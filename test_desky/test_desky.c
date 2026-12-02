/*
 * Testovaci firmware pro oziveni desky susicky (RP2350A + RM2).
 *
 * Vystup a ovladani: UART0 na liste J2 (GPIO0 TX, GPIO1 RX), 115200 8N1.
 * Debug Probe: konektor U -> J2, konektor D -> J3 (SWD).
 *
 * Testuje se po castech - kazdou cast zapnes prepinacem nize (1 = zapnuto, 0 = vypnuto)
 * a firmware znovu prelozis. Zaklad (cip, krystal, flash, RM2 + LED, tlacitko) bezi vzdy.
 *
 * Vsechny vystupy (ventilatory, topeni) jsou po startu VYPNUTE a vypnute cast drzi svuj pin v 0.
 * Watchdog 2 s -> pri zaseknuti reset, gate tranzistoru pak drzi dole R15/R18/R24.
 */

// ================= PREPINACE CASTI TESTU =================
#define TEST_VENTILATORY  1   // J8 ventilator (GPIO13) + J9 odtah (GPIO12), prikazy f / e
#define TEST_TOPENI       1   // J5 topeni (GPIO14) na zadanou dobu (max 60 s), prikaz t - jen s TCO na J13
#define TEST_NTC          1   // NTC 100k na GP28 (J12), pull-up 22k k 3V3 mimo desku
#define TEST_HX711        1  // HX711 na J7 (GPIO4 DT, GPIO5 SCK)
#define TEST_I2C          1   // SHT40 na J6 (I2C1: GPIO2 SDA, GPIO3 SCL) a J11 (I2C0: GPIO8 SDA, GPIO9 SCL), prikaz c
// =========================================================

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "pico/stdlib.h"
#include "pico/unique_id.h"
#include "pico/cyw43_arch.h"
#include "hardware/adc.h"
#include "hardware/clocks.h"
#include "hardware/flash.h"
#include "hardware/i2c.h"
#include "hardware/pwm.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"
#include "hardware/structs/sysinfo.h"

// ---- Piny podle schematu ----
#define PIN_HX_DT      4   // J7 HX711 DOUT
#define PIN_HX_SCK     5   // J7 HX711 SCK
#define PIN_EXH        12  // J9 odtahovy ventilator (Q4)
#define PIN_FAN        13  // J8 ventilator (Q2)
#define PIN_HEAT       14  // J5 topeni (Q1)
#define PIN_BTN        15  // SW1 proti GND, interni pull-up
#define PIN_NTC        28  // ADC2, lista J12
#define PIN_SDA1       2   // J6 pin 4, I2C1 (SHT40 v komore)
#define PIN_SCL1       3   // J6 pin 3
#define PIN_SDA0       8   // J11 pin 3, I2C0 (druhy SHT40 venku)
#define PIN_SCL0       9   // J11 pin 4
#define I2C_HZ         100000u
#define SHT40_ADDR     0x44
#define ADC_CH_NTC     2

#define NTC_PULLUP     22000.0f
#define NTC_R25        100000.0f
#define NTC_B          3950.0f
#define NTC_R_OPEN     400000.0f   // nad tim = rozpojene cidlo
#define NTC_R_SHORT    100.0f      // pod tim = zkrat

#define FAN_PWM_WRAP   5999u         // 150 MHz / 6000 = 25 kHz
#define HEAT_LIMIT_MS  60000u        // topeni max 60 s na jeden prikaz (doba se zadava)
#define HEAT_MAX_NTC_C 80.0f         // nad touto teplotou NTC topeni nepusti / vypne (rezistor zatim neprisroubovany)

static bool wifi_ok = false;
static bool periodic = true;

static void out_low(uint pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_OUT);
    gpio_put(pin, 0);
}

