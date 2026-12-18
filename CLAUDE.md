# Modulární IoT sušička filamentu – maturitní projekt

@.claude/pamet.md

Maturitní práce (SPŠE a VOŠ Plzeň, obor Elektrotechnika – Internet věcí). Návrh HW, FW i cloudu
pro sušení, uchovávání a tisk z filamentových boxů s dohledem v reálném čase.
GitHub: https://github.com/xxzoomczexx/multi_dryer_box · Web: https://xxzoomczexx.github.io/multi_dryer_box/

## Struktura složek

Na jednom PC je tahle složka bare git repozitář (`.git`, `core.bare=true`) se třemi worktree (na druhém PC je rozložení
jiné – viz `.claude/pamet.md`):

| Složka | Větev | Obsah |
|---|---|---|
| `PCB/` | `PCB` | KiCad 9 projekt `susicka_filamentu.kicad_pro` |
| `FIRMWARE/` | `FIRMWARE` | C, Pico SDK 2.x, lwIP MQTT (`main.c`, `serial_mqtt_bridge.py`) |
| `WEB/` | `WEB` | single-file dashboard `index.html` (vlastní CSS styl „Terminál 95“, mqtt.js, Chart.js); GitHub Pages servíruje tuto větev |

Větev `main` (výchozí na GitHubu) není checkoutnutá (`git worktree add MAIN main`); její README je ze září 2026 a zastaralé. Git příkazy spouštět uvnitř podsložek.
Subagenti v `.claude/agents/`: `hledac` (Haiku – jen hledání/čtení souborů), `pcb-navrhar` (Opus – PCB, schéma,
součástky, výpočty a vše náročné). Uživatel chce: jednoduché hledání → Haiku, těžké nebo PCB → Opus.
`soucastky.xlsx` (zde v kořeni, mimo git) = nákupní seznam hlavních součástek + tabulka zapojení RM2.

## Koncept

- Každý box je **samostatná deska**: RP2350A (jako Pico 2) + Wi-Fi modul RM2 (jako Pico 2 W),
  posílá telemetrii přímo přes Wi-Fi/MQTT. Box ID = výrobní číslo čipu (`pico_get_unique_board_id_string`,
  16 hex znaků, v JSON jako string) → web sám přidá kartu nového boxu
  (ověřeno: Pico 1 W se přihlásilo na web jako další box).
- **Master Node / kaskáda RP2040 sensor nodů přes CAN/RS-485/I2C je zrušená** (2026-12-18, uživatel: „teď se na to
  nehrajeme“) – z firmwaru i README odstraněno, nepoužívat ani v textech práce. (`GEMINI_README.md` smazán 2026-12-18.)
- MQTT (od 2026-12-18): **vlastní broker Mosquitto na rpi4 uživatele** (Docker `~/mqtt`, heslo + ACL), Pico se připojuje
  přes **Tailscale Funnel** `<rpi4>.ts.net:10000` (TLS 1.2, ověření certifikátu ISRG Root X1/X2 v `ca_cert.h`, SNI),
  funguje z libovolné sítě (otestováno přes mobilní hotspot). Účty: `drybox` (deska), `dashboard` (web), `monitor`
  (Uptime Kuma). Dashboard běží i na rpi4 (Caddy :8447, `/mqtt` = websocket, jen zařízení uživatele).
  Veřejný `test.mosquitto.org` se už nepoužívá.
- Topicy: `drybox/status/{id}` (JSON 1 Hz: stav, chyba, nastavení, čidla komory/venku/chladiče, váha, topení,
  ventilátory, režim do sucha), příkazy `drybox/commands/{id}` (i společný `drybox/commands` s polem id): `start`,
  `stop` (zároveň potvrdí chybu), `toggle`, `set_material`, `config` (name, type, target_temp, duration_min, store_temp,
  dry_mode), `tare`, `calibrate`. Úplný formát je ve FIRMWARE `README.md` – zdroj pravdy, tady jen přehled.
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
- **Režim „do sucha“ (2026-12-18, nápad uživatele)**: místo pevné doby suší, dokud filament pouští vlhkost.
  Cyklus provětrat 20 s → 1 min → 10 min měřit nárůst AH v zavřené komoře (regrese, jen SHT40 v komoře → nevadí
  odchylka mezi čidly). Hotovo = 3 měření po sobě < 1 g/m³/h a ≥ 2 h; `duration_min` = pojistka (0 = 24 h, web
  předvyplní 2× profil). Proč ne „vlhkost se přestala měnit“: ustálí se i mokrý filament (přítok = únik netěsnostmi).
  Konstanty `AUTO_*` v `main.c` NEOVĚŘENÉ – při testu s mokrým a suchým filamentem odečíst `dry_rate` z telemetrie
  a podle toho upravit práh. Možné rozšíření: druhé potvrzení přes úbytek hmotnosti (pozor na teplotní drift tenzometru).
- **Stav desky 2026-12-18** (konzole COM6 + MQTT, box online přes hotspot): čidla **nejsou připojená** → očekávané hodnoty
  `temp`/`hum`/`temp_out` = null (SHT40 neodpovídá), `heater_temp` ≈ 101,6 °C (NTC / pull-up 22k na J12 nezapojený → ADC
  u maxima, čte se jako horký = bezpečná strana, start nejde), `weight` null (HX711 / tára). Nejde o chybu firmwaru.
- **Konzole**: UART0 J2 → Debug Probe COM6, 115200 8N1. Po startu banner + ID, `[WIFI]`, `[MQTT]`, pak každou
  sekundu `[TELEMETRY] {json}` (jen když je MQTT spojení); události `[ČIDLA]`, `[STAV]`, `[CHYBA]`, `[REGULACE]`,
  `[VĚTRÁNÍ]`, `[VÁHA]`, `[CONFIG]`. Klávesa `s` / mezera = start/stop sušení (jako SW1). Debug Probe posílá data jen při zapnutém **DTR** (v PowerShellu `DtrEnable = $true`). COM6 umí mít obsazený
  sériový monitor uživatele → pak číst telemetrii z brokeru (`drybox/status/#`).
