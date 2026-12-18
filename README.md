# 📦 Modulární sušička filamentu – firmware

Firmware sušicího boxu na filament. Každý box je **samostatná deska** (RP2350A jako Pico 2 + Wi-Fi modul RM2
jako Pico 2 W), která měří, reguluje a sama posílá telemetrii přes Wi-Fi a MQTT a přijímá příkazy a nastavení
z webového dashboardu.

## 🔌 Hardware a řízení

Ovladače v `hw.c` jsou převzaté z testovacího firmwaru `test_desky/`, se kterým byla deska oživena.

| Část | Pin | Použití ve firmwaru |
| :--- | :--- | :--- |
| SHT40 v komoře (J6) | I2C1 GP2/GP3 | teplota a vlhkost komory = regulovaná veličina |
| SHT40 venku (J11) | I2C0 GP8/GP9 | okolí, pro rozhodnutí o větrání |
| NTC 100k na chladiči | GP28 (ADC2, J12) | hlídání přehřátí topení (medián z 5 měření) |
| HX711 + tenzometr (J7) | GP4 DT / GP5 SCK | hmotnost cívky, průměr 10 s, tára a kalibrace z webu |
| Topení HS50 (J5, Q1) | GP14 | PI regulátor, spínání v 10s okně, střída max. 85 % |
| Cirkulační ventilátor (J8) | GP13 PWM 25 kHz | při ohřevu, po vypnutí doběh do vychladnutí chladiče |
| Odtahový ventilátor (J9) | GP12 PWM 25 kHz | větrání 20 s, když AH uvnitř > venku + 3 g/m³ (pauza 3 min) |
| Tlačítko SW1 | GP15 | spustit / zastavit sušení |

**Režimy sušení:** *na čas* (nastavená doba, 0 = bez omezení) nebo *do sucha*. Do sucha box opakuje
cyklus: provětrat 20 s → 1 min promíchat → 10 min měřit, jak rychle v zavřené komoře roste absolutní vlhkost
(lineární regrese ze vzorků SHT40 po 2 s). Hned po provětrání je v komoře málo vody, takže netěsnostmi skoro nic
neuniká a nárůst odpovídá tomu, kolik vody filament ještě pouští. Samotné ustálení vlhkosti nestačí – ustálí se
i u mokrého filamentu, když přítok vody = únik. Konec: 3 měření po sobě pod 1 g/m³ za hodinu a aspoň 2 h sušení
(jádro cívky schne pomaleji než povrch); `duration_min` je pak jen pojistka (0 = 24 h). Měří se jen čidlem v komoře,
takže nevadí výrobní odchylka mezi dvěma SHT40. Měření začíná 20 min po dosažení cílové teploty. Limity jsou v `main.c`
(`AUTO_*`) a ještě nejsou ověřené na skutečném filamentu.

**Bezpečnost:** po startu je vše vypnuté; sušení nejde spustit bez platného SHT40 v komoře a NTC;
chladič nad 85 °C = střída se snižuje, nad 100 °C = topení vypnuto (TCO 133 °C na J13 je hardwarová pojistka);
komora nad strop + 10 °C, porucha čidla nebo topení, které nehřeje (5 min naplno bez nárůstu teploty), = chyba,
topení vypnuto, potvrzuje se příkazem `stop`; watchdog 8 s. Parametry regulace jsou v `main.c` (laditelné).

---

## 🧪 Stav a další testy

**Stav (18. 12. 2026):** ostrý firmware s ovladači z oživení (`test_desky/`) je nahraný v desce, připojuje se
k brokeru a dashboard ho zobrazuje. Ověřené je zatím jen bez připojených čidel: start sušení se odmítne chybou
`sht_chamber` a topení zůstane vypnuté. **Další krok: otestovat čidla, topení a všechny periferie s novým firmwarem.**

Postup (výpis na konzoli COM6, 115200 Bd, a telemetrie na dashboardu):

- [ ] **SHT40 v komoře (J6) a venku (J11):** teplota a vlhkost dávají smysl; obě čidla vedle sebe ukazují
      podobné hodnoty (odchylka mezi nimi ovlivní větrání podle rozdílu vlhkosti).
- [ ] **NTC na chladiči (J12, pull-up 22k):** za studena zhruba pokojová teplota (bez čidla ukazuje ~100 °C),
      po zahřátí rukou roste.
- [ ] **Váha (HX711, J7):** tára prázdné kolébky a kalibrace závažím známé hmotnosti v nastavení na webu;
      hmotnost drží stabilně, tára a kalibrace přežijí restart.
- [ ] **Ventilátory (J8, J9):** cirkulační běží při ohřevu a po vypnutí dobíhá, dokud chladič nevychladne;
      odtah se zapne při větrání.
- [ ] **Topení (J5):** krátké sušení s nízkým cílem (35–40 °C) **pod dohledem**: sledovat střídu, teplotu
      komory a chladiče; cíl se dosáhne a udrží bez velkého překmitu; „Zastavit“ topení vypne.
- [ ] **Pojistky:** odpojení SHT40 nebo NTC za běhu = chyba a topení vypnuté; omezení výkonu při teplém chladiči;
      kontrola účinnosti topení nehlásí falešnou chybu.
- [ ] **Regulace:** doladit `PI_KP` / `PI_KI` a limity chladiče v `main.c` podle naměřeného průběhu.
- [ ] **Režim „do sucha“:** sušení vlhkého a suchého filamentu, zapsat `dry_rate` z telemetrie a podle toho
      upravit práh `AUTO_DRY_RATE`.

## 🏗️ Architektura