// ================================================================== ZAKLAD: cip, takty, flash
static void print_chip_info(void) {
    char id[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
    pico_get_unique_board_id_string(id, sizeof id);
    uint32_t pkg = sysinfo_hw->package_sel & SYSINFO_PACKAGE_SEL_BITS;
    printf("Cip:      RP2350%s (package_sel=%lu), revize A%u, chip_id 0x%08lx\n",
           pkg ? "A (QFN-60)" : "B (QFN-80)", (unsigned long)pkg,
           rp2350_chip_version(), (unsigned long)sysinfo_hw->chip_id);
    printf("Box ID:   %s\n", id);
    printf("Reset:    %s\n", watchdog_caused_reboot() ? "WATCHDOG (zaseknuti nebo prikaz r)" : "normalni zapnuti / RUN");

    uint32_t xosc = frequency_count_khz(CLOCKS_FC0_SRC_VALUE_XOSC_CLKSRC);
    uint32_t sys  = frequency_count_khz(CLOCKS_FC0_SRC_VALUE_CLK_SYS);
    printf("Takty:    krystal %lu kHz (ma byt ~12000) %s, clk_sys %lu kHz\n",
           (unsigned long)xosc, (xosc > 11900 && xosc < 12100) ? "OK" : "!! CHYBA",
           (unsigned long)sys);

    // JEDEC ID flash: W25Q128JV = EF 40 18
    uint8_t tx[4] = {0x9F, 0, 0, 0}, rx[4] = {0};
    uint32_t irq = save_and_disable_interrupts();
    flash_do_cmd(tx, rx, 4);
    restore_interrupts(irq);
    bool flash_ok = rx[1] == 0xEF && rx[2] == 0x40 && rx[3] == 0x18;
    printf("Flash:    JEDEC %02X %02X %02X %s\n", rx[1], rx[2], rx[3],
           flash_ok ? "OK (Winbond W25Q128JV, 16 MB)" : "!! neocekavane (ceka se EF 40 18)");
}

static float chip_temp_c(void) {
    adc_select_input(ADC_TEMPERATURE_CHANNEL_NUM);
    uint32_t s = 0;
    for (int i = 0; i < 16; i++) s += adc_read();
    float v = (s / 16.0f) * 3.3f / 4096.0f;
    return 27.0f - (v - 0.706f) / 0.001721f;
}

// ================================================================== ZAKLAD: Wi-Fi scan (RM2)
static int scan_cb(void *env, const cyw43_ev_scan_result_t *r) {
    (void)env;
    if (r) {
        char ssid[33];
        memcpy(ssid, r->ssid, r->ssid_len);
        ssid[r->ssid_len] = 0;
        printf("  %-32s  RSSI %4d dBm  kanal %2u  %02x:%02x:%02x:%02x:%02x:%02x\n",
               ssid[0] ? ssid : "(skryta)", r->rssi, r->channel,
               r->bssid[0], r->bssid[1], r->bssid[2], r->bssid[3], r->bssid[4], r->bssid[5]);
    }
    return 0;
}

static void wifi_scan(void) {
    if (!wifi_ok) { printf("Wi-Fi: RM2 neni inicializovany\n"); return; }
    cyw43_wifi_scan_options_t opts = {0};
    if (cyw43_wifi_scan(&cyw43_state, &opts, NULL, scan_cb) != 0) {
        printf("Wi-Fi scan: nepodarilo se spustit\n");
        return;
    }
    printf("Wi-Fi scan (nekolik s, site se mohou opakovat):\n");
    absolute_time_t end = make_timeout_time_ms(10000);
    while (cyw43_wifi_scan_active(&cyw43_state) && !time_reached(end)) {
        watchdog_update();
        sleep_ms(50);
    }
    printf("Wi-Fi scan hotovo\n");
}

// ================================================================== CAST: ventilatory
#if TEST_VENTILATORY
static uint8_t fan_pct = 0, exh_pct = 0;

static void pwm_pin_init(uint pin) {
    gpio_set_function(pin, GPIO_FUNC_PWM);
    uint slice = pwm_gpio_to_slice_num(pin);
    pwm_set_wrap(slice, FAN_PWM_WRAP);
    pwm_set_clkdiv(slice, 1.0f);
    pwm_set_gpio_level(pin, 0);
    pwm_set_enabled(slice, true);
}

static void pwm_pin_set(uint pin, uint8_t pct) {
    pwm_set_gpio_level(pin, (uint32_t)(FAN_PWM_WRAP + 1) * pct / 100u);
}

static uint8_t next_duty(uint8_t pct) {
    return pct == 0 ? 50 : (pct == 50 ? 100 : 0);
}

static void fans_init(void) {
    pwm_pin_init(PIN_FAN);
    pwm_pin_init(PIN_EXH);
}

static void fans_off(void) {
    fan_pct = exh_pct = 0;
    pwm_pin_set(PIN_FAN, 0);
    pwm_pin_set(PIN_EXH, 0);
}
#endif

// ================================================================== CAST: NTC
#if TEST_NTC
// NTC proti GND, pull-up k 3V3. Vraci NAN pri rozpojeni / zkratu.
static float ntc_temp_c(uint16_t *raw_out, float *r_out) {
    adc_select_input(ADC_CH_NTC);
    // Vzorkovaci kondenzator ADC drzi napeti predchoziho kanalu (teplota cipu ~0,7 V) a pres 22k
    // se nestihne prebit -> prvni prevody vychazi nizko (~3 C navic). Prvnich 64 prevodu zahodit.
    for (int i = 0; i < 64; i++) (void)adc_read();
    uint32_t s = 0;
    for (int i = 0; i < 16; i++) s += adc_read();
    uint16_t raw = (uint16_t)(s / 16);
    *raw_out = raw;
    // Rozpojene NTC neda plnych 4095 (namereno 3943 = "570 kohm"), proto prah podle odporu:
    // > 400 kohm (= pod ~-3 C) bereme jako rozpojeno, < 100 ohm (= nad ~300 C) jako zkrat.
    float r = raw >= 4095 ? INFINITY : NTC_PULLUP * (float)raw / (4095.0f - (float)raw);
    *r_out = r;
    if (r > NTC_R_OPEN || r < NTC_R_SHORT) return NAN;
    return 1.0f / (1.0f / 298.15f + logf(r / NTC_R25) / NTC_B) - 273.15f;
}
#endif

// ================================================================== CAST: I2C / SHT40
#if TEST_I2C
typedef struct {
    i2c_inst_t *i2c;
    uint sda, scl;
    const char *name;
} i2c_bus_t;

static const i2c_bus_t buses[2] = {
    { i2c1, PIN_SDA1, PIN_SCL1, "J6  (I2C1 GP2/GP3)" },
    { i2c0, PIN_SDA0, PIN_SCL0, "J11 (I2C0 GP8/GP9)" },
};

// Pred zapnutim I2C: obe linky musi byt v klidu v 1 (pull-upy 4k7 na desce).
// 0 = zkrat na GND, vadne / spatne zapojene cidlo drzi linku, nebo chybi pull-up.
static void i2c_lines_check(const i2c_bus_t *b) {
    gpio_init(b->sda); gpio_set_dir(b->sda, GPIO_IN); gpio_disable_pulls(b->sda);
    gpio_init(b->scl); gpio_set_dir(b->scl, GPIO_IN); gpio_disable_pulls(b->scl);
    sleep_us(100);
    bool sda = gpio_get(b->sda), scl = gpio_get(b->scl);
    printf("I2C %s: klid SDA=%d SCL=%d %s\n", b->name, sda, scl,
           (sda && scl) ? "OK" : "!! linka v 0 (zkrat, chybi pull-up, nebo cidlo drzi sbernici)");
}

static void i2c_bus_init(const i2c_bus_t *b) {
    i2c_init(b->i2c, I2C_HZ);
    gpio_set_function(b->sda, GPIO_FUNC_I2C);
    gpio_set_function(b->scl, GPIO_FUNC_I2C);
    // interni pull-upy netreba, na desce jsou 4k7 (R21/R22, R26/R27)
}

static void i2c_scan(const i2c_bus_t *b) {
    printf("I2C %s scan:", b->name);
    int n = 0;
    for (uint8_t a = 0x08; a < 0x78; a++) {
        uint8_t d;
        if (i2c_read_timeout_us(b->i2c, a, &d, 1, false, 2000) >= 0) {
            printf(" 0x%02X%s", a, a == SHT40_ADDR ? " (SHT40)" : "");
            n++;
        }
        watchdog_update();
    }
    printf(n ? "\n" : " nic nenalezeno\n");
}

static uint8_t sht_crc(const uint8_t *d) {   // CRC-8, polynom 0x31, start 0xFF
    uint8_t c = 0xFF;
    for (int i = 0; i < 2; i++) {
        c ^= d[i];
        for (int k = 0; k < 8; k++) c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x31) : (uint8_t)(c << 1);
    }
    return c;
}

