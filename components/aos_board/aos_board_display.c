/*
 * PocketOS - The 1.91-M's AMOLED (RM67162, QSPI) and touch (FT3168, I2C).
 *
 * The panel speaks the same QSPI framing as the CO5300 and SH8601 (opcode
 * 0x02 for commands, 0x32 for pixels, 24-bit command address), so the
 * espressif/esp_lcd_co5300 driver already in the dependency tree drives it,
 * with this board's own init table in place of the driver's default. That
 * default enables the tearing-effect output (0x35); ours never does. The
 * driver never reads from the panel, and neither does this file: the
 * panel's SDO may share a line with the microSD card.
 */
#include "aos_board.h"
#include "aos_board_hw.h"
#include "aos_board_pins.h"

#include "esp_log.h"
#include "esp_check.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_co5300.h"
#include "esp_lcd_touch_ft5x06.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "aos_panel";

AOS_PIN_ASSERT_USABLE_OUTPUT(47);   /* AOS_PIN_LCD_SCK */
AOS_PIN_ASSERT_USABLE_OUTPUT(18);   /* AOS_PIN_LCD_D0  */
AOS_PIN_ASSERT_USABLE_OUTPUT(7);    /* AOS_PIN_LCD_D1  */
AOS_PIN_ASSERT_USABLE_OUTPUT(48);   /* AOS_PIN_LCD_D2  */
AOS_PIN_ASSERT_USABLE_OUTPUT(5);    /* AOS_PIN_LCD_D3  */
_Static_assert(AOS_PIN_LCD_SCK == 47 && AOS_PIN_LCD_D0 == 18 && AOS_PIN_LCD_D1 == 7 &&
               AOS_PIN_LCD_D2 == 48 && AOS_PIN_LCD_D3 == 5,
               "update the assertions above with the pin map");

#define LCD_SPI_HOST        SPI2_HOST
#define LCD_BITS_PER_PIXEL  16
/* The command word of a QSPI write: opcode 0x02, then the command. */
#define LCD_QSPI_CMD(c)     ((0x02 << 24) | ((c) << 8))

const gpio_num_t aos_board_lcd_pins[6] = {
    AOS_PIN_LCD_CS, AOS_PIN_LCD_SCK, AOS_PIN_LCD_D0,
    AOS_PIN_LCD_D1, AOS_PIN_LCD_D2, AOS_PIN_LCD_D3,
};

/* Waveshare's verified sequence for this panel, in native portrait.
 *  - 0x11 sleep out, then 120 ms;
 *  - 0x36 MADCTL 0x00: portrait, RGB order (the examples' 0xF0 is their
 *    landscape); the exact value is confirmed in bring-up;
 *  - 0x3A 0x55: RGB565;
 *  - 0x51 0x00: brightness 0 until the first frame is on the glass;
 *  - 0x29 display on.
 * NOT here, ever: 0x35 (tearing effect on). */
static const co5300_lcd_init_cmd_t s_rm67162_init[] = {
    { 0x11, NULL,                  0, 120 },
    { 0x36, (uint8_t[]){ 0x00 },   1, 0   },
    { 0x3A, (uint8_t[]){ 0x55 },   1, 0   },
    { 0x51, (uint8_t[]){ 0x00 },   1, 10  },
    { 0x29, NULL,                  0, 10  },
};

static esp_lcd_panel_handle_t    s_panel;
static esp_lcd_panel_io_handle_t s_io;
static int64_t                   s_reset_release_us;

static void panel_touch_reset_pulse(void)
{
    /* GPIO17 resets the panel and the touch controller together. */
    gpio_set_level(AOS_PIN_LCD_TP_RESET, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(AOS_PIN_LCD_TP_RESET, 1);
    s_reset_release_us = esp_timer_get_time();
    vTaskDelay(pdMS_TO_TICKS(150));
}

esp_err_t aos_board_display_new(esp_lcd_panel_handle_t *panel, esp_lcd_panel_io_handle_t *io)
{
    if (s_panel) {
        if (panel) *panel = s_panel;
        if (io)    *io    = s_io;
        return ESP_OK;
    }
    aos_board_gpio_safe_init();

    const spi_bus_config_t bus = CO5300_PANEL_BUS_QSPI_CONFIG(
        AOS_PIN_LCD_SCK, AOS_PIN_LCD_D0, AOS_PIN_LCD_D1, AOS_PIN_LCD_D2, AOS_PIN_LCD_D3,
        AOS_LCD_H_RES * AOS_LCD_V_RES * LCD_BITS_PER_PIXEL / 8);
    ESP_RETURN_ON_ERROR(spi_bus_initialize(LCD_SPI_HOST, &bus, SPI_DMA_CH_AUTO), TAG,
                        "SPI2 bus init");

    esp_lcd_panel_io_spi_config_t io_cfg = CO5300_PANEL_IO_QSPI_CONFIG(AOS_PIN_LCD_CS, NULL, NULL);
    io_cfg.pclk_hz = CONFIG_AOS_BOARD_LCD_PCLK_MHZ * 1000 * 1000;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_SPI_HOST,
                                                 &io_cfg, &s_io), TAG, "panel IO");

    co5300_vendor_config_t vendor = {
        .init_cmds      = s_rm67162_init,
        .init_cmds_size = sizeof(s_rm67162_init) / sizeof(s_rm67162_init[0]),
        .flags.use_qspi_interface = 1,
    };
    const esp_lcd_panel_dev_config_t dev = {
        /* -1: the driver would otherwise take GPIO17 over and pulse it on
         * its own schedule; the reset is ours (it also resets touch). */
        .reset_gpio_num = -1,
        .rgb_ele_order  = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = LCD_BITS_PER_PIXEL,
        .vendor_config  = &vendor,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_co5300(s_io, &dev, &s_panel), TAG, "panel");

    panel_touch_reset_pulse();
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(s_panel), TAG, "panel init table");
    esp_lcd_panel_set_gap(s_panel, 0, 0);
    ESP_LOGI(TAG, "RM67162 %dx%d portrait, QSPI %d MHz, TE off, never read",
             AOS_LCD_H_RES, AOS_LCD_V_RES, CONFIG_AOS_BOARD_LCD_PCLK_MHZ);

    if (panel) *panel = s_panel;
    if (io)    *io    = s_io;
    return ESP_OK;
}

