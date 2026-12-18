# Dashboard sušičky filamentu

Webová stránka, na které je vidět, co dělají všechny sušičky, a odkud se ovládají. Celé je to jeden soubor `index.html`, nic se neinstaluje.

![Dashboard s ukázkovými daty](obrazky/dashboard.png)

*Ukázka s testovacími daty.*

## Co umí

- kartu pro každý box, který pošle data; nový box se přidá sám
- teplotu, vlhkost a hmotnost cívky s grafem za posledních 5 minut, stav topení a ventilátorů
- spustit a zastavit sušení, rychle přepnout materiál
- nastavení boxu: název, materiál, teplota, sušení na čas nebo do sucha, co dělat po dosušení, tára a kalibrace váhy

Na mobilu funguje taky.

## Spuštění

Na mém Raspberry Pi stránku servíruje Caddy a připojí se sama. Jinde stačí `index.html` otevřít v prohlížeči a v nastavení (ozubené kolečko vpravo nahoře) vyplnit adresu brokeru (`wss://…`), uživatele a heslo.

Verze na [GitHub Pages](https://xxzoomczexx.github.io/multi_dryer_box/) je stejná, jen bez přístupu k mému brokeru zůstane prázdná.

## Vzhled a knihovny

Barvy jsou z palety Solarized Dark, písmo VT323 a IBM Plex Mono, styl se inspiruje Windows 95. Komunikace běží přes [MQTT.js](https://github.com/mqttjs/MQTT.js), grafy kreslí [Chart.js](https://www.chartjs.org/).