- **Další krok – první test s čidly** (spouští uživatel u desky, ne na dálku): zapojit SHT40 J6 + J11, NTC + 22k na J12,
  HX711 → zkontrolovat pokojové hodnoty místo null / ~100 °C → tára prázdné kolébky a kalibrace závažím v nastavení
  na webu → krátké sušení s nízkým cílem (35–40 °C) a sledovat střídu, T komory, T NTC → doladit Kp/Ki a limity chladiče.

## Hardware (PCB)

- RP2350A0A4 QFN-60 7×7, interní VREG + AOTA-B201610S3R3-101-T (0806), krystal 12 MHz ABM8-272-T3,
  flash W25Q128JVSIQ (SOIC-8 208 mil), RM2 na GPIO23 (WL_ON+BT_ON), 24 (data; DO přes 470 Ω, nIRQ přes 10 k), 25 (CS), 29 (CLK).
- Napájení 24 V (jack PJ-102AH) → AP63203WU-7 → 3,3 V.
- Topení (rozhodnuto 2026-11-25): **výkonový rezistor Arcol HS50 10R J** (TME, 10 Ω, 50 W, hliníkové pouzdro 72,5 × 29,7 × 14,8 mm)
  na chladiči Fischer SK 189 100 AL (TME, 100 × 41,5 × 34, základna 8 mm, TCO a NTC za rezistorem; SK 100 100 nebyl skladem) s ventilátorem 5015 – model `mechanika/topny_modul/topny_modul.py` (rozměry z datasheetu Arcol HS: 2 díry Ø 3,2 úhlopříčně, rozteč 39,7 × 21,4 mm → šrouby M3).
  Při 24 V 2,4 A / 57,6 W bez náběhového rázu → firmware omezí střídu na max. ~85 % (≈ 49 W). Nahrazuje PTC
  (RS 336-739 drahá doprava, AliExpress PTC nejisté parametry); zapojení desky beze změny (J5, Q1 na GPIO14; firmware spíná v 10s okně, PI regulátor).
- Senzory: SHT4x přes I2C (J6: 3V3, GND, SCL GPIO3, SDA GPIO2), HX711 + tenzometr (J7: 3V3, GND, SCK GPIO5, DT GPIO4).
- Výstupy a další vstupy (list `vystupy.kicad_sch`): GPIO13 = ventilátor (J8), GPIO14 = topení (J5),
  **GPIO12 = odtahový ventilátor** (J9), **GPIO8/9 = I2C0 pro druhý SHT40** (J11: 3V3, GND, SDA, SCL),
  **GPIO26 = NTC topení** (J10: ADC, GND – na prototypu neosazeno, NTC je na **GP28 / J12** s pull-upem 22k mimo desku),
  GPIO15 = tlačítko, RM2 GPIO0 = stavová LED.
- Tepelná pojistka topení: svorkovnice J13 v sérii (24V → J13 → `HEAT_V` → J5.2), TCO je mimo desku na tělese topení.
- List `rozsireni.kicad_sch`: lišta J12 2×7 s volnými GPIO (GP10, 11, 16–22, 27, 28 + 3V3 + 2× GND) a testovací body
  TP1 24V, TP2 3V3, TP3 1V1 (ploška 1,5 mm), TP4/TP5 GND (očko pro krokosvorku).
  GPIO6/7 nejsou vyvedené – na hlavním listu jim v cestě vede propojení J7 (GPIO4/5).
  Montážní otvory H1–H4 (M3, `MountingHole_3.2mm_M3`, bez mědi) – pozice se volí až v layoutu.
  Testovací body komunikace TP6–TP19 (plošky Ø 1 mm) + TP12 GND očko: I2C1, I2C0, HX711, RM2 gSPI, 3× PWM, NTC_ADC.
  HX711: **GPIO4 = DT (DOUT), GPIO5 = SCK** (sítě `HX711_DT`, `HX711_SCK`). RM2 sítě: `WL_CLK` GPIO29, `WL_CS` GPIO25, `WL_DATA` GPIO24.
  Na hlavním listu jsou GPIO2–5 → J6/J7 a GPIO24/25/29 → RM2 propojené globálními labely (ne dráty); J6 posunutá níž.
- Ladění: SWD (J3: SWDIO, SWCLK, GND, RUN) + UART0 (J2: GPIO0/1 přes 220 Ω, GND).
- **USB-C (J1, D1, R2–R6, C3) je záměrně DNP** – programuje se přes SWD; USB zůstává v návrhu jako záloha.
- 4 vrstvy: Top signál / In1 GND / In2 +3V3 / Bottom silové trasy; keepout pod anténou RM2 35,5 × 18,5 mm ve všech vrstvách.
- Součástky se kupují po 5 ks jako rezerva na poškození při osazování (deska je jedna).

## Rozhodnutí (2026-10-19)

- Teď se dělá **jeden testovací box**, rozšíření až potom. Zatím bez CAN/RS-485/I2C mezi boxy.
- Napájení: 24V DC jack (adaptér jako k notebooku / PC zdroj), USB-C PD zamítnuto (složité).
- Testovací materiály: PETG, ABS, TPU; vyšší teploty / těžší materiály později.
- Programování přes SWD, USB DNP. Každé rozhraní má vlastní lištu (SWD, UART, I2C, HX711).
- Pasiva preferovat **0402 / 0603** (pájení v peci + pinzeta), větší jen kde je nutné (C21 1210/50 V,
  C23/C24 0805, L2 4×4 mm). Rozpis v `PCB/README.md`. VREG (C4, C5, C6 4,7 µF 6,3 V X5R + R7 33 Ω) je v 0402
  jako v referenci, aby šel layout okopírovat 1:1 (pozice vůči U1 v `PCB/README.md`).
  Layout VREG je HOTOVÝ (2026-10-19, skriptem přes pcbnew API podle reference): C5/C6 mají footprint
  `susicka:C_0402_1005Metric_RPi` (plošky 0,47×0,55 na ±0,515 → mezera 0,56 mm pro LX pod tělem), zóny F.Cu
  +3V3/VIN prio 7, +1V1 prio 6, VREG_LX prio 5, GND prio 4 (solid, clearance 0,15, min. šířka 0,15), GND cesta
  pin 47 → C6 (jinak LX zóna odřízne PGND), prokovy GND (3,1;−4,9)(3,1;−5,5)(3,85;−3,85), +1V1 (0,5;−5,2)(0,5;−5,8)
  pro rozvod k DVDD pinům 6/23/39, +3V3 prokov pod pouzdrem (1,6;−2,45) napájí VIN z In2. Souřadnice vůči středu U1.
