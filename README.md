# Dashboard sušičky filamentu

Webová stránka, na které je vidět, co dělají všechny sušičky, a odkud se ovládají. Celé je to jeden soubor `index.html`, nic se neinstaluje.

![Dashboard s ukázkovými daty](obrazky/dashboard.png)

*Ukázka s testovacími daty.*

## Co umí

- kartu pro každý box, který pošle data; nový box se přidá sám
- teplotu, vlhkost a hmotnost cívky s grafem za posledních 5 minut, stav topení a ventilátorů
- pohled do komory z ASCII znaků: točí se ventilátor, topí topení a ze sušené cívky odchází vlhkost
- spustit a zastavit sušení, rychle přepnout materiál
- nastavení boxu: název, materiál, teplota, sušení na čas nebo do sucha, co dělat po dosušení, tára a kalibrace váhy

Na mobilu funguje taky.

## Spuštění

Na mém Raspberry Pi stránku servíruje Caddy a připojí se sama. Jinde stačí `index.html` otevřít v prohlížeči a v nastavení (ozubené kolečko vpravo nahoře) vyplnit adresu brokeru (`wss://…`), uživatele a heslo.

Verze na [GitHub Pages](https://xxzoomczexx.github.io/multi_dryer_box/) je stejná, jen bez přístupu k mému brokeru zůstane prázdná.

## Vzhled

V nastavení se dá přepnout mezi pěti vzhledy. Prohlížeč si volbu pamatuje.

**Terminál 95** – výchozí, paleta Solarized Dark a okna jako ve Windows 95 (obrázek nahoře).

**Text** – všechno jedním neproporcionálním písmem, rámečky z čar a tlačítka v hranatých závorkách.

![Vzhled Text](obrazky/dashboard_text.png)

**BIOS** – modrá obrazovka se šedými lištami jako v nastavení BIOSu.

![Vzhled BIOS](obrazky/dashboard_bios.png)

**macOS** – světlý, každý box je okno se šedým titulkovým pruhem a třemi barevnými tečkami (šedé, když box nic nedělá).

![Vzhled macOS](obrazky/dashboard_mac.png)

**Liquid Glass** – tmavý, karty z průsvitného skla nad barevnými skvrnami, plovoucí horní lišta.

![Vzhled Liquid Glass](obrazky/dashboard_glass.png)

## Knihovny

Písma jsou VT323, IBM Plex Mono a Inter (macOS a Liquid Glass; na Macu se použije systémové písmo). Komunikace běží přes [MQTT.js](https://github.com/mqttjs/MQTT.js), grafy kreslí [Chart.js](https://www.chartjs.org/).
