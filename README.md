# Firmware sušičky filamentu

Program pro řídicí desku boxu (RP2350A s Wi-Fi modulem RM2). Měří teplotu, vlhkost a hmotnost cívky, reguluje topení, větrá a přes MQTT posílá data na web, odkud se box i ovládá.

## Co dělá

- topí na nastavenou teplotu a hlídá teplotu topení; při chybě čidla nebo přehřátí topení vypne
- větrá, když je v komoře vlhčí vzduch než venku
- suší nastavenou dobu, nebo dokud z filamentu odchází vlhkost (režim „do sucha“)
- váží cívku, tára a kalibrace se dělají z webu
- nastavení si pamatuje i po vypnutí, ale po zapnutí sám nikdy nezačne topit

Ovladače čidel a výstupů (`hw.c`) jsou převzaté z testovacího programu `test_desky/`, se kterým jsem desku oživoval.

## Zapojení

| Pin | Co je připojené |
|---|---|
| GP2, GP3 | SHT40 v komoře (J6) |
| GP8, GP9 | SHT40 venku (J11) |
| GP28 | teplotní čidlo topení NTC 100k (J12, pull-up 22k) |
| GP4, GP5 | váha HX711 (J7) |
| GP14 | topení (J5) |
| GP13 | ventilátor v komoře (J8) |
| GP12 | odtahový ventilátor (J9) |
| GP15 | tlačítko SW1 – spustí nebo zastaví sušení |
| GP0, GP1 | sériová konzole (J2) |

## Stav a testy

Firmware je nahraný v desce, připojuje se k brokeru a web ho zobrazuje. Zatím jsem ho zkoušel jen bez připojených čidel, takže teď přijde na řadu test se vším zapojeným:

- [ ] obě čidla SHT40 ukazují rozumnou teplotu a vlhkost a navzájem se moc neliší
- [ ] čidlo topení ukazuje za studena pokojovou teplotu (bez čidla ukazuje kolem 100 °C)
- [ ] váha: tára, kalibrace závažím, hodnota drží a přežije restart
- [ ] ventilátory: v komoře běží při topení a chvíli po něm, odtah se zapne při větrání
- [ ] topení: krátké sušení na 35–40 °C pod dohledem, cíl se udrží a „Zastavit“ topení vypne
- [ ] pojistky: odpojené čidlo za běhu vypne topení
- [ ] doladit regulaci (`PI_KP`, `PI_KI`) a limity v `main.c`
- [ ] režim do sucha: vyzkoušet na vlhkém a suchém filamentu a upravit práh `AUTO_DRY_RATE`

## Sestavení a nahrání

1. Zkopírovat `config.h.example` na `config.h` a vyplnit Wi-Fi, adresu brokeru a heslo (soubor je v `.gitignore`).
2. Přeložit ve VS Code s rozšířením Raspberry Pi Pico (Pico SDK 2.3.1, deska `pico2_w`), nebo ručně:
   ```bash
   cmake -B build -S . -G Ninja -DPICO_BOARD=pico2_w
   cmake --build build
   ```
3. Deska nemá USB, nahrává se přes SWD sondou Raspberry Pi Debug Probe (ve VS Code „Flash Project (SWD)“):
   ```powershell
   openocd -f interface/cmsis-dap.cfg -f target/rp2350.cfg -c "adapter speed 5000" -c "program build/drybox_firmware.elf verify reset exit"
   ```

| Deska | Debug Probe |
|---|---|
| J3.1 SWDIO | „D“ žlutý |
| J3.2 SWCLK | „D“ oranžový |
| J3.3 GND | „D“ černý |
| J2.1 GP0 (TX) | „U“ žlutý |
| J2.2 GP1 (RX) | „U“ oranžový |
| J2.3 GND | „U“ černý |

Konzole běží na COM portu sondy, 115200 Bd (v terminálu zapnout DTR). Klávesa `s` spustí nebo zastaví sušení.

## Komunikace

Box posílá jednou za sekundu stav a hodnoty čidel jako JSON na `drybox/status/<ID>`. ID je výrobní číslo čipu, takže každý box se na webu objeví sám. Příkazy přijímá na `drybox/commands/<ID>`:

```json
{"cmd": "start"}   {"cmd": "stop"}   {"cmd": "set_material", "type": "PETG"}
{"cmd": "config", "name": "Box 1", "target_temp": 60, "duration_min": 240, "dry_mode": "auto"}
{"cmd": "tare"}    {"cmd": "calibrate", "grams": 167}
```

Broker je Mosquitto na mém Raspberry Pi s heslem. Z jiné sítě se k němu box dostane přes Tailscale Funnel, spojení je šifrované (TLS).

Na stejném Raspberry Pi běží malá služba ze složky `nastroje/notify/`, která mi přes ntfy pošle na mobil upozornění, když je filament dosušený, když box hlásí chybu nebo když během sušení přestane posílat data.
