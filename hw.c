/**
 * @file hw.c
 * @brief Ovladače hardwaru desky sušičky
 *
 * Funkce pro SHT40, NTC, HX711 a ventilátory jsou převzaté z testovacího firmwaru
 * test_desky.c, se kterým byla deska oživena (2026-11-18 až 2026-12-02).
 */
#include "hw.h"

#include <math.h>

#include "pico/stdlib.h"
#include "hardware/adc.h"
#include "hardware/i2c.h"
#include "hardware/pwm.h"
#include "hardware/sync.h"

/* I2C */
#define PIN_SDA1       2            /* J6 pin 4, I2C1 (SHT40 v komoře) */
#define PIN_SCL1       3            /* J6 pin 3 */
#define PIN_SDA0       8            /* J11 pin 3, I2C0 (druhý SHT40 venku) */
#define PIN_SCL0       9            /* J11 pin 4 */
#define I2C_HZ         100000u
#define SHT40_ADDR     0x44

/* NTC 100k, B 3950, pull-up 22k k 3V3 */
#define ADC_CH_NTC     2
#define NTC_PULLUP     22000.0f
#define NTC_R25        100000.0f
#define NTC_B          3950.0f
#define NTC_R_OPEN     400000.0f    /* nad tím = rozpojené čidlo */
#define NTC_R_SHORT    100.0f       /* pod tím = zkrat */

/* PWM ventilátorů: 150 MHz / 6000 = 25 kHz */
#define FAN_PWM_WRAP   5999u

typedef struct {
    i2c_inst_t *i2c;
    uint sda, scl;
} i2c_bus_t;

static const i2c_bus_t k_buses[2] = {
    [SHT_CHAMBER] = { i2c1, PIN_SDA1, PIN_SCL1 },
    [SHT_OUTSIDE] = { i2c0, PIN_SDA0, PIN_SCL0 },
};

static bool g_heater_on = false;

static void out_low(uint pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_OUT);
    gpio_put(pin, 0);
}

void hw_outputs_safe(void) {
    out_low(PIN_HEAT);
    out_low(PIN_FAN);
    out_low(PIN_EXH);
    g_heater_on = false;
}

static void pwm_pin_init(uint pin) {
    gpio_set_function(pin, GPIO_FUNC_PWM);
    uint slice = pwm_gpio_to_slice_num(pin);
    pwm_set_wrap(slice, FAN_PWM_WRAP);
    pwm_set_clkdiv(slice, 1.0f);
    pwm_set_gpio_level(pin, 0);
    pwm_set_enabled(slice, true);
}

void hw_init(void) {
    // Tlačítko SW1
    gpio_init(PIN_BTN);
    gpio_set_dir(PIN_BTN, GPIO_IN);
    gpio_pull_up(PIN_BTN);

    // ADC: NTC + teplota čipu
    adc_init();
    adc_set_temp_sensor_enabled(true);
    adc_gpio_init(PIN_NTC);

    // HX711
    out_low(PIN_HX_SCK);
    gpio_init(PIN_HX_DT);
    gpio_set_dir(PIN_HX_DT, GPIO_IN);

    // I2C (pull-upy 4k7 jsou na desce)
    for (int i = 0; i < 2; i++) {
        i2c_init(k_buses[i].i2c, I2C_HZ);
        gpio_set_function(k_buses[i].sda, GPIO_FUNC_I2C);
        gpio_set_function(k_buses[i].scl, GPIO_FUNC_I2C);
    }

    // Ventilátory (PWM, startují vypnuté)
    pwm_pin_init(PIN_FAN);
    pwm_pin_init(PIN_EXH);
}

/* ------------------------------------------------------------------ výstupy */

void hw_heater_set(bool on) {
    g_heater_on = on;
    gpio_put(PIN_HEAT, on);
}

bool hw_heater_get(void) {
    return g_heater_on;
}

static void pwm_pin_set(uint pin, uint8_t pct) {
    if (pct > 100) pct = 100;
    pwm_set_gpio_level(pin, (uint32_t)(FAN_PWM_WRAP + 1) * pct / 100u);
}

