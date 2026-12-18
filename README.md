# 🌐 Multi-Box Filament Dryer - Web Dashboard (Frontend)

Webový dashboard pro zobrazení real-time telemetrie a vzdálené řízení více filamentových sušiček současně.

---

## 🚀 Živá Aplikace (GitHub Pages)

Dashboard je nasazen jako plně statická single-file aplikace:  
👉 **[https://xxzoomczexx.github.io/multi_dryer_box/](https://xxzoomczexx.github.io/multi_dryer_box/)**

---

## ✨ Vlastnosti Webového Rozhraní

- 📊 **Real-time Grafy (Chart.js):** Vykreslování historie úbytku hmotnosti v čase (posledních 5 minut) pro každý box.
- ⚡ **Plug & Play Multi-Box:** Karty pro nové sušičky se generují automaticky při přijetí zprávy z nového ID.
- 🎛️ **Vzdálené Řízení:** Spuštění/zastavení sušení a rychlý výběr materiálu (PLA, PETG, ABS, ASA, TPU, PA, PC, PVA, HIPS) – box nastaví doporučenou teplotu a dobu.
- 🔧 **Nastavení boxu:** Formulář u každé karty (název, materiál, teplota, režim *na čas* / *do sucha* podle vlhkosti, délka nebo max. doba, co dělat po dosušení). Box nastavení uloží do flash; teplotu omezí strop boxu (`max_temp`, box z PETG 65 °C). Karta ukazuje cíl a zbývající čas, u režimu do sucha počet měření bez přírůstku vlhkosti (např. „suché 2/3“).
- ⚙️ **Konfigurace MQTT Brokeru:** URL brokeru, topicy i přihlašovací údaje v UI. Na Raspberry Pi se dashboard připojí sám k `wss://<adresa>/mqtt` (vlastní Mosquitto s heslem, účet `dashboard`); na GitHub Pages se adresa brokeru zadá v nastavení. Příkazy jdou na `drybox/commands/<ID boxu>`.
- 🎨 **Styl „Terminál 95“:** paleta Solarized Dark, ostré rohy a plastická tlačítka jako ve Windows 95, pixelové písmo VT323 na nadpisy a čísla, IBM Plex Mono na text. Tvar štítku nese význam (trojúhelník = suší, čtverec = stojí, kosočtverec = skladuje, výstražný trojúhelník = chyba). Barvy jsou CSS proměnné v `:root`; malý text jen ve světlých odstínech kvůli čitelnosti. Responzivní od 320 px.

---

## 🛠️ Použitý Tech Stack

| Komponenta | Použitá Technologie | Popis |
| :--- | :--- | :--- |
| **Frontend Framework** | Vanilla HTML5 / ES6 JavaScript | Single-file SPA aplikace bez nutnosti Node.js build kroku. |
| **Styling** | Vlastní CSS + Google Fonts (VT323, IBM Plex Mono) | Styl Terminál 95, bez frameworku. |
| **MQTT Client** | MQTT.js (CDN) | WebSockets komunikace s brokerem. |
| **Vizualizace** | Chart.js (CDN) | Schodovitý graf váhy za posledních 5 minut. |

---