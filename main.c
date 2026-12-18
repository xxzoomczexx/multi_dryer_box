/**
 * @file main.c
 * @brief Firmware sušicího boxu na filament (RP2350A + Wi-Fi modul RM2)
 *
 * Každý box je samostatná deska (RP2350A jako Pico 2 + RM2 jako Pico 2 W).
 * Firmware:
 *  - měří teplotu a vlhkost v komoře i venku (2x SHT40), teplotu chladiče topení (NTC)
 *    a hmotnost cívky (HX711 + tenzometr),
 *  - reguluje teplotu komory topením (PI regulátor, pomalé spínání v 10s oknech),
 *    řídí cirkulační a odtahový ventilátor (větrá podle absolutní vlhkosti),
 *  - hlídá bezpečnost (přehřátí chladiče, porucha čidel, topení nehřeje, watchdog),
 *  - posílá telemetrii přes Wi-Fi a MQTT (TLS + jméno/heslo) na vlastní broker,
 *  - přijímá příkazy a nastavení z webového dashboardu, nastavení ukládá do flash.
 *
 * Konzole: UART0 (GP0 TX / GP1 RX, konektor J2), 115200 Bd.
 * Příkazy z konzole: 's' / mezera = spustit/zastavit sušení.
 * Ovladače hardwaru jsou v hw.c (převzaté z ověřeného testovacího firmwaru test_desky).
 */

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "pico/stdlib.h"
#if LIB_PICO_STDIO_USB
#include "pico/stdio_usb.h"
#endif
#include "pico/time.h"
#include "pico/unique_id.h"
#include "pico/flash.h"
#include "pico/cyw43_arch.h"
#include "hardware/flash.h"
#include "hardware/watchdog.h"

#include "lwip/apps/mqtt.h"
#include "lwip/dns.h"
#include "lwip/dhcp.h"
#include "lwip/ip_addr.h"

#include "config.h"
#include "hw.h"

/* Výchozí hodnoty, pokud je config.h nedefinuje */
#ifndef MQTT_USE_TLS
#define MQTT_USE_TLS            0           /**< 1 = šifrované spojení (TLS) s brokerem */
#endif
#ifndef MQTT_TOPIC_CMD
#define MQTT_TOPIC_CMD          "drybox/commands"
#endif
#ifndef MAX_CHAMBER_TEMP_C
#define MAX_CHAMBER_TEMP_C      65.0f       /**< Strop teploty komory (box z PETG) */
#endif

#include "mbedtls/platform_time.h"

#if MQTT_USE_TLS
#include "lwip/altcp_tls.h"
#include "lwip/apps/mqtt_priv.h"            /* přístup ke client->conn kvůli SNI */
#include "mbedtls/ssl.h"
#include "ca_cert.h"
#endif

/* ========================================================================== */
/* Parametry                                                                  */
/* ========================================================================== */
#define TELEMETRY_INTERVAL_MS   1000UL      /**< Perioda odesílání telemetrie v ms */
#define JSON_BUFFER_SIZE        900         /**< Velikost bufferu pro JSON telemetrie */
#define WATCHDOG_MS             8000u       /**< Zaseknutí -> reset (topení drží vypnuté R15) */

/** Délka ID boxu: 64bitové výrobní číslo čipu jako 16 hex znaků + '\0' */
#define DRYBOX_ID_STR_LEN       (2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1)

/* Meze nastavení z webu */
#define MIN_TARGET_TEMP_C       30.0f       /**< Nejnižší cílová teplota sušení */
#define MIN_STORE_TEMP_C        30.0f       /**< Nejnižší teplota skladování (0 = vypnuto) */
#define MAX_STORE_TEMP_C        45.0f       /**< Nejvyšší teplota skladování */
#define MAX_DURATION_MIN        (72U * 60U) /**< Nejdelší sušení: 72 h (0 = bez omezení) */
#define CONFIG_SAVE_DELAY_MS    2000UL      /**< Uložení do flash až po uklidnění změn */

/* Měření */
#define SHT_PERIOD_MS           2000UL      /**< Čtení obou SHT40 */
#define SHT_MAX_FAILS           3           /**< Po kolika chybách za sebou je čidlo neplatné */
#define NTC_PERIOD_MS           200UL       /**< Čtení NTC (medián z 5 = odmítnutí skoků) */
#define NTC_MEDIAN_N            5
#define HX_WINDOW               100         /**< Průměr váhy z 100 vzorků = 10 s (HX711 10 vz./s) */
#define HX_TARE_SAMPLES         30          /**< Tára / kalibrace z 3 s čerstvých vzorků */
#define HX_TIMEOUT_MS           2000UL      /**< Bez vzorku déle -> HX711 chybí */
#define HX_DEFAULT_SCALE        518.0f      /**< bodů/g (kalibrace mobilem 167 g, 2026-12-02) */

/* Regulace topení (PI na teplotu komory, pomalé spínání v okně) - laditelné */
#define HEAT_WINDOW_MS          10000UL     /**< Délka okna spínání topení */
#define HEAT_DUTY_MAX           0.85f       /**< Max. střída (HS50 57,6 W -> ~49 W) */
#define PI_KP                   0.10f       /**< střída na 1 °C odchylky */
#define PI_KI                   0.0005f     /**< střída na 1 °C·s integrálu */
#define REACHED_BAND_C          1.0f        /**< |odchylka| pod tím = cíl dosažen */
#define REACHED_LOST_C          3.0f        /**< pod cílem víc než tohle = zase "ohřev" */

/* Bezpečnost */
#define HEATSINK_SOFT_C         85.0f       /**< nad tím se střída plynule snižuje */
#define HEATSINK_MAX_C          100.0f      /**< nad tím topení vypnuto (TCO 133 °C je poslední záchrana) */
#define CHAMBER_OVER_C          5.0f        /**< komora o tolik nad cílem -> v okně netopit */
#define CHAMBER_ERROR_C         (MAX_CHAMBER_TEMP_C + 10.0f)  /**< nad tím chyba přehřátí */
#define RUNAWAY_PERIOD_MS       (5UL * 60UL * 1000UL)         /**< kontrola účinnosti topení */
#define RUNAWAY_MIN_DUTY        0.70f
#define RUNAWAY_MIN_RISE_C      0.5f

/* Ventilátory */
#define FAN_ACTIVE_PCT          100         /**< cirkulace při ohřevu */
#define FAN_RUNON_NTC_C         45.0f       /**< po vypnutí běží, dokud chladič nevychladne */
#define FAN_RUNON_MIN_MS        60000UL     /**< a aspoň 1 minutu */
#define VENT_AH_DIFF            3.0f        /**< větrat, když AH uvnitř > venku + 3 g/m³ */
#define VENT_ON_MS              20000UL     /**< délka větrání */
#define VENT_PAUSE_MS           180000UL    /**< pauza mezi větráními */
#define VENT_PCT                100

/* Sušení "do sucha": po provětrání se měří, jak rychle roste absolutní vlhkost v komoře
 * (= kolik vody filament ještě uvolňuje). Jen čidlo v komoře -> nevadí odchylka mezi čidly. */
#define AUTO_SETTLE_MS          (20UL * 60UL * 1000UL)  /**< po dosažení cíle nechat teplotu ustálit */
#define AUTO_AFTER_VENT_MS      60000UL     /**< po provětrání počkat na promíchání vzduchu */
#define AUTO_WINDOW_MS          (10UL * 60UL * 1000UL)  /**< délka jednoho měření */
#define AUTO_WINDOW_MIN_MS      (3UL * 60UL * 1000UL)   /**< kratší měření se nepočítá */
#define AUTO_EARLY_RISE_AH      3.0f        /**< AH vzrostla o tolik -> mokré, ukončit měření a větrat */
#define AUTO_DRY_RATE           1.0f        /**< g/m³ za hodinu: pod tím filament už (skoro) nic nepouští */
#define AUTO_DRY_CHECKS         3           /**< tolik měření po sobě pod limitem = suchý */
#define AUTO_MIN_MIN            120U        /**< nejkratší sušení (jádro cívky schne pomaleji než povrch) */
#define AUTO_MAX_DEFAULT_MIN    (24U * 60U) /**< pojistka, když není zadaná max. doba */

/* Opětovné připojování (Wi-Fi / MQTT) */
#define MQTT_RETRY_MIN_MS       2000UL
#define MQTT_RETRY_MAX_MS       30000UL
#define WIFI_JOIN_TIMEOUT_MS    30000UL     /**< max. doba pokusu o jednu síť */
#define WIFI_RETRY_PAUSE_MS     10000UL     /**< pauza, když selžou všechny sítě */
#define WIFI_CHECK_INTERVAL_MS  5000UL

/* Příjem příkazů (zpracovávají se v hlavní smyčce, ne v přerušení) */
#define CMD_TOPIC_LEN           64
#define CMD_PAYLOAD_LEN         384
#define CMD_QUEUE_LEN           4

#define MS(x)                   ((uint64_t)(x) * 1000ULL)

/* ========================================================================== */
/* Datové struktury                                                           */
/* ========================================================================== */