esp_err_t aos_board_display_brightness(int percent)
{
    if (!s_io) {
        return ESP_ERR_INVALID_STATE;
    }
    if (percent < 0)   percent = 0;
    if (percent > 100) percent = 100;
    uint8_t level = (uint8_t)(percent * 255 / 100);
    return esp_lcd_panel_io_tx_param(s_io, LCD_QSPI_CMD(0x51), &level, 1);
}

esp_err_t aos_board_display_sleep(void)
{
    if (!s_io) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t zero = 0;
    esp_lcd_panel_io_tx_param(s_io, LCD_QSPI_CMD(0x51), &zero, 1);
    esp_err_t e = esp_lcd_panel_io_tx_param(s_io, LCD_QSPI_CMD(0x28), NULL, 0);  /* display off */
    vTaskDelay(pdMS_TO_TICKS(10));
    if (e == ESP_OK) {
        e = esp_lcd_panel_io_tx_param(s_io, LCD_QSPI_CMD(0x10), NULL, 0);        /* sleep in */
        vTaskDelay(pdMS_TO_TICKS(120));
    }
    return e;
}

void aos_board_panel_hw_reset(void)
{
    if (!s_panel) {
        /* Before the panel exists: just the pulse; display_new() runs the
         * init table. */
        aos_board_gpio_safe_init();
        panel_touch_reset_pulse();
        return;
    }
    /* A reset puts the panel back to its power-on state, so the table runs
     * again. The touch controller is reset with it and returns in its
     * factory state, which is the state the FT3168 driver expects. */
    panel_touch_reset_pulse();
    esp_lcd_panel_init(s_panel);
    ESP_LOGI(TAG, "panel hardware reset through GPIO17 (touch reset with it)");
}

esp_err_t aos_board_touch_new(esp_lcd_touch_handle_t *tp)
{
    if (!tp) {
        return ESP_ERR_INVALID_ARG;
    }
    i2c_master_bus_handle_t bus = aos_board_i2c_bus();
    if (!bus) {
        return ESP_ERR_INVALID_STATE;
    }
    /* The FT3168 needs a few hundred ms after its reset before it answers. */
    int64_t since_ms = (esp_timer_get_time() - s_reset_release_us) / 1000;
    if (s_reset_release_us && since_ms < 300) {
        vTaskDelay(pdMS_TO_TICKS(300 - since_ms));
    }
    if (i2c_master_probe(bus, AOS_I2C_ADDR_TOUCH, 100) != ESP_OK) {
        ESP_LOGE(TAG, "FT3168 does not answer at 0x%02X", AOS_I2C_ADDR_TOUCH);
        return ESP_ERR_NOT_FOUND;
    }

    esp_lcd_panel_io_handle_t tp_io = NULL;
    esp_lcd_panel_io_i2c_config_t io_cfg = ESP_LCD_TOUCH_IO_I2C_FT5x06_CONFIG();
    io_cfg.scl_speed_hz = AOS_I2C_HZ;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(bus, &io_cfg, &tp_io), TAG, "touch IO");

    const esp_lcd_touch_config_t cfg = {
        .x_max        = AOS_LCD_H_RES,
        .y_max        = AOS_LCD_V_RES,
        .rst_gpio_num = GPIO_NUM_NC,    /* shared with the panel: GPIO17 */
        .int_gpio_num = AOS_PIN_TOUCH_INT,
        .levels       = { .reset = 0, .interrupt = 0 },
        .flags        = { .swap_xy = 0, .mirror_x = 0, .mirror_y = 0 },
    };
    ESP_RETURN_ON_ERROR(esp_lcd_touch_new_i2c_ft5x06(tp_io, &cfg, tp), TAG, "FT3168");
    /* The driver's gpio_config() leaves INT without a pull; ours goes back. */
    gpio_pullup_en(AOS_PIN_TOUCH_INT);
    ESP_LOGI(TAG, "FT3168 touch at 0x%02X, INT on GPIO%d, %dx%d", AOS_I2C_ADDR_TOUCH,
             AOS_PIN_TOUCH_INT, AOS_LCD_H_RES, AOS_LCD_V_RES);
    return ESP_OK;
}
