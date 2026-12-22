# The board layer for the Waveshare ESP32-S3-Touch-AMOLED-1.91-M V2, the one
# board PocketOS targets (Kconfig: AOS_BOARD). The inherited 1.8" layer
# (AXP2101, PCF85063A, TCA9554) is in git history, not in the build; the
# AXP2101 names it exported stay as stubs (axp2101_stubs.c).
idf_component_register(
    SRCS "aos_board_191m.c" "aos_board_display.c" "aos_board_storage.c"
         "axp2101_stubs.c" "qmi8658.c" "aos_step_detect.c"
    INCLUDE_DIRS "include"
    REQUIRES waveshare__qmi8658
             esp_timer
             esp_driver_i2c
             esp_driver_gpio
             esp_driver_sdmmc
             esp_lcd
             espressif__esp_lcd_touch
    PRIV_REQUIRES esp_adc
                  esp_driver_spi
                  esp_driver_usb_serial_jtag
                  espressif__esp_lcd_co5300
                  espressif__esp_lcd_touch_ft5x06
                  fatfs
                  spiffs
                  sdmmc
                  nvs_flash
)
