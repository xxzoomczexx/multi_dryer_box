# Dashboard sušičky – podrobnosti pro Clauda (větev WEB)

Webový dashboard (jeden soubor `index.html`). **Hlavní `CLAUDE.md` projektu je ve větvi PCB** (přehled, pravidla,
stav) – pokud ho nemáš v kontextu, přečti si ho jako první (cesty níže). Formát dat, která web čte a posílá, je ve
`CLAUDE.md` větve FIRMWARE (sekce „MQTT protokol“). README tady je krátké pro lidi.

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

- `DEFAULT_MQTT_PASS` je v gitu vždy prázdné, heslo se doplňuje jen při nasazení na rpi4.
- Do gitu ani README nedávat adresu brokeru s názvem tailnetu (`*.ts.net`).
- `PROFILES` musí sedět s `k_profiles[]` ve FIRMWARE `main.c`.
- Telemetrii a příkazy určuje firmware; když web potřebuje nové pole, upravit nejdřív firmware (jeho `CLAUDE.md`).

## Soubory a struktura

- `index.html`: HTML + vlastní CSS + JS v jednom. Z CDN: mqtt.js (unpkg), Chart.js (jsdelivr), Google Fonts VT323
  a IBM Plex Mono, Inter (pro macOS / Liquid Glass). `obrazky/dashboard.png` = snímek pro README (ukázková data, 1280 px).
- Nastavení připojení v `localStorage` (`mqttBroker`, `mqttTopic` = `drybox/status/#`, `mqttCmdTopic` = `drybox/commands`,
  `mqttUser` = `dashboard`, `mqttPass`). Když stránka běží přes https mimo `github.io` (= rpi4), výchozí broker je
  `wss://<stejný host>/mqtt`; na GitHub Pages se zadává ručně.
- `connectMQTT()` → `processTelemetry(data)` vytvoří (`createNewBoxCard`) nebo aktualizuje kartu podle `data.id`,
  graf hmotnosti drží posledních 5 minut (`updateChart`). Příkazy `sendBoxCommand(id, {...})` na `drybox/commands/<id>`
  (`toggleDrying`, `sendSetMaterialCommand`, `sendTare`, `sendCalibrate`).
- Konfigurační okno boxu: `openBoxConfig` / `saveBoxConfig` (pole `cfg*`), režim na čas / do sucha `updateModeLabels`,
  `profileHours` (do sucha předvyplní 2× dobu profilu jako pojistku), strop teploty `maxTempFor`.

## Styl „Terminál 95“

- Styl „Terminál 95“ (vybral uživatel 2026-12-18 ze tří variant na návrhovém plátně v Claude – soukromý odkaz je v lokální paměti, ne v gitu):
  paleta Solarized Dark (= motiv jeho VS Code) jako CSS proměnné v `:root`, plastické hrany jako Windows 95 (`.raised`,
  `.sunken`, stisk tlačítka otočí hrany), VT323 na nadpisy a čísla, IBM Plex Mono na text, rohy 0, čáry 2 px.
  Uživatel má rád 90s/Y2K a geometrické tvary. Bez Tailwindu (vlastní CSS), graf Chart.js `stepped`.
- Malý text jen `--text` #93a1a1 / `--head` #eee8d5 (kontrast); žlutá/azurová jen velké nápisy a čísla, oranžová/červená
  jen tvary. Štítky stavu nesou význam tvarem (`.tag-drying` trojúhelník, nečinný čtverec, `.tag-storing` kosočtverec,
  `.tag-error` výstražný trojúhelník) – barvoslepí je rozliší.
- Horní lišta (2026-12-19, přání uživatele) = titulkový pruh okna Windows 95 přes celou šířku, přilepený nahoře
  (`header.titlebar.appbar`, `position: sticky`): azurový pruh, tmavý trojúhelník + „Sušička filamentu“, vpravo stav
  připojení (štítek s tmavým pozadím) a ozubené kolečko. Pod 480 px má štítek jen tvar a barvu (text zůstává pro čtečky).
  Blikající kurzor `_` za nadpisem uživatel nechtěl → odstraněn. **Uživateli připadají plovoucí „dlaždice/destičky“
  jako od AI** – raději prvky oken Win95 (titulkové pruhy, plastické hrany) než volně položené panely.
- Karta boxu (2026-12-19) = okno Win95: `section.drybox-card.card.raised[data-state]` → `.titlebar.card-bar` (název,
  tlačítko nastavení, výběr materiálu), `.card-body` (chyba, váha/teplota/vlhkost, dva rámečky `fieldset.group`
  s řádky `.prop` – sušení a hardware, ASCII pohled do komory, graf, hlavní tlačítko); rámečky jsou bez popisků
  (`legend` uživatel nechtěl) a `.statusbar` dole (štítek stavu + ID). Barva pruhu podle
  `data-state` (nastavuje `processTelemetry` přes `ui.root`): suší/skladuje = azurová (aktivní okno), nečinný = šedá
  `--line` (neaktivní okno), chyba = červená. JS hledá prvky podle tříd `box-*` a `tile-val` – při úpravách zachovat.