- U1 a L1 mají footprinty převzaté z oficiálního RP2350A Minimal R4 (MIT) v `rp2350A_QFN60.pretty`.
  Rozmístění VREG (L1 tečkou k +1V1, C5, C6, C4/R7) kopírovat podle Pico 2 / Minimal – design guide to vyžaduje.
- Pull-up na QSPI_SS není potřeba (v referenci DNF, s W25Q128JV zbytečný).
- L1 = AOTA-B201610S3R3-101-T (doporučení RPi). Vybráno 2026-10-19 (MPN v poli `MPN` ve schématu, rozpis v `PCB/README.md`):
  Q1 SiS434DN (PowerPAK 1212-8, footprint `susicka:Vishay_PowerPAK_1212-8_Single_GSD` = stock s pady 1=G 2=S 3=D),
  Q2/Q4 AO3422 (SOT-23), Q3 AOD4185 (DPAK), L2 Würth 74438356047 (4,7 µH, WE-MAPI 4020; 3,9 µH z datasheetu
  ve 4×4 se neshání, 4,7 µH má SparkFun BabyBuck), F1 Littelfuse 0454004.MR, R25 (NTC pull-up) 22k Yageo RC0603FR-0722KL.
  Q1 při 3,3 V na gate není v datasheetu garantovaný → na prototypu změřit U_DS při náběhu topení (< ~0,2 V = OK).
  D5 = SMBJ24CA (místo SMBJ26CA), aby TVS omezovala špičky pod 40 V tranzistoru Q1 (V_C 38,9 V).
  Alternativa Q1 zvažovaná a zamítnutá: Rohm RQ5H030TN (45 V, garantovaný při 2,5 V, sedí na SOT-23), ale jen 3 A
  trvale – náběh PTC 3–5 A by ho přetěžoval. 40V+ MOSFET s garantovaným 2,5V buzením a ≥ 5 A se nenašel.
- **BOM.md a PCB/README.md nejsou spolehlivé** (generované Gemini pro jeho layout, cca 50 % špatně) – nebrat jako zdroj pravdy.
- Firmware ve větvi FIRMWARE je od 2026-12-18 ostrý pro tuto desku (RP2350A + RM2), web ve větvi WEB k němu patří.
  ID z výrobního čísla (FIRMWARE `42b6fb4`) přepsal commit `6957c26` zpátky na MAC % 8 → 2026-12-18 znovu vráceno.
  Firmware: deska `pico2_w` (CMake default), konzole na UART0 (GP0/GP1, J2) místo USB, nahrává se přes SWD (`.elf`).
  Projekt používá Pico SDK 2.3.1 / toolchain 15_2_Rel1; ve VS Code otevírat přímo složku `FIRMWARE`, ne kořen.

## Princip fungování

Značení: ✅ rozhodnuto · 💡 návrh (zatím nerozhodnuto).

### Konstrukce boxu
- ✅ Box z PETG FR (UL94 V-0), později ABS FR. Hliník topení nesmí přímo na plast (izolační podložky).
  Tisk na Bambu Lab A1 (2026-11-25): box 272 × 116 × 292 se nevejde (A1 256³) → díly spojené šrouby M3 do zalisovacích matic;
  ABS/ASA výrobce na A1 nedoporučuje (otevřená tiskárna, kroucení velkých stěn) → stěny, přepážka, kolébka z PETG,
  jen malé horké díly (kanál/rukáv kolem topení, držák rezistoru) z ASA. Zvenku XPS/EPS 10 mm.
  V PETG boxu komora max. ~65 °C (PLA, PETG, TPU); ABS 70–80 °C až v boxu z ABS/ASA (tiskárna s krytem).
- ✅ Dva oddíly oddělené izolovanou přepážkou: **sušicí komora** (cívka, topení, ventilátor, SHT40)
  a **oddíl elektroniky** (deska, tenzometr) – teplo se k elektronice a tenzometru nedostane.
- 💡 Komora nad elektronikou; přepážka dvojitá se vzduchovou mezerou nebo s pěnou/korkem,
  oddíl elektroniky větraný ven (ne do komory).

### Vážení (HX711 + tenzometr)
- ✅ Cívka leží na kolébce (💡 2 hřídelky s ložisky 608), kolébka tlačí sloupkem přes přepážku na tenzometr.
- 💡 Tenzometr: hliníkový nosník (straight bar) **2 kg** (3–5 kg s rezervou; 1 kg ne – plná cívka ~1,25 kg).
  Uživatel už má nějaký tenzometr, později výměna za lepší levný (např. TAL220B).
- Pravidla:
  - sloupek se **nesmí dotýkat přepážky** – otvor o 2–3 mm větší, těsnění měkkou membránou/labyrintem,
    které nenese sílu (jinak část váhy jde mimo tenzometr);
  - sloupek **ne z PETG** (creep při 65 °C pod stálou zátěží) – ocel nebo karbon, na konci u tenzometru
    tepelný izolant FR4 nebo PTFE;
  - tenzometr pevně jedním koncem přes podložky (střed volný), šipka ve směru síly, pod volným koncem
    šroub jako **doraz proti přetížení** (~0,5 mm);
  - nic jiného než cívka nesmí ležet na kolébce (např. silikagel by svým přírůstkem vody kazil měření úbytku).
- Firmware: průměrovat 10–30 s (při tisku filament cívku tahá → kolísání), úbytek hodnotit z trendu;
  tára s prázdnou kolébkou, odečet hmotnosti prázdné cívky. (Ostrý FW 2026-12-18: průměr 10 s, tára + kalibrace z webu;
  odečet prázdné cívky ani hodnocení trendu zatím nejsou.)

### Ohřev a cirkulace
- ✅ Topný rezistor HS50 (dříve PTC) na chladiči ohřívá vzduch, ventilátor (24 V, PWM na GPIO13) ho rozhání po komoře a cirkuluje.
- 💡 Ventilátor radiální 5015 (lépe překoná odpor tělesa) nebo axiální 4010.
- 💡 PTC 30 W / Curie 70 °C je bezpečné, ale vzduch nejspíš jen ~55–60 °C (PETG na hraně, ABS ne);
  případně PTC s ventilátorem 50–100 W s vyšší povrchovou teplotou a regulací ve firmwaru.