// Posle prikaz, pocka a precte 6 bajtu (2 slova + 2x CRC). Vraci false pri NACK / spatnem CRC.
static bool sht_cmd(const i2c_bus_t *b, uint8_t cmd, uint32_t wait_ms, uint16_t *w0, uint16_t *w1) {
    if (i2c_write_timeout_us(b->i2c, SHT40_ADDR, &cmd, 1, false, 5000) != 1) return false;
    sleep_ms(wait_ms);
    uint8_t d[6];
    if (i2c_read_timeout_us(b->i2c, SHT40_ADDR, d, 6, false, 5000) != 6) return false;
    if (sht_crc(d) != d[2] || sht_crc(d + 3) != d[5]) return false;
    *w0 = (uint16_t)(d[0] << 8 | d[1]);
    *w1 = (uint16_t)(d[3] << 8 | d[4]);
    return true;
}

static void sht_serial(const i2c_bus_t *b) {
    uint16_t a, c;
    if (sht_cmd(b, 0x89, 2, &a, &c))
        printf("SHT40 %s: OK, seriove cislo %04X%04X\n", b->name, a, c);
    else
        printf("SHT40 %s: neodpovida na 0x44\n", b->name);
}

static void sht_print(const i2c_bus_t *b) {
    uint16_t rt, rh;
    if (!sht_cmd(b, 0xFD, 10, &rt, &rh)) {   // 0xFD = vysoka presnost, mereni max 8,3 ms
        printf("SHT40 %s: chyba cteni (NACK nebo CRC)\n", b->name);
        return;
    }
    float t = -45.0f + 175.0f * rt / 65535.0f;
    float h = -6.0f + 125.0f * rh / 65535.0f;
    if (h < 0) h = 0;
    if (h > 100) h = 100;
    // absolutni vlhkost (Magnusuv vzorec) - podle ni se bude ridit vetrani
    float ah = 216.7f * (h / 100.0f * 6.112f * expf(17.62f * t / (243.12f + t))) / (273.15f + t);
    printf("SHT40 %s: %.2f C  %.1f %%RH  %.1f g/m3\n", b->name, t, h, ah);
}

