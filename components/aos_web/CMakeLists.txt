# Beta 1.1: the developer benchmarks only with POCKETOS_DEV_BENCHMARKS (D-7),
# the radio's station editor only on a board with audio output (D-2).
set(_aos_web_srcs "aos_web.c" "aos_web_access.c" "aos_log.c" "aos_mem.c" "aos_jpegbench.c" "aos_player_api.c" "aos_ble_api.c" "aos_store.c")
if(CONFIG_POCKETOS_DEV_BENCHMARKS)
    list(APPEND _aos_web_srcs "aos_h264bench.c")   # aos_jpegbench.c gates its own
endif()
if(CONFIG_AOS_BOARD_HAS_AUDIO_OUT)
    list(APPEND _aos_web_srcs "aos_radio_api.c")
endif()

idf_component_register(
    SRCS ${_aos_web_srcs}
    INCLUDE_DIRS "include"
    PRIV_REQUIRES aos_version
    REQUIRES aos_hal aos_ui mbedtls aos_apps aos_dynapp aos_usb aos_board spi_flash esp_mm esp_http_server espcoredump esp_partition app_update esp_app_format espressif__esp_new_jpeg espressif__esp_h264
    # the pages of the card's apps (clima, radio, mapas...) are not here: each
    # lives in its app, apps/<app>/web/<app>.html, and is served from the card
    EMBED_TXTFILES "portal.html" "wifi.html" "red.html"
                   "ap.html" "pato.html" "usb.html" "iconos.html"
                   "inicio.html" "ajustes.html" "pantalla.html" "registro.html" "alarmas.html"
                   "aos.css" "aos.js" "menu.html" "aic.js" "glifos.js" "tienda.html"
)