typedef enum {
    DRY_STATE_STANDBY       = 0,            /**< Nečinný / vypnuto (idle) */
    DRY_STATE_HEATING       = 1,            /**< Ohřev na cílovou teplotu (drying) */
    DRY_STATE_TARGET_REACHED= 2,            /**< Cílová teplota dosažena, udržování (drying) */
    DRY_STATE_ERROR         = 3,            /**< Chyba - topení vypnuto */
    DRY_STATE_STORING       = 4             /**< Po dosušení udržovací teplota (storing) */
} drybox_state_t;

typedef enum {
    ERR_NONE = 0,
    ERR_SHT_CHAMBER,                        /**< čidlo v komoře neodpovídá */
    ERR_NTC,                                /**< NTC na chladiči rozpojené / zkrat */
    ERR_OVERHEAT,                           /**< komora přehřátá */
    ERR_NO_HEAT,                            /**< topí naplno, ale chladič ani komora se nehřejí */
    ERR_NO_AIRFLOW,                         /**< chladič horký, komora studená (stojí ventilátor?) */
} drybox_error_t;

static const char *const k_error_code[] = {
    [ERR_NONE] = "", [ERR_SHT_CHAMBER] = "sht_chamber", [ERR_NTC] = "ntc",
    [ERR_OVERHEAT] = "overheat", [ERR_NO_HEAT] = "no_heat", [ERR_NO_AIRFLOW] = "no_airflow",
};
static const char *const k_error_msg[] = {
    [ERR_NONE] = "",
    [ERR_SHT_CHAMBER] = "Čidlo SHT40 v komoře neodpovídá",
    [ERR_NTC] = "Čidlo NTC na topení je rozpojené nebo ve zkratu",
    [ERR_OVERHEAT] = "Komora je přehřátá",
    [ERR_NO_HEAT] = "Topení nehřeje (TCO, vodiče, Q1?)",
    [ERR_NO_AIRFLOW] = "Chladič je horký, ale komora se nehřeje (stojí ventilátor?)",
};

/** Uživatelské nastavení boxu (nastavuje se z webu, ukládá se do flash) */
typedef struct {
    uint32_t        magic;                  /**< CONFIG_MAGIC - platná data ve flash */
    uint32_t        version;                /**< CONFIG_VERSION - změna struktury */
    char            name[24];               /**< Pojmenování boxu (UTF-8) */
    char            material[16];           /**< Typ filamentu (popisek) */
    float           target_temp;            /**< Cílová teplota sušení (°C) */
    uint32_t        duration_min;           /**< Délka sušení v minutách, 0 = bez omezení */
    float           store_temp;             /**< Teplota skladování po dosušení, 0 = vypnout */
    uint32_t        dry_mode;               /**< DRY_MODE_TIME / DRY_MODE_AUTO */
    float           hx_offset;              /**< Tára váhy (surová hodnota HX711 bez zátěže) */
    float           hx_scale;               /**< Měřítko váhy (bodů na gram) */
    uint32_t        hx_tared;               /**< 1 = tára je nastavená */
    uint32_t        checksum;               /**< Kontrolní součet (FNV-1a) */
} drybox_config_t;

#define CONFIG_MAGIC            0x44425843u /* "DBXC" */
#define CONFIG_VERSION          3u
#define DRY_MODE_TIME           0u          /**< sušit nastavenou dobu */
#define DRY_MODE_AUTO           1u          /**< sušit do sucha, duration_min = max. doba (pojistka) */
/* Nastavení je v posledním sektoru flash (4 MB podle pico2_w, deska má 16 MB) */
#define CONFIG_FLASH_OFFSET     (PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE)

_Static_assert(sizeof(drybox_config_t) <= FLASH_PAGE_SIZE, "drybox_config_t se nevejde do stránky flash");

/** Doporučené profily materiálů (stejná tabulka je i na webu) */
typedef struct {
    const char *material;
    float       temp;                       /**< Doporučená teplota (°C), omezí se stropem boxu */
    uint32_t    minutes;                    /**< Doporučená délka sušení */
} material_profile_t;

static const material_profile_t k_profiles[] = {
    { "PLA",        50.0f, 240 },
    { "PETG",       65.0f, 240 },
    { "TPU",        50.0f, 360 },
    { "ABS",        80.0f, 240 },
    { "ASA",        80.0f, 240 },
    { "PA (Nylon)", 80.0f, 480 },
    { "PC",         80.0f, 480 },
    { "PVA",        50.0f, 480 },
    { "HIPS",       65.0f, 240 },
};
#define PROFILE_COUNT (sizeof(k_profiles) / sizeof(k_profiles[0]))

/** Naměřené hodnoty (NAN = čidlo neplatné) */
typedef struct {
    float   temp, hum, ah;                  /**< komora (SHT40 na J6) */
    float   temp_out, hum_out, ah_out;      /**< venku (SHT40 na J11) */
    int     sht_fails[2];
    float   ntc;                            /**< chladič topení (medián) */
    float   weight;                         /**< g, NAN = HX711 chybí / bez táry */
    bool    hx_ok;
} sensors_t;

/** Přijatá zpráva čekající na zpracování v hlavní smyčce */
typedef struct {
    char topic[CMD_TOPIC_LEN];
    char payload[CMD_PAYLOAD_LEN];
} mqtt_cmd_msg_t;

/* ========================================================================== */
/* Globální proměnné                                                          */
/* ========================================================================== */

static char g_box_id[DRYBOX_ID_STR_LEN];    /**< ID boxu = výrobní číslo čipu (hex) */
static drybox_config_t g_config;
static bool g_config_dirty = false;
static uint64_t g_config_changed_us = 0;
static bool g_publish_now = false;          /**< Odeslat telemetrii hned (po změně) */

static sensors_t g_sens = {
    .temp = NAN, .hum = NAN, .ah = NAN, .temp_out = NAN, .hum_out = NAN, .ah_out = NAN,
    .ntc = NAN, .weight = NAN,
};

/* Stav sušení a regulace */
static drybox_state_t g_state = DRY_STATE_STANDBY;
static drybox_error_t g_error = ERR_NONE;
static uint64_t g_drying_started_us = 0;
static uint64_t g_heat_stopped_us = 0;      /**< kdy přestalo topení (doběh ventilátoru) */
static float g_pi_integral = 0.0f;
static float g_duty = 0.0f;                 /**< střída v aktuálním okně 0..1 */
static uint64_t g_window_start_us = 0;
static bool g_window_valid = false;
static uint8_t g_fan_pct = 0, g_vent_pct = 0;
static uint64_t g_vent_end_us = 0;          /**< konec posledního (nebo běžícího) větrání */
static uint64_t g_reached_us = 0;           /**< kdy bylo poprvé dosaženo cíle (0 = ještě ne) */

/* Sušení do sucha */
static bool g_auto_window = false;          /**< právě běží měření (větrání podle AH počká) */
static bool g_purge_due = false;            /**< měření čeká na provětrání */
static float g_dry_rate = NAN;              /**< poslední změřený nárůst AH (g/m³ za hodinu) */
static int g_dry_checks = 0;                /**< kolik měření po sobě bylo pod AUTO_DRY_RATE */

/* Váha: klouzavý průměr a čekající tára / kalibrace */
static int32_t g_hx_buf[HX_WINDOW];
static int g_hx_count = 0, g_hx_pos = 0;
static int64_t g_hx_sum = 0;
static uint64_t g_hx_last_us = 0;
typedef enum { HX_OP_NONE, HX_OP_TARE, HX_OP_CALIBRATE } hx_op_t;
static hx_op_t g_hx_op = HX_OP_NONE;
static float g_hx_cal_grams = 0.0f;

/* Síť */
static mqtt_client_t *g_mqtt_client = NULL;
static ip_addr_t g_broker_ip;
static bool g_wifi_connected = false;
/* Následující příznaky mění callbacky lwIP (běží v přerušení) -> volatile */
static volatile bool g_dns_resolved = false;
static volatile bool g_dns_pending = false;
static volatile bool g_mqtt_connected = false;
static volatile bool g_mqtt_connecting = false;
static volatile uint64_t g_mqtt_next_attempt_us = 0;
static uint32_t g_mqtt_backoff_ms = MQTT_RETRY_MIN_MS;
#if MQTT_USE_TLS
static struct altcp_tls_config *g_tls_config = NULL;
#endif

/* Fronta příkazů: plní ji callback lwIP (přerušení), vybírá hlavní smyčka */
static mqtt_cmd_msg_t g_cmd_queue[CMD_QUEUE_LEN];
static volatile uint32_t g_cmd_head = 0;    /**< Zapisuje callback */
static volatile uint32_t g_cmd_tail = 0;    /**< Čte hlavní smyčka */
static char g_rx_topic[CMD_TOPIC_LEN];
static char g_rx_payload[CMD_PAYLOAD_LEN];
static size_t g_rx_len = 0;
static bool g_rx_overflow = false;

/**
 * @brief Milisekundový čas pro mbedtls (MBEDTLS_PLATFORM_MS_TIME_ALT).
 * Pico nemá RTC, stačí čas od startu - mbedtls ho používá jen pro TLS session.
 */
mbedtls_ms_time_t mbedtls_ms_time(void) {
    return (mbedtls_ms_time_t)(time_us_64() / 1000ULL);
}