static void i2c_test_all(void) {
    for (int i = 0; i < 2; i++) { i2c_scan(&buses[i]); sht_serial(&buses[i]); }
}
#endif

// ================================================================== CAST: topeni
#if TEST_TOPENI
static bool heat_on = false;
static absolute_time_t heat_off_at, heat_started, heat_next_log;

static void heat_set(bool on) {
    heat_on = on;
    gpio_put(PIN_HEAT, on);
}

// Precte cele cislo z terminalu (cislice + Enter), 0 = zruseno / timeout 30 s
static uint32_t read_number(void) {
    uint32_t v = 0;
    int n = 0;
    absolute_time_t to = make_timeout_time_ms(30000);
    while (!time_reached(to)) {
        watchdog_update();
        int c = getchar_timeout_us(10000);
        if (c == '\r' || c == '\n') { if (n) break; else continue; }
        if (c >= '0' && c <= '9' && n < 5) { v = v * 10 + (uint32_t)(c - '0'); n++; putchar(c); }
    }
    printf("\n");
    return v;
}

static void heat_command(void) {
    if (heat_on) { heat_set(false); printf("Topeni VYP (rucne)\n"); return; }
    printf("Topeni: doba v sekundach (1-%u) + Enter: ", HEAT_LIMIT_MS / 1000);
    uint32_t sec = read_number();
    if (sec == 0 || sec > HEAT_LIMIT_MS / 1000) { printf("Topeni zruseno\n"); return; }
#if TEST_NTC
    uint16_t raw; float r, tn = ntc_temp_c(&raw, &r);
    if (isnan(tn)) {   // rozpojene / zkratovane cidlo = nevime teplotu -> netopit
        printf("Topeni odmitnuto: NTC %s\n", r > NTC_R_OPEN ? "rozpojeno" : "zkrat");
        return;
    }
    if (tn > HEAT_MAX_NTC_C) {
        printf("Topeni odmitnuto: NTC %.1f C > %.0f C\n", tn, HEAT_MAX_NTC_C);
        return;
    }
#endif
    heat_set(true);
    heat_started = get_absolute_time();
    heat_off_at = make_timeout_time_ms(sec * 1000);
    heat_next_log = heat_started;
    printf("Topeni ZAP na %lu s (NTC limit %.0f C, znovu t = vypnout)\n", (unsigned long)sec, HEAT_MAX_NTC_C);
}