```
 Box (RP2350A + RM2) ──Wi-Fi──► internet ──TLS :10000──► Tailscale Funnel ──► Mosquitto (Raspberry Pi 4)
                                                                                    │
                     Dashboard (prohlížeč) ◄──wss /mqtt (jen vlastní zařízení)──────┘
```

- **Vlastní broker** Mosquitto na Raspberry Pi 4 – žádný veřejný broker. Vyžaduje jméno a heslo,
  každý účet smí jen svoje topicy (ACL): `drybox` publikuje telemetrii a čte příkazy, `dashboard` naopak.
- **Tailscale Funnel** zpřístupní broker z libovolné sítě (doma, ve škole, z hotspotu) bez otevírání portů
  na routeru. Spojení je šifrované (TLS 1.2) a box ověřuje certifikát serveru (`ca_cert.h`, ISRG Root X1/X2).
- **ID boxu** = výrobní číslo čipu (16 hex znaků) → dashboard sám přidá kartu nového boxu.

---

## 📡 MQTT

| Topic | Směr | Obsah |
| :--- | :--- | :--- |
| `drybox/status/<ID>` | box → web | telemetrie 1× za sekundu (a hned po změně) |
| `drybox/commands/<ID>` | web → box | příkaz pro konkrétní box |
| `drybox/commands` | web → boxy | příkaz pro všechny (s polem `"id"` jen pro vybraný) |

**Telemetrie:**
```json
{"id": "92F9A8974326FCBF", "name": "Sušička", "status": "drying", "dry_state": 1, "error": null, "error_msg": "",
 "type": "PETG", "target_temp": 65.0, "duration_min": 240, "remaining_min": 212, "store_temp": 0.0, "max_temp": 65.0,
 "heater_on": true, "heater_duty": 62, "fan": 100, "vent": 0, "tared": true,
 "temp": 58.3, "hum": 12.1, "ah": 15.2, "temp_out": 23.0, "hum_out": 45.0, "ah_out": 9.3,
 "heater_temp": 78.4, "weight": 1012.6, "dry_mode": "auto", "dry_checks": 1, "dry_checks_need": 3, "dry_rate": 0.62}
```
`status`: `idle` / `drying` / `storing` / `error` (`error` = kód chyby: `sht_chamber`, `ntc`, `overheat`,
`no_heat`, `no_airflow`); `remaining_min` = −1, když neběží časovač; neplatné čidlo = `null`.

**Příkazy:**
```json
{"cmd": "start"}            {"cmd": "stop"}            {"cmd": "toggle"}
{"cmd": "set_material", "type": "PETG"}
{"cmd": "config", "name": "Box 1", "type": "PETG", "target_temp": 60, "duration_min": 240, "store_temp": 0}
{"cmd": "config", "dry_mode": "auto", "duration_min": 480}     (do sucha, pojistka 8 h; "time" = na čas)
{"cmd": "tare"}             {"cmd": "calibrate", "grams": 167}
```
- `stop` zároveň potvrdí (zruší) chybu.
- `tare` = prázdná kolébka (měří 3 s), `calibrate` = po táře závaží známé hmotnosti. Ukládá se do flash.
- `set_material` nastaví materiál a k němu doporučenou teplotu a dobu (profily v `main.c` a stejně na webu).
- `config` může obsahovat libovolnou podmnožinu polí. Teplota se omezí stropem `MAX_CHAMBER_TEMP_C`
  (box z PETG = 65 °C), `duration_min` 0 = bez omezení (max. 72 h), `store_temp` 0 = po dosušení vypnout,
  jinak udržovací teplota 30–45 °C.
- Nastavení se ukládá do **flash** (poslední sektor), takže vydrží reset i odpojení napájení.
  Po zapnutí je ohřev z bezpečnostních důvodů vždy vypnutý.

---

## 🚀 Sestavení a nahrání

### 1. Konfigurace
```bash
cp config.h.example config.h
```
V `config.h` vyplňte Wi-Fi (volitelně záložní sítě `WIFI_SSID_2/3`, např. hotspot), adresu brokeru
a heslo účtu `drybox`. Soubor `config.h` je v `.gitignore`.

### 2. Kompilace
Projekt ve VS Code s rozšířením **Raspberry Pi Pico** (Pico SDK 2.3.1), deska `pico2_w`:
```bash
cmake -B build -S . -G Ninja -DPICO_BOARD=pico2_w
cmake --build build
```

### 3. Nahrání přes SWD (Raspberry Pi Debug Probe)
Deska nemá USB, programuje se přes SWD. Zapojení:

| Deska | Debug Probe |
| :--- | :--- |
| J3.1 SWDIO | „D“ žlutý (SD) |
| J3.2 SWCLK | „D“ oranžový (SC) |
| J3.3 GND | „D“ černý |
| J2.1 GP0 (TX desky) | „U“ žlutý (RX sondy) |
| J2.2 GP1 (RX desky) | „U“ oranžový (TX sondy) |
| J2.3 GND | „U“ černý |

Nahrání: ve VS Code **Flash Project (SWD)**, nebo
```powershell
openocd -f interface/cmsis-dap.cfg -f target/rp2350.cfg -c "adapter speed 5000" -c "program build/drybox_firmware.elf verify reset exit"
```
Konzole: COM port Debug Probe, **115200 Bd**. Klávesa `s` přepne sušení (stejně jako tlačítko SW1).

---

## 💻 Software

| Vrstva | Technologie |
| :--- | :--- |
| Firmware | C, Pico SDK 2.3.1, lwIP MQTT, mbedtls 3.6 (TLS) |
| Broker | Mosquitto 2 (Docker na Raspberry Pi 4), Tailscale Funnel |
| Dashboard | větev `WEB` – HTML + JavaScript, vlastní CSS (styl Terminál 95), MQTT.js, Chart.js |
