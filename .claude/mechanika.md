# Mechanika a princip boxu – podrobnosti pro Clauda (větev PCB)

Přesunuto z hlavního `CLAUDE.md` 2026-12-19, obsah beze změny. Režimy sušení (jak je dělá firmware) jsou
ve `CLAUDE.md` větve FIRMWARE, bezpečnost v hlavním `CLAUDE.md`.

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

### PLA prototyp na fitment check – `susicka_celek_v4_proto_PLA` (2026-12-19)
Kopie v3 (v3 beze změny). Účel: vyzkoušet, jestli vše sedí, a mít „domov“ pro elektroniku na práci. Bez izolace,
**bez šroubů** (uživatel žádné nemá, má lepidlo na plasty). Všechny přidané prvky v timeline začínají `PLA:`.
STL k tisku: `mechanika/proto_PLA/` (01–17, souřadnice sestavy – v sliceru natočit).
- Obal rozřezán rovinami z = −11 (komora/vanička) a x = 40 (L/P) na 4 díly: Komora L 161×100×248, Komora P 119×100×248
  (tisk naležato na vnější boční stěně, bez podpor), Vanička L 161×100×48, Vanička P 119×100×48 (dnem dolů).
  Přepážka (obě desky) je **přilitá jako podlaha komory**; původní komponent Přepážka skrytý.
- L↔P se **lepí**: na levých dílech přeplátovací lišty 2 mm (x 32…48, jazyk s vůlí 0,2) na stěnách, pod stropem a na podlaze.
  Komora na vaničce jen leží, pod podlahou středicí okraj 2×4 mm (vůle 0,2) zleva, zprava a vzadu → jde sundat.
- Přední stěna vaničky vyříznutá → 2 servisní kryty (L tenzometr, P deska): deska 2 mm přes čelo + vnitřní límec 6 mm
  na tření (vůle 0,15) + úchyt. Tisknout nastojato na spodní hraně.
- Deska: zadní drážka (štěrbina 2,2 mm, přesah 1,2) + vpředu 2 vodorovné pružné západky (ramínko 16 mm, háček přes
  okraj 1 mm, 0,4 nad deskou, x 74–78 a 112–116). ⚠ Skutečná deska má **1,6 mm** (JLCPCB), model desky ve Fusionu jen
  1,5 mm → kontrola kolizí to neodhalí; vůle počítat k 1,6. Vůle ve směru Z tisku dávat ≥ 0,4 (vrstva 0,28 zaokrouhlí
  výšky o ±0,14) – proto i klec tenzometru nahoře, zarážka kapsy 4010 a sloupky kolébky 5015 mají 0,4.
  Dál podložky pod okraj + 2 dorazy vlevo (x 51,4); doprava doráží jack o stěnu.
  Vložení: zadní hranu do drážky, západky odtáhnout prstem, desku položit. Sloupky M3 z v3 skryté. Ramínka západek tisknout s podporou.
- Tenzometr: držák z v3 přilitý k vaničce L + klec 12,7 (bok +0,15, nahoře +0,4) přes pevný konec, nosník se zasune podél x;
  doraz M5 nahrazen tištěným sloupkem. **Sloupek váhy PLA se sedlem** (nasadí se na nosník u x 0), kuželový nákružek
  Ø 14 (z 4,9–8) nese kolébku, konec Ø 7,9 prochází dírou Ø 8,1 v desce kolébky (lepit / na tření). Náboj pod kolébkou
  potlačen (kolébka se tiskne naplocho bez podpor). Původní ocel + PTFE skryté.
  ⚠ Zjištěno: ve v3 kolébka stojí jen na hrotu PTFE sloupku → bez pevného spojení by se převrhla; do finálu vyřešit
  (pevně spojit kolébka–sloupek–nosník jako plošinová váha, tepelný izolant mezi).
- Kolébka: přidané díry Ø 8,3 pro hřídelky (ve v3 chyběly, kolize 0,6 cm³). Potlačení náboje potlačilo i navazující
  řez děr (STL v commitu ee3406b díry neměl) → nový řez `PLA: diry hridelek 8.3` na konci historie.
- 5015: kolébka na podlaze (podložka 4,8 mm + boční stěny, sání na −x nezakryté). 4010: kapsa na levé stěně, zasune se shora.
- SHT40 komora (zadní stěna x 87–113) a venku (vanička L, sloupky x −103…−77): štěrbiny 2 mm, deska 20×12 se zasune shora
  (rozměr modulu ověřit na skutečném kusu).
- Průchodky kabelů v podlaze: P x 145–154, y 38,7–44,5 (topení, TCO, NTC, 5015, SHT40) a L x −108…−98 (4010).
- Rukáv: díry ve stěně 3,4 → 4,2, místo M3 4 tištěné kolíky Ø 4,0 (hlava Ø 7) zalisované do otvorů Ø 4,0 v blocích
  rukávu. Komponent šroubů/matic skrytý. Žaluzie (volitelně) přilepit.
- Neřešeno: uchycení chladiče SK 189 v rukávu (ve v3 sloupky M3) – **HS50 na chladič musí být přišroubovaný M3**
  (tepelný kontakt) → na ostrou verzi koupit sadu M3. V PLA boxu netopit (rukáv u chladiče až ~85 °C).
- Interference po úpravách: jen součástky uvnitř modelu desky (byly i ve v3).
- **Podložky pro A1** (`mechanika/proto_PLA/bambu_A1/`, připravené CLI Bambu Studia 2.6, A1 0,4; uživatel chce
  rychle → **0,28 mm Extra Draft, 2 stěny, výplň grid 8 %**, tree podpory, filament uživatele
  `alzament-basic` = Generic PLA 195 °C, limit průtoku 12 mm³/s → tisk je omezený průtokem, širší čáry zpomalí).
  Jeden nenaslicovaný projekt `susicka_proto_PLA_4_podlozky.3mf` se 4 podložkami – uživatel slicuje sám v Bambu Studiu.
  Zkušební slicování: 1 komora L + kryty 9 h 14 min 366 g · 2 komora P + rukáv + kryt 5015 9 h 47 min 372 g ·
  3 vaničky 3 h 25 min 131 g · 4 víko, kolébka, drobnosti 4 h 16 min 140 g → **~26,7 h, ~1,0 kg PLA**
  (dřív 0,20 Standard / 3 stěny: 33 h, 1,25 kg; výplň 15 → 8 % ušetří jen ~20 g, stěny 3 mm vychází plné).
  Další zrychlení jen přes vyšší průtok filamentu (teplota + `filament_max_volumetric_speed`) – bez souhlasu neměnit.
  Skripty `bambu_A1/skripty/`: `priprava.py` (zploštění profilů
  z dědičnosti + natočení STL, argument = výstupní složka), `podlozky.py` (pozice dílů), `projekt.py` (assemble_list.json
  pro `bambu-studio.exe --load-assemble-list … --export-3mf`, spouštět ve výstupní složce – cesty jen jménem souboru,
  jinak se do 3mf uloží celá cesta s uživatelským jménem; `pos_x/pos_y` = posun od polohy v STL,
  každý kus zvlášť s `count` 1, protože u kopií se pozice počítá od první kopie). `--arrange 1` dává každý díl na vlastní
  podložku. Volitelné díly (žaluzie, nožičky) na podložkách nejsou.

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
