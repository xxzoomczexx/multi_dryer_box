/**
 * @file hw.h
 * @brief Ovladače hardwaru desky sušičky (převzato z ověřeného testovacího firmwaru test_desky)
 *
 * Zapojení (schéma multi_dryer_box_PCB):
 *   GPIO2/3   I2C1  SHT40 v komoře (J6)
 *   GPIO8/9   I2C0  SHT40 venku / v oddílu elektroniky (J11)
 *   GPIO4/5   HX711 DT / SCK (J7) + tenzometr
 *   GPIO12    odtahový ventilátor (J9, PWM 25 kHz)
 *   GPIO13    cirkulační ventilátor (J8, PWM 25 kHz)
 *   GPIO14    topení (J5, Q1) - pomalé spínání v okně (ne rychlé PWM)
 *   GPIO15    tlačítko SW1 proti GND
 *   GPIO28    NTC 100k na chladiči topení (ADC2, lišta J12, pull-up 22k)
 */
#ifndef HW_H
#define HW_H

#include <stdbool.h>
#include <stdint.h>

#define PIN_HX_DT      4
#define PIN_HX_SCK     5
#define PIN_EXH        12
#define PIN_FAN        13
#define PIN_HEAT       14
#define PIN_BTN        15
#define PIN_NTC        28

/** Hned po startu: všechny výkonové výstupy do 0 (topení, ventilátory). */
void hw_outputs_safe(void);

/** Inicializace I2C, ADC, HX711 a PWM ventilátorů. */
void hw_init(void);

/* --- Výstupy --- */
void hw_heater_set(bool on);
bool hw_heater_get(void);
void hw_fan_set(uint8_t pct);           /**< cirkulační ventilátor 0-100 % */
void hw_exhaust_set(uint8_t pct);       /**< odtahový ventilátor 0-100 % */

/* --- SHT40 (teplota a vlhkost) --- */
typedef enum { SHT_CHAMBER = 0, SHT_OUTSIDE = 1 } sht_id_t;

/** Změří teplotu (°C) a relativní vlhkost (%). Blokuje ~10 ms. false = čidlo neodpovídá / CRC. */
bool hw_sht40_read(sht_id_t which, float *temp_c, float *rh_pct);

/** Absolutní vlhkost v g/m³ (Magnusův vzorec). */
float hw_abs_humidity(float temp_c, float rh_pct);

/* --- NTC na chladiči topení --- */
/** Teplota NTC (°C), NAN při rozpojení / zkratu. r_ohm (může být NULL) = změřený odpor. */
float hw_ntc_read(float *r_ohm);

/* --- HX711 (váha) --- */
/** Neblokující čtení: true, když byl HX711 připravený a vzorek se přečetl. */
bool hw_hx711_poll(int32_t *raw);

/* --- Ostatní --- */
bool hw_button_pressed(void);
float hw_chip_temp(void);

#endif /* HW_H */
