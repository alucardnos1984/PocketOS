idf_component_register(
    SRCS "bringup.c"
    PRIV_REQUIRES aos_board esp_lcd esp_driver_gpio esp_driver_i2c esp_driver_usb_serial_jtag
                  esp_psram spi_flash fatfs sdmmc esp_timer
)