- Horký vzduch nesmí foukat přímo na sloupek váhy.
- Simulace 2026-11-14 (`mechanika/simulace/`, model `susicka_celek_v2` = sendvič 2× chladič 60×60×10 + PTC RS 336-739):
  bez izolace max. ~63 °C (PTC ~37 W), s 10 mm izolace zvenku ~76 °C; chladiče/TCO ~88 °C; vlevo dole za cívkou
  o ~25 K chladněji než u stropu (2D, přehání) → zvážit izolaci, usměrnění proudu a polohu SHT40.
  V `susicka_celek_v2` přidané vedení vzduchu (rukáv kolem sendviče + šachta + kanál pod strop s tryskou u X 65,
  ASA/ABS) a SHT40 u vstupu 5015 → rozptyl teplot kolem cívky 36 → 23 K, celý průtok jde žebry, pravá stěna 85 → 34 °C.
- 2026-11-25 v `susicka_celek_v2` (přes Fusion MCP): sendvič s PTC **skrytý** (nesmazaný), nový komponent `Topny modul HS50 + SK 189 100`
  – chladič svisle (žebra po proudu, z 76–176, žebra k −Y), HS50 na základně v proudu vzduchu, TCO + NTC nad rezistorem,
  4× sloupek M3×15 + PTFE do stěny rukávu (+Y), nový kryt 5015 → rukáv. Rukáv rozšířen (náčrty 1–4): vnitřek x 108,5–151,
  y −34,8…16,5 (42,5 × 51,3 mm), od cívky 6,9 mm, od stěny boxu 3,9 mm; staré díry pro montáž ke stěně (rukáv Extrude5–8)
  potlačené, průchodka posunutá na novou stěnu. Otevřené: simulace je ještě pro PTC sendvič.
- **`susicka_celek_v3`** (2026-11-25, Default Project, uloženo): v2 s modulem HS50 + **hloubka boxu 116 → 100 mm**
  (obal 272 × 100 × 292, vnitřek y ±47, cívka 12 mm od stěn; přepážka ±47; kolébka ±44, bloky 6 mm, hřídelky 88 mm; nožičky
  y ±41; odtah 4010 + žaluzie + zpětný ventil y +8; venkovní SHT40 +8, SHT40 v komoře −8; otvor + záslepka v zadní stěně,
  díry staré montáže sendviče a rozbité díry žaluzie potlačené, nové 4 díry rámečku žaluzie). Topný blok natočený rezistorem
  dozadu (do volného prostoru, ne na cívku), mezera rukáv–cívka 6,9 mm ponechaná kvůli ohřevu cívky. v2 zůstává uložená s PTC.
  Ležaté topení dole (úspora šířky) zamítnuto: chladič 100 mm + 5015 se do hloubky 94 mm nevejde (řezat chladič uživatel nechce).
  Uchycení rukávu (v3): 4 bloky ASA 10 × 9 × 12 mm na bocích rukávu u pravé stěny (y −40,9 / 22,6; z 101 / 188), zalisovací
  matice M3 (otvor Ø 4,0 × 7), podložka PTFE 1 mm ke stěně, šrouby M3×8 zvenku přes pravou stěnu (4 díry Ø 3,4 v obalu).
  Vkládání cívky (v3): **víko nahoře** – otvor ve stropu 212 × 80 mm (x −104…108, y ±40), víko 229 × 100 × 4 mm (vejde se na A1)
  s límcem 5 mm do otvoru a úchytem, drží vlastní vahou na těsnicí pásce 6 × 2 kolem otvoru (bez magnetů). Kanál pod stropem
  rozdělen na hraně rukávu (x 106,9): pevná část nad rukávem, část s tryskou (x 65…106,6) visí pod víkem a zvedá se s ním
  (tupý spoj, netěsnost jde jen do komory). Cívka ven **svisle nahoru** (nad ní nic není), kolébka a váha zůstávají.
  Tryskový kanál vede vzduch ~80–90 °C → tisknout z ASA zvlášť a přišroubovat k víku (2× M3 + zalisovací matice), víko z PETG FR.
  Přední dvířka s magnety (předchozí varianta) jsou v modelu potlačená/skrytá. Zamítnuto: vysouvací komora (kolejnice by nesly
  váhu mimo tenzometr), dělení boxu v půlce výšky (zbytečně dlouhé těsnění, dělený rukáv, 272 mm se nevejde na A1).
  Přívod čerstvého vzduchu = drážky ve dně oddílu elektroniky → oddíl → zpětný ventil → 5015; izolovat jen komoru, drážky nezakrýt.

### Odvod vlhkosti
Ohřátý vzduch vlhkost z filamentu přijme, ale v uzavřené komoře se absolutní vlhkost zvyšuje a sušení
se zpomalí – vlhkost musí z komory pryč. Uživatel zvažuje silikagel nebo krátké vyvětrání.
- **Silikagel** (kuličky, indikační oranžový → zelený, regenerace 110–120 °C v troubě):
  při 50–65 °C má výrazně nižší kapacitu (při vyšší teplotě vodu spíš uvolňuje) → při aktivním sušení
  pomáhá málo, hodí se hlavně na **skladování** za studena. Nesmí ležet na kolébce váhy.
- **Větrání**: komerční sušičky mají malé větrací otvory. ✅ Řízeně: odtahový ventilátor (GPIO12, J9)
  + druhý SHT40 v oddílu elektroniky/venku; firmware z T a RH spočítá **absolutní vlhkost** (Magnusův vzorec)
  a větrá jen když je uvnitř vyšší než venku (jinak by nasával vlhčí vzduch a ztrácel teplo).
  Dva SHT40 mají stejnou I2C adresu 0x44 → ✅ vyřešeno druhou sběrnicí I2C0 (GPIO8/9, J11).
