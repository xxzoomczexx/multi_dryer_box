# Řídicí deska sušičky filamentu

Deska pro jeden sušicí box: měří teplotu, vlhkost a hmotnost cívky, spíná topení a ventilátory a přes Wi-Fi posílá data na web. Navržená v KiCadu 9, čtyři vrstvy, 70 × 100 mm, vyrobená u JLCPCB a osazená v reflow peci.

![Deska – 3D náhled z KiCadu](obrazky/deska_3d.png)

*3D náhled z KiCadu. Wi-Fi modul RM2 nahoře a napájecí konektor nemají 3D model, proto je tam jen ploška.*

## Co na desce je

- mikrokontrolér RP2350A, flash 16 MB a Wi-Fi modul Raspberry Pi RM2, zapojené stejně jako na Raspberry Pi Pico 2 W
- napájení 24 V z adaptéru, měnič na 3,3 V, pojistka a ochrana proti přepólování
- spínání topení (výkonový rezistor 50 W) a dvou ventilátorů 24 V
- konektory pro čidla a váhu, tlačítko a stavová LED
- programování přes SWD a sériová konzole; USB na desce je, ale neosazuje se

## Konektory

| | Co se připojuje |
|---|---|
| J2 | sériová konzole (TX, RX, GND) |
| J3 | SWD pro nahrávání programu |
| J4 | napájení 24 V |
| J5 | topení |
| J13 | tepelná pojistka v sérii s topením |
| J6 | čidlo teploty a vlhkosti SHT40 v komoře |
| J11 | druhé SHT40 venku |
| J7 | převodník váhy HX711 s tenzometrem |
| J8 | ventilátor v komoře (na desce „VENT“) |
| J9 | odtahový ventilátor („ODTAH“) |
| J12 | volné piny; na prototypu je tu i teplotní čidlo topení (GP28), protože J10 není osazený |

## Soubory

- `susicka_filamentu.kicad_pro` – projekt (schéma je rozdělené na několik listů)
- `gerber/` – výrobní data a postup objednávky u JLCPCB
- `jlcpcb/BOM_JLCPCB.csv` – seznam součástek s čísly dílů (starší `BOM.md` neplatí)
- `OZIVENI.md` – postup prvního zapnutí a měření
- `osazeni/` – profil pece a průběh pájení
- `mechanika/` – model topného modulu a simulace ohřevu boxu
- `NAKUP.md` – co je koupené a co ještě chybí

## Stav

Deska je vyrobená, osazená a oživená. Testovacím programem jsem postupně vyzkoušel všechno: procesor, Wi-Fi, obě čidla, váhu, ventilátory i topení. Teď na ní běží ostrý firmware (větev [FIRMWARE](https://github.com/xxzoomczexx/multi_dryer_box/tree/FIRMWARE)) a dál se testuje už v boxu.
