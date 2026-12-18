# Firmware sušičky – podrobnosti pro Clauda (větev FIRMWARE)

Firmware řídicí desky boxu (RP2350A + RM2). **Hlavní `CLAUDE.md` projektu je ve větvi PCB** (přehled, pravidla, stav,
hardware, mechanika) – pokud ho nemáš v kontextu, přečti si ho jako první (cesty níže). README v této větvi je
krátké pro lidi; pravidla psaní jsou v hlavním `CLAUDE.md`, sekce „Dvě vrstvy dokumentace“.

## Větve a cesty – kde hledat, co v téhle větvi není

Projekt je jeden GitHub repozitář (`xxzoomczexx/multi_dryer_box`, veřejný) se čtyřmi větvemi. **Každá větev má vlastní
`CLAUDE.md`** s podrobnostmi ke svému kódu. Když při práci v jedné větvi potřebuješ změnit nebo pochopit jinou
(např. děláš web a musíš upravit firmware), **nejdřív si přečti `CLAUDE.md` té druhé větve** a pak pracuj v její složce
(commit patří do větve, které se změna týká).

| Větev | Co v ní je | Co najdeš v jejím `CLAUDE.md` |
|---|---|---|
| `PCB` | KiCad projekt, mechanika (Fusion skripty), nákup, oživení, **hlavní `CLAUDE.md`** | přehled projektu, pravidla, stav; deska → `.claude/deska.md`, mechanika boxu → `.claude/mechanika.md`, uživatel a postupy → `.claude/pamet.md` |
| `FIRMWARE` | C, Pico SDK (`main.c`, `hw.c`, `test_desky/`) | logika řízení, režimy, do sucha, **MQTT protokol**, sestavení, SWD, konzole, testy |
| `WEB` | dashboard `index.html` (GitHub Pages) | styl Terminál 95, struktura JS, nasazení na rpi4, testování |
| `main` | jen přehledové README (výchozí větev na GitHubu) | nemá `CLAUDE.md` |

Složky se na uživatelových dvou PC liší (vždy ověř `git worktree list` a `git branch -vv`; v bare repu spouštět git
příkazy uvnitř podsložek):

| Větev | PC s bare repem | PC s oddělenými složkami (vedle sebe v `susicka_filamentu/`) |
|---|---|---|
| `PCB` | `multi_dryer_box_PCB/PCB/` | `multi_dryer_box_PCB/` (samostatný klon jen větve PCB) |
| `FIRMWARE` | `multi_dryer_box_PCB/FIRMWARE/` | `multi_dryer_box/` |
| `WEB` | `multi_dryer_box_PCB/WEB/` | `multi_dryer_box_WEB/` (worktree repa `multi_dryer_box`) |

Na PC s oddělenými složkami je v repu `multi_dryer_box` i stará lokální větev `PCB` (pozadu) – nepoužívat, PCB je
v `multi_dryer_box_PCB/`.

Když druhá větev není na disku:
1. přečíst bez checkoutu: `git fetch origin <VĚTEV>` a `git show FETCH_HEAD:CLAUDE.md` (funguje i v klonu jen s PCB),
   nebo veřejně `https://raw.githubusercontent.com/xxzoomczexx/multi_dryer_box/<VĚTEV>/CLAUDE.md`;
2. kvůli úpravám si ji vyzvednout jako worktree vedle (`git worktree add ../<složka> <VĚTEV>`) – novou složku
   nejdřív navrhnout uživateli.

## Pravidla pro tuhle větev

- Topení nespouštět na dálku (MQTT `start`, konzole `s`) bez výslovného souhlasu uživatele.
- `config.h` (Wi-Fi, broker, heslo účtu `drybox`) je v `.gitignore`; do gitu jen `config.h.example` bez údajů.
- Profily materiálů `k_profiles[]` v `main.c` musí sedět s `PROFILES` ve WEB `index.html`.
- Změna telemetrie nebo příkazů = upravit i web (WEB `index.html`: `processTelemetry`, konfigurační okno)
  a sekci „MQTT protokol“ níže.

## Soubory