/* ========================================================================== */
/* Pomocné funkce                                                             */
/* ========================================================================== */

static float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static bool state_is_drying(drybox_state_t s) {
    return s == DRY_STATE_HEATING || s == DRY_STATE_TARGET_REACHED;
}

static bool state_is_heating_active(drybox_state_t s) {
    return state_is_drying(s) || s == DRY_STATE_STORING;
}

/** Zkopíruje řetězec a zkrátí ho tak, aby nerozdělil znak UTF-8. */
static void copy_utf8(char *dst, size_t dst_len, const char *src) {
    size_t n = strlen(src);
    if (n >= dst_len) {
        n = dst_len - 1;
        while (n > 0 && ((unsigned char)src[n] & 0xC0) == 0x80) n--;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

/* ========================================================================== */
/* Minimalistické čtení JSON (jen ploché objekty z dashboardu)                 */
/* ========================================================================== */

/** Najde hodnotu klíče "key" a vrátí ukazatel na její začátek (nebo NULL). */
static const char *json_find_value(const char *json, const char *key) {
    char pattern[32];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *p = strstr(json, pattern);
    if (!p) return NULL;
    p += strlen(pattern);
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != ':') return NULL;
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

static bool json_get_number(const char *json, const char *key, float *out) {
    const char *p = json_find_value(json, key);
    if (!p) return false;
    char *end;
    float v = strtof(p, &end);
    if (end == p || !isfinite(v)) return false;
    *out = v;
    return true;
}

/**
 * @brief Přečte řetězcovou hodnotu. Odmítne escape sekvence a řídicí znaky,
 * takže výsledek jde bezpečně vložit zpět do JSON telemetrie.
 */
static bool json_get_string(const char *json, const char *key, char *out, size_t out_len) {
    const char *p = json_find_value(json, key);
    if (!p || *p != '"') return false;
    p++;
    const char *start = p;
    while (*p && *p != '"') {
        if (*p == '\\' || (unsigned char)*p < 0x20) return false;
        p++;
    }
    if (*p != '"') return false;

    char tmp[64];
    size_t len = (size_t)(p - start);
    if (len >= sizeof(tmp)) len = sizeof(tmp) - 1;
    memcpy(tmp, start, len);
    tmp[len] = '\0';
    copy_utf8(out, out_len, tmp);
    return true;
}

/* ========================================================================== */
/* Nastavení boxu a jeho uložení do flash                                     */
/* ========================================================================== */

static uint32_t config_checksum(const drybox_config_t *cfg) {
    const uint8_t *b = (const uint8_t *)cfg;
    uint32_t h = 2166136261u;                       // FNV-1a
    for (size_t i = 0; i < offsetof(drybox_config_t, checksum); i++) {
        h ^= b[i];
        h *= 16777619u;
    }
    return h;
}

static const material_profile_t *profile_find(const char *material) {
    for (size_t i = 0; i < PROFILE_COUNT; i++) {
        if (strcmp(k_profiles[i].material, material) == 0) return &k_profiles[i];
    }
    return NULL;
}

/** Nastaví materiál a k němu doporučenou teplotu a dobu (omezenou stropem boxu). */
static void config_apply_profile(const char *material) {
    copy_utf8(g_config.material, sizeof(g_config.material), material);
    const material_profile_t *p = profile_find(material);
    if (p) {
        g_config.target_temp = clampf(p->temp, MIN_TARGET_TEMP_C, MAX_CHAMBER_TEMP_C);
        g_config.duration_min = p->minutes;
    }
}

static void config_set_defaults(void) {
    memset(&g_config, 0, sizeof(g_config));
    g_config.magic = CONFIG_MAGIC;
    g_config.version = CONFIG_VERSION;
    copy_utf8(g_config.name, sizeof(g_config.name), "Sušička");
    g_config.store_temp = 0.0f;
    g_config.hx_scale = HX_DEFAULT_SCALE;
    g_config.hx_tared = 0;
    config_apply_profile("PLA");
}

/** Ošetří hodnoty (i ty z flash) do povolených mezí. */
static void config_sanitize(void) {
    g_config.name[sizeof(g_config.name) - 1] = '\0';
    g_config.material[sizeof(g_config.material) - 1] = '\0';
    if (!isfinite(g_config.target_temp)) g_config.target_temp = MIN_TARGET_TEMP_C;
    g_config.target_temp = clampf(g_config.target_temp, MIN_TARGET_TEMP_C, MAX_CHAMBER_TEMP_C);
    if (g_config.duration_min > MAX_DURATION_MIN) g_config.duration_min = MAX_DURATION_MIN;
    if (g_config.dry_mode != DRY_MODE_AUTO) g_config.dry_mode = DRY_MODE_TIME;
    if (!isfinite(g_config.store_temp) || g_config.store_temp < MIN_STORE_TEMP_C) {
        g_config.store_temp = 0.0f;
    } else {
        g_config.store_temp = clampf(g_config.store_temp, MIN_STORE_TEMP_C, MAX_STORE_TEMP_C);
    }
    if (!isfinite(g_config.hx_scale) || fabsf(g_config.hx_scale) < 10.0f) g_config.hx_scale = HX_DEFAULT_SCALE;
    if (!isfinite(g_config.hx_offset)) { g_config.hx_offset = 0.0f; g_config.hx_tared = 0; }
}

static void config_load(void) {
    const drybox_config_t *stored = (const drybox_config_t *)(XIP_BASE + CONFIG_FLASH_OFFSET);
    if (stored->magic == CONFIG_MAGIC && stored->version == CONFIG_VERSION &&
        stored->checksum == config_checksum(stored)) {
        memcpy(&g_config, stored, sizeof(g_config));
        config_sanitize();
        printf("[CONFIG] Nastavení načteno z flash.\n");
    } else {
        config_set_defaults();
        printf("[CONFIG] Ve flash není platné nastavení, použity výchozí hodnoty.\n");
    }
    printf("[CONFIG] '%s': %s, %.0f °C, %s %lu min, skladování %.0f °C, váha %s (%.1f bodů/g)\n",
           g_config.name, g_config.material, g_config.target_temp,
           g_config.dry_mode == DRY_MODE_AUTO ? "do sucha, max." : "na čas",
           (unsigned long)g_config.duration_min, g_config.store_temp,
           g_config.hx_tared ? "tárovaná" : "BEZ TÁRY", g_config.hx_scale);
}

/* Zápis do flash musí běžet s vypnutými přerušeními (kód se vykonává z flash) */
static void config_flash_write_cb(void *param) {
    flash_range_erase(CONFIG_FLASH_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(CONFIG_FLASH_OFFSET, (const uint8_t *)param, FLASH_PAGE_SIZE);
}

static void config_save(void) {
    static uint8_t page[FLASH_PAGE_SIZE] __attribute__((aligned(4)));
    g_config.magic = CONFIG_MAGIC;
    g_config.version = CONFIG_VERSION;
    g_config.checksum = config_checksum(&g_config);

    const drybox_config_t *stored = (const drybox_config_t *)(XIP_BASE + CONFIG_FLASH_OFFSET);
    if (memcmp(stored, &g_config, sizeof(g_config)) == 0) return;   // beze změny = šetřit flash

    memset(page, 0xFF, sizeof(page));
    memcpy(page, &g_config, sizeof(g_config));
    int rc = flash_safe_execute(config_flash_write_cb, page, 1000);
    if (rc == PICO_OK) {
        printf("[CONFIG] Nastavení uloženo do flash.\n");
    } else {
        printf("[CONFIG CHYBA] Uložení do flash selhalo (%d)\n", rc);
    }
}

static void config_mark_changed(void) {
    g_config_dirty = true;
    g_config_changed_us = time_us_64();
    g_publish_now = true;
}

/* ========================================================================== */
/* Měření                                                                     */
/* ========================================================================== */

static void sht_update(sht_id_t id, float *t, float *h, float *ah) {
    float tt, hh;
    if (hw_sht40_read(id, &tt, &hh)) {
        g_sens.sht_fails[id] = 0;
        *t = tt;
        *h = hh;
        *ah = hw_abs_humidity(tt, hh);
    } else if (++g_sens.sht_fails[id] >= SHT_MAX_FAILS) {
        if (g_sens.sht_fails[id] == SHT_MAX_FAILS) {
            printf("[ČIDLA] SHT40 %s neodpovídá\n", id == SHT_CHAMBER ? "v komoře (J6)" : "venku (J11)");
        }
        *t = *h = *ah = NAN;
    }
}

static int cmp_float(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}

/** NTC: medián z posledních 5 měření (odmítne ojedinělé skoky), NAN když většina chybí. */
static void ntc_update(void) {
    static float hist[NTC_MEDIAN_N];
    static int pos = 0, filled = 0;
    hist[pos] = hw_ntc_read(NULL);
    pos = (pos + 1) % NTC_MEDIAN_N;
    if (filled < NTC_MEDIAN_N) filled++;

    float valid[NTC_MEDIAN_N];
    int n = 0;
    for (int i = 0; i < filled; i++) {
        if (!isnan(hist[i])) valid[n++] = hist[i];
    }
    if (n * 2 <= filled) {          // většina měření je chybných -> čidlo neplatné
        g_sens.ntc = NAN;
        return;
    }
    qsort(valid, (size_t)n, sizeof(float), cmp_float);
    g_sens.ntc = valid[n / 2];
}

static void hx_reset_window(void) {
    g_hx_count = g_hx_pos = 0;
    g_hx_sum = 0;
}

static float hx_average(void) {
    return g_hx_count ? (float)((double)g_hx_sum / g_hx_count) : NAN;
}

/** Váha: neblokující čtení HX711, klouzavý průměr 10 s, dokončení táry / kalibrace. */
static void hx_update(void) {
    uint64_t now = time_us_64();
    int32_t raw;
    if (hw_hx711_poll(&raw)) {
        g_hx_last_us = now;
        if (g_hx_count == HX_WINDOW) {
            g_hx_sum -= g_hx_buf[g_hx_pos];
        } else {
            g_hx_count++;
        }
        g_hx_buf[g_hx_pos] = raw;
        g_hx_sum += raw;
        g_hx_pos = (g_hx_pos + 1) % HX_WINDOW;
    }
    g_sens.hx_ok = g_hx_count > 0 && (now - g_hx_last_us) < MS(HX_TIMEOUT_MS);

    if (g_hx_op != HX_OP_NONE && g_hx_count >= HX_TARE_SAMPLES) {
        float avg = hx_average();
        if (g_hx_op == HX_OP_TARE) {
            g_config.hx_offset = avg;
            g_config.hx_tared = 1;
            printf("[VÁHA] Tára nastavena (offset %.0f)\n", avg);
            config_mark_changed();
        } else {
            float s = (avg - g_config.hx_offset) / g_hx_cal_grams;
            if (fabsf(s) < 10.0f) {
                printf("[VÁHA] Kalibrace zrušena: změna jen %.0f bodů - je závaží na kolébce?\n",
                       avg - g_config.hx_offset);
            } else {
                g_config.hx_scale = s;
                printf("[VÁHA] Kalibrace: %.2f bodů/g\n", s);
                config_mark_changed();
            }
        }
        g_hx_op = HX_OP_NONE;
    }

    g_sens.weight = (g_sens.hx_ok && g_config.hx_tared && g_hx_op == HX_OP_NONE)
                  ? (hx_average() - g_config.hx_offset) / g_config.hx_scale
                  : NAN;
}

static void sensors_task(void) {
    static uint64_t next_sht = 0, next_ntc = 0;
    uint64_t now = time_us_64();
    if (now >= next_ntc) {
        next_ntc = now + MS(NTC_PERIOD_MS);
        ntc_update();
    }
    if (now >= next_sht) {
        next_sht = now + MS(SHT_PERIOD_MS);
        sht_update(SHT_CHAMBER, &g_sens.temp, &g_sens.hum, &g_sens.ah);
        sht_update(SHT_OUTSIDE, &g_sens.temp_out, &g_sens.hum_out, &g_sens.ah_out);
    }
    hx_update();
}

/* ========================================================================== */
/* Řízení sušení                                                              */
/* ========================================================================== */

static void heater_off(void) {
    if (hw_heater_get()) g_heat_stopped_us = time_us_64();
    hw_heater_set(false);
}

static void enter_error(drybox_error_t err) {
    heater_off();
    if (state_is_heating_active(g_state)) g_heat_stopped_us = time_us_64();
    g_state = DRY_STATE_ERROR;
    g_error = err;
    g_window_valid = false;
    g_duty = 0.0f;
    g_publish_now = true;
    printf("[CHYBA] %s - topení vypnuto\n", k_error_msg[err]);
}

/** Bez platných čidel nejde bezpečně topit. */
static drybox_error_t sensors_fault(void) {
    if (isnan(g_sens.temp)) return ERR_SHT_CHAMBER;
    if (isnan(g_sens.ntc)) return ERR_NTC;
    return ERR_NONE;
}

static void drying_start(void) {
    drybox_error_t f = sensors_fault();
    if (f != ERR_NONE) {
        printf("[STAV] Sušení nelze spustit.\n");
        enter_error(f);
        return;
    }
    g_state = DRY_STATE_HEATING;
    g_error = ERR_NONE;
    g_drying_started_us = time_us_64();
    g_reached_us = 0;
    g_dry_rate = NAN;
    g_dry_checks = 0;
    g_pi_integral = 0.0f;
    g_window_valid = false;
    g_publish_now = true;
    printf("[STAV] Sušení SPUŠTĚNO: %s, %.0f °C, %s\n", g_config.material, g_config.target_temp,
           g_config.dry_mode == DRY_MODE_AUTO ? "do sucha (podle vlhkosti)" :
           g_config.duration_min ? "s časovačem" : "bez časového omezení");
}

static void drying_stop(void) {
    if (state_is_heating_active(g_state)) g_heat_stopped_us = time_us_64();
    heater_off();
    g_state = DRY_STATE_STANDBY;
    g_error = ERR_NONE;
    g_window_valid = false;
    g_duty = 0.0f;
    g_publish_now = true;
    printf("[STAV] Sušení ZASTAVENO.\n");
}

static void drying_toggle(void) {
    if (state_is_heating_active(g_state)) {
        drying_stop();
    } else {
        drying_start();
    }
}

/** Časový limit sušení v minutách (0 = bez omezení). U "do sucha" je to pojistka. */
static uint32_t drying_limit_min(void) {
    if (g_config.dry_mode == DRY_MODE_AUTO) {
        return g_config.duration_min ? g_config.duration_min : AUTO_MAX_DEFAULT_MIN;
    }
    return g_config.duration_min;
}

/** Zbývající minuty sušení (u "do sucha" do pojistky), -1 = neběží nebo bez omezení. */
static int32_t drying_remaining_min(void) {
    uint32_t limit = drying_limit_min();
    if (!state_is_drying(g_state) || limit == 0) return -1;
    uint64_t elapsed_min = (time_us_64() - g_drying_started_us) / 60000000ULL;
    if (elapsed_min >= limit) return 0;
    return (int32_t)(limit - elapsed_min);
}

/** Konec sušení -> skladování nebo vypnutí. */
static void drying_finish(const char *why) {
    if (g_config.store_temp > 0.0f) {
        g_state = DRY_STATE_STORING;
        g_pi_integral = 0.0f;
        printf("[STAV] Sušení dokončeno (%s), skladování na %.0f °C.\n", why, g_config.store_temp);
    } else {
        g_heat_stopped_us = time_us_64();
        heater_off();
        g_state = DRY_STATE_STANDBY;
        g_duty = 0.0f;
        printf("[STAV] Sušení dokončeno (%s), ohřev vypnut.\n", why);
    }
    g_window_valid = false;
    g_publish_now = true;
}

/** Konec sušení po uplynutí nastavené doby (u "do sucha" po uplynutí pojistky). */
static void drying_check_timer(void) {
    uint32_t limit = drying_limit_min();
    if (!state_is_drying(g_state) || limit == 0) return;
    if ((time_us_64() - g_drying_started_us) < MS((uint64_t)limit * 60000ULL)) return;
    drying_finish(g_config.dry_mode == DRY_MODE_AUTO ? "uplynula max. doba, suchý stav nepotvrzen" : "uplynul čas");
}

/**
 * @brief Sušení do sucha. Cyklus: provětrat -> 1 min promíchat -> 10 min měřit, jak rychle
 *        v zavřené komoře roste absolutní vlhkost (lineární regrese ze vzorků po 2 s).
 *        Hned po provětrání je v komoře málo vody, takže netěsnostmi skoro nic neuniká
 *        a nárůst odpovídá tomu, kolik vody filament ještě pouští. Ustálená vlhkost
 *        sama o sobě nestačí - ustálí se i u mokrého filamentu (přítok = únik).
 *        AUTO_DRY_CHECKS měření po sobě pod AUTO_DRY_RATE (a aspoň AUTO_MIN_MIN) = suchý.
 */
static void auto_dry_task(void) {
    static bool active = false;
    static uint64_t win_start = 0, last_sample = 0, last_close = 0;
    static float ah0 = 0.0f;
    static double n, st, sa, stt, sta;
    uint64_t now = time_us_64();

    if (!state_is_drying(g_state) || g_config.dry_mode != DRY_MODE_AUTO ||
        g_reached_us == 0 || (now - g_reached_us) < MS(AUTO_SETTLE_MS) || isnan(g_sens.ah)) {
        active = false;
        g_auto_window = false;
        g_purge_due = false;
        if (!state_is_drying(g_state)) last_close = 0;
        return;
    }
    if (last_close == 0) last_close = now;      // první měření až po čerstvém provětrání

    if (!active) {
        if (g_vent_pct > 0) return;
        if (g_vent_end_us <= last_close) { g_purge_due = true; return; }
        if (now < g_vent_end_us + MS(AUTO_AFTER_VENT_MS)) return;
        active = true;
        g_auto_window = true;
        win_start = now;
        last_sample = 0;
        ah0 = g_sens.ah;
        n = st = sa = stt = sta = 0.0;
        return;
    }

    if (now - last_sample >= MS(SHT_PERIOD_MS)) {
        last_sample = now;
        double t = (double)(now - win_start) / 3.6e9;   // hodiny
        n += 1.0; st += t; sa += g_sens.ah; stt += t * t; sta += t * g_sens.ah;
    }
    bool wet = g_sens.ah > ah0 + AUTO_EARLY_RISE_AH;
    if (!wet && (now - win_start) < MS(AUTO_WINDOW_MS)) return;

    active = false;
    g_auto_window = false;
    last_close = now;
    double den = n * stt - st * st;
    if (n < 5.0 || den <= 0.0) return;
    g_dry_rate = (float)((n * sta - st * sa) / den);
    if (!wet && (now - win_start) < MS(AUTO_WINDOW_MIN_MS)) return;

    if (!wet && g_dry_rate < AUTO_DRY_RATE) g_dry_checks++; else g_dry_checks = 0;
    g_publish_now = true;
    printf("[DO SUCHA] Vlhkost v komoře roste o %.2f g/m³ za hodinu (limit %.1f) -> %d/%d měření pod limitem\n",
           g_dry_rate, AUTO_DRY_RATE, g_dry_checks, AUTO_DRY_CHECKS);

    if (g_dry_checks >= AUTO_DRY_CHECKS && (now - g_drying_started_us) >= MS((uint64_t)AUTO_MIN_MIN * 60000ULL)) {
        drying_finish("filament je suchý");
    }
}

/** Hlídání účinnosti topení (jako thermal runaway u 3D tiskáren). */
static void runaway_check(float target, bool new_window) {
    static uint64_t t0 = 0;
    static float tc0 = 0, ntc0 = 0, duty_sum = 0;
    static int windows = 0;
    uint64_t now = time_us_64();

    if (t0 == 0 || !state_is_heating_active(g_state)) {
        t0 = now; tc0 = g_sens.temp; ntc0 = g_sens.ntc; duty_sum = 0; windows = 0;
        return;
    }
    if (new_window) { duty_sum += g_duty; windows++; }
    if ((now - t0) < MS(RUNAWAY_PERIOD_MS)) return;

    float avg_duty = windows ? duty_sum / windows : 0;
    float d_tc = g_sens.temp - tc0, d_ntc = g_sens.ntc - ntc0;
    if (avg_duty >= RUNAWAY_MIN_DUTY && g_sens.temp < target - 3.0f && d_tc < RUNAWAY_MIN_RISE_C) {
        if (g_sens.ntc < g_sens.temp + 15.0f && d_ntc < 3.0f) {
            enter_error(ERR_NO_HEAT);
        } else if (g_sens.ntc > g_sens.temp + 40.0f) {
            enter_error(ERR_NO_AIRFLOW);
        } else {
            printf("[REGULACE] Komora se ohřívá pomalu (%.1f °C za 5 min) - ztráty? (víko, izolace)\n", d_tc);
        }
    }
    t0 = now; tc0 = g_sens.temp; ntc0 = g_sens.ntc; duty_sum = 0; windows = 0;
}

/**
 * @brief Regulace topení: PI regulátor na teplotu komory, výstup = střída v 10s okně
 *        (pomalé spínání HS50 přes Q1, jak bylo ověřeno při oživení).
 */
static void heater_task(void) {
    uint64_t now = time_us_64();

    if (!state_is_heating_active(g_state)) {
        heater_off();
        g_pi_integral = 0.0f;
        g_duty = 0.0f;
        runaway_check(0, false);
        return;
    }

    // Bezpečnost - kontroluje se v každém průchodu smyčkou
    drybox_error_t f = sensors_fault();
    if (f != ERR_NONE) { enter_error(f); return; }
    if (g_sens.temp > CHAMBER_ERROR_C) { enter_error(ERR_OVERHEAT); return; }

    float target = (g_state == DRY_STATE_STORING) ? g_config.store_temp : g_config.target_temp;
    float err = target - g_sens.temp;

    // Nové okno: přepočet střídy
    bool new_window = !g_window_valid || (now - g_window_start_us) >= MS(HEAT_WINDOW_MS);
    if (new_window) {
        float window_s = HEAT_WINDOW_MS / 1000.0f;
        float duty = PI_KP * err + PI_KI * g_pi_integral;
        // Anti-windup: integrovat jen když výstup není v saturaci (nebo by ho integrál vracel)
        if ((duty > 0.0f && duty < HEAT_DUTY_MAX) || (duty >= HEAT_DUTY_MAX && err < 0) || (duty <= 0.0f && err > 0)) {
            g_pi_integral += err * window_s;
        }
        g_pi_integral = clampf(g_pi_integral, 0.0f, HEAT_DUTY_MAX / PI_KI);
        duty = clampf(PI_KP * err + PI_KI * g_pi_integral, 0.0f, HEAT_DUTY_MAX);

        // Chladič moc horký -> plynule ubrat
        if (g_sens.ntc > HEATSINK_SOFT_C) {
            duty *= clampf((HEATSINK_MAX_C - g_sens.ntc) / (HEATSINK_MAX_C - HEATSINK_SOFT_C), 0.0f, 1.0f);
        }
        if (g_sens.temp > target + CHAMBER_OVER_C) duty = 0.0f;

        g_duty = duty;
        g_window_start_us = now;
        g_window_valid = true;

        // Stav ohřev / cíl dosažen (s hysterezí)
        if (state_is_drying(g_state)) {
            if (fabsf(err) <= REACHED_BAND_C) {
                if (g_state != DRY_STATE_TARGET_REACHED) printf("[REGULACE] Cílová teplota %.0f °C dosažena.\n", target);
                g_state = DRY_STATE_TARGET_REACHED;
                if (g_reached_us == 0) g_reached_us = now;
            } else if (err > REACHED_LOST_C) {
                g_state = DRY_STATE_HEATING;
            }
        }
    }
    runaway_check(target, new_window);
    if (g_state == DRY_STATE_ERROR) return;

    // Spínání v okně; chladič nad limitem = okamžitě vypnout
    bool want = (now - g_window_start_us) < (uint64_t)(g_duty * HEAT_WINDOW_MS * 1000.0f);
    if (g_sens.ntc >= HEATSINK_MAX_C) want = false;
    if (want != hw_heater_get()) {
        if (want) hw_heater_set(true); else heater_off();
    }
}

/** Cirkulační ventilátor (při ohřevu + doběh) a odtah (větrání podle absolutní vlhkosti). */
static void fans_task(void) {
    static uint64_t vent_until = 0, vent_next_allowed = 0;
    uint64_t now = time_us_64();

    // Cirkulace: při ohřevu vždy, po vypnutí dokud chladič nevychladne (min. 1 min)
    uint8_t fan = 0;
    if (state_is_heating_active(g_state)) {
        fan = FAN_ACTIVE_PCT;
    } else if (g_heat_stopped_us != 0 &&
               ((now - g_heat_stopped_us) < MS(FAN_RUNON_MIN_MS) ||
                (!isnan(g_sens.ntc) && g_sens.ntc > FAN_RUNON_NTC_C))) {
        fan = FAN_ACTIVE_PCT;
    } else if (isnan(g_sens.ntc) && g_state == DRY_STATE_ERROR) {
        fan = FAN_ACTIVE_PCT;   // teplota chladiče neznámá -> radši chladit
    }

    // Odtah: jen při sušení (skladování = zavřeno), když je uvnitř víc vody než venku,
    // nebo když sušení do sucha chce provětrat před měřením (během měření se nevětrá)
    uint8_t vent = 0;
    if (state_is_drying(g_state)) {
        if (now < vent_until) {
            vent = VENT_PCT;
        } else if (now >= vent_next_allowed) {
            bool purge = g_purge_due;
            bool humid = !g_auto_window && !isnan(g_sens.ah) && !isnan(g_sens.ah_out) &&
                         g_sens.ah > g_sens.ah_out + VENT_AH_DIFF;
            if (purge || humid) {
                vent_until = now + MS(VENT_ON_MS);
                vent_next_allowed = vent_until + MS(VENT_PAUSE_MS);
                g_vent_end_us = vent_until;
                g_purge_due = false;
                vent = VENT_PCT;
                if (purge) {
                    printf("[VĚTRÁNÍ] Provětrání před měřením vlhkosti (do sucha), %lu s\n",
                           (unsigned long)(VENT_ON_MS / 1000));
                } else {
                    printf("[VĚTRÁNÍ] AH uvnitř %.1f g/m³ > venku %.1f g/m³ -> větrám %lu s\n",
                           g_sens.ah, g_sens.ah_out, (unsigned long)(VENT_ON_MS / 1000));
                }
            }
        }
    } else {
        vent_until = 0;
    }

    if (fan != g_fan_pct) { g_fan_pct = fan; hw_fan_set(fan); }
    if (vent != g_vent_pct) { g_vent_pct = vent; hw_exhaust_set(vent); }
}

/** LED na RM2: svítí při ohřevu, bliká při chybě. */
static void led_task(void) {
    static int last = -1;
    int want;
    if (g_state == DRY_STATE_ERROR) {
        want = (time_us_64() / 250000ULL) & 1;
    } else {
        want = state_is_heating_active(g_state);
    }
    if (want != last) {
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, want);
        last = want;
    }
}

/** Tlačítko SW1 (s ošetřením zákmitů) nebo klávesa z konzole přepne sušení. */
static bool check_toggle_request(void) {
    static bool prev = false;
    static uint64_t last_change_us = 0;
    uint64_t now = time_us_64();

    bool pressed = hw_button_pressed();
    if (pressed != prev && (now - last_change_us) > 150000ULL) {
        last_change_us = now;
        prev = pressed;
        if (pressed) return true;
    }

    int c = getchar_timeout_us(0);
    if (c >= 0) {
        while (getchar_timeout_us(0) >= 0);
        if (c == 's' || c == 'S' || c == ' ') return true;
    }
    return false;
}

/* ========================================================================== */
/* Telemetrie                                                                 */
/* ========================================================================== */

static const char *state_to_status(drybox_state_t s) {
    switch (s) {
        case DRY_STATE_HEATING:
        case DRY_STATE_TARGET_REACHED: return "drying";
        case DRY_STATE_STORING:        return "storing";
        case DRY_STATE_ERROR:          return "error";
        default:                       return "idle";
    }
}

/** Připojí do JSON "klíč": číslo, nebo null, když hodnota není platná. */
static void json_num(char *buf, size_t len, size_t *pos, const char *key, float v, int decimals) {
    if (*pos >= len) return;
    int n = isnan(v) ? snprintf(buf + *pos, len - *pos, ", \"%s\": null", key)
                     : snprintf(buf + *pos, len - *pos, ", \"%s\": %.*f", key, decimals, v);
    if (n > 0) *pos += (size_t)n;
}

static bool telemetry_json(char *buf, size_t len) {
    size_t pos = 0;
    int n = snprintf(buf, len,
        "{\"id\": \"%s\", \"name\": \"%s\", \"status\": \"%s\", \"dry_state\": %d, "
        "\"error\": %s%s%s, \"error_msg\": \"%s\", \"type\": \"%s\", \"target_temp\": %.1f, "
        "\"dry_mode\": \"%s\", \"dry_checks\": %d, \"dry_checks_need\": %d, "
        "\"duration_min\": %lu, \"remaining_min\": %ld, \"store_temp\": %.1f, \"max_temp\": %.1f, "
        "\"heater_on\": %s, \"heater_duty\": %d, \"fan\": %u, \"vent\": %u, \"tared\": %s",
        g_box_id, g_config.name, state_to_status(g_state), (int)g_state,
        g_error ? "\"" : "", g_error ? k_error_code[g_error] : "null", g_error ? "\"" : "",
        k_error_msg[g_error], g_config.material, g_config.target_temp,
        g_config.dry_mode == DRY_MODE_AUTO ? "auto" : "time", g_dry_checks, AUTO_DRY_CHECKS,
        (unsigned long)g_config.duration_min, (long)drying_remaining_min(), g_config.store_temp,
        MAX_CHAMBER_TEMP_C, hw_heater_get() ? "true" : "false", (int)lroundf(g_duty * 100.0f),
        (unsigned)g_fan_pct, (unsigned)g_vent_pct, g_config.hx_tared ? "true" : "false");
    if (n < 0 || (size_t)n >= len) return false;
    pos = (size_t)n;
    json_num(buf, len, &pos, "temp", g_sens.temp, 1);
    json_num(buf, len, &pos, "hum", g_sens.hum, 1);
    json_num(buf, len, &pos, "ah", g_sens.ah, 1);
    json_num(buf, len, &pos, "temp_out", g_sens.temp_out, 1);
    json_num(buf, len, &pos, "hum_out", g_sens.hum_out, 1);
    json_num(buf, len, &pos, "ah_out", g_sens.ah_out, 1);
    json_num(buf, len, &pos, "heater_temp", g_sens.ntc, 1);
    json_num(buf, len, &pos, "weight", g_sens.weight, 1);
    json_num(buf, len, &pos, "dry_rate", g_dry_rate, 2);
    if (pos + 2 > len) return false;
    buf[pos++] = '}';
    buf[pos] = '\0';
    return true;
}

static void mqtt_pub_request_cb(void *arg, err_t err) {
    if (err != ERR_OK) {
        printf("[MQTT CHYBA] Publikace selhala, err: %d\n", err);
    }
}

static void telemetry_publish(const char *json_payload) {
    printf("[TELEMETRY] %s\n", json_payload);

    if (g_mqtt_client && mqtt_client_is_connected(g_mqtt_client)) {
        char status_topic[64];
        snprintf(status_topic, sizeof(status_topic), "drybox/status/%s", g_box_id);

        cyw43_arch_lwip_begin();
        err_t err = mqtt_publish(g_mqtt_client, status_topic, json_payload, strlen(json_payload),
                                 0, 0, mqtt_pub_request_cb, NULL);
        cyw43_arch_lwip_end();

        if (err != ERR_OK) {
            printf("[MQTT CHYBA] Chyba při volání mqtt_publish: %d\n", err);
        }
    }
}

/* ========================================================================== */
/* Zpracování příkazů z dashboardu                                            */
/* ========================================================================== */

/**
 * Příkazy (JSON) chodí na drybox/commands/<ID> (jen pro tento box) nebo na
 * drybox/commands (všem boxům; s polem "id" jen vybranému):
 *   {"cmd":"start"} / {"cmd":"stop"} / {"cmd":"toggle"}     (stop zároveň ruší chybu)
 *   {"cmd":"set_material","type":"PETG"}      - materiál + doporučená teplota a doba
 *   {"cmd":"config","name":"Box 1","type":"PETG","target_temp":60,
 *    "duration_min":240,"store_temp":0,
 *    "dry_mode":"auto"}                       - libovolná podmnožina polí; dry_mode "time" /
 *                                               "auto" (do sucha, duration_min = max. doba)
 *   {"cmd":"tare"}                            - tára váhy (prázdná kolébka)
 *   {"cmd":"calibrate","grams":167}           - kalibrace závažím (po táře)
 */
static void handle_command(const char *topic, const char *payload) {
    printf("[MQTT IN] Topic: %s | Payload: %s\n", topic, payload);

    // Zpráva pro jiný box (broadcast s cizím "id") se ignoruje
    char target_id[DRYBOX_ID_STR_LEN + 8];
    if (json_get_string(payload, "id", target_id, sizeof(target_id)) && strcmp(target_id, g_box_id) != 0) {
        return;
    }

    char cmd[24] = "";
    json_get_string(payload, "cmd", cmd, sizeof(cmd));
    float num;

    if (strcmp(cmd, "start") == 0) {
        drying_start();
    } else if (strcmp(cmd, "stop") == 0) {
        drying_stop();
    } else if (strcmp(cmd, "toggle") == 0) {
        drying_toggle();
    } else if (strcmp(cmd, "set_material") == 0 || (cmd[0] == '\0' && json_find_value(payload, "type"))) {
        char mat[sizeof(g_config.material)];
        if (json_get_string(payload, "type", mat, sizeof(mat)) && mat[0] != '\0') {
            config_apply_profile(mat);
            config_mark_changed();
            printf("[CONFIG] Materiál %s: %.0f °C, %lu min\n", g_config.material,
                   g_config.target_temp, (unsigned long)g_config.duration_min);
        }
    } else if (strcmp(cmd, "config") == 0) {
        char text[sizeof(g_config.name)];
        if (json_get_string(payload, "name", text, sizeof(text))) {
            copy_utf8(g_config.name, sizeof(g_config.name), text[0] ? text : "Sušička");
        }
        if (json_get_string(payload, "type", text, sizeof(text)) && text[0] != '\0') {
            copy_utf8(g_config.material, sizeof(g_config.material), text);
        }
        if (json_get_number(payload, "target_temp", &num)) g_config.target_temp = num;
        if (json_get_number(payload, "duration_min", &num)) {
            g_config.duration_min = (num <= 0.0f) ? 0 : (uint32_t)lroundf(fminf(num, (float)MAX_DURATION_MIN));
        }
        if (json_get_number(payload, "store_temp", &num)) g_config.store_temp = num;
        if (json_get_string(payload, "dry_mode", text, sizeof(text))) {
            g_config.dry_mode = (strcmp(text, "auto") == 0) ? DRY_MODE_AUTO : DRY_MODE_TIME;
        }
        config_sanitize();
        config_mark_changed();
        printf("[CONFIG] Nové nastavení '%s': %s, %.0f °C, %s %lu min, skladování %.0f °C\n",
               g_config.name, g_config.material, g_config.target_temp,
               g_config.dry_mode == DRY_MODE_AUTO ? "do sucha, max." : "na čas",
               (unsigned long)g_config.duration_min, g_config.store_temp);
    } else if (strcmp(cmd, "tare") == 0) {
        if (!g_sens.hx_ok) { printf("[VÁHA] Tára nejde: HX711 neodpovídá\n"); return; }
        hx_reset_window();
        g_hx_op = HX_OP_TARE;
        printf("[VÁHA] Tára: měřím 3 s (kolébka musí být prázdná)...\n");
    } else if (strcmp(cmd, "calibrate") == 0) {
        if (!g_sens.hx_ok || !g_config.hx_tared) { printf("[VÁHA] Kalibrace nejde: chybí HX711 nebo tára\n"); return; }
        if (!json_get_number(payload, "grams", &num) || num < 10.0f || num > 5000.0f) {
            printf("[VÁHA] Kalibrace: zadej hmotnost závaží 10-5000 g\n");
            return;
        }
        g_hx_cal_grams = num;
        hx_reset_window();
        g_hx_op = HX_OP_CALIBRATE;
        printf("[VÁHA] Kalibrace závažím %.0f g: měřím 3 s...\n", num);
    } else {
        printf("[MQTT CMD] Neznámý příkaz '%s' - ignoruji.\n", cmd);
    }
}

static void process_command_queue(void) {
    while (g_cmd_tail != g_cmd_head) {
        mqtt_cmd_msg_t *m = &g_cmd_queue[g_cmd_tail % CMD_QUEUE_LEN];
        handle_command(m->topic, m->payload);
        g_cmd_tail++;
    }
}

/* ========================================================================== */
/* MQTT callbacky (běží v kontextu lwIP)                                      */
/* ========================================================================== */

static void mqtt_incoming_publish_cb(void *arg, const char *topic, u32_t tot_len) {
    snprintf(g_rx_topic, sizeof(g_rx_topic), "%s", topic);
    g_rx_len = 0;
    g_rx_overflow = (tot_len >= sizeof(g_rx_payload));
}

/* Data můžou přijít po částech - skládají se, dokud nepřijde poslední část */
static void mqtt_incoming_data_cb(void *arg, const u8_t *data, u16_t len, u8_t flags) {
    if (!g_rx_overflow) {
        size_t room = sizeof(g_rx_payload) - 1 - g_rx_len;
        if (len > room) {
            g_rx_overflow = true;
        } else {
            memcpy(g_rx_payload + g_rx_len, data, len);
            g_rx_len += len;
        }
    }
    if (!(flags & MQTT_DATA_FLAG_LAST)) return;

    if (g_rx_overflow) {
        printf("[MQTT CHYBA] Příliš dlouhá zpráva na %s - zahozena\n", g_rx_topic);
        return;
    }
    if (g_cmd_head - g_cmd_tail >= CMD_QUEUE_LEN) {
        printf("[MQTT CHYBA] Fronta příkazů je plná - zpráva zahozena\n");
        return;
    }
    mqtt_cmd_msg_t *m = &g_cmd_queue[g_cmd_head % CMD_QUEUE_LEN];
    memcpy(m->topic, g_rx_topic, sizeof(m->topic));
    memcpy(m->payload, g_rx_payload, g_rx_len);
    m->payload[g_rx_len] = '\0';
    g_cmd_head++;
}

static void mqtt_sub_request_cb(void *arg, err_t err) {
    const char *topic = (const char *)arg;
    if (err == ERR_OK) {
        printf("[MQTT] Odběr příkazů: %s\n", topic);
    } else {
        printf("[MQTT CHYBA] Přihlášení k topicu %s selhalo (%d)\n", topic, err);
    }
}

/** Naplánuje další pokus o připojení (exponenciální backoff 2 s -> 30 s). */
static void mqtt_schedule_retry(void) {
    g_mqtt_next_attempt_us = time_us_64() + MS(g_mqtt_backoff_ms);
    printf("[MQTT] Další pokus o připojení za %lu s\n", (unsigned long)(g_mqtt_backoff_ms / 1000));
    g_mqtt_backoff_ms *= 2;
    if (g_mqtt_backoff_ms > MQTT_RETRY_MAX_MS) g_mqtt_backoff_ms = MQTT_RETRY_MAX_MS;
}

static const char *mqtt_status_str(mqtt_connection_status_t status) {
    switch (status) {
        case MQTT_CONNECT_REFUSED_PROTOCOL_VERSION: return "nepodporovaná verze protokolu";
        case MQTT_CONNECT_REFUSED_IDENTIFIER:       return "odmítnuté client ID";
        case MQTT_CONNECT_REFUSED_SERVER:           return "server nedostupný";
        case MQTT_CONNECT_REFUSED_USERNAME_PASS:    return "špatné jméno nebo heslo";
        case MQTT_CONNECT_REFUSED_NOT_AUTHORIZED_:  return "nepovolený přístup";
        case MQTT_CONNECT_DISCONNECTED:             return "spojení ukončeno";
        case MQTT_CONNECT_TIMEOUT:                  return "vypršel časový limit";
        default:                                    return "neznámá chyba";
    }
}

/*
 * Pozn.: klienta zde NEUVOLŇUJEME (mqtt_client_free) - callback volá lwIP
 * zevnitř klienta, uvolnění by vedlo k přístupu do uvolněné paměti.
 * Klient se alokuje jednou a mqtt_client_connect() ho při dalším pokusu
 * sám vynuluje a použije znovu.
 */
static void mqtt_connection_cb(mqtt_client_t *client, void *arg, mqtt_connection_status_t status) {
    static char box_cmd_topic[CMD_TOPIC_LEN];
    g_mqtt_connecting = false;

    if (status == MQTT_CONNECT_ACCEPTED) {
        printf("[MQTT] Úspěšně připojeno k brokeru%s!\n", MQTT_USE_TLS ? " (TLS)" : "");
        g_mqtt_connected = true;
        g_mqtt_backoff_ms = MQTT_RETRY_MIN_MS;
        g_publish_now = true;

        mqtt_set_inpub_callback(client, mqtt_incoming_publish_cb, mqtt_incoming_data_cb, NULL);

        // Odběr příkazů: společný topic + topic jen pro tento box
        snprintf(box_cmd_topic, sizeof(box_cmd_topic), "%s/%s", MQTT_TOPIC_CMD, g_box_id);
        mqtt_subscribe(client, MQTT_TOPIC_CMD, 0, mqtt_sub_request_cb, (void *)MQTT_TOPIC_CMD);
        mqtt_subscribe(client, box_cmd_topic, 0, mqtt_sub_request_cb, box_cmd_topic);
    } else {
        printf("[MQTT CHYBA] Spojení s brokerem selhalo: %s (kód %d)\n", mqtt_status_str(status), status);
        g_mqtt_connected = false;
        g_dns_resolved = false;   // adresa se mohla změnit -> příště znovu přeložit
        mqtt_schedule_retry();
    }
}

static void dns_found_cb(const char *name, const ip_addr_t *ipaddr, void *arg) {
    g_dns_pending = false;
    if (ipaddr) {
        g_broker_ip = *ipaddr;
        g_dns_resolved = true;
        printf("[DNS] Broker '%s' přeložen na IP: %s\n", name, ipaddr_ntoa(ipaddr));
    } else {
        printf("[DNS CHYBA] Nelze přeložit doménové jméno brokeru '%s'\n", name);
        mqtt_schedule_retry();
    }
}

/* ========================================================================== */
/* Wi-Fi (neblokující - regulace topení běží i během připojování)              */
/* ========================================================================== */

typedef struct {
    const char *ssid;
    const char *password;
} wifi_network_t;

static const wifi_network_t k_wifi_networks[] = {
    { WIFI_SSID, WIFI_PASSWORD },
#ifdef WIFI_SSID_2
    { WIFI_SSID_2, WIFI_PASSWORD_2 },
#endif
#ifdef WIFI_SSID_3
    { WIFI_SSID_3, WIFI_PASSWORD_3 },
#endif
};
#define WIFI_NETWORK_COUNT (sizeof(k_wifi_networks) / sizeof(k_wifi_networks[0]))

typedef enum { WIFI_IDLE, WIFI_JOINING, WIFI_UP, WIFI_WAIT } wifi_state_t;
static wifi_state_t g_wifi_state = WIFI_IDLE;
static size_t g_wifi_idx = 0;
static uint64_t g_wifi_t0 = 0;
static bool g_wifi_dhcp_kicked = false;
static bool g_wifi_hw_ok = false;

static bool wifi_hw_init(void) {
    printf("[WIFI] Inicializace Wi-Fi modulu RM2 (CYW43439, CZ kód země)...\n");
    if (cyw43_arch_init_with_country(CYW43_COUNTRY('C', 'Z', 0))) {
        printf("[WIFI CHYBA] Nelze inicializovat cyw43_arch!\n");
        return false;
    }
    cyw43_arch_enable_sta_mode();
    cyw43_wifi_pm(&cyw43_state, CYW43_NO_POWERSAVE_MODE);

    uint8_t mac[6];
    cyw43_wifi_get_mac(&cyw43_state, CYW43_ITF_STA, mac);
    printf("[WIFI] MAC adresa: %02X:%02X:%02X:%02X:%02X:%02X\n",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return true;
}

static void wifi_task(void) {
    if (!g_wifi_hw_ok) return;
    uint64_t now = time_us_64();
    struct netif *netif = &cyw43_state.netif[CYW43_ITF_STA];

    switch (g_wifi_state) {
    case WIFI_IDLE: {
        const wifi_network_t *net = &k_wifi_networks[g_wifi_idx];
        uint32_t auth = (net->password[0] == '\0') ? CYW43_AUTH_OPEN : CYW43_AUTH_WPA2_AES_PSK;
        printf("[WIFI] Připojování k AP: '%s' ...\n", net->ssid);
        if (cyw43_arch_wifi_connect_async(net->ssid, net->password, auth) == 0) {
            g_wifi_state = WIFI_JOINING;
            g_wifi_t0 = now;
            g_wifi_dhcp_kicked = false;
        } else {
            g_wifi_state = WIFI_WAIT;
            g_wifi_t0 = now;
        }
        break;
    }
    case WIFI_JOINING: {
        int st = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA);
        if (st == CYW43_LINK_UP && netif_ip4_addr(netif)->addr != 0) {
            printf("[WIFI] Připojeno k '%s', IP %s\n", k_wifi_networks[g_wifi_idx].ssid,
                   ip4addr_ntoa(netif_ip4_addr(netif)));
            g_wifi_state = WIFI_UP;
            g_wifi_connected = true;
            g_dns_resolved = false;
            g_mqtt_next_attempt_us = 0;
            g_wifi_t0 = now;
            break;
        }
        // Spojeno, ale bez IP -> jednou nakopnout DHCP (pozorováno u některých AP)
        if (st == CYW43_LINK_JOIN && !g_wifi_dhcp_kicked && (now - g_wifi_t0) > MS(15000)) {
            printf("[WIFI] Spojeno bez IP adresy, restartuji DHCP...\n");
            cyw43_arch_lwip_begin();
            dhcp_stop(netif);
            dhcp_start(netif);
            cyw43_arch_lwip_end();
            g_wifi_dhcp_kicked = true;
        }
        if (st < 0 || (now - g_wifi_t0) > MS(WIFI_JOIN_TIMEOUT_MS)) {
            printf("[WIFI CHYBA] Připojení k '%s' selhalo (stav %d)\n", k_wifi_networks[g_wifi_idx].ssid, st);
            cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
            g_wifi_idx = (g_wifi_idx + 1) % WIFI_NETWORK_COUNT;
            g_wifi_state = (g_wifi_idx == 0) ? WIFI_WAIT : WIFI_IDLE;
            g_wifi_t0 = now;
        }
        break;
    }
    case WIFI_UP:
        if ((now - g_wifi_t0) >= MS(WIFI_CHECK_INTERVAL_MS)) {
            g_wifi_t0 = now;
            if (cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) != CYW43_LINK_UP) {
                printf("[WIFI] Spojení ztraceno, připojuji znovu...\n");
                g_wifi_connected = false;
                cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
                g_wifi_idx = 0;
                g_wifi_state = WIFI_IDLE;
            }
        }
        break;
    case WIFI_WAIT:
        if ((now - g_wifi_t0) >= MS(WIFI_RETRY_PAUSE_MS)) g_wifi_state = WIFI_IDLE;
        break;
    }
}

/* ========================================================================== */
/* Připojení k MQTT brokeru                                                   */
/* ========================================================================== */

static void start_mqtt_connection(void) {
    if (!g_wifi_connected || g_mqtt_connected || g_mqtt_connecting || g_dns_pending) return;
    if (time_us_64() < g_mqtt_next_attempt_us) return;

    // 1. Překlad jména brokeru (IP adresa se použije přímo)
    if (!g_dns_resolved) {
        if (ipaddr_aton(MQTT_BROKER_HOST, &g_broker_ip)) {
            g_dns_resolved = true;
        } else {
            printf("[DNS] Překládám doménu brokeru '%s'...\n", MQTT_BROKER_HOST);
            g_dns_pending = true;
            cyw43_arch_lwip_begin();
            err_t err = dns_gethostbyname(MQTT_BROKER_HOST, &g_broker_ip, dns_found_cb, NULL);
            cyw43_arch_lwip_end();

            if (err == ERR_OK) {
                g_dns_pending = false;
                g_dns_resolved = true;
            } else if (err != ERR_INPROGRESS) {
                g_dns_pending = false;
                printf("[DNS CHYBA] Chyba zahájení DNS dotazu: %d\n", err);
                mqtt_schedule_retry();
                return;
            } else {
                return; // výsledek přijde do dns_found_cb
            }
        }
    }

    // 2. Klient se alokuje jen jednou a používá se opakovaně
    if (g_mqtt_client == NULL) {
        g_mqtt_client = mqtt_client_new();
        if (!g_mqtt_client) {
            printf("[MQTT CHYBA] Nelze alokovat paměť pro MQTT klienta!\n");
            mqtt_schedule_retry();
            return;
        }
    }

    char client_id_buf[32];
    snprintf(client_id_buf, sizeof(client_id_buf), "drybox_%s", g_box_id);

    struct mqtt_connect_client_info_t client_info = {0};
    client_info.client_id = client_id_buf;
    client_info.keep_alive = 60;
#ifdef MQTT_USER
    client_info.client_user = MQTT_USER;
    client_info.client_pass = MQTT_PASS;
#endif

#if MQTT_USE_TLS
    // 3. TLS: načtení důvěryhodných kořenových certifikátů (jen poprvé)
    if (g_tls_config == NULL) {
        cyw43_arch_lwip_begin();
        g_tls_config = altcp_tls_create_config_client((const u8_t *)MQTT_CA_CERT_PEM, sizeof(MQTT_CA_CERT_PEM));
        cyw43_arch_lwip_end();
        if (g_tls_config == NULL) {
            printf("[TLS CHYBA] Nelze načíst CA certifikáty (málo paměti?)\n");
            mqtt_schedule_retry();
            return;
        }
    }
    client_info.tls_config = g_tls_config;
#endif

    printf("[MQTT] Připojování k MQTT brokeru %s (%s:%d)%s ...\n", MQTT_BROKER_HOST,
           ipaddr_ntoa(&g_broker_ip), MQTT_BROKER_PORT, MQTT_USE_TLS ? " přes TLS" : "");

    cyw43_arch_lwip_begin();
    err_t err = mqtt_client_connect(g_mqtt_client, &g_broker_ip, MQTT_BROKER_PORT,
                                    mqtt_connection_cb, NULL, &client_info);
#if MQTT_USE_TLS
    if (err == ERR_OK) {
        // SNI + kontrola jména v certifikátu. TCP se teprve navazuje, takže
        // jméno stihneme nastavit před odesláním TLS ClientHello.
        // Tailscale Funnel podle SNI pozná, kterému zařízení spojení patří.
        mbedtls_ssl_set_hostname(altcp_tls_context(g_mqtt_client->conn), MQTT_BROKER_HOST);
    }
#endif
    cyw43_arch_lwip_end();

    if (err == ERR_OK) {
        g_mqtt_connecting = true;
    } else {
        printf("[MQTT CHYBA] Příkaz mqtt_client_connect selhal (%d)\n", err);
        mqtt_schedule_retry();
    }
}

/* ========================================================================== */
/* Hlavní program                                                             */
/* ========================================================================== */

int main(void) {
    // Výkonové výstupy co nejdřív do 0 (gate drží i pull-downy na desce, ale ať je to jisté)
    hw_outputs_safe();
    stdio_init_all();
    hw_init();

#if LIB_PICO_STDIO_USB
    uint32_t wait_start = to_ms_since_boot(get_absolute_time());
    while (!stdio_usb_connected()) {
        if ((to_ms_since_boot(get_absolute_time()) - wait_start) > 3000) break;
        sleep_ms(50);
    }
#endif

    printf("\n======================================================\n");
    printf("  SUŠIČKA FILAMENTU (RP2350 + RM2)\n");
    printf("======================================================\n");
    if (watchdog_caused_reboot()) {
        printf("[SYSTEM] !! Restart watchdogem (zaseknutí) - topení zůstává vypnuté.\n");
    }

    // ID boxu z výrobního čísla čipu (OTP RP2350). Posílá se jako řetězec,
    // 64bitové číslo by JavaScript na webu nepřesně zaokrouhlil.
    pico_get_unique_board_id_string(g_box_id, sizeof(g_box_id));
    printf("[SYSTEM] ID boxu (výrobní číslo čipu): %s\n", g_box_id);

    config_load();

    g_wifi_hw_ok = wifi_hw_init();
    watchdog_enable(WATCHDOG_MS, true);

    char json_buffer[JSON_BUFFER_SIZE];
    uint64_t last_telemetry_us = time_us_64();

    while (true) {
        watchdog_update();
        uint64_t now = time_us_64();

        // 1. Měření a řízení (běží vždy, i bez sítě)
        sensors_task();
        heater_task();
        drying_check_timer();
        auto_dry_task();
        fans_task();

        // 2. Tlačítko nebo příkaz z konzole
        if (check_toggle_request()) {
            drying_toggle();
        }

        // 3. Síť (Wi-Fi + MQTT) a příchozí příkazy
        wifi_task();
        start_mqtt_connection();
        process_command_queue();
        if (g_wifi_hw_ok) led_task();

        // 4. Uložení změněného nastavení do flash (s odstupem, ať se flash nešetří zbytečně)
        if (g_config_dirty && (now - g_config_changed_us) >= MS(CONFIG_SAVE_DELAY_MS)) {
            g_config_dirty = false;
            config_save();
        }

        // 5. Telemetrie každou sekundu, po změně hned
        if (g_publish_now || (now - last_telemetry_us) >= MS(TELEMETRY_INTERVAL_MS)) {
            g_publish_now = false;
            last_telemetry_us = now;
            if (telemetry_json(json_buffer, sizeof(json_buffer))) {
                telemetry_publish(json_buffer);
            }
        }

        sleep_ms(5);
    }

    return 0;
}