- Větrání v `susicka_celek_v2` (2026-11-14): odtah 4010 vlevo dole s gravitační žaluzií zvenku (3 lamely 43 × ~13 mm,
  tl. 1 mm, čepy drát Ø 1,5 mm v bočnicích, okénka 38 × 8 mm s příčkami 6 mm, venku ~12 mm; rámeček na původní 4 díry M3); přívod = zpětný ventil v přepážce u sání 5015 (sedlo Ø 18, kotouček Ø 26 × 0,6 mm,
  otevře ~8 Pa), vzduch jde zespodu: drážky ve dně oddílu elektroniky pod venkovním SHT40 + nožičky 8 mm
  (původní boční přívod Ø 20 v zadní stěně zaslepen – box může stát u zdi). Firmware: větrat krátce (10–30 s,
  pauza ≥ 2–5 min) jen když AH uvnitř > AH venku + ~3 g/m³; nepřetržitý odtah by stál ~130 W.
- 💡 Doporučená kombinace: **sušení = ohřev + cirkulace + řízené větrání**, **skladování = uzavřeno + silikagel**,
  topení vypnuté nebo udržovací (~35 °C).

### Režimy (✅ jak je to v ostrém firmwaru 2026-12-18)
| Režim | Topení | Ventilátor | Větrání | Konec |
|---|---|---|---|---|
| Sušení – na čas | PI na cílovou teplotu (okno 10 s, max 85 %) | běží | když AH uvnitř > venku + 3 g/m³ | nastavená doba (0 = bez limitu) |
| Sušení – do sucha | totéž | běží | navíc provětrání před každým měřením | nárůst AH v komoře < 1 g/m³/h 3× po sobě, min. 2 h (ne „vlhkost se zploští“ – viz výše) |
| Skladování | udržovací 30–45 °C, nebo vypnuto | při ohřevu | ne | – (silikagel) |
| Tisk z boxu | 💡 zatím není | | | |

Profily: PLA 45–50 °C (při tisku 40–45), PETG 60–65, TPU ~45–55, ABS/PA 70–80+.

### Bezpečnost
- ✅ R15 pull-down na gate (topení vypnuté při resetu). Rezistor HS50 **není samoomezující** (dřív strop Curie teplota PTC)
  → při zkratu Q1 nebo zamrzlém firmwaru topí naplno. Vrstvy ochrany: firmware (NTC na chladiči: od 85 °C ubírá, nad
  100 °C vypne; vypne i při chybě čidla; watchdog 8 s; strop teploty komory podle materiálu boxu) + **TCO SF129R0 na J13 povinná**, na chladiči
  hned u rezistoru s teplovodivou pastou (hardwarová pojistka nezávislá na SW).
- ✅ NTC 100k (jako v 3D tiskárnách) na chladiči u topení, na prototypu GP28 (J12) + 22k pull-up: vypnout topení při
  přehřátí tělesa nebo když SHT40 přestane odpovídat. ✅ Watchdog ve firmwaru (8 s). ✅ Tepelná pojistka v obvodu topení (svorkovnice J13, TCO na tělese topení;
  vybavovací teplota musí být s rezervou nad provozní teplotou tělesa, protože holding temperature bývá jen ~75–85 °C u 98°C typů).
- ✅ Broker s heslem a ACL místo veřejného (2026-12-18), spojení boxu šifrované TLS.

## Stav layoutu (2026-10-20)

- Deska 70 × 100 mm (na výšku), obrys v Edge.Cuts, H1–H4 M3 v rozích. Zadní (spodní kratší) hrana = jack J4 + svorkovnice;
  RM2 na horní hraně anténou ven, rule area `nrf_keep_out` (všechny Cu vrstvy, x 204–239,5, y 23,05–43,05; zákaz
  footprintů vypnout – jinak DRC hlásí samotný U2).
- Hotovo: krystal (Y1 otočený, XIN/XOUT krátké), VREG podle reference (zóny + C5/C6 RPi footprint), blokování U1,
  RM2 (gSPI WL_CLK 16,5 mm, WL_DATA 14,4 mm, CLK bez prokovů, nic pod modulem), LED, TP12–TP15.
- Další: napájení u jacku (J4 → F1 → Q3 + D4/R19 → D5/C25, U4 + C21–C24/L2), silová část, zóny In1 GND / In2 +3V3,
  zbytek TP a lišt, DRC, popisky.
- Simulace SI: projekt `PCB/simulace/wl_clk.kicad_pro` (ngspice v KiCadu): WL_CLK jako TLINE Z0 ≈ 94 Ω, td ≈ 96 ps
  (0,2 mm, 16,5 mm, h 0,48 mm, FR4) → překmit 3 %, −3 dB na 901 MHz. Přeslech (vázané vedení) model nezahrnuje.
- Kontroly desky dělat přes `kicad-cli pcb drc --format json` a Python API KiCadu
  (`C:/Program Files/KiCad/9.0/bin/python.exe`, `import pcbnew`) – jen při uložené desce a zavřeném KiCadu.

## Generálka desky (2026-10-25, deska uložená 22. 10.)

DRC: 0 chyb clearance, 7 nespojených (J12: GP10, 11, 16, 18, 19, 20, 27), TP3 (+1V1) chybí na desce. Zóny po přepočtu
každá v jednom kuse, cesty bez ostrých úhlů (jen 45°), schéma zapojené správně, footprinty sedí na MPN.
Rozhodnuto 2026-10-26 (deska = prototyp, počítá se s další verzí):
- J12: 7 nedotažených GPIO zůstává záměrně (DRC je bude hlásit). NTC (J10, R25, C26, TP19) na prototypu není –
  topení hlídá jen Curie PTC + TCO na J13 (musí být osazená). (Překonáno: topení je HS50, NTC na GP28 / J12, viz níže.) TP3 se nepoužije (zatím jen varování parity v DRC).
- J6 (3V3, GND, SCL, SDA) vs J11 (3V3, GND, SDA, SCL) – opačné pořadí záměrně kvůli routingu, popisky sedí.
- J4 přečnívá spodní hranu o ~5 mm záměrně; kolík 2,0 mm = koncovka 5,5/2,1 (pro 5,5/2,5 je PJ-102BH, stejný footprint).
- U JLCPCB se objednává jen deska (bez osazení) → LCSC čísla ani fiduciály netřeba.
- D6 (150060GS75000, U_F 3,2 V) → menší R20, doporučeno 220 Ω (stejný díl jako R8/R9).
- Hotovo: značky +/− u J5, J8, J9 přesunuté do pruhu u hrany desky (0,8 mm / 0,15 mm), popisek D4 vlevo od diody.
  R14 zůstává pod U2 (kolem není místo).
