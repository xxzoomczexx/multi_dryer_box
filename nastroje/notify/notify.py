"""Notifikace sušiček do ntfy.

Odebírá telemetrii boxů (drybox/status/#) z Mosquitta na rpi4 a při změně stavu pošle
upozornění do ntfy: dosušeno / zastaveno, chyba, box offline a zase online.
Nastavení přes proměnné prostředí (viz .env.example).
"""

import json
import os
import threading
import time
import urllib.request

import paho.mqtt.client as mqtt

MQTT_HOST = os.environ.get("MQTT_HOST", "127.0.0.1")
MQTT_PORT = int(os.environ.get("MQTT_PORT", "1883"))
MQTT_USER = os.environ.get("MQTT_USER", "notify")
MQTT_PASS = os.environ.get("MQTT_PASS", "")
MQTT_TOPIC = os.environ.get("MQTT_TOPIC", "drybox/status/#")
NTFY_URL = os.environ.get("NTFY_URL", "http://127.0.0.1:2586").rstrip("/")
NTFY_TOPIC = os.environ.get("NTFY_TOPIC", "susicka")
DASHBOARD_URL = os.environ.get("DASHBOARD_URL", "")
OFFLINE_S = int(os.environ.get("OFFLINE_S", "120"))

ERRORS = {
    "sht_chamber": "nečte čidlo v komoře",
    "ntc": "chyba čidla topení",
    "overheat": "přehřátá komora",
    "no_heat": "topení nehřeje",
    "no_airflow": "neproudí vzduch",
}

boxes = {}          # id -> {"data": poslední telemetrie, "seen": čas, "offline": bool}
lock = threading.Lock()
connected = False


def box_name(d):
    name = d.get("name") or d.get("id", "?")
    return f"{name} ({d['type']})" if d.get("type") else name


def readings(d):
    parts = []
    if d.get("temp") is not None:
        parts.append(f"{d['temp']:.1f} °C")
    if d.get("hum") is not None:
        parts.append(f"{d['hum']:.0f} %RH")
    if d.get("weight") is not None:
        parts.append(f"{d['weight']:.0f} g")
    return ", ".join(parts)


def evaluate(prev, cur):
    """Porovná předchozí a novou telemetrii boxu, vrátí seznam notifikací (dict pro ntfy)."""
    out = []
    name = box_name(cur)
    now_st = cur.get("status")
    was_st = prev.get("status") if prev else None

    if now_st == "error" and was_st != "error":
        code = cur.get("error") or ""
        text = cur.get("error_msg") or ERRORS.get(code, code) or "neznámá chyba"
        out.append(dict(title=f"Chyba: {name}", message=f"{text}. Topení je vypnuté, potvrdit tlačítkem Zastavit.",
                        priority=5, tags=["rotating_light"]))

    if was_st == "drying" and now_st in ("storing", "idle"):
        auto = cur.get("dry_mode") == "auto"
        checks_ok = (cur.get("dry_checks") or 0) >= (cur.get("dry_checks_need") or 99)
        rem = prev.get("remaining_min")
        time_up = rem is not None and 0 <= rem <= 1
        after = "skladuje" if now_st == "storing" else "topení vypnuto"
        info = readings(cur)
        if auto and checks_ok:
            out.append(dict(title=f"Dosušeno: {name}", message=f"Filament už nepouští vlhkost, {after}. {info}",
                            priority=4, tags=["white_check_mark"]))
        elif now_st == "storing" or time_up:
            if auto:
                title, msg = f"Konec sušení: {name}", f"Uplynula maximální doba, suchý stav se nepotvrdil, {after}. {info}"
            else:
                title, msg = f"Dosušeno: {name}", f"Nastavený čas uplynul, {after}. {info}"
            out.append(dict(title=title, message=msg, priority=4, tags=["white_check_mark"]))
        else:
            out.append(dict(title=f"Zastaveno: {name}", message=f"Sušení bylo zastaveno. {info}",
                            priority=2, tags=["stop_button"]))
    return out


def send(n):
    body = {"topic": NTFY_TOPIC, **n}
    body["message"] = body["message"].strip()
    if DASHBOARD_URL:
        body["click"] = DASHBOARD_URL
    req = urllib.request.Request(NTFY_URL + "/", data=json.dumps(body).encode("utf-8"),
                                 headers={"Content-Type": "application/json"}, method="POST")
    try:
        with urllib.request.urlopen(req, timeout=10) as r:
            print(f"[ntfy] {r.status} {n['title']}", flush=True)
    except Exception as e:
        print(f"[ntfy] chyba odeslání: {e}", flush=True)


def on_connect(client, userdata, flags, reason, props):
    global connected
    print(f"[mqtt] připojeno: {reason}", flush=True)
    client.subscribe(MQTT_TOPIC)
    with lock:
        connected = True
        now = time.time()
        for b in boxes.values():      # výpadek služby není výpadek boxu
            b["seen"] = now


def on_disconnect(client, userdata, flags, reason, props):
    global connected
    print(f"[mqtt] odpojeno: {reason}", flush=True)
    with lock:
        connected = False


def on_message(client, userdata, msg):
    try:
        cur = json.loads(msg.payload)
    except ValueError:
        return
    box_id = str(cur.get("id") or msg.topic.rsplit("/", 1)[-1])
    cur["id"] = box_id
    with lock:
        b = boxes.get(box_id)
        prev = b["data"] if b else None
        notes = evaluate(prev, cur)
        if b and b["offline"]:
            notes.append(dict(title=f"Zase online: {box_name(cur)}", message=f"Box se znovu ozval. {readings(cur)}",
                              priority=3, tags=["signal_strength"]))
        boxes[box_id] = {"data": cur, "seen": time.time(), "offline": False}
    for n in notes:
        send(n)


def watch_offline():
    while True:
        time.sleep(10)
        notes = []
        with lock:
            if not connected:
                continue
            now = time.time()
            for b in boxes.values():
                d = b["data"]
                if not b["offline"] and d.get("status") in ("drying", "storing") and now - b["seen"] > OFFLINE_S:
                    b["offline"] = True
                    notes.append(dict(title=f"Box offline: {box_name(d)}",
                                      message=f"Během sušení přes {OFFLINE_S // 60} min neposlal data. Box topí dál sám, "
                                              "ale není vidět – zkontroluj napájení a Wi-Fi.",
                                      priority=5, tags=["warning"]))
        for n in notes:
            send(n)


def main():
    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="drybox-notify")
    client.username_pw_set(MQTT_USER, MQTT_PASS)
    client.on_connect = on_connect
    client.on_disconnect = on_disconnect
    client.on_message = on_message
    client.reconnect_delay_set(1, 30)
    threading.Thread(target=watch_offline, daemon=True).start()
    print(f"[start] {MQTT_HOST}:{MQTT_PORT} {MQTT_TOPIC} -> {NTFY_URL}/{NTFY_TOPIC}", flush=True)
    client.connect(MQTT_HOST, MQTT_PORT, keepalive=60)
    client.loop_forever(retry_first_connection=True)


if __name__ == "__main__":
    main()
