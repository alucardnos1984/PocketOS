/*
 * PocketOS - Every GPIO of the Waveshare ESP32-S3-Touch-AMOLED-1.91-M (V2).
 *
 * The single source of pin numbers for the firmware and the bring-up image.
 * docs/HARDWARE.md ("Pin map") is the evidence behind each line. Nothing
 * outside the board layer should name a GPIO number.
 */
#pragma once

#include "sdkconfig.h"
#include "driver/gpio.h"

#if !defined(CONFIG_AOS_BOARD_WAVESHARE_AMOLED_1_91M)
#error "aos_board_pins.h describes the Waveshare 1.91-M V2 only"
#endif

#define AOS_BOARD_NAME          "Waveshare ESP32-S3-Touch-AMOLED-1.91-M V2"
#define AOS_BOARD_SHORT_NAME    "AMOLED-1.91-M V2"

/* --- Display: RM67162, QSPI on SPI2 ------------------------------------- */
#define AOS_PIN_LCD_CS          GPIO_NUM_6
#define AOS_PIN_LCD_SCK         GPIO_NUM_47
#define AOS_PIN_LCD_D0          GPIO_NUM_18
#define AOS_PIN_LCD_D1          GPIO_NUM_7
#define AOS_PIN_LCD_D2          GPIO_NUM_48
#define AOS_PIN_LCD_D3          GPIO_NUM_5
/* One reset line for the panel AND the touch controller. */
#define AOS_PIN_LCD_TP_RESET    GPIO_NUM_17
#define AOS_LCD_H_RES           240
#define AOS_LCD_V_RES           536

/* --- I2C: FT3168 touch (0x38) and QMI8658C IMU (0x6B) ------------------- */
#define AOS_PIN_I2C_SDA         GPIO_NUM_40
#define AOS_PIN_I2C_SCL         GPIO_NUM_39
#define AOS_I2C_PORT            I2C_NUM_0
#define AOS_I2C_HZ              400000
#define AOS_I2C_ADDR_TOUCH      0x38
#define AOS_I2C_ADDR_IMU        0x6B
#define AOS_PIN_TOUCH_INT       GPIO_NUM_41     /* active low; not an RTC GPIO */
#define AOS_PIN_IMU_INT1        GPIO_NUM_45     /* strapping pin: INPUT ONLY   */
#define AOS_PIN_IMU_INT2        GPIO_NUM_46     /* strapping pin: INPUT ONLY   */

/* --- microSD: SDMMC slot 1, 1-bit, through the GPIO matrix (V2) --------- */
#define AOS_PIN_SD_CLK          GPIO_NUM_9
#define AOS_PIN_SD_CMD          GPIO_NUM_42
#define AOS_PIN_SD_D0           GPIO_NUM_8

/* --- Battery voltage: 100k/100k divider, 100 nF on the node ------------- */
#define AOS_PIN_VBAT_ADC        GPIO_NUM_1      /* ADC1 channel 0 */
#define AOS_VBAT_DIVIDER        2.0f

/* --- Buttons ------------------------------------------------------------- */
#define AOS_PIN_BOOT_BUTTON     GPIO_NUM_0      /* active low; RTC GPIO */

/* --- Pins that must never be configured by PocketOS ---------------------- */
/* 26 and 33-37: the in-package octal PSRAM. 27-32: the SPI flash.
 * 45 and 46 are strapping pins wired to the IMU's interrupt outputs: they
 * may be inputs, NEVER outputs (a driven level there at reset changes the
 * boot mode or the flash voltage). 19/20 are USB-Serial-JTAG. */
#define AOS_PIN_IS_FORBIDDEN(p) \
    ((p) == 26 || ((p) >= 27 && (p) <= 37) || (p) == 19 || (p) == 20)
#define AOS_PIN_IS_INPUT_ONLY(p) ((p) == 45 || (p) == 46)

/* Compile-time guard: no output or bus pin above may be a forbidden one. */
#define AOS_PIN_ASSERT_USABLE_OUTPUT(p) \
    _Static_assert(!AOS_PIN_IS_FORBIDDEN(p) && !AOS_PIN_IS_INPUT_ONLY(p), \
                   "pin " #p " must never be driven by PocketOS")