#if TEST_NTC
// ---- Regulace na teplotu NTC (dlouhodoby test): okno 10 s, strida podle odchylky (P regulator),
//      max 50 % (5 s topi / 5 s ne, prumer ~29 W). Konec po case, pri NTC > limit nebo chybe NTC, x / o.
#define REG_WINDOW_MS  10000u
#define REG_DUTY_MAX   0.5f
#define REG_KP         0.25f   // strida na 1 C pod cilem (2 C pod cilem = 50 %)
#define REG_MAX_MIN    15u
static bool reg_on = false, reg_new_window;
static float reg_target;
static absolute_time_t reg_started, reg_end, reg_win_start, reg_next_log;
static uint32_t reg_on_ms, reg_on_sum_ms;

static void reg_stop(const char *why) {
    heat_set(false);
    if (!reg_on) return;
    reg_on = false;
    float el = absolute_time_diff_us(reg_started, get_absolute_time()) / 1e6f;
    float duty = el > 0 ? (reg_on_sum_ms / 1000.0f) / el : 0;
    if (duty > 1) duty = 1;
    printf("Regulace KONEC (%s): %.0f s, prumerna strida %.0f %% (~%.0f W)\n", why, el, duty * 100, duty * 57.0f);
}

static void reg_command(void) {
    if (reg_on) { reg_stop("rucne"); return; }
    if (heat_on) { heat_set(false); printf("Topeni VYP\n"); }
    printf("Regulace: cilova teplota NTC ve C (25-60) + Enter: ");
    uint32_t t = read_number();
    if (t < 25 || t > 60) { printf("Regulace zrusena\n"); return; }
    printf("Regulace: doba v minutach (1-%u) + Enter: ", REG_MAX_MIN);
    uint32_t m = read_number();
    if (m < 1 || m > REG_MAX_MIN) { printf("Regulace zrusena\n"); return; }
    uint16_t raw; float r, tn = ntc_temp_c(&raw, &r);
    if (isnan(tn)) { printf("Regulace odmitnuta: NTC %s\n", r > NTC_R_OPEN ? "rozpojeno" : "zkrat"); return; }
    if (tn > HEAT_MAX_NTC_C) { printf("Regulace odmitnuta: NTC %.1f C\n", tn); return; }
    reg_target = (float)t;
    reg_started = reg_win_start = reg_next_log = get_absolute_time();
    reg_end = make_timeout_time_ms(m * 60000u);
    reg_on_ms = reg_on_sum_ms = 0;
    reg_new_window = true;
    reg_on = true;
    printf("Regulace START: cil %lu C, %lu min, okno 10 s, max strida 50 %% (x = stop)\n",
           (unsigned long)t, (unsigned long)m);
}

static void reg_task(void) {
    if (!reg_on) return;
    uint16_t raw; float r, tn = ntc_temp_c(&raw, &r);
    if (isnan(tn)) { reg_stop(r > NTC_R_OPEN ? "NTC rozpojeno" : "NTC zkrat"); return; }
    if (tn > HEAT_MAX_NTC_C) { reg_stop("NTC nad limitem"); return; }
    if (time_reached(reg_end)) { reg_stop("cas vyprsel"); return; }

    absolute_time_t now = get_absolute_time();
    if (reg_new_window || absolute_time_diff_us(reg_win_start, now) >= (int64_t)REG_WINDOW_MS * 1000) {
        float duty = REG_KP * (reg_target - tn);
        if (duty < 0) duty = 0;
        if (duty > REG_DUTY_MAX) duty = REG_DUTY_MAX;
        reg_on_ms = (uint32_t)(duty * REG_WINDOW_MS);
        reg_on_sum_ms += reg_on_ms;
        reg_win_start = now;
        reg_new_window = false;
    }
    bool want = absolute_time_diff_us(reg_win_start, now) < (int64_t)reg_on_ms * 1000;
    if (want != heat_on) heat_set(want);

    if (time_reached(reg_next_log)) {
        printf("  reg %4.0f s  NTC %5.1f C  cil %.0f  strida %3lu %%  topeni %s  cip %.1f C\n",
               absolute_time_diff_us(reg_started, now) / 1e6, tn, reg_target,
               (unsigned long)(reg_on_ms * 100u / REG_WINDOW_MS), heat_on ? "ZAP" : "vyp", chip_temp_c());
        reg_next_log = delayed_by_ms(reg_next_log, 1000);
    }
}
#else
static const bool reg_on = false;
static void reg_stop(const char *why) { (void)why; }
static void reg_command(void) { printf("Regulace potrebuje TEST_NTC 1\n"); }
static void reg_task(void) {}
#endif
#endif

