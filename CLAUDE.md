# Modulární IoT sušička filamentu – maturitní projekt

@.claude/pamet.md

Maturitní práce (SPŠE a VOŠ Plzeň, obor Elektrotechnika – Internet věcí). Návrh HW, FW i cloudu
pro sušení, uchovávání a tisk z filamentových boxů s dohledem v reálném čase. Odevzdání duben 2027.
GitHub: https://github.com/xxzoomczexx/multi_dryer_box · Web: https://xxzoomczexx.github.io/multi_dryer_box/

Tohle je **hlavní `CLAUDE.md` celého projektu**: přehled, pravidla, stav a mapa, kde co je. Podrobnosti jsou
rozdělené podle tématu – načti si příslušný soubor, až na tom tématu pracuješ:

| Téma | Soubor |
|---|---|
| deska: zapojení, díly, layout, výroba, osazení a oživení (naměřené hodnoty) | `.claude/deska.md` |
| konstrukce boxu, Fusion modely, simulace, vážení, větrání | `.claude/mechanika.md` |
| uživatel, postupy pro KiCad a Fusion, součástky, subagenti | `.claude/pamet.md` (načítá se automaticky) |
| firmware: logika, režimy, do sucha, MQTT protokol, build, SWD, konzole, testy | `CLAUDE.md` ve větvi FIRMWARE |
| dashboard: styl, JS, nasazení na rpi4, testování | `CLAUDE.md` ve větvi WEB |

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

## Dvě vrstvy dokumentace (rozhodnutí uživatele 2026-12-18)

- **`CLAUDE.md` (+ `.claude/pamet.md`) = pro Clauda**: všechno do detailu – rozhodnutí, čísla, proč, co je ověřené
  a co ne. Sem patří každá podrobnost, kterou z README vynecháš.
- **`README.md` v každé větvi = pro lidi** (GitHub, učitelé, obhajoba): krátce, co to je, jak to vypadá, co je kde,
  jak to spustit, stav. Funkce nevysvětlovat do hloubky. Psát jako student, ne jako marketing ani vysokoškolská práce.
  Než README uložíš, projdi ho proti znakům textu od AI (podle wikipedijského „Signs of AI writing“):
  - žádné emoji v nadpisech, žádné „Klíčové vlastnosti“, „Real-time“, „Plug & Play“, „robustní“, „plně“,
    „moderní“, „pokročilý“, „inovativní“, „bezproblémový“, „špičkový“, „pro maximální…“;
  - žádné odrážky s tučným nadpisem na začátku každé, žádné trojice pro efekt, žádné „nejen …, ale i …“,
    žádné shrnující věty na konci („Díky tomu je systém…“), žádné dlouhé pomlčky jako ozdoba;
  - fakta a čísla místo přívlastků, krátké věty, vynechat, co čtenář nepotřebuje; tabulka jen když je opravdu tabulková.
  Pluginy na tohle existují v adresáři pluginů (např. „Humanize Writing“, „anti-ai-writing“), ale nejsou nainstalované
  (třetí strany, bez kontroly) – instalovat jen se souhlasem uživatele.
- Platí pro všechny větve. Podrobnost patří do `CLAUDE.md` té větve (nebo tématu), které se týká; hlavní `CLAUDE.md`
  držet krátký (přehled + odkazy), aby se nenačítalo zbytečně moc textu.

## Pravidla

- Repozitář je **veřejný**: do gitu nikdy hesla, název tailnetu (`*.ts.net`), SSID Wi-Fi ani e-mail uživatele.
  Před každým pushem projít diff. `config.h` firmwaru je v `.gitignore`, hesla jsou jen na rpi4
  (`/root/mqtt-credentials.txt`, čte jen root).
- Commit a push jen se souhlasem uživatele (na konci práce navrhnout – pracuje na dvou PC, viz `.claude/pamet.md`).
- Žádné veřejné MQTT brokery, jen vlastní Mosquitto na rpi4.
- Topení nespouštět na dálku (MQTT, konzole) bez výslovného souhlasu uživatele.
- Na rpi4 před změnou konfigurace zálohovat a nerozbít Caddy / HTTPS.
- Pluginy a skilly třetích stran instalovat jen se souhlasem uživatele.

## Koncept

- Každý box je **samostatná deska**: RP2350A (jako Pico 2) + Wi-Fi modul RM2 (jako Pico 2 W),
  posílá telemetrii přímo přes Wi-Fi/MQTT. Box ID = výrobní číslo čipu (`pico_get_unique_board_id_string`,
  16 hex znaků, v JSON jako string) → web sám přidá kartu nového boxu
  (ověřeno: Pico 1 W se přihlásilo na web jako další box).
- **Master Node / kaskáda RP2040 sensor nodů přes CAN/RS-485/I2C je zrušená** (2026-12-18, uživatel: „teď se na to
  nehrajeme“) – z firmwaru i README odstraněno, nepoužívat ani v textech práce. (`GEMINI_README.md` smazán 2026-12-18.)
- Komunikace: box → Wi-Fi → MQTT broker Mosquitto na rpi4 uživatele (z jakékoli sítě přes Tailscale Funnel, TLS)
  → dashboard (na rpi4 přes Caddy, nebo GitHub Pages s ručně zadaným brokerem). Podrobně FIRMWARE `CLAUDE.md`.
- Box se nastavuje jen z webu (displej a enkodér na desce nejsou), nastavení je ve flash, po startu je ohřev vždy
  vypnutý. Profily materiálů jsou stejné ve firmwaru (`main.c`) i na webu (`index.html`) – měnit oboje.

## Hardware v kostce (podrobně `.claude/deska.md`)

