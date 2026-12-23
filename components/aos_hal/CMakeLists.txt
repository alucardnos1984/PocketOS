# Beta 1.1 (D-1): the speech engine only on a board with audio output.
# Without it, aos_tts_none.c keeps aos_hal_say*() (lent to modules) and says
# there is no voice; PicoTTS is not linked. components/aos_board/Kconfig.
set(_aos_hal_srcs "aos_hal_esp32.c" "aos_audio.c" "aos_lvmem.c" "aos_http.c" "aos_scan.c" "aos_notif.c" "aos_steps.c" "aos_device_name.c" "aos_link.c" "aos_link_esp32.c" "aos_stats.c" "aos_soc.c" "aos_tcp.c" "aos_h264.c" "aos_radio.c" "aos_aac_esp.c" "aos_fetch.c" "aos_update.c" "aos_prefs_kv.c" "aos_kvfile.c" "aos_app_prefs.c" "aos_sysinfo.c")
set(_aos_hal_priv "")
if(CONFIG_AOS_BOARD_HAS_AUDIO_OUT)
    list(APPEND _aos_hal_srcs "aos_tts.c")
    list(APPEND _aos_hal_priv picotts)
else()
    list(APPEND _aos_hal_srcs "aos_tts_none.c")
endif()

idf_component_register(
    SRCS ${_aos_hal_srcs}
    INCLUDE_DIRS "include"
    REQUIRES aos_ble aos_board lvgl esp_wifi esp_netif nvs_flash esp_timer espressif__mdns lwip esp_mm
             espressif__esp_lcd_touch espressif__esp_lvgl_port espressif__esp_codec_dev
    # mbedtls es de aos_http.c: el bundle de certificados y el handshake.
    PRIV_REQUIRES aos_bootlogo fatfs spiffs bootloader_support spi_flash esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_lcd mbedtls app_update esp_mm
                  esp_driver_tsens espressif__esp_h264 espressif__esp_audio_codec ${_aos_hal_priv}
)

# The I2S channels are caught on creation so the power policy can disable
# them (see __wrap_i2s_new_channel in aos_hal_esp32.c). The panel's QSPI
# clock no longer needs a wrap: the board layer sets it (Phase 4.2b).
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=i2s_new_channel")

# RAM audit switches (docs/RAM-AUDIT.md). All ON by default since the
# candidate build of 2026-09-12; pass -D<name>=0 to idf.py to turn one off.
foreach(_sw AOS_AUDIT_LVGL_PSRAM AOS_AUDIT_LVGL_STACK16 AOS_AUDIT_PSRAM_STACKS)
    if(NOT DEFINED ${_sw})
        set(${_sw} 1)
    endif()
endforeach()
#   AOS_AUDIT_LVGL_PSRAM    LVGL objects, styles and layers go to PSRAM (aos_lvmem.c)
#   AOS_AUDIT_LVGL_STACK16  LVGL task stack 16 KB instead of 20
#   AOS_AUDIT_PSRAM_STACKS  the tone task's stack in PSRAM (http/player/mic stay internal: they can reach NVS)
if(AOS_AUDIT_LVGL_PSRAM)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=lv_malloc_core" "-Wl,--wrap=lv_realloc_core")
endif()
if(AOS_AUDIT_LVGL_STACK16)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE AOS_AUDIT_LVGL_STACK16=1)
endif()
if(AOS_AUDIT_PSRAM_STACKS)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE AOS_AUDIT_PSRAM_STACKS=1)
endif()

# Test-only, OFF by default and never for a release: the brightness write
# WITHOUT the LVGL lock, the way it was before 2026-09-15, so that
# /api/mem?spin=N reproduces the SPI bus assert on the A side of an A/B
# (docs/POWER.md 5.9). Like the switches above it sticks in the CMake cache:
# build with -DAOS_TEST_UNLOCKED_BRIGHTNESS=0 afterwards.
if(AOS_TEST_UNLOCKED_BRIGHTNESS)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE AOS_TEST_UNLOCKED_BRIGHTNESS=1)
endif()