- Hotovo 2026-10-26: TP12 posunutý (3,75 mm od keepoutu antény), popisek TP13 nad ploškou, R20 = 220 Ω, J4 o 0,67 mm výš
  (přesah ~4,4 mm), na In2 GND zóna přes celou desku s prioritou 0 (3V3 zóny 2 a 14) → měď na vrstvách vyrovnaná.
- Stackup v KiCadu (3 × 0,48 mm) neodpovídá JLC JLC04161H-7628 (F.Cu–In1 0,21 mm, vnitřní Cu 0,5 oz) → Z0 WL_CLK
  reálně ≈ 67 Ω, ne 94 Ω; simulaci případně přepočítat.
- Výrobní data: `gerber/susicka_filamentu_JLCPCB_2026-10-26.zip` + návod a parametry objednávky
  `gerber/OBJEDNAVKA_JLCPCB.md`. 2026-10-27: 16 děr 0,25 mm (7 prokovů VREG + 9 v termální plošce U1) zvětšeno na 0,3 mm (kroužek 0,6 mm, DRC i zóny beze změny) kvůli ceně u JLC → nový ZIP `susicka_filamentu_JLCPCB_2026-10-27.zip`, povrch OSP místo ENIG, stencil 0,10 mm. **Deska OBJEDNÁNA 2026-10-27** u JLCPCB (5 ks, OSP, via plugged, stencil 0,1 mm, apertury 1:1 podle F.Paste, EuroPacket DDP, 5–9 prac. dnů). **Součástky OBJEDNÁNY 2026-10-27 na Mouseru** (38 položek, FedEx DDP; podle `jlcpcb/MOUSER_IMPORT.csv`, počty rezerv v košíku ručně snížené) + pasta Chip Quik TS391SNL50 (SAC305 T4, kelímek 50 g, bez lednice, peak ~245 °C) a tavidlo SMD291NL-5M. Náhrady proti původnímu BOM (stejná hodnota i pouzdro, zapsané jen v `BOM_JLCPCB.csv`, schéma beze změny): D3/D7 1N5819HW-7-F (B5819W-TP jen po cívce), C19 CL10A106KP8NQSC, C22 KEMET C0603C104K5RACTU, C23/C24 Taiyo Yuden MLASL21GBB5226MTNA01, U3 W25Q128JVSIQ TR, D5 SMBJ24CA od Semtech; U1 na Mouseru jako SC1509(13)-A4 (358-SC150913). Koupeno na TME: AO3422 + AOD4185 (Mouser je nevede). Debug Probe (SWD) uživatel už má (2026-11-03); otestovaná 2026-11-18 bez cíle (OpenOCD `interface/cmsis-dap.cfg` +
`target/rp2350.cfg` → „Interface ready“, UART smyčka OK na COM6), firmware aktualizovaný z 1.0.1 (USB REV 0231). Stav 2026-11-14: deska od JLCPCB už dorazila; koupené 2× ventilátor 24 V (J8, J9) a NTC 100k (B 3950 jako v 3D tiskárnách, ověřit; na chladič topení) – připojí se na **GPIO28 (ADC2) na liště J12** místo neosazené J10 (pull-up 22k k 3V3 mimo desku, firmware ADC kanál 2). Topení: RS PRO 033-6739 (PTC v hliníkovém pouzdře, 24 V, 50 W, peak ~100 °C, sáček 2 ks) – víc než plánovaných 30 W (~2,1 A trvale; PJ-102AH 5 A, F1 4 A, Q1 OK); TCO na J13 musí mít vybavovací teplotu nad ~100 °C a těleso nesmí sahat na PETG. Napájení zatím z laboratorního zdroje přes kabelovou zástrčku 5,5/2,1 (RS 487-820, 5 A; Lumberg 1636 06 je 6,5/4,1 JEITA = nesedí). 2026-11-25 objednáno na TME: 2× Arcol HS50 10R J, chladič Fischer SK 189 100 AL, pasta ART.AGT-057, 22k pull-up NTC, adaptér ESPE E90P-9024-211 (24 V / 3,75 A, 2,1 × 5,5 plus uprostřed, vstup C14). Laskakit 2026-11-25: 2× LaskaKit SHT40, 1× HX711 (zelený), tenzometr YZC-131 5 kg; kabel C13 má. Zbývá koupit (aktuální seznam v `NAKUP.md`): mechanika (šrouby M3, sloupky, zalisovací matice, ložiska 608, závitník M3), izolace XPS, filament PETG + ASA; TCO: uživatel má 3× SCHOTT SF129R0 (Tf 133 °C, Th 118 °C, 15 A) a 3× AUPO A2-5A-F (115 °C, 5 A) → k PTC 120 °C
  použít SF129R0 na chladiči (ne přímo na PTC), A2-5A-F by vybavovala v běžném provozu; teplotu chladiče na místě TCO
  změřit (cíl < ~110 °C), vývody TCO nepájet těsně u těla (krimp nebo pájet s odvodem tepla).
  `jlcpcb/BOM_JLCPCB.csv` = nákupní soupiska s MPN (ověřeno proti schématu 2026-10-26, R20 220 Ω): svorkovnice
  Phoenix 1715022 (MKDS 1,5/ 2, rozteč 5,0 mm – 1715721 je 5,08 mm!), lišty Würth WR-PHD 61300311121 / 61300411121 /
  61301421121, GND očka TP4/TP5/TP12 Keystone 5001 (díra 1,0 mm). Nekupuje se: H1–H4 a ploškové TP (vyrobí JLC).
  SW1 má uživatel vlastní. Sloupce Qty (ks na desku) + Mouser/TME = odkazy na vyhledávání podle MPN (RP2350A a RM2
  hledat jako „RP2350A“ / „SC1169“ – Raspberry Pi kódy; na TME je nejspíš nemají). `CPL_JLCPCB.csv` není v gitu.

## Osazení (2026-11-18)

- Deska osazená v peci Puhui T-937 (sdílená) profilem v pozici 6 / recept `TS391_SAC305` – postup, profil, grafy a fotky
  v `osazeni/README.md`. Zkušební deska OK. Po pečení můstky na U1 (opraveno ručně tavidlem) a zkrat 3V3–GND
  0 Ω (holá deska OK, opraveno).