// ================================================================== CAST: HX711
#if TEST_HX711
// Vraci false, kdyz HX711 neni pripraveny (DT v 1 = chybi modul nebo jeste meri).
static bool hx711_read(int32_t *val) {
    if (gpio_get(PIN_HX_DT)) return false;
    uint32_t v = 0;
    uint32_t irq = save_and_disable_interrupts();   // SCK nesmi byt v 1 dele nez 60 us
    for (int i = 0; i < 24; i++) {
        gpio_put(PIN_HX_SCK, 1);
        busy_wait_us_32(1);
        v = (v << 1) | gpio_get(PIN_HX_DT);
        gpio_put(PIN_HX_SCK, 0);
        busy_wait_us_32(1);
    }
    gpio_put(PIN_HX_SCK, 1);   // 25. puls = kanal A, zisk 128
    busy_wait_us_32(1);
    gpio_put(PIN_HX_SCK, 0);
    restore_interrupts(irq);
    if (v & 0x800000) v |= 0xFF000000;   // znamenkove rozsireni 24 -> 32 bitu
    *val = (int32_t)v;
    return true;
}

// Prumer z n vzorku (HX711 dela 10 vzorku/s). Vraci false, kdyz modul neodpovida.
static bool hx711_read_avg(int n, float *avg) {
    int64_t sum = 0;
    for (int i = 0; i < n; i++) {
        absolute_time_t to = make_timeout_time_ms(300);
        int32_t v;
        while (!hx711_read(&v)) {
            if (time_reached(to)) return false;
            watchdog_update();
            sleep_ms(2);
        }
        sum += v;
    }
    *avg = (float)sum / n;
    return true;
}

// Zatizeni ve smeru sipky -> hodnota KLESA, proto hmotnost = (offset - raw) / meritko.
// Vychozi meritko z datasheetu (1 mV/V, 5 kg, zisk 128): 2^23 * 256 * 1e-3 / 5000 g = 429,5 bodu/g (+-15 %).
static float hx_offset = 0.0f;
static float hx_scale = 429.5f;   // bodu na gram
static bool hx_tared = false;

static void hx711_tare(void) {
    float avg;
    if (!hx711_read_avg(10, &avg)) { printf("Tara: HX711 neodpovida\n"); return; }
    hx_offset = avg;
    hx_tared = true;
    printf("Tara: offset %.0f (kolebka musi byt prazdna)\n", hx_offset);
}

// Kalibrace: nejdriv tara bez zateze, pak polozit zavazi a zadat jeho hmotnost v gramech + Enter.
static void hx711_calibrate(void) {
    if (!hx_tared) { printf("Kalibrace: nejdriv tara (z) bez zateze\n"); return; }
    printf("Kalibrace: poloz zavazi, napis jeho hmotnost v gramech a Enter (30 s): ");
    char buf[12];
    int n = 0;
    absolute_time_t to = make_timeout_time_ms(30000);
    while (!time_reached(to)) {
        watchdog_update();
        int c = getchar_timeout_us(10000);
        if (c == '\r' || c == '\n') { if (n) break; else continue; }
        if (((c >= '0' && c <= '9') || c == '.') && n < (int)sizeof buf - 1) { buf[n++] = (char)c; putchar(c); }
    }
    buf[n] = 0;
    printf("\n");
    float grams = n ? strtof(buf, NULL) : 0.0f;
    if (grams <= 0.0f) { printf("Kalibrace zrusena\n"); return; }
    float avg;
    if (!hx711_read_avg(20, &avg)) { printf("Kalibrace: HX711 neodpovida\n"); return; }
    // znamenko meritka podle toho, jestli hodnota pri zatizeni klesa (+) nebo roste (-)
    float s = (hx_offset - avg) / grams;
    if (fabsf(s) < 10.0f) { printf("Kalibrace: zmena jen %.0f bodu - je zavazi polozene?\n", avg - hx_offset); return; }
    hx_scale = s;
    printf("Kalibrace: meritko %.2f bodu/g (datasheet ~429,5), pri zatizeni hodnota %s\n",
           fabsf(hx_scale), hx_scale > 0 ? "KLESA" : "ROSTE");
}
#endif

// ================================================================== vypisy
static void all_off(void) {
#if TEST_VENTILATORY
    fans_off();
#endif
#if TEST_TOPENI
    reg_stop("x / vse vypnout");
    heat_set(false);
#endif
}