| Soubor | Co dělá |
|---|---|
| `main.c` | logika: stavy, PI regulace, ventilátory a větrání, do sucha, chyby, MQTT, konfigurace ve flash, konzole |
| `hw.c`, `hw.h` | ovladače z oživení: SHT40 ×2, NTC, HX711, PWM, topení (převzaté z `test_desky` beze změny) |
| `config.h.example` → `config.h` | Wi-Fi (+ záložní `WIFI_SSID_2/3`), broker, port 10000, TLS, uživatel a heslo |
| `ca_cert.h`, `mbedtls_config.h`, `lwipopts.h` | TLS (ISRG Root X1 + X2) a nastavení lwIP |
| `test_desky/` | testovací firmware pro oživení a diagnostiku (přepínače `TEST_*`, návod v PCB `OZIVENI.md`) |
| `serial_mqtt_bridge.py`, `requirements.txt` | starý most USB → MQTT z doby Pico W a veřejného brokeru; ostrý firmware ho nepotřebuje |
| `build/` | poslední `drybox_firmware.elf` / `.uf2` |

Mimo git leží ve složce staré soubory z routování desky ze září 2026 (`susicka.dsn/.ses`, `test_netlist*.net`,
`susicka_filamentu-backups/`, `logs/`) a `zadani/zadani_maturitni_prace.png` (zadání práce). DRC/ERC výpisy smazány 2026-12-19.

## Sestavení a nahrání

- Firmware ve větvi FIRMWARE je od 2026-12-18 ostrý pro tuto desku (RP2350A + RM2), web ve větvi WEB k němu patří.
  ID z výrobního čísla (FIRMWARE `42b6fb4`) přepsal commit `6957c26` zpátky na MAC % 8 → 2026-12-18 znovu vráceno.
  Firmware: deska `pico2_w` (CMake default), konzole na UART0 (GP0/GP1, J2) místo USB, nahrává se přes SWD (`.elf`).
  Projekt používá Pico SDK 2.3.1 / toolchain 15_2_Rel1; ve VS Code otevírat přímo složku firmwaru
  (`FIRMWARE/` nebo `multi_dryer_box/`), ne kořen.
- Rozšíření VS Code má vlastní nástroje v `~/.pico-sdk/` (nejsou v PATH): cmake `~/.pico-sdk/cmake/v4.3.4/bin/cmake.exe`,
  openocd `~/.pico-sdk/openocd/0.12.0+dev/openocd.exe -s ~/.pico-sdk/openocd/0.12.0+dev/scripts -f interface/cmsis-dap.cfg
  -f target/rp2350.cfg -c "adapter speed 5000" -c "program build/drybox_firmware.elf verify reset exit"`.
  Zapojení sondy (SWD J3, UART J2) je v README.

## Konzole

- **Konzole**: UART0 J2 → Debug Probe COM6, 115200 8N1. Po startu banner + ID, `[WIFI]`, `[MQTT]`, pak každou
  sekundu `[TELEMETRY] {json}` (jen když je MQTT spojení); události `[ČIDLA]`, `[STAV]`, `[CHYBA]`, `[REGULACE]`,
  `[VĚTRÁNÍ]`, `[VÁHA]`, `[CONFIG]`. Klávesa `s` / mezera = start/stop sušení (jako SW1). Debug Probe posílá data jen při zapnutém **DTR** (v PowerShellu `DtrEnable = $true`). COM6 umí mít obsazený
  sériový monitor uživatele → pak číst telemetrii z brokeru (`drybox/status/#`).

## Logika ostrého firmwaru

- **Nastavení boxu přes web** (displej a enkodér na desce nejsou): ozubené kolečko na kartě → název, materiál,
  teplota (strop `MAX_CHAMBER_TEMP_C` = 65 °C kvůli PETG boxu), délka sušení (0 = bez limitu, max 72 h), po dosušení
  vypnout / skladovat 30–45 °C. Firmware ukládá do posledního sektoru flash (`flash_safe_execute`), po startu je
  ohřev vždy vypnutý. Profily materiálů jsou stejné v `main.c` i `index.html`.
- **Ostrý firmware (2026-12-18)**: simulace nahrazena skutečným hardwarem – ovladače `hw.c` převzaté z `test_desky`
  (SHT40 ×2, NTC GP28, HX711, PWM ventilátorů, topení GP14). Regulace: PI na teplotu komory (SHT40 J6), okno 10 s,
  střída max. 85 %, Kp 0,10 / Ki 0,0005 (NEODLADĚNO – ladit při testu v boxu). Chladič NTC: > 85 °C ubírá, > 100 °C vypne.
  Odtah: AH uvnitř > venku + 3 g/m³ → 20 s, pauza 3 min, jen při sušení. Cirkulace při ohřevu + doběh (min 1 min / NTC > 45 °C).
  Chyby (topení vyp., potvrzení `stop`): sht_chamber, ntc, overheat (komora > strop + 10), no_heat / no_airflow
  (5 min střída ≥ 70 % a komora +< 0,5 °C). Váha: průměr 10 s, tára/kalibrace z webu do flash (výchozí 518 bodů/g,
  hmotnost = (raw − tára) / měřítko). Watchdog 8 s, Wi-Fi neblokující (regulace běží i při výpadku sítě).
  Ostrý firmware **staví na ovladačích z oživení** (`test_desky` beze změny, dál slouží k diagnostice); nová je jen logika nad nimi.
  Ověřeno 2026-12-18 jen bez připojených čidel (start odmítnut chybou sht_chamber); **topení s novým firmwarem zatím netestované**.
