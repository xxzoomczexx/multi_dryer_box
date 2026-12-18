# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.1)
set(toolchainVersion 15_2_Rel1)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
# Generated CMake Pico project file for Multi-box Filament Drybox
cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# == Integrace s Raspberry Pi Pico VS Code rozšířením ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.1)
set(toolchainVersion 15_2_Rel1)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================

# Nastavení desky na Pico 2 W (RP2350 s Wi-Fi)
set(PICO_BOARD pico2_w CACHE STRING "Board type")

# Načtení Pico SDK
include(pico_sdk_import.cmake)

project(drybox_firmware C CXX ASM)

# Inicializace Pico SDK
pico_sdk_init()

# Cílová binárka
add_executable(drybox_firmware
    main.c
    hw.c                   # ovladače hardwaru (SHT40, NTC, HX711, ventilátory, topení)
)

pico_set_program_name(drybox_firmware "drybox_firmware")
pico_set_program_version(drybox_firmware "1.0")

# Konfigurace stdio: deska nemá USB (USB_DP/DM nezapojené) -> konzole na UART0
# GP0 = TX, GP1 = RX (konektor J2), 115200 Bd - čte se přes Raspberry Pi Debug Probe
pico_enable_stdio_uart(drybox_firmware 1)
pico_enable_stdio_usb(drybox_firmware 0)

# Linkování knihoven z Pico SDK pro Wi-Fi (cyw43_arch) a MQTT (lwIP)
target_link_libraries(drybox_firmware
    pico_stdlib
    pico_cyw43_arch_lwip_threadsafe_background
    pico_lwip_mqtt
    pico_lwip_mbedtls      # TLS (altcp_tls) pro sifrovane MQTT
    pico_mbedtls           # mbedtls knihovna (konfigurace v mbedtls_config.h)
    pico_time
    pico_unique_id         # ID boxu z výrobního čísla čipu
    pico_flash             # flash_safe_execute (uložení nastavení)
    hardware_flash
    hardware_timer
    hardware_adc           # NTC na chladiči topení
    hardware_i2c           # 2x SHT40
    hardware_pwm           # ventilátory
    hardware_watchdog
)

target_include_directories(drybox_firmware PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
)

# Generování výstupních formátů (.uf2, .hex, .bin, .elf)
pico_add_extra_outputs(drybox_firmware)