static void print_status(void) {
    printf("---\n");
#if TEST_I2C
    for (int i = 0; i < 2; i++) sht_print(&buses[i]);
#endif
#if TEST_HX711
    float hx;
    if (hx711_read_avg(5, &hx))
        printf("HX711 J7: raw %.0f  ->  %.3f kg  (offset %.0f, %.2f bodu/g%s)\n", hx,
               (hx_offset - hx) / hx_scale / 1000.0f, hx_offset, hx_scale,
               hx_tared ? "" : ", BEZ TARY");
    else
        printf("HX711 J7: neodpovida (DT=1)\n");
#endif
#if TEST_NTC
    uint16_t raw; float r, tn = ntc_temp_c(&raw, &r);
    if (isnan(tn)) printf("NTC GP28: ADC %4u -> %s\n", raw, r > NTC_R_OPEN ? "rozpojeno" : "zkrat");
    else           printf("NTC GP28: ADC %4u -> %.0f ohm -> %.1f C\n", raw, r, tn);
#endif
#if TEST_VENTILATORY
    printf("Ventilator J8 %u %%, odtah J9 %u %%\n", fan_pct, exh_pct);
#endif
#if TEST_TOPENI
    printf("Topeni J5 %s\n", heat_on ? "ZAP" : "vyp");
#endif
    printf("Cip %.1f C, tlacitko SW1 %s, RM2 %s\n", chip_temp_c(),
           gpio_get(PIN_BTN) ? "pusteno" : "STISKNUTO", wifi_ok ? "OK" : "CHYBA");
}

static void print_help(void) {
    printf("\nZapnute casti testu: zaklad%s%s%s%s%s\n",
           TEST_VENTILATORY ? ", ventilatory" : "", TEST_TOPENI ? ", topeni" : "",
           TEST_NTC ? ", NTC" : "", TEST_HX711 ? ", HX711" : "", TEST_I2C ? ", I2C" : "");
    printf("Prikazy:\n"
           "  h  napoveda           i  info o cipu        s  stav ted\n"
           "  p  periodicky vypis zap/vyp (2 s)\n"
           "  w  Wi-Fi scan (test RM2 a anteny)\n");
#if TEST_VENTILATORY
    printf("  f  ventilator J8   0 -> 50 -> 100 %%      e  odtah J9   0 -> 50 -> 100 %%\n");
#endif
#if TEST_I2C
    printf("  c  I2C scan obou sbernic + seriove cislo SHT40\n");
#endif
#if TEST_HX711
    printf("  z  tara vahy (bez zateze)    k  kalibrace zavazim (zadat gramy + Enter)\n");
#endif
#if TEST_TOPENI
    printf("  t  topeni J5, zadat dobu 1-%u s + Enter (znovu t = vypnout)\n", HEAT_LIMIT_MS / 1000);
    printf("  o  regulace na teplotu NTC: cil 25-60 C, doba 1-%u min, max strida 50 %% (znovu o / x = stop)\n", REG_MAX_MIN);
#endif
    printf("  x  vse vypnout        r  restart (watchdog)\n\n");
}