- Oživení 2026-11-18 (testovací firmware přes SWD, UART J2 → probe COM6): SWD DPIDR 0x4c013477, RP2350A rev 3,
  krystal 12 000 kHz, flash JEDEC EF 40 18 (16 MB), RM2 init OK + LED D6 bliká, Wi-Fi scan OK (−52 dBm nejbližší AP),
  teplota čipu ~29 °C, ventilátory 24 V na J8 i J9 (PWM přes Q2/Q4) OK, SW1 OK, odběr s oběma ventilátory ~0,18 A @ 24 V. **Box ID desky: `92F9A8974326FCBF`.**
  Zbývá: NTC (GP28), topení (J5 + TCO), HX711, I2C/SHT40 (moduly se kupují).
- 2026-12-02: deska běží z adaptéru ESPE 24 V (už ne z laboratorního zdroje). Do `test_desky` přidán `TEST_I2C`
  (klidové úrovně linek, scan obou sběrnic, sériové číslo + T/RH/AH ze SHT40, příkaz `c`), návod v `OZIVENI.md` bod 12. **I2C hotové: SHT40 na J6 (I2C1) i J11 (I2C0) OK** (24,3 °C, 44 %RH).
  **HX711 + tenzometr YZC-131 na J7 OK**: bez zátěže ~−103 400 ± 70 bodů, při zatížení změna o stovky tisíc,
  vrací se na stejnou nulu (odhad ~400 bodů/g, kalibrace závažím až v ostrém firmwaru).
  Zapojení červená E+, černá E−, bílá A−, zelená A+. **Zatížení ve směru šipky (dolů) → hodnota ROSTE.**
  Kalibrace mobilem Galaxy S22 (167 g) po čerstvé táře: **518 bodů/g** (datasheet ~429,5; zatím jen jedno závaží,
  tenzometr ještě nepřišroubovaný). Nula se za ~30 min posunula −103 400 → −92 300 (~13 g; teplo z rukou / ohýbání /
  uchycení) → stabilitu nuly ověřit po montáži do kolébky. Test firmware: měřítko se znaménkem, hmotnost =
  (offset − raw) / měřítko (v testu záporné), kalibrace jen v RAM (po resetu znovu `z` + `k`).
  **NTC 100k na GP28 (J12 pin 13, pull-up 22k k pinu 1, NTC k pinu 2) OK**: ADC ~3346 → ~98 kΩ → 25,4 °C
  (SHT40 dříve 24,3 °C), v prstech 35,5 °C. **Rozpojené NTC dává ADC jen ~3941, ne 4095**, přitom napětí na J12 pin 13
  je 3,309 V (pull-up 20k + 2k na breadboardu) → žádný únik, nejspíš se vzorkovací kondenzátor ADC nestihne nabít přes 22k
  → doporučeno 100 nF mezi pin 13 a GND (jako C26 u GPIO26), zatím neověřeno. Rozpojení se detekuje podle odporu (> 400 kΩ = rozpojeno, < 100 Ω = zkrat), ne podle
  raw ≥ 4080. Test topení teď odmítne topit při chybě NTC a během topení ho hlídá.
- **Topení oživeno 2026-12-02** (HS50 10,1 Ω jen položený na chladiči bez pasty, TCO SF129R0 na J13, adaptér ESPE):
  pulzy 3, 5, 10 s OK, na rezistoru plných 24 V, napájení pod zátěží klesne 24 → 23,64 V,
  **U_DS Q1 = 0,029 V** při ~2,3 A (R_DS(on) ≈ 12 mΩ, ztráta ~0,07 W) → SiS434DN při 3,3 V na gate spíná naplno.
  Test firmware: `t` + doba 1–30 s, NTC limit 80 °C; `o` = regulace na teplotu NTC (P, okno 10 s, max střída 50 %).
  Regulace 35 °C / 10 min (2026-12-02, HS50 položený bez pasty, NTC vedle na chladiči, bez ventilátoru): náběh 29,9 → 35 °C
  za ~80 s, **překmit na 38,7 °C** (teplo v rezistoru dobíhá po vypnutí), pak ~35–36 °C při střídě 9–13 %, průměr 8 % (~4 W). Na dotek teplý jen rezistor (~40 °C), Q1, svorkovnice, jack, F1/Q3 a adaptér studené.
  Regulace 50 °C / 10 min: náběh 33,5 → 48,6 °C za 150 s (~6 °C/min při 50 %), překmit 52,6 °C, pak 49,1–50,0 °C
  při střídě 5–14 % (3–8 W), celkem 20 % (~11 W). 29 skoků NTC hlavně při sahání na desku (breadboard); Q1 a Q3 minutu po startu na dotek jen vlažné (~30 °C, deska sama má ~28 °C), dál se nezahřívaly. Elektronika
  na dotek studená (Q1, J5, J13, jack, adaptér). Dlouhý provoz při 85 % ověří až test v boxu.
  Úbytky na pájených spojích HS50 a TCO při 2,4 A: 9–23 mV (4–10 mΩ) = OK. Stress test 1 min a 2 min naplno
  (2× `t 60`) OK, NTC na chladiči max ~60–65 °C (odhad +30 °C sedí). Půl hodiny naplno na stole bez ventilátoru ne
  (chladič by se ustálil ~110–140 °C → TCO) – dlouhý test až s přišroubovaným HS50, ventilátorem, v boxu s regulací.
- **Ověřit při testu boxu** (odhad 2026-12-02, neměřeno): ztráty komory při 60 °C (ΔT 38 K, ~0,2 m² stěn PETG + 10 mm XPS,
  U ≈ 2 W/m²K) ~16 W stěnami, realisticky **20–30 W** i s víkem, přepážkou a větráním → udržování ~40–60 % střídy,
  náběh 22 → 60 °C naplno (85 % ≈ 49 W) odhadem 15–30 min; bez izolace ~35 W (~70 %, malá rezerva). Chladič v proudu
  5015 odhadem 70–90 °C. Ostrý firmware musí logovat střídu, T komory, T NTC → změřit skutečné W a dobu náběhu.
