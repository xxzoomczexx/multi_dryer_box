# Testovací firmware desky (oživení)

Samostatný projekt pro první zapnutí osazené desky (RP2350A + RM2). Nepotřebuje Wi-Fi heslo ani MQTT.
Sestavuje se jako `pico2_w` (stejný krystal 12 MHz a zapojení RM2 jako Pico 2 W), flash 16 MB.

## Testování po částech

Nahoře v `test_desky.c` jsou přepínače – část, kterou zrovna máš připojenou, dej na `1` a přelož znovu.
**Základ** (čip, krystal, flash, RM2 + LED, Wi-Fi scan, tlačítko SW1, teplota čipu) běží vždy.

| Přepínač | Výchozí | Co testuje |
|---|---|---|
| `TEST_VENTILATORY` | 1 | J8 ventilátor (GPIO13) + J9 odtah (GPIO12), příkazy `f` / `e` |
| `TEST_TOPENI` | 1 | J5 topení (GPIO14) na zadanou dobu 1–60 s, příkaz `t` – jen s TCO na J13 |
| `TEST_NTC` | 1 | NTC 100k na GP28 (J12), pull-up 22k k 3V3 mimo desku |
| `TEST_HX711` | 1 | HX711 na J7 (GPIO4 DT, GPIO5 SCK) |
| `TEST_I2C` | 1 | SHT40 na J6 (I2C1: GPIO2 SDA, GPIO3 SCL) a J11 (I2C0: GPIO8 SDA, GPIO9 SCL), příkaz `c` |

Vypnuté části drží své výstupní piny v 0.

I2C test po startu: kontrola klidových úrovní linek (obě musí být 1 díky pull-upům 4k7 na desce),
scan adres 0x08–0x77 na obou sběrnicích, sériové číslo SHT40 (0x44). V periodickém výpisu teplota,
relativní a absolutní vlhkost z obou čidel (CRC se kontroluje).

## Zapojení Debug Probe

| Probe | Deska |
|---|---|
| D – oranžový | J3 SWCLK |
| D – černý | J3 GND |
| D – žlutý | J3 SWDIO |
| U – oranžový (TX probe) | J2 GPIO1 (RX) |
| U – žlutý (RX probe) | J2 GPIO0 (TX) |
| U – černý | J2 GND |

Terminál: COM port probe, 115200 8N1 (PuTTY / Serial Monitor ve VS Code). Pokud nic nechodí, zapnout DTR.

## Sestavení a nahrání

VS Code: otevřít **složku `test_desky`** → Pico rozšíření → Compile, pak „Flash Project (SWD)“.

Ručně (Git Bash, cesty k `~/.pico-sdk`):

```
cmake -G Ninja -S . -B build && ninja -C build
openocd -s <openocd>/scripts -f interface/cmsis-dap.cfg -f target/rp2350.cfg -c "adapter speed 5000" \
        -c "program build/test_desky.elf verify reset exit"
```

## Co vypíše po startu

- čip (RP2350A, revize, ID boxu), důvod resetu
- **krystal** změřený frekvenčním čítačem (má být ~12 000 kHz) a clk_sys (150 MHz)
- **flash JEDEC ID** (W25Q128JV = `EF 40 18`)
- **RM2**: inicializace gSPI a MAC adresa; LED D6 bliká 1 Hz (při stisku SW1 svítí)
- pak každé 2 s stav zapnutých částí, teplota čipu a tlačítko

## Příkazy (jeden znak v terminálu)

| Znak | Akce |
|---|---|
| `h` | nápověda |
| `i` | info o čipu znovu |
| `s` | stav senzorů hned |
| `p` | periodický výpis zap/vyp |
| `w` | Wi-Fi scan – test RM2 a antény bez hesla |
| `c` (I2C) | scan obou I2C sběrnic + sériové číslo SHT40 |
| `z` (HX711) | tára váhy (bez zátěže; dělá se i automaticky po startu) |
| `k` (HX711) | kalibrace závažím: položit, napsat hmotnost v gramech + Enter (jen v RAM) |
| `f` / `e` (ventilátory) | ventilátor J8 / odtah J9: 0 → 50 → 100 % (PWM 25 kHz) |
| `t` (topení) | zadat dobu 1–60 s + Enter, každou sekundu vypíše NTC; vypne se po čase, při NTC > 80 °C nebo chybě NTC (při chybě NTC vůbec nesepne); znovu `t` = vypnout |
| `o` (topení + NTC) | regulace na teplotu NTC: cíl 25–60 °C, doba 1–15 min; okno 10 s, P regulátor, max střída 50 %, výpis každou sekundu, na konci průměrná střída a výkon (znovu `o` / `x` = stop) |
| `x` | vše vypnout |
| `r` | restart |

Po startu je všechno vypnuté. Watchdog 2 s – při zaseknutí reset, gate Q1 pak drží dole R15.