// ================================================================== main
int main(void) {
    // Vystupy co nejdriv do 0 (gate drzi i pull-downy na desce, ale at je to jiste)
    out_low(PIN_HEAT);
    out_low(PIN_FAN);
    out_low(PIN_EXH);
#if TEST_VENTILATORY
    fans_init();
#endif

    stdio_init_all();
    sleep_ms(1500);   // cas na otevreni terminalu

    printf("\n\n===== Susicka filamentu - test desky =====\n");
    print_chip_info();

    gpio_init(PIN_BTN);
    gpio_set_dir(PIN_BTN, GPIO_IN);
    gpio_pull_up(PIN_BTN);

    adc_init();
    adc_set_temp_sensor_enabled(true);
#if TEST_NTC
    adc_gpio_init(PIN_NTC);
#endif
#if TEST_HX711
    out_low(PIN_HX_SCK);
    gpio_init(PIN_HX_DT);
    gpio_set_dir(PIN_HX_DT, GPIO_IN);
#endif

#if TEST_I2C
    for (int i = 0; i < 2; i++) { i2c_lines_check(&buses[i]); i2c_bus_init(&buses[i]); }
    i2c_test_all();
#endif

    printf("RM2:      inicializace gSPI...\n");
    if (cyw43_arch_init() == 0) {
        wifi_ok = true;
        cyw43_arch_enable_sta_mode();
        uint8_t mac[6];
        cyw43_hal_get_mac(0, mac);
        printf("RM2:      OK, MAC %02x:%02x:%02x:%02x:%02x:%02x\n",
               mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    } else {
        printf("RM2:      !! CHYBA inicializace (gSPI GPIO24/25/29, WL_ON GPIO23, napajeni modulu)\n");
    }

    print_help();
    watchdog_enable(2000, true);
#if TEST_HX711
    hx711_tare();   // tara pri startu - zapinat s prazdnou vahou
#endif

    absolute_time_t next_print = get_absolute_time();
    absolute_time_t next_led = get_absolute_time();
    bool led = false, btn_prev = true;

    while (true) {
        watchdog_update();

        int c = getchar_timeout_us(0);
        switch (c) {
            case 'h': case '?': print_help(); break;
            case 'i': print_chip_info(); break;
            case 's': print_status(); break;
            case 'p': periodic = !periodic; printf("Periodicky vypis %s\n", periodic ? "ZAP" : "VYP"); break;
            case 'w': wifi_scan(); break;
#if TEST_I2C
            case 'c': i2c_test_all(); break;
#endif
#if TEST_HX711
            case 'z': hx711_tare(); break;
            case 'k': hx711_calibrate(); break;
#endif
#if TEST_VENTILATORY
            case 'f': fan_pct = next_duty(fan_pct); pwm_pin_set(PIN_FAN, fan_pct);
                      printf("Ventilator J8: %u %%\n", fan_pct); break;
            case 'e': exh_pct = next_duty(exh_pct); pwm_pin_set(PIN_EXH, exh_pct);
                      printf("Odtah J9: %u %%\n", exh_pct); break;
#endif
#if TEST_TOPENI
            case 't': if (reg_on) reg_stop("t"); else heat_command(); break;
            case 'o': reg_command(); break;
#endif
            case 'x': all_off(); printf("Vse vypnuto\n"); break;
            case 'r': printf("Restart...\n"); all_off(); watchdog_reboot(0, 0, 10); while (1) tight_loop_contents();
            default: break;
        }

#if TEST_TOPENI
        reg_task();   // regulace si NTC hlida sama
#endif
#if TEST_TOPENI && TEST_NTC
        // behem topeni hlidat NTC: vypnout pri prehrati nebo ztrate cidla
        if (heat_on && !reg_on) {
            uint16_t raw; float r, tn = ntc_temp_c(&raw, &r);
            if (isnan(tn) || tn > HEAT_MAX_NTC_C) {
                heat_set(false);
                if (isnan(tn)) printf("Topeni VYP: NTC %s\n", r > NTC_R_OPEN ? "rozpojeno" : "zkrat");
                else           printf("Topeni VYP: NTC %.1f C > %.0f C\n", tn, HEAT_MAX_NTC_C);
            } else if (time_reached(heat_next_log)) {   // prubeh teploty kazdou sekundu
                printf("  topi %4.1f s  NTC %.1f C\n",
                       absolute_time_diff_us(heat_started, get_absolute_time()) / 1e6, tn);
                heat_next_log = delayed_by_ms(heat_next_log, 1000);
            }
        }
#endif
#if TEST_TOPENI
        if (heat_on && !reg_on && time_reached(heat_off_at)) {
            heat_set(false);
            printf("Topeni VYP (casovy limit)\n");
        }
#endif

        bool btn = gpio_get(PIN_BTN);
        if (btn != btn_prev) {
            sleep_ms(20);   // jednoduche odruseni zakmitu
            if (gpio_get(PIN_BTN) == btn) {
                printf("Tlacitko SW1: %s\n", btn ? "pusteno" : "STISKNUTO");
                btn_prev = btn;
            }
        }

        // LED na RM2 GPIO0: 1 Hz = vse bezi; pri stisknutem tlacitku sviti trvale
        if (wifi_ok && time_reached(next_led)) {
            led = !btn_prev ? true : !led;
            cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, led);
            next_led = make_timeout_time_ms(500);
        }

#if TEST_TOPENI
        bool quiet = heat_on || reg_on;   // behem topeni / regulace jen rychly vypis NTC (bez pomaleho cteni vahy)
#else
        bool quiet = false;
#endif
        if (periodic && !quiet && time_reached(next_print)) {
            print_status();
            next_print = make_timeout_time_ms(2000);
        }

        sleep_ms(5);
    }
}