- **Ostrý firmware – hlídání účinnosti topení** (jako thermal runaway u 3D tiskáren): topí naplno a teplota za čas
  neroste (např. < 2 °C / 5 min) nebo cíl nedosažen do ~45 min → chyba přes MQTT. Rozlišit podle NTC a SHT40:
  chladič horký + komora studená = stojí cirkulační ventilátor (vypnout); chladič studený při topení = netopí
  (TCO, vodič, Q1 – vypnout); obojí roste pomalu = velké ztráty (víko, izolace, odtah) → topit dál, hlásit „nedosahuje cíle“.
  Kdyby výkon reálně nestačil: nejdřív izolace / těsnění, pak menší R (např. 8,2 Ω ≈ 70 W – přepočítat konektory a TCO).
- **Kabeláž topení** (2,4 A, horké prostředí): ve svorkovnicích lanko s **dutinkou**, ne pocínované (cín teče → spoj
  povolí), dotáhnout a po prvních ohřevech dotáhnout znovu. U chladiče **silikonové / PTFE vodiče** (PVC jen 70–105 °C).
  TCO SF129R0 je jednorázová (133 °C) → **nepájet u těla**: krimp, nebo pájet ≥ 10 mm od těla s pinzetou jako odvodem
  tepla. Vodiče u HS50 a TCO mechanicky odlehčit (spoj nesmí nést tah). Kontrola: při topení změřit úbytek na každém spoji
  (mV, při 2,4 A < ~20 mV = < ~8 mΩ) a po 30 min sáhnout / IR teploměr. NTC ani TCO před horkým spojem nechrání.
  **Ojedinělé skoky NTC o 3–9 °C v jednom vzorku** (26,0 / 47,3 °C…) – kontakty na breadboardu / sahání → v ostrém firmwaru
  medián + odmítnutí skoků (jinak falešné vypnutí přehřátím), NTC na pevných vodičích. Zbývá: přišroubovat HS50 s pastou (vrták + závitník M3)
  a delší topení s ventilátorem → teplota chladiče u TCO (cíl < ~110 °C).
- Testovací firmware pro oživení: větev FIRMWARE, `test_desky/` (přepínače částí `TEST_*` v `test_desky.c`).
- Program pece: `C:\Users\mirac\T937\Pb-Free.exe` (VB6, nezadávat desetinná čísla), pec = CH340 COM7 na domácím PC.

## Harmonogram

Říjen 2026 schválení konceptu · listopad–prosinec KiCad + 3D model · leden 2027 osazení a oživení ·
únor firmware a MQTT · březen–duben web a testy sušení · odevzdání duben 2027.

## Otevřené body z revize schématu (2026-10-19)

- ✅ Tepelná pojistka (TCO na J13): vybraná SCHOTT SF129R0 (133 °C) na chladiči, topení s ní oživeno 2026-12-02.
- ERC zatím neřešit (53 porušení: hlavně neshoda symbolů s knihovnou, chybějící knihovna vlastních symbolů,
  PWR_FLAG, nezapojené GPIO6/7, R4/R5 a footprint J1). USB (J1…) zůstává v návrhu.
- USB se nebude používat (DNP) → jeho chyby (prohozené D+/D-, R4/R5) se neřeší.
- BOOTSEL tlačítko (1 k na QSPI_SS) zatím ne – programuje se přes SWD.

Hotovo 2026-10-19: list `vystupy.kicad_sch` – topení (přesunuto z hlavního listu, J5/Q1/R16 100 Ω/R15 100 k/D2),
ventilátor 24 V na GPIO13 (J8/Q2/R17/R18/D3), ochrana vstupu F1/Q3/D4/R19/D5/C25, LED na RM2 GPIO0, tlačítko GPIO15,
I2C pull-upy. Svorkovnice J5/J8: pin 1 = spínaná zem, pin 2 = +24 V. D2 = `Device:D_Schottky` (oprava A/K vs 1/2).
Schéma se generovalo skriptem – vizuálně zkontrolováno přes `kicad-cli sch export pdf` + Poppler (`pdftoppm`, nainstalován přes winget).
Hotovo 2026-10-19 (2. kolo, list `vystupy`): odtahový ventilátor na GPIO12 (J9, Q4, R23 100 Ω, R24 100 k, D7 B5819W;
kopie bloku Q2, J9 pin 1 = spínaná zem, pin 2 = +24 V), NTC topení na GPIO26 (R25 4k7 pull-up na 3V3, C26 100 nF 0402
na GND – umístit u U1, J10: 1 = ADC, 2 = GND), druhý SHT40 na I2C0 GPIO8/9 (J11 3V3/GND/SDA/SCL jako J6,
R26/R27 4k7 pull-upy, C27 100 nF u lišty). ERC 69 → 65, žádné nové chyby.
Hotovo 2026-10-19 (3. kolo): tepelná pojistka J13 v obvodu topení (`HEAT_V`), nový list `rozsireni` (J12 GPIO lišta,
TP1–TP5), viditelné hodnoty +3V3/+1V1 u napájecích šipek. ERC 65 → 54, žádné nové chyby.
Hotovo 2026-10-19 (4. kolo): vybrané součástky Q1–Q4, L2, F1 s footprinty a poli Manufacturer/MPN, nová knihovna
`susicka.pretty` (PowerPAK GSD), odstraněn duplicitní pull-down R12 na BT_ON (zůstává R11 na WL_ON). ERC 54 → 53.
✅ Hotovo v ostrém firmwaru 2026-12-18 (NTC nakonec na GP28 / ADC2, ne GPIO26). Původní zadání – firmware musí doplnit: ventilátor na GPIO13 (PWM), topení na GPIO14, I2C1 na GPIO2/3, HX711 na GPIO4/5,
PWM odtahového ventilátoru na GPIO12, I2C0 na GPIO8/9 (druhý SHT40), ADC0 (GPIO26) s převodem NTC na °C
(Steinhart–Hart / B rovnice, B = 3950, R25 = 22 k – změněno z 4,7 k kvůli citlivosti v rozsahu 25–90 °C) a vypnutí topení při přehřátí nebo chybě čidla (NTC rozpojené/zkrat).
- `config.h` s Wi-Fi heslem odebrán z gitu v PCB (`203bbed`) i WEB (`d374922`), ale heslo zůstává
  v historii na GitHubu → heslo k Wi-Fi změnit.