- NTC: medián z 5 měření (`NTC_MEDIAN_N`, odmítne ojedinělé skoky z oživení), rozpojení/zkrat se pozná podle odporu
  (> 400 kΩ / < 100 Ω), ne podle surové hodnoty ADC (rozpojené NTC dává jen ~3941). Konstanty jsou na začátku `main.c`
  (`PI_*`, `HEATSINK_*`, `FAN_*`, `VENT_*`, `AUTO_*`, `MAX_*`), konfigurace ve flash má `CONFIG_VERSION 3`.

### Režimy (✅ jak je to v ostrém firmwaru 2026-12-18)
| Režim | Topení | Ventilátor | Větrání | Konec |
|---|---|---|---|---|
| Sušení – na čas | PI na cílovou teplotu (okno 10 s, max 85 %) | běží | když AH uvnitř > venku + 3 g/m³ | nastavená doba (0 = bez limitu) |
| Sušení – do sucha | totéž | běží | navíc provětrání před každým měřením | nárůst AH v komoře < 1 g/m³/h 3× po sobě, min. 2 h (ne „vlhkost se zploští“ – viz níže) |
| Skladování | udržovací 30–45 °C, nebo vypnuto | při ohřevu | ne | – (silikagel) |
| Tisk z boxu | 💡 zatím není | | | |

Profily: PLA 45–50 °C (při tisku 40–45), PETG 60–65, TPU ~45–55, ABS/PA 70–80+.

- **Režim „do sucha“ (2026-12-18, nápad uživatele)**: místo pevné doby suší, dokud filament pouští vlhkost.
  Cyklus provětrat 20 s → 1 min → 10 min měřit nárůst AH v zavřené komoře (regrese, jen SHT40 v komoře → nevadí
  odchylka mezi čidly). Hotovo = 3 měření po sobě < 1 g/m³/h a ≥ 2 h; `duration_min` = pojistka (0 = 24 h, web
  předvyplní 2× profil). Proč ne „vlhkost se přestala měnit“: ustálí se i mokrý filament (přítok = únik netěsnostmi).
  Konstanty `AUTO_*` v `main.c` NEOVĚŘENÉ – při testu s mokrým a suchým filamentem odečíst `dry_rate` z telemetrie
  a podle toho upravit práh. Možné rozšíření: druhé potvrzení přes úbytek hmotnosti (pozor na teplotní drift tenzometru).
- V kódu: `auto_dry_task()` (volá se v hlavní smyčce za `drying_check_timer()`, lineární regrese nárůstu AH),
  `drying_finish()`, `drying_limit_min()`. Měřit začne 20 min po prvním dosažení cíle (`AUTO_SETTLE_MS`), během
  měřicího okna se nevětrá podle prahu; okno skončí dřív, když AH vzroste o víc než 3 g/m³ (`AUTO_EARLY_RISE_AH`).
  Telemetrie: `dry_mode`, `dry_checks`, `dry_checks_need`, `dry_rate` (g/m³/h).

## MQTT

- MQTT (od 2026-12-18): **vlastní broker Mosquitto na rpi4 uživatele** (Docker `~/mqtt`, heslo + ACL), Pico se připojuje
  přes **Tailscale Funnel** `<rpi4>.ts.net:10000` (TLS 1.2, ověření certifikátu ISRG Root X1/X2 v `ca_cert.h`, SNI),
  funguje z libovolné sítě (otestováno přes mobilní hotspot). Účty: `drybox` (deska), `dashboard` (web), `monitor`
  (Uptime Kuma). Dashboard běží i na rpi4 (Caddy :8447, `/mqtt` = websocket, jen zařízení uživatele).
  Veřejný `test.mosquitto.org` se už nepoužívá.
- Topicy: `drybox/status/{id}` (JSON 1 Hz: stav, chyba, nastavení, čidla komory/venku/chladiče, váha, topení,
  ventilátory, režim do sucha), příkazy `drybox/commands/{id}` (i společný `drybox/commands` s polem id): `start`,
  `stop` (zároveň potvrdí chybu), `toggle`, `set_material`, `config` (name, type, target_temp, duration_min, store_temp,
  dry_mode), `tare`, `calibrate`. Úplný formát v sekci „MQTT protokol“ níže (README firmwaru je jen stručné).

