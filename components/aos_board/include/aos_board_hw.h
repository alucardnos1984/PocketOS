/*
 * PocketOS - The board's hardware, for the firmware itself.
 *
 * What the Waveshare BSP used to provide (I2C, display, touch, microSD,
 * SPIFFS) for the one board PocketOS targets, the 1.91-M V2. This header is
 * NOT part of the module interface: nothing here is exported through the
 * symbol table, and modules keep using aos_hal.h.
 *
 * Rules this layer keeps (docs/PHASE42-BOARD-SUPPORT-PLAN.md):
 *  - GPIO45 and GPIO46 are never outputs.
 *  - The display's tearing-effect output (0x35) is never enabled, and the
 *    panel is never read: its SDO may share a line with the card.
 *  - A microSD card is never formatted.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/i2c_master.h"
#include "esp_lcd_types.h"
#include "esp_lcd_touch.h"
#include "driver/sdmmc_host.h"
#include "aos_board_pins.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AOS_BOARD_SD_MOUNT_POINT        "/sdcard"
#define AOS_BOARD_SPIFFS_MOUNT_POINT    "/spiffs"
#define AOS_BOARD_SPIFFS_LABEL          "storage"

/* The first thing app_main does, before any driver: every pin the board
 * uses to a known, harmless state, and one hardware reset of the panel and
 * the touch controller (they share GPIO17). Idempotent. */
void aos_board_gpio_safe_init(void);

/* The I2C master bus on 40/39, created on first use. */
i2c_master_bus_handle_t aos_board_i2c_bus(void);

/* --- Display ------------------------------------------------------------- */
/* SPI2 in QSPI mode, the RM67162 initialised in native portrait (240 x 536,
 * RGB565, brightness 0, TE off). The caller owns LVGL. */
esp_err_t aos_board_display_new(esp_lcd_panel_handle_t *panel,
                                esp_lcd_panel_io_handle_t *io);
/* 0..100 through command 0x51. Takes the panel's IO handle as it is, so the
 * caller decides the locking (see panel_tx_on_core in aos_hal_esp32.c). */
esp_err_t aos_board_display_brightness(int percent);
/* Display off (0x28) and sleep in (0x10). */
esp_err_t aos_board_display_sleep(void);
/* The six QSPI pins, for gpio_sleep_sel_dis(). */
extern const gpio_num_t aos_board_lcd_pins[6];

/* --- Touch --------------------------------------------------------------- */
/* FT3168 at 0x38 through esp_lcd_touch_ft5x06, mapped to 240 x 536. Its
 * reset is the panel's, so it waits for the controller to come out of the
 * reset aos_board_gpio_safe_init() gave it. */
esp_err_t aos_board_touch_new(esp_lcd_touch_handle_t *tp);

/* --- Storage ------------------------------------------------------------- */
/* The internal SPIFFS partition. It may be formatted when it does not mount:
 * it is the firmware's own flash, written by nobody else. */
esp_err_t aos_board_spiffs_mount(void);
/* The microSD: SDMMC 1-bit at CONFIG_AOS_BOARD_SD_FREQ_KHZ. NEVER formats:
 * a card that does not mount is reported and left as it is. */
esp_err_t aos_board_sd_mount(void);
esp_err_t aos_board_sd_unmount(void);
/* The mounted card, or NULL. */
sdmmc_card_t *aos_board_sd_card(void);
/* The SDMMC slot configuration, for code that takes the card raw (USB disk
 * mode). Same pins, pull-ups and width as aos_board_sd_mount(). */
void aos_board_sd_slot(sdmmc_host_t *host, sdmmc_slot_config_t *slot);

/* --- Battery ------------------------------------------------------------- */
typedef struct {
    int   raw;              /* averaged ADC counts                           */
    int   pin_mv;           /* calibrated millivolts at the pin              */
    int   vbat_mv;          /* pin_mv x divider x per-board correction       */
    bool  calibrated;       /* the eFuse curve-fitting calibration was used  */
    bool  valid;
} aos_board_vbat_t;

bool aos_board_vbat_read(aos_board_vbat_t *out);
/* Whether a cell is declared fitted (CONFIG_AOS_BOARD_BATTERY_FITTED). The
 * hardware cannot tell. */
bool aos_board_battery_fitted(void);
/* The per-board correction of the divider, measured against a meter: stored
 * in NVS as parts per million (1000000 = none). */
bool aos_board_vbat_correction_set(int32_t ppm);
int32_t aos_board_vbat_correction_get(void);

/* At boot, before the display or the radio: on a fitted battery at or below
 * the boot threshold, with no USB host seen, it goes straight to deep sleep
 * (BOOT wakes it). Returns otherwise. */
void aos_board_low_voltage_boot_guard(void);

#ifdef __cplusplus
}
#endif
