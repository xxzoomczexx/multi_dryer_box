# Sušička filamentu

Maturitní práce, SPŠE a VOŠ Plzeň, obor Elektrotechnika – internet věcí.

Box na cívku filamentu pro 3D tisk. Filament v něm vyschne, box hlídá vlhkost a váží, kolik filamentu na cívce zbývá. Ovládá se přes web, doma i odjinud.

![Řídicí deska](https://raw.githubusercontent.com/xxzoomczexx/multi_dryer_box/PCB/obrazky/deska_3d.png)

## Jak to funguje

Každý box má vlastní desku s mikrokontrolérem RP2350A a Wi-Fi. Topení ohřívá vzduch, ventilátor ho žene kolem cívky a druhý ventilátor vyfouká vlhký vzduch ven, když je uvnitř víc vody než venku. Teplotu a vlhkost měří dvě čidla (v komoře a venku), hmotnost tenzometr pod cívkou.

Data jdou přes MQTT na můj Raspberry Pi. Na webu má každý box kartu s hodnotami a grafem hmotnosti a v nastavení se volí materiál, teplota a délka sušení. Sušit jde buď nastavenou dobu, nebo dokud z filamentu přestane odcházet vlhkost.

## Co je ve kterých větvích

| Větev | Obsah |
|---|---|
| [PCB](https://github.com/xxzoomczexx/multi_dryer_box/tree/PCB) | deska v KiCadu, výrobní data, osazení, mechanika boxu |
| [FIRMWARE](https://github.com/xxzoomczexx/multi_dryer_box/tree/FIRMWARE) | program pro desku (C, Pico SDK) |
| [WEB](https://github.com/xxzoomczexx/multi_dryer_box/tree/WEB) | webový dashboard |
| main | tohle README a kód úplně prvního pokusu s Raspberry Pi Pico W ze září 2026 |

Dashboard je i na [GitHub Pages](https://xxzoomczexx.github.io/multi_dryer_box/). Tam je ale jen rozhraní: data z boxu jdou na můj broker a ten je přístupný jen mým zařízením.

## Stav (prosinec 2026)

Deska je vyrobená a oživená, firmware i web běží. Teď testuju čidla a topení s novým firmwarem, potom přijde na řadu box. Odevzdání je v dubnu 2027.