### MQTT protokol (podrobně, přesunuto z FIRMWARE README 2026-12-18)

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

## Stav desky a testy

- **Stav desky 2026-12-18** (konzole COM6 + MQTT, box online přes hotspot): čidla **nejsou připojená** → očekávané hodnoty
  `temp`/`hum`/`temp_out` = null (SHT40 neodpovídá), `heater_temp` ≈ 101,6 °C (NTC / pull-up 22k na J12 nezapojený → ADC
  u maxima, čte se jako horký = bezpečná strana, start nejde), `weight` null (HX711 / tára). Nejde o chybu firmwaru.
- **Další krok – první test s čidly** (spouští uživatel u desky, ne na dálku): zapojit SHT40 J6 + J11, NTC + 22k na J12,
  HX711 → zkontrolovat pokojové hodnoty místo null / ~100 °C → tára prázdné kolébky a kalibrace závažím v nastavení
  na webu → krátké sušení s nízkým cílem (35–40 °C) a sledovat střídu, T komory, T NTC → doladit Kp/Ki a limity chladiče.
- Checklist testů je v `README.md` (sekce „Stav a testy“) – po testu odškrtnout a výsledky zapsat sem.
- Naměřené hodnoty z oživení (HX711 518 bodů/g, zatížení → hodnota roste; topení, NTC, úbytky na spojích, odhad
  výkonu a ztrát komory, nápad na hlídání účinnosti topení) jsou v PCB `.claude/deska.md`, sekce „Osazení“.

## Notifikace do ntfy (běží od 2026-12-19)

Kód je v `nastroje/notify/` (`notify.py`, `Dockerfile`, `docker-compose.yml`, `.env.example`), na rpi4 nasazený
v `~/drybox-notify` (kontejner `drybox-notify`, `restart: unless-stopped`, síť host). `.env` s heslem je jen na rpi4
(práva 600, v gitu ignorovaný); obsahuje i adresu dashboardu pro proklik (název tailnetu → nesmí do gitu).

- Služba odebírá `drybox/status/#` z Mosquitta (`127.0.0.1:1883`, účet `notify` jen s `topic read drybox/status/#`,
  heslo v `/root/mqtt-credentials.txt`) a posílá JSON na ntfy `http://127.0.0.1:2586/` do topicu `susicka`
  (ntfy běží v `~/monitoring`, bez přihlášení, ven jen přes Caddy v tailnetu; `pi-alerty` je monitoring Pi).
- Události (`evaluate()` porovná předchozí a novou telemetrii boxu):
  - chyba: `status` → `error`, priorita 5, text z `error_msg` (nebo kódu chyby); i když je box v chybě už při startu služby;
  - `drying` → `storing`/`idle`: do sucha s `dry_checks` ≥ `dry_checks_need` → „Dosušeno“ (4); do sucha bez
    potvrzení po pojistce → „Konec sušení“ (4); na čas s předchozím `remaining_min` 0–1 nebo přechod do `storing`
    → „Dosušeno“ (4); jinak ruční stop → „Zastaveno“ (2);
  - box offline: ve stavu `drying`/`storing` přes `OFFLINE_S` (120 s) bez telemetrie → priorita 5, po návratu
    „Zase online“ (3). Když se odpojí sama služba, časy se po připojení obnoví (žádné falešné offline).
- Ověřeno 2026-12-19 smyšleným boxem `TEST-NOTIFIKACE` (zprávy publikované účtem `mira`): „Dosušeno“ i „Chyba“
  dorazily do ntfy s prioritou a proklikem, uživatel je dostal na mobil a proklik otevřel dashboard; skutečný box
  (nečinný) služba odebírá. Skutečné sušení zatím neproběhlo.
- Nasazení změn: `scp notify.py Dockerfile docker-compose.yml` do `~/drybox-notify/` a tam `docker compose up -d --build`;
  log `docker logs drybox-notify`. Při zakládání účtu zálohováno `~/mqtt/config/acl.bak-20261219-0024`
  a `passwd.bak-20261219-0024`, nastavení načteno přes `docker kill -s HUP mosquitto` (bez odpojení klientů).
- Uživatel si v aplikaci ntfy přidá topic `susicka` na svém serveru ntfy (stejný jako u `pi-alerty`).
- Možné vylepšení firmwaru: posílat důvod konce sušení (např. `"finish": "time" / "dry" / "stop"`) – služba by ho
  pak nemusela odhadovat. Při změně upravit sekci MQTT protokol i `evaluate()`.