- ASCII experimenty (2026-12-19, plátno v Claude, soukromý odkaz v lokální paměti): uživateli se líbí čistě textový
  vzhled. „Terminál 95 v textu“ hezký, ale hůř čitelný; „Správce sušiček“ ve stylu Norton Commanderu připomíná UEFI BIOS
  (líbí se velmi); „dungeon“ (komora jako roguelike mapa) super; účtenka vtipná; teletext zajímavý, ale ne na maturitu.
  Z toho vzešla ASCII animace komory a přepínač vzhledu (níž).
- ASCII pohled do komory (2026-12-19): `pre.box-scene` v kartě, kreslí `sceneHTML(data, tick)` (34 × 4 znaky),
  společný takt 160 ms (`setInterval`, stojí na skryté záložce a při `prefers-reduced-motion`). Řídí se jen telemetrií:
  ventilátor `|/-\` rychlostí podle `fan`, šipky `<` proudění jen při `fan` > 0, topení `[HS50]` oranžové + tetelení
  při `heater_on`, červené při chybě; vlhkost `~` od cívky `@` k odtahu `«` jen při sušení (počet podle `dry_rate`,
  při `vent` víc a rychleji); nečinný box šedý a statický. `aria-label` popisuje stav slovy.
- Vzhledy (2026-12-19): v okně „Nastavení“ (ozubené kolo; dřív „Připojení MQTT“, to je teď sekce v něm) volba
  Terminál 95 / Text / BIOS / macOS / Liquid Glass. `data-theme` na `<html>` (`text`, `bios`, `mac`, `glass`; výchozí bez atributu), uloženo
  v `localStorage('theme')`, malý skript v `<head>` ho nastaví před vykreslením (bez probliknutí). „Text“ = všude
  IBM Plex Mono, bez plastických hran, rámečky z čar (dvojité okno, čárkované skupiny), tlačítka `[ … ]`. „BIOS“ =
  přepsané barevné proměnné (modrá #0000aa, šedé lišty, azurová aktivní, žluté zvýraznění), rámečky místo hran.
  Barvy jdou přes CSS proměnné (přibyly `--grid` pro mřížku grafu a `--backdrop` pro pozadí modálu); graf si je čte
  v `chartColors()` a `applyTheme()` přebarví existující grafy. Nový barevný prvek = použít proměnnou, ne hex.
- Vzhledy macOS a Liquid Glass (2026-12-21, uživatel vybral ze čtyř návrhů na plátně v Claude – soukromý odkaz
  v lokální paměti): `data-theme="mac"` / `"glass"`. Společný základ je v CSS pod `:is([data-theme="mac"],
  [data-theme="glass"])`, rozdíly jen v proměnných (`--win` okno, `--well` vnitřní bloky, `--bar` lišta, `--sep`/`--edge`
  čáry, `--blur`, `--r-win`/`--r`/`--r-btn` rohy, `--primary`/`--danger` tlačítka, `--sans`). Písmo `--sans` (SF na
  Macu, jinak Inter z Google Fonts), ASCII komora zůstává neproporcionální (`--mono`). macOS: světlý, karta = okno
  s „semaforem“ `.card-bar::before` (barevný = suší/skladuje, šedý = nečinný, chyba = načervenalý pruh), horní lišta
  průsvitná. Liquid Glass: tmavý, `body::before` s barevnými skvrnami (oranžová/azurová/fialová), karty
  `backdrop-filter`, horní lišta = plovoucí kapsle. Štítky stavu jsou kapsle, tvar stavu zůstává. Graf je v těchto dvou
  vzhledech hladký (`isSmoothTheme()` v `applyChartColors`, `tension`), písmo grafu z `--chart-font`. Vlastní media
  queries pro ≤480/380/350 px (obecné velikosti VT323 by tu přetekly). Snímky `obrazky/dashboard_mac.png`, `_glass.png`.
- Modály se posouvají (`.modal` overflow-y auto + `.window` margin auto), ověřeno 320–1280 px přes Playwright + Brave.

## Nasazení a testování

- Nasazení na rpi4: `/srv/drybox-dashboard/index.html`, při nasazení se `sed`em doplní `DEFAULT_MQTT_PASS` (heslo účtu
  `dashboard` z `/root/mqtt-credentials.txt`); v gitu zůstává prázdné. GitHub Pages servíruje větev WEB (bez hesla).
  Postup: `scp index.html` na rpi4 do `/tmp`, tam zálohovat `/srv/drybox-dashboard/index.html`, `sed` doplní heslo
  do `const DEFAULT_MQTT_PASS = '';` a výsledek přes `sudo tee` na místo; ověřit `grep`em. Před nasazením se zeptat.
- Testování: Playwright (Python) s prohlížečem Brave (`executable_path` na `brave.exe`), šířky 320–1280 px, kontrola
  přetečení a posouvání modálů, konzole bez chyb. Snímek do README: otevřít `index.html` ze souboru, zavolat
  `updateConnectionStatus(true)` a `processTelemetry({...})` s ukázkovými daty (pro graf posouvat `Date.now`).