- RP2350A + Wi-Fi modul RM2 (jako Pico 2 W), 4 vrstvy, 70 × 100 mm, napájení 24 V jack → AP63203 → 3,3 V.
  USB je DNP, programuje se přes SWD (Raspberry Pi Debug Probe), konzole UART0 na J2.
- Piny: SHT40 komora GP2/GP3 (J6, I2C1), SHT40 venku GP8/GP9 (J11, I2C0), NTC 100k GP28 (J12, pull-up 22k mimo desku),
  HX711 GP4 DT / GP5 SCK (J7), topení GP14 (J5), ventilátor GP13 (J8), odtah GP12 (J9), tlačítko GP15 (SW1).
- Topení: rezistor Arcol HS50 10 Ω na chladiči Fischer SK 189 100 + ventilátor 5015, tepelná pojistka SCHOTT SF129R0 na J13.
- Box ID desky `92F9A8974326FCBF`. `BOM.md` je nespolehlivý, platí `jlcpcb/BOM_JLCPCB.csv`. Nákup zbytku v `NAKUP.md`,
  postup oživení v `OZIVENI.md`, osazení v `osazeni/README.md`.

## Bezpečnost
- ✅ R15 pull-down na gate (topení vypnuté při resetu). Rezistor HS50 **není samoomezující** (dřív strop Curie teplota PTC)
  → při zkratu Q1 nebo zamrzlém firmwaru topí naplno. Vrstvy ochrany: firmware (NTC na chladiči: od 85 °C ubírá, nad
  100 °C vypne; vypne i při chybě čidla; watchdog 8 s; strop teploty komory podle materiálu boxu) + **TCO SF129R0 na J13 povinná**, na chladiči
  hned u rezistoru s teplovodivou pastou (hardwarová pojistka nezávislá na SW).
- ✅ NTC 100k (jako v 3D tiskárnách) na chladiči u topení, na prototypu GP28 (J12) + 22k pull-up: vypnout topení při
  přehřátí tělesa nebo když SHT40 přestane odpovídat. ✅ Watchdog ve firmwaru (8 s). ✅ Tepelná pojistka v obvodu topení (svorkovnice J13, TCO na tělese topení;
  vybavovací teplota musí být s rezervou nad provozní teplotou tělesa, protože holding temperature bývá jen ~75–85 °C u 98°C typů).
- ✅ Broker s heslem a ACL místo veřejného (2026-12-18), spojení boxu šifrované TLS.

## Stav (2026-12-19)

- Deska vyrobená, osazená a oživená testovacím firmwarem `test_desky` (všechny periferie OK, topení regulované do 50 °C).
- Ostrý firmware je v desce, MQTT a web fungují. S připojenými čidly a topením zatím **netestovaný** → další krok je test
  podle checklistu v README větve FIRMWARE (dělá uživatel u desky). Pak doladit PI (`PI_KP`, `PI_KI`) a `AUTO_DRY_RATE`.
- Mechanika: aktuální model `susicka_celek_v3` ve Fusionu. Jak daleko je tisk a sestavení boxu, zapsané není – zeptat se.
- Notifikace do ntfy běží od 2026-12-19 (služba `drybox-notify` na rpi4, topic `susicka`: dosušeno, chyba, box
  offline) → FIRMWARE `CLAUDE.md`, sekce „Notifikace do ntfy“, kód v FIRMWARE `nastroje/notify/`.
- Dokumentace 2026-12-18/19: README všech větví přepsaná pro lidi, podrobnosti v `CLAUDE.md` po větvích.
- `config.h` s Wi-Fi heslem odebrán z gitu v PCB (`203bbed`) i WEB (`d374922`), ale heslo zůstává
  v historii na GitHubu → heslo k Wi-Fi změnit.

## Nápady na později (nic z toho není schválené ani rozpracované)

Jeden řádek na nápad, podrobnosti jsou v odkazovaném souboru. Nový nápad zapsat sem + rozepsat tam, kam patří.

- **Tisk z boxu** (režim pro tisk přímo z boxu) → FIRMWARE `CLAUDE.md`, tabulka Režimy.
- **Do sucha potvrdit i úbytkem hmotnosti** (pozor na teplotní drift tenzometru) → FIRMWARE `CLAUDE.md`, Režim „do sucha“.
- **Váha: odečet prázdné cívky a hodnocení trendu** → `.claude/mechanika.md`, Vážení.
- **Lepší tenzometr** (např. TAL220B) → `.claude/mechanika.md`, Vážení.
- **Box z ABS/ASA** pro vyšší teploty (ABS 70–80 °C) → `.claude/mechanika.md`, Konstrukce boxu.

## Harmonogram

Říjen 2026 schválení konceptu · listopad–prosinec KiCad + 3D model · leden 2027 osazení a oživení ·
únor firmware a MQTT · březen–duben web a testy sušení · odevzdání duben 2027.

Tohle je oficiální harmonogram práce a tak má zůstat (neupravovat podle skutečnosti). Uživatel na projektu ve
skutečnosti začal pracovat už v květnu 2026, proto je před harmonogramem (deska osazená a oživená v listopadu
a prosinci 2026, ostrý firmware a web v prosinci 2026).

## Subagenti a další soubory

Subagenti v `.claude/agents/`: `hledac` (Haiku – jen hledání/čtení souborů), `pcb-navrhar` (Opus – PCB, schéma,
součástky, výpočty a vše náročné). Uživatel chce: jednoduché hledání → Haiku, těžké nebo PCB → Opus.
`soucastky.xlsx` (na PC s bare repem v jeho kořeni, mimo git) = nákupní seznam hlavních součástek + tabulka zapojení RM2.