void hw_fan_set(uint8_t pct)     { pwm_pin_set(PIN_FAN, pct); }
void hw_exhaust_set(uint8_t pct) { pwm_pin_set(PIN_EXH, pct); }

/* ------------------------------------------------------------------ SHT40 */

static uint8_t sht_crc(const uint8_t *d) {      // CRC-8, polynom 0x31, start 0xFF
    uint8_t c = 0xFF;
    for (int i = 0; i < 2; i++) {
        c ^= d[i];
        for (int k = 0; k < 8; k++) c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x31) : (uint8_t)(c << 1);
    }
    return c;
}

// Pošle příkaz, počká a přečte 6 bajtů (2 slova + 2x CRC). false při NACK / špatném CRC.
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

bool hw_sht40_read(sht_id_t which, float *temp_c, float *rh_pct) {
    uint16_t rt, rh;
    if (!sht_cmd(&k_buses[which], 0xFD, 10, &rt, &rh)) return false;   // 0xFD = vysoká přesnost, max 8,3 ms
    float t = -45.0f + 175.0f * rt / 65535.0f;
    float h = -6.0f + 125.0f * rh / 65535.0f;
    if (h < 0) h = 0;
    if (h > 100) h = 100;
    *temp_c = t;
    *rh_pct = h;
    return true;
}

float hw_abs_humidity(float t, float h) {
    return 216.7f * (h / 100.0f * 6.112f * expf(17.62f * t / (243.12f + t))) / (273.15f + t);
}

/* ------------------------------------------------------------------ NTC */

float hw_ntc_read(float *r_ohm) {
    adc_select_input(ADC_CH_NTC);
    // Vzorkovací kondenzátor ADC drží napětí předchozího kanálu a přes 22k se nestihne
    // přebít -> prvních 64 převodů zahodit (ověřeno při oživení).
    for (int i = 0; i < 64; i++) (void)adc_read();
    uint32_t s = 0;
    for (int i = 0; i < 16; i++) s += adc_read();
    uint16_t raw = (uint16_t)(s / 16);
    // Rozpojené NTC nedá plných 4095 (naměřeno ~3943), proto práh podle odporu.
    float r = raw >= 4095 ? INFINITY : NTC_PULLUP * (float)raw / (4095.0f - (float)raw);
    if (r_ohm) *r_ohm = r;
    if (r > NTC_R_OPEN || r < NTC_R_SHORT) return NAN;
    return 1.0f / (1.0f / 298.15f + logf(r / NTC_R25) / NTC_B) - 273.15f;
}

/* ------------------------------------------------------------------ HX711 */

bool hw_hx711_poll(int32_t *val) {
    if (gpio_get(PIN_HX_DT)) return false;          // DT v 1 = nepřipraveno / modul chybí
    uint32_t v = 0;
    uint32_t irq = save_and_disable_interrupts();   // SCK nesmí být v 1 déle než 60 µs
    for (int i = 0; i < 24; i++) {
        gpio_put(PIN_HX_SCK, 1);
        busy_wait_us_32(1);
        v = (v << 1) | gpio_get(PIN_HX_DT);
        gpio_put(PIN_HX_SCK, 0);
        busy_wait_us_32(1);
    }
    gpio_put(PIN_HX_SCK, 1);                        // 25. puls = kanál A, zisk 128
    busy_wait_us_32(1);
    gpio_put(PIN_HX_SCK, 0);
    restore_interrupts(irq);
    if (v & 0x800000) v |= 0xFF000000;              // znaménkové rozšíření 24 -> 32 bitů
    *val = (int32_t)v;
    return true;
}

/* ------------------------------------------------------------------ ostatní */

bool hw_button_pressed(void) {
    return !gpio_get(PIN_BTN);
}

float hw_chip_temp(void) {
    adc_select_input(ADC_TEMPERATURE_CHANNEL_NUM);
    uint32_t s = 0;
    for (int i = 0; i < 16; i++) s += adc_read();
    float v = (s / 16.0f) * 3.3f / 4096.0f;
    return 27.0f - (v - 0.706f) / 0.001721f;
}
