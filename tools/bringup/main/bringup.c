/*
 * PocketOS bring-up image for the Waveshare ESP32-S3-Touch-AMOLED-1.91-M V2.
 *
 * The checklist of docs/PHASE42-BOARD-SUPPORT-PLAN.md section 7. At boot it
 * runs only the checks that write nothing: chip and memory, I2C, IMU, the
 * display patterns, touch, the battery ADC and the card's mount and
 * description. Each step is reported on the USB-Serial-JTAG console as
 *
 *     BRINGUP <step> <name>: PASS|FAIL|INFO|SKIP <details>
 *
 * and as a coloured square on the screen (green pass, red fail, blue info,
 * grey skipped). Then the touch echo stays running, a live line with the IMU
 * and the battery pin is printed every 10 s, and the console takes commands
 * (help). The card's write tests (sdtest, stress) run only when typed.
 * The touch echo is instrumented (TOUCH lines; see "Touch diagnostics"); its
 * tinit command is the only one that writes to a chip's registers: the touch
 * controller's runtime settings, after a reset.
 * Holding BOOT for 3 s, or typing sleep, puts the board in deep sleep with
 * BOOT as the only wake source (step 10).
 *
 * It boots the same with or without a card. What it never does: format or
 * erase the card, write any file but its own new PKOS_BRINGUP.TMP (created
 * with O_EXCL, deleted after each test), write to the flash, touch an eFuse,
 * start a radio, start TinyUSB, drive GPIO45/46, enable the panel's
 * tearing-effect output or read from the panel. On a panic it prints and
 * halts (CONFIG_ESP_SYSTEM_PANIC_PRINT_HALT): no reboot loop, and no test
 * ever starts by itself after a reset.
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_chip_info.h"
#include "esp_heap_caps.h"
#include "esp_psram.h"
#include "esp_flash.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_idf_version.h"
#include "esp_rom_crc.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch.h"
#include "driver/i2c_master.h"
#include "sdmmc_cmd.h"
#include "esp_vfs_fat.h"
#include "sdkconfig.h"

#include "aos_board.h"
#include "aos_board_hw.h"
#include "aos_board_pins.h"

static const char *TAG = "bringup";

#define W   AOS_LCD_H_RES
#define H   AOS_LCD_V_RES
#define BAND_ROWS   40                              /* rows per transfer */

/* RGB565, byte-swapped for the panel (it takes the high byte first). */
#define RGB(r, g, b)  ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
#define SWAP16(c)     ((uint16_t)(((c) >> 8) | ((c) << 8)))

static esp_lcd_panel_handle_t    s_panel;
static esp_lcd_panel_io_handle_t s_io;
static esp_lcd_touch_handle_t    s_touch;
static uint16_t                 *s_band;           /* W x BAND_ROWS, DMA-capable */
static SemaphoreHandle_t         s_flush_done;
static SemaphoreHandle_t         s_panel_lock;

typedef enum { R_PASS, R_FAIL, R_INFO, R_SKIP } result_t;
static result_t s_results[12];

static void report(int step, const char *name, result_t r, const char *fmt, ...)
    __attribute__((format(printf, 4, 5)));

static void report(int step, const char *name, result_t r, const char *fmt, ...)
{
    static const char *const word[] = { "PASS", "FAIL", "INFO", "SKIP" };
    char details[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(details, sizeof(details), fmt, ap);
    va_end(ap);
    if (step >= 0 && step < (int)(sizeof(s_results) / sizeof(s_results[0]))) {
        s_results[step] = r;
    }
    printf("BRINGUP %d %s: %s %s\n", step, name, word[r], details);
}

/* ------------------------------------------------------------------------ */
/* Drawing: straight esp_lcd, 2-pixel-aligned windows, wait for the DMA      */
/* ------------------------------------------------------------------------ */

static bool on_color_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *ev, void *ctx)
{
    (void)io; (void)ev; (void)ctx;
    BaseType_t woke = pdFALSE;
    xSemaphoreGiveFromISR(s_flush_done, &woke);
    return woke == pdTRUE;
}

/* x1, y1 inclusive, x2, y2 exclusive, as esp_lcd wants; rounded outwards to
 * even starts and even sizes, which the RM67162 needs. */
static void blit(int x1, int y1, int x2, int y2, const uint16_t *px)
{
    esp_lcd_panel_draw_bitmap(s_panel, x1, y1, x2, y2, px);
    xSemaphoreTake(s_flush_done, pdMS_TO_TICKS(500));
}

static void fill_rect(int x1, int y1, int x2, int y2, uint16_t rgb)
{
    x1 &= ~1; y1 &= ~1;
    x2 = (x2 + 1) & ~1; y2 = (y2 + 1) & ~1;
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 > W) x2 = W;
    if (y2 > H) y2 = H;
    if (x2 <= x1 || y2 <= y1) {
        return;
    }
    int w = x2 - x1;
    int rows = BAND_ROWS * W / w;
    if (rows > y2 - y1) rows = y2 - y1;
    rows &= ~1;
    if (rows < 2) rows = 2;
    uint16_t c = SWAP16(rgb);
    xSemaphoreTake(s_panel_lock, portMAX_DELAY);
    for (int i = 0; i < w * rows; i++) {
        s_band[i] = c;
    }
    for (int y = y1; y < y2; y += rows) {
        int ye = y + rows > y2 ? y2 : y + rows;
        blit(x1, y, x2, ye, s_band);
    }
    xSemaphoreGive(s_panel_lock);
}

static void fill_screen(uint16_t rgb)
{
    fill_rect(0, 0, W, H, rgb);
}

/* A 3x5 digit font, scaled. Enough to echo touch coordinates on the glass. */
static const uint8_t s_digits[10][5] = {
    { 7, 5, 5, 5, 7 }, { 2, 6, 2, 2, 7 }, { 7, 1, 7, 4, 7 }, { 7, 1, 7, 1, 7 }, { 5, 5, 7, 1, 1 },
    { 7, 4, 7, 1, 7 }, { 7, 4, 7, 5, 7 }, { 7, 1, 1, 1, 1 }, { 7, 5, 7, 5, 7 }, { 7, 5, 7, 1, 7 },
};

static void draw_number(int x, int y, int value, uint16_t fg, uint16_t bg)
{
    char text[8];
    snprintf(text, sizeof(text), "%4d", value);
    const int s = 4;                                /* scale: 12 x 20 per digit */
    for (int i = 0; text[i]; i++) {
        int ox = x + i * 4 * s;
        fill_rect(ox, y, ox + 4 * s, y + 6 * s, bg);
        if (text[i] < '0' || text[i] > '9') {
            continue;
        }
        const uint8_t *g = s_digits[text[i] - '0'];
        for (int row = 0; row < 5; row++) {
            for (int col = 0; col < 3; col++) {
                if (g[row] & (4 >> col)) {
                    fill_rect(ox + col * s, y + row * s, ox + (col + 1) * s, y + (row + 1) * s, fg);
                }
            }
        }
    }
}

static void status_square(int step, result_t r)
{
    static const uint16_t colour[] = { RGB(0, 200, 0), RGB(220, 0, 0), RGB(0, 80, 220), RGB(90, 90, 90) };
    int col = (step - 1) % 5, row = (step - 1) / 5;
    int x = 12 + col * 44, y = H - 150 + row * 44;   /* clear of the corner targets */
    fill_rect(x, y, x + 36, y + 36, colour[r]);
}

/* ------------------------------------------------------------------------ */
/* Steps                                                                     */
/* ------------------------------------------------------------------------ */

static void step1_boot_and_memory(void)
{
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    uint32_t flash_size = 0, flash_id = 0;
    esp_flash_get_size(NULL, &flash_size);
    esp_flash_read_id(NULL, &flash_id);
    size_t psram = esp_psram_is_initialized() ? esp_psram_get_size() : 0;
    esp_reset_reason_t why = esp_reset_reason();
    bool ok = chip.model == CHIP_ESP32S3 && flash_size == 16 * 1024 * 1024 &&
              psram == 8 * 1024 * 1024;
    report(1, "boot", ok ? R_PASS : R_FAIL,
           "ESP32-S3 rev v%d.%d, %d cores; flash ID 0x%06lX, %lu MB; PSRAM %u MB; IDF %s; "
           "reset reason %d; wake causes 0x%lx",
           chip.revision / 100, chip.revision % 100, chip.cores, (unsigned long)flash_id,
           (unsigned long)(flash_size >> 20), (unsigned)(psram >> 20), esp_get_idf_version(),
           (int)why, (unsigned long)esp_sleep_get_wakeup_causes());
    report(2, "flash_mode", R_INFO, "built for %s %s; the bootloader's \"SPI Mode\" line above confirms it",
#if CONFIG_ESPTOOLPY_FLASHMODE_QIO
           "QIO",
#elif CONFIG_ESPTOOLPY_FLASHMODE_DIO
           "DIO",
#else
           "other",
#endif
           CONFIG_ESPTOOLPY_FLASHFREQ);
}

static void step_memory(int step)
{
    report(step, "memory", R_INFO,
           "internal free %u (largest %u), DMA free %u (largest %u), PSRAM free %u (largest %u)",
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
           (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA),
           (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA),
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
           (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
}

static void step3_i2c_scan(void)
{
    i2c_master_bus_handle_t bus = aos_board_i2c_bus();
    if (!bus) {
        report(3, "i2c_scan", R_FAIL, "no I2C bus on %d/%d", AOS_PIN_I2C_SDA, AOS_PIN_I2C_SCL);
        return;
    }
    char found[128] = "";
    int n = 0;
    bool touch = false, imu = false, other = false;
    for (int a = 0x08; a < 0x78; a++) {
        if (i2c_master_probe(bus, a, 20) == ESP_OK) {
            n += snprintf(found + n, sizeof(found) - n, " 0x%02X", a);
            if (a == AOS_I2C_ADDR_TOUCH) touch = true;
            else if (a == AOS_I2C_ADDR_IMU) imu = true;
            else other = true;
        }
    }
    report(3, "i2c_scan", touch && imu && !other ? R_PASS : R_FAIL,
           "found:%s (expected 0x38 touch and 0x6B IMU only)", n ? found : " nothing");
}

static void step4_imu(void)
{
    i2c_master_bus_handle_t bus = aos_board_i2c_bus();
    uint8_t who = 0, rev = 0;
    i2c_master_dev_handle_t dev = NULL;
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = AOS_I2C_ADDR_IMU, .scl_speed_hz = 100000,
    };
    if (bus && i2c_master_bus_add_device(bus, &cfg, &dev) == ESP_OK) {
        uint8_t reg = 0x00;
        i2c_master_transmit_receive(dev, &reg, 1, &who, 1, 50);
        reg = 0x01;
        i2c_master_transmit_receive(dev, &reg, 1, &rev, 1, 50);
        i2c_master_bus_rm_device(dev);
    }
    float mag_sum = 0;
    int samples = 0;
    aos_imu_sample_t s = {0};
    for (int i = 0; i < 20; i++) {
        vTaskDelay(pdMS_TO_TICKS(20));
        if (aos_board_imu_read(&s) && s.valid) {
            mag_sum += sqrtf(s.ax * s.ax + s.ay * s.ay + s.az * s.az);
            samples++;
        }
    }
    float mag = samples ? mag_sum / samples : 0;
    bool ok = who == 0x05 && samples > 15 && mag > 0.8f && mag < 1.2f;
    report(4, "imu", ok ? R_PASS : R_FAIL,
           "WHO_AM_I 0x%02X (expect 0x05), revision 0x%02X, %d/20 samples, |a| %.3f g "
           "(last %.2f %.2f %.2f g, %.1f C); GPIO45 (INT1) level %d, GPIO46 (INT2) level %d, inputs only; "
           "interrupt edges are not configured in this image",
           who, rev, samples, mag, s.ax, s.ay, s.az, s.temperature,
           gpio_get_level(AOS_PIN_IMU_INT1), gpio_get_level(AOS_PIN_IMU_INT2));
}

static void step5_display(void)
{
    /* The panel is set up once; the display command shows the patterns again. */
    if (!s_band) {
        if (aos_board_display_new(&s_panel, &s_io) != ESP_OK) {
            s_panel = NULL;
            report(5, "display", R_FAIL, "panel init failed");
            return;
        }
        const esp_lcd_panel_io_callbacks_t cbs = { .on_color_trans_done = on_color_done };
        esp_lcd_panel_io_register_event_callbacks(s_io, &cbs, NULL);
        s_band = heap_caps_malloc(W * BAND_ROWS * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        if (!s_band) {
            s_panel = NULL;     /* nothing may draw without the band */
            report(5, "display", R_FAIL, "no DMA memory for a %d-row band", BAND_ROWS);
            return;
        }
    }
    fill_screen(RGB(0, 0, 0));
    aos_board_display_brightness(60);

    static const struct { const char *name; uint16_t c; } full[] = {
        { "red", RGB(255, 0, 0) }, { "green", RGB(0, 255, 0) }, { "blue", RGB(0, 0, 255) },
        { "white", RGB(255, 255, 255) }, { "black", RGB(0, 0, 0) },
    };
    int64_t t0 = esp_timer_get_time();
    for (unsigned i = 0; i < sizeof(full) / sizeof(full[0]); i++) {
        printf("BRINGUP 5 display: showing full-screen %s\n", full[i].name);
        fill_screen(full[i].c);
        vTaskDelay(pdMS_TO_TICKS(800));
    }
    int64_t per_frame = (esp_timer_get_time() - t0) / 5 - 800000;

    /* Eight vertical colour bars, then the orientation marks:
     * red square top-left, green top-right, blue bottom-left, white
     * bottom-right. On a correctly oriented portrait screen (USB-C at the
     * bottom edge as the board is held for portrait) they appear in those
     * corners. */
    static const uint16_t bars[8] = {
        RGB(255, 255, 255), RGB(255, 255, 0), RGB(0, 255, 255), RGB(0, 255, 0),
        RGB(255, 0, 255), RGB(255, 0, 0), RGB(0, 0, 255), RGB(0, 0, 0),
    };
    for (int i = 0; i < 8; i++) {
        fill_rect(i * W / 8, 0, (i + 1) * W / 8, H, bars[i]);
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
    fill_screen(RGB(0, 0, 0));
    fill_rect(0, 0, 40, 40, RGB(255, 0, 0));
    fill_rect(W - 40, 0, W, 40, RGB(0, 255, 0));
    fill_rect(0, H - 40, 40, H, RGB(0, 0, 255));
    fill_rect(W - 40, H - 40, W, H, RGB(255, 255, 255));
    /* Alignment: a 2-pixel grid every 20 px; every line must be continuous
     * and evenly spaced, with nothing doubled or shifted. */
    for (int x = 0; x < W; x += 20) fill_rect(x, 40, x + 2, H - 40, RGB(120, 120, 120));
    for (int y = 40; y < H - 40; y += 20) fill_rect(0, y, W, y + 2, RGB(120, 120, 120));
    printf("BRINGUP 5 display: brightness ramp 0 -> 100 -> 60\n");
    for (int b = 0; b <= 100; b += 5) {
        aos_board_display_brightness(b);
        vTaskDelay(pdMS_TO_TICKS(40));
    }
    aos_board_display_brightness(60);
    report(5, "display", R_INFO,
           "RM67162 %dx%d at %d MHz; full-screen fill about %lld ms. CHECK BY EYE: red, green, blue, "
           "white, black; eight bars white..black left to right; red top-left, green top-right, blue "
           "bottom-left, white bottom-right; a clean grid",
           W, H, CONFIG_AOS_BOARD_LCD_PCLK_MHZ, (long long)(per_frame > 0 ? per_frame / 1000 : 0));
    vTaskDelay(pdMS_TO_TICKS(2000));
}

static void step6_touch_init(void)
{
    if (!s_panel) {
        report(6, "touch", R_SKIP, "no display");
        return;
    }
    if (aos_board_touch_new(&s_touch) != ESP_OK) {
        report(6, "touch", R_FAIL, "FT3168 did not initialise at 0x%02X", AOS_I2C_ADDR_TOUCH);
        return;
    }
    report(6, "touch", R_INFO, "FT3168 ready; touch the five targets: the console logs each "
           "point as \"BRINGUP touch x y\" (corners should read about 0/239 and 0/535)");
}

static void step7_battery_adc(void)
{
    int n = 0, min_mv = 1 << 30, max_mv = 0, sum_mv = 0, raw_sum = 0, pin_sum = 0;
    bool cal = false;
    for (int i = 0; i < 16; i++) {
        aos_board_vbat_t v;
        if (aos_board_vbat_read(&v) && v.valid) {
            n++;
            sum_mv += v.vbat_mv;
            raw_sum += v.raw;
            pin_sum += v.pin_mv;
            if (v.vbat_mv < min_mv) min_mv = v.vbat_mv;
            if (v.vbat_mv > max_mv) max_mv = v.vbat_mv;
            cal = v.calibrated;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (!n) {
        report(7, "battery_adc", R_FAIL, "no ADC reading on GPIO1");
        return;
    }
    report(7, "battery_adc", R_INFO,
           "%d readings of 32 samples: raw %d, pin %d mV, scaled %d mV (min %d, max %d), %s; "
           "battery %s. With no battery this is the charger's output, NOT a battery voltage",
           n, raw_sum / n, pin_sum / n, sum_mv / n, min_mv, max_mv,
           cal ? "eFuse curve-fitting calibration" : "UNCALIBRATED",
           aos_board_battery_fitted() ? "declared fitted" : "not fitted");
}

/* ------------------------------------------------------------------------ */
/* The card                                                                  */
/*                                                                           */
/* At boot: mounted (never formatted) and described, nothing written. The    */
/* write tests run only when asked on the console (sdtest, stress), and only */
/* ever on one dedicated file, created new: an existing file of that name is */
/* never opened for writing, truncated or deleted, unless it carries this    */
/* image's own header (sdclean).                                             */
/* ------------------------------------------------------------------------ */

#define TEST_NAME       "PKOS_BRINGUP.TMP"
#define TEST_FILE       AOS_BOARD_SD_MOUNT_POINT "/" TEST_NAME
#define TEST_BYTES      (4 * 1024 * 1024)
#define TEST_CHUNK      (32 * 1024)
#define TEST_MAGIC      "PKOS-BRINGUP-TMP"              /* 16 bytes, at offset 0 */
#define TEST_HEADER     32                              /* magic + seed + zeros  */
#define TEST_MARGIN     (8u * 1024 * 1024)              /* free space left over  */

static bool s_sd_mounted;

static uint32_t xorshift(uint32_t *s)
{
    uint32_t x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}

static bool test_file_exists(void)
{
    struct stat st;
    return stat(TEST_FILE, &st) == 0;
}

/* Writes the header and TEST_BYTES of a seeded pattern into a file it creates
 * itself (O_EXCL), reads it back, compares and checks a CRC32, then deletes
 * it. Never touches a file it did not create. */
static bool sd_integrity(uint32_t seed, double *write_mbs, double *read_mbs, char *why, size_t why_len)
{
    uint8_t *buf = heap_caps_malloc(TEST_CHUNK, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    uint8_t *chk = heap_caps_malloc(TEST_CHUNK, MALLOC_CAP_INTERNAL);
    bool ok = false, created = false;
    FILE *f = NULL;
    uint64_t total = 0, free_bytes = 0;

    if (!buf || !chk) {
        snprintf(why, why_len, "no memory");
        goto out;
    }
    if (esp_vfs_fat_info(AOS_BOARD_SD_MOUNT_POINT, &total, &free_bytes) != ESP_OK ||
        free_bytes < (uint64_t)TEST_BYTES + TEST_MARGIN) {
        snprintf(why, why_len, "not enough free space (%llu MB free, %u MB needed)",
                 (unsigned long long)(free_bytes >> 20), (unsigned)((TEST_BYTES + TEST_MARGIN) >> 20));
        goto out;
    }
    int fd = open(TEST_FILE, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd < 0) {
        snprintf(why, why_len, errno == EEXIST
                 ? "%s already exists and was NOT touched (type sdclean if it is a leftover of this test)"
                 : "cannot create %s", TEST_NAME);
        goto out;
    }
    created = true;
    f = fdopen(fd, "wb");
    if (!f) {
        close(fd);
        snprintf(why, why_len, "cannot open the new file");
        goto out;
    }

    uint8_t header[TEST_HEADER] = {0};
    memcpy(header, TEST_MAGIC, 16);
    memcpy(header + 16, &seed, sizeof(seed));
    uint32_t s = seed, crc_w = 0;
    int64_t t0 = esp_timer_get_time();
    if (fwrite(header, 1, sizeof(header), f) != sizeof(header)) {
        snprintf(why, why_len, "header write failed");
        goto out;
    }
    for (int done = 0; done < TEST_BYTES; done += TEST_CHUNK) {
        for (int i = 0; i < TEST_CHUNK; i += 4) {
            uint32_t v = xorshift(&s);
            memcpy(buf + i, &v, 4);
        }
        crc_w = esp_rom_crc32_le(crc_w, buf, TEST_CHUNK);
        if (fwrite(buf, 1, TEST_CHUNK, f) != TEST_CHUNK) {
            snprintf(why, why_len, "write failed at %d", done);
            goto out;
        }
    }
    fflush(f);
    fsync(fileno(f));
    fclose(f);
    f = NULL;
    int64_t t1 = esp_timer_get_time();

    f = fopen(TEST_FILE, "rb");
    if (!f || fread(header, 1, sizeof(header), f) != sizeof(header) || memcmp(header, TEST_MAGIC, 16) != 0) {
        snprintf(why, why_len, "cannot read the header back");
        goto out;
    }
    s = seed;
    uint32_t crc_r = 0;
    for (int done = 0; done < TEST_BYTES; done += TEST_CHUNK) {
        if (fread(chk, 1, TEST_CHUNK, f) != TEST_CHUNK) {
            snprintf(why, why_len, "read failed at %d", done);
            goto out;
        }
        for (int i = 0; i < TEST_CHUNK; i += 4) {
            uint32_t v = xorshift(&s);
            if (memcmp(chk + i, &v, 4) != 0) {
                snprintf(why, why_len, "data mismatch at byte %d", done + i);
                goto out;
            }
        }
        crc_r = esp_rom_crc32_le(crc_r, chk, TEST_CHUNK);
    }
    int64_t t2 = esp_timer_get_time();
    if (crc_r != crc_w) {
        snprintf(why, why_len, "CRC32 0x%08lX written, 0x%08lX read", (unsigned long)crc_w, (unsigned long)crc_r);
        goto out;
    }
    *write_mbs = (double)TEST_BYTES / (double)(t1 - t0);
    *read_mbs  = (double)TEST_BYTES / (double)(t2 - t1);
    snprintf(why, why_len, "CRC32 0x%08lX", (unsigned long)crc_w);
    ok = true;
out:
    if (f) {
        fclose(f);
    }
    if (created) {
        unlink(TEST_FILE);          /* only the file this call created */
    }
    free(buf);
    free(chk);
    return ok;
}

/* Step 8 at boot, and the sdmount command: mount (never format), describe. */
static void sd_mount_and_describe(void)
{
    if (!s_sd_mounted) {
        esp_err_t e = aos_board_sd_mount();
        if (e != ESP_OK) {
            bool absent = e == ESP_ERR_TIMEOUT || e == ESP_ERR_NOT_FOUND || e == ESP_ERR_INVALID_RESPONSE;
            report(8, "sd", absent ? R_SKIP : R_FAIL,
                   "%s (%s). Nothing was formatted or written. Insert an expendable FAT32/exFAT card "
                   "and type sdmount",
                   absent ? "no card answered" : "the card did not mount", esp_err_to_name(e));
            return;
        }
        s_sd_mounted = true;
    }
    sdmmc_card_t *card = aos_board_sd_card();
    printf("BRINGUP 8 sd: card info follows\n");
    sdmmc_card_print_info(stdout, card);
    uint64_t total = 0, free_bytes = 0;
    esp_vfs_fat_info(AOS_BOARD_SD_MOUNT_POINT, &total, &free_bytes);
    report(8, "sd", R_PASS,
           "mounted, nothing written: SDMMC 1-bit CLK %d CMD %d D0 %d at %d kHz; %llu MB, %llu MB free; "
           "%s The write test needs the command sdtest",
           AOS_PIN_SD_CLK, AOS_PIN_SD_CMD, AOS_PIN_SD_D0, card->real_freq_khz,
           (unsigned long long)(total >> 20), (unsigned long long)(free_bytes >> 20),
           test_file_exists() ? "A " TEST_NAME " from an earlier run is present (sdclean removes it)." : "");
}

static void cmd_sdtest(void)
{
    if (!s_sd_mounted) {
        report(8, "sd_write", R_SKIP, "no card mounted (sdmount)");
        return;
    }
    printf("BRINGUP 8 sd_write: writing %d MB to the new file %s, then reading it back\n",
           TEST_BYTES >> 20, TEST_NAME);
    double w = 0, r = 0;
    char why[160];
    bool ok = sd_integrity(0x1234567u, &w, &r, why, sizeof(why));
    report(8, "sd_write", ok ? R_PASS : R_FAIL,
           "%d MB temporary file: %s; write %.2f MB/s, read %.2f MB/s; %s",
           TEST_BYTES >> 20, why, w, r, ok ? "the file was deleted" : "see the reason");
}

/* sdclean: deletes PKOS_BRINGUP.TMP only if it starts with this image's header. */
static void cmd_sdclean(void)
{
    if (!s_sd_mounted) {
        printf("BRINGUP sdclean: no card mounted\n");
        return;
    }
    FILE *f = fopen(TEST_FILE, "rb");
    if (!f) {
        printf("BRINGUP sdclean: no %s on the card; nothing to do\n", TEST_NAME);
        return;
    }
    char magic[16] = {0};
    bool ours = fread(magic, 1, sizeof(magic), f) == sizeof(magic) && memcmp(magic, TEST_MAGIC, 16) == 0;
    fclose(f);
    if (!ours) {
        printf("BRINGUP sdclean: %s does NOT carry the test header; it was left alone\n", TEST_NAME);
        return;
    }
    printf("BRINGUP sdclean: %s was a leftover of this test: %s\n", TEST_NAME,
           unlink(TEST_FILE) == 0 ? "deleted" : "could not be deleted");
}

/* Display and card at the same time: a full-screen animation in one task,
 * integrity passes on the card in this one. */
static volatile bool s_anim_run;
static volatile uint32_t s_anim_frames;

static void anim_task(void *arg)
{
    (void)arg;
    int phase = 0;
    while (s_anim_run) {
        for (int y = 0; y < H && s_anim_run; y += BAND_ROWS) {
            uint16_t c = SWAP16(RGB((y + phase) & 0xFF, (phase * 3) & 0xFF, (255 - y / 2) & 0xFF));
            xSemaphoreTake(s_panel_lock, portMAX_DELAY);
            for (int i = 0; i < W * BAND_ROWS; i++) s_band[i] = c;
            blit(0, y, W, y + BAND_ROWS > H ? H : y + BAND_ROWS, s_band);
            xSemaphoreGive(s_panel_lock);
        }
        phase += 8;
        s_anim_frames++;
    }
    vTaskDelete(NULL);
}

static bool key_pressed(void)
{
    uint8_t c;
    return usb_serial_jtag_read_bytes(&c, 1, 0) > 0;
}

/* stress [N | Nm]: N passes (default 3), or N minutes; any key stops it. */
static void cmd_stress(const char *arg)
{
    if (!s_panel || !s_sd_mounted) {
        report(9, "display_sd", R_SKIP, "needs both the display and a mounted card");
        return;
    }
    int n = arg && *arg ? atoi(arg) : 3;
    bool minutes = arg && strchr(arg, 'm');
    if (n < 1 || (minutes ? n > 120 : n > 1000)) {
        printf("BRINGUP stress: 1-1000 passes, or 1m-120m\n");
        return;
    }
    int64_t t0 = esp_timer_get_time();
    int64_t until = minutes ? t0 + (int64_t)n * 60 * 1000000 : 0;
    printf("BRINGUP 9 display_sd: %s of %d MB card integrity passes while the screen redraws; "
           "any key stops it\n", minutes ? "minutes" : "a count", TEST_BYTES >> 20);
    s_anim_run = true;
    s_anim_frames = 0;
    xTaskCreatePinnedToCore(anim_task, "anim", 4096, NULL, 5, NULL, 1);
    bool ok = true, stopped = false;
    char why[160] = "";
    double w = 0, r = 0;
    uint32_t pass = 0;
    while (ok) {
        if (minutes ? esp_timer_get_time() >= until : (int)pass >= n) {
            break;
        }
        if (key_pressed()) {
            stopped = true;
            break;
        }
        ok = sd_integrity(0xC0FFEEu + pass, &w, &r, why, sizeof(why));
        pass++;
        if (pass % 10 == 0) {
            printf("BRINGUP 9 display_sd: %lu passes so far, last %s\n", (unsigned long)pass, why);
        }
    }
    s_anim_run = false;
    vTaskDelay(pdMS_TO_TICKS(200));
    double secs = (double)(esp_timer_get_time() - t0) / 1e6;
    report(9, "display_sd", ok ? R_PASS : R_FAIL,
           "%lu x %d MB written, read and compared while the screen redrew%s: %s; %lu frames in %.1f s "
           "(%.1f fps); last pass write %.2f MB/s, read %.2f MB/s. CHECK BY EYE: no corruption",
           (unsigned long)pass, TEST_BYTES >> 20, stopped ? " (stopped by a key)" : "", why,
           (unsigned long)s_anim_frames, secs, secs > 0 ? s_anim_frames / secs : 0, w, r);
}

/* ------------------------------------------------------------------------ */
/* Touch echo, the console and the idle loop                                 */
/* ------------------------------------------------------------------------ */

static const int s_targets[5][2] = {
    { 12, 12 }, { W - 13, 12 }, { W / 2, H / 2 }, { 12, H - 13 }, { W - 13, H - 13 },
};

static void draw_targets(void)
{
    fill_screen(RGB(0, 0, 0));
    for (int i = 0; i < 5; i++) {
        int x = s_targets[i][0], y = s_targets[i][1];
        fill_rect(x - 12, y - 1, x + 12, y + 1, RGB(255, 255, 0));
        fill_rect(x - 1, y - 12, x + 1, y + 12, RGB(255, 255, 0));
    }
    for (int step = 1; step <= 10; step++) {
        status_square(step, s_results[step]);
    }
}

static void deep_sleep_now(void)
{
    printf("BRINGUP 10 deep_sleep: entering deep sleep; press BOOT to wake. Measure the USB current now.\n");
    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(100));
    aos_board_display_sleep();
    aos_board_imu_power_down();
    rtc_gpio_pullup_en(AOS_PIN_BOOT_BUTTON);
    rtc_gpio_pulldown_dis(AOS_PIN_BOOT_BUTTON);
    esp_sleep_enable_ext1_wakeup_io(1ULL << AOS_PIN_BOOT_BUTTON, ESP_EXT1_WAKEUP_ANY_LOW);
    esp_deep_sleep_start();
}

static void summary(void)
{
    int pass = 0, fail = 0;
    for (int i = 1; i <= 10; i++) {
        pass += s_results[i] == R_PASS;
        fail += s_results[i] == R_FAIL;
    }
    printf("BRINGUP summary: %d PASS, %d FAIL; steps 2, 5, 6, 7, 10 need the owner's eyes or meter; "
           "the card write tests run only on command (help)\n", pass, fail);
}

static void help(void)
{
    printf("BRINGUP commands (type, then Enter):\n"
           "  help        this list\n"
           "  status      the summary, the memory and a live reading\n"
           "  display     the display patterns again\n"
           "  sdmount     mount the card (after inserting one); never formats, writes nothing\n"
           "  sdtest      WRITES one new %d MB file " TEST_NAME ", reads it back, compares, deletes it\n"
           "  stress [N]  display + card together: N sdtest passes (default 3), or Nm for N minutes; any key stops\n"
           "  sdclean     deletes " TEST_NAME " only if it carries this test's header\n"
           "  sleep       deep sleep now; BOOT wakes it (also: hold BOOT for 3 s)\n"
           "  tstat [reset]  touch counters        tregs   touch registers (read-only)\n"
           "  tpoll N     touch poll period, ms     tclk N  touch I2C clock, kHz\n"
           "  tmoves on|off  log touch moves\n"
           "  tinit ws|drv   reset panel and touch (GPIO17), then write the touch\n"
           "              registers: ws = 0x00 only (Waveshare), drv = the driver's nine\n",
           TEST_BYTES >> 20);
}

/* ------------------------------------------------------------------------ */
/* Touch diagnostics (Phase 4.2c touch investigation)                        */
/* ------------------------------------------------------------------------ */
/*
 * The idle loop reads the FT3168 itself, with the read sequence of both the
 * esp_lcd_touch_ft5x06 driver and Waveshare's factory code: one byte at 0x02
 * (TD_STATUS), then, when it is 1..5, 6 bytes per point from 0x03. It logs
 * what the driver hides:
 *
 *   TOUCH down|move|up ...   every press, coordinate change and release, with
 *                            the time (ms since boot), the raw 0x02 byte, the
 *                            event and id bits of 0x03 and 0x05, and the INT
 *                            line (GPIO41) with its edges since the last line
 *   TOUCH err ...            every failed transaction: register, esp_err_t,
 *                            duration, INT, and one immediate retry (logged
 *                            only: its result is not used)
 *   TOUCH raw ...            a non-zero 0x02 outside 1..5, which the driver
 *                            drops and Waveshare's code would take as a touch
 *
 * A failed read is not taken as a release: the state is kept for up to
 * TD_HOLD_ERRORS failures in a row, then released and logged as forced. The
 * old loop took every failed read as "no finger".
 *
 * Commands: tstat, tregs (read-only), tpoll N, tclk N, tmoves on|off and
 * tinit ws|drv. Only tinit writes: it resets the panel and the touch
 * controller together (GPIO17), then writes the touch controller's runtime
 * registers. "drv" writes the nine values the driver writes at every boot;
 * "ws" writes only 0x00 = 0, as Waveshare's factory code does.
 */
#define TD_HOLD_ERRORS 3

static i2c_master_dev_handle_t s_tdev;
static int      s_td_clk_khz = 400;             /* AOS_I2C_HZ, as the driver */
static int      s_td_poll_ms = 30;              /* the old loop's period */
static bool     s_td_moves = true;
static bool     s_td_down;
static int      s_td_err_run;
static int64_t  s_td_down_us;
static uint32_t s_td_samples;
static uint16_t s_td_x, s_td_y;
static volatile uint32_t s_td_int_falls, s_td_int_rises;
static uint32_t s_td_int_seen;
static struct {
    uint32_t polls, errs, err02, err03, retry_ok, downs, ups, forced_up, held, rejected;
} s_td;

static void IRAM_ATTR td_int_isr(void *arg)
{
    (void)arg;
    if (gpio_get_level(AOS_PIN_TOUCH_INT)) {
        s_td_int_rises++;
    } else {
        s_td_int_falls++;
    }
}

static bool td_dev_open(void)
{
    if (s_tdev) {
        i2c_master_bus_rm_device(s_tdev);
        s_tdev = NULL;
    }
    i2c_master_bus_handle_t bus = aos_board_i2c_bus();
    if (!bus) {
        return false;
    }
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address  = AOS_I2C_ADDR_TOUCH,
        .scl_speed_hz    = (uint32_t)s_td_clk_khz * 1000,
    };
    return i2c_master_bus_add_device(bus, &cfg, &s_tdev) == ESP_OK;
}

static void td_start(void)
{
    if (!td_dev_open()) {
        printf("TOUCH diag: could not add the I2C device; touch echo off\n");
        return;
    }
    /* Count INT edges: the driver configured the pin as an input with a
     * falling-edge interrupt type but registered no handler. */
    esp_err_t e = gpio_install_isr_service(0);
    if (e == ESP_OK || e == ESP_ERR_INVALID_STATE) {
        gpio_set_intr_type(AOS_PIN_TOUCH_INT, GPIO_INTR_ANYEDGE);
        gpio_isr_handler_add(AOS_PIN_TOUCH_INT, td_int_isr, NULL);
        gpio_intr_enable(AOS_PIN_TOUCH_INT);
    }
    printf("TOUCH diag: own reader at %d kHz, poll %d ms, INT on GPIO%d now %d; "
           "a failed read is held for up to %d polls, not taken as a release\n",
           s_td_clk_khz, s_td_poll_ms, AOS_PIN_TOUCH_INT, gpio_get_level(AOS_PIN_TOUCH_INT),
           TD_HOLD_ERRORS);
}

/* The same transaction as the driver's: write the register, repeated start,
 * read. No timeout, as the driver (esp_lcd's default is to wait forever; the
 * controller's SCL timeout still ends a stuck transfer). */
static esp_err_t td_read(uint8_t reg, uint8_t *buf, size_t len, int64_t *us)
{
    int64_t t = esp_timer_get_time();
    esp_err_t e = i2c_master_transmit_receive(s_tdev, &reg, 1, buf, len, -1);
    if (us) {
        *us = esp_timer_get_time() - t;
    }
    return e;
}

static uint32_t td_int_delta(void)
{
    uint32_t f = s_td_int_falls, d = f - s_td_int_seen;
    s_td_int_seen = f;
    return d;
}

static void td_release(int64_t now, const char *why)
{
    s_td_down = false;
    s_td.ups++;
    printf("TOUCH up t=%lld dur=%lld samples=%lu last=%u,%u int=%d intf=+%lu%s\n",
           now / 1000, (now - s_td_down_us) / 1000, (unsigned long)s_td_samples, s_td_x, s_td_y,
           gpio_get_level(AOS_PIN_TOUCH_INT), (unsigned long)td_int_delta(), why);
}

static void td_failed(uint8_t reg, esp_err_t e, int64_t us, int64_t now)
{
    s_td.errs++;
    if (reg == 0x02) s_td.err02++; else s_td.err03++;
    uint8_t b[1];
    int64_t us2 = 0;
    esp_err_t e2 = td_read(0x02, b, 1, &us2);
    if (e2 == ESP_OK) s_td.retry_ok++;
    printf("TOUCH err t=%lld reg=0x%02X code=0x%x %s us=%lld int=%d intf=+%lu down=%d | "
           "retry 0x02: 0x%x %s us=%lld val=0x%02X\n",
           now / 1000, reg, e, esp_err_to_name(e), us, gpio_get_level(AOS_PIN_TOUCH_INT),
           (unsigned long)td_int_delta(), s_td_down, e2, esp_err_to_name(e2), us2,
           e2 == ESP_OK ? b[0] : 0);
    if (s_td_down) {
        if (++s_td_err_run > TD_HOLD_ERRORS) {
            s_td.forced_up++;
            td_release(now, " (forced: read failed too often)");
        } else {
            s_td.held++;
        }
    }
}

static void td_poll(void)
{
    if (!s_tdev) {
        return;
    }
    int64_t now = esp_timer_get_time(), us = 0;
    uint8_t st = 0, d[30];
    s_td.polls++;
    esp_err_t e = td_read(0x02, &st, 1, &us);
    if (e != ESP_OK) {
        td_failed(0x02, e, us, now);
        return;
    }
    if (st == 0 || st > 5) {
        if (st > 5) {
            s_td.rejected++;
            printf("TOUCH raw t=%lld 0x02=0x%02X: outside 1..5; the driver drops it, "
                   "Waveshare's code would take it as a touch\n", now / 1000, st);
        }
        s_td_err_run = 0;
        if (s_td_down) {
            td_release(now, "");
        }
        return;
    }
    e = td_read(0x03, d, 6 * st, &us);
    if (e != ESP_OK) {
        td_failed(0x03, e, us, now);
        return;
    }
    s_td_err_run = 0;
    uint16_t x = (uint16_t)(((d[0] & 0x0F) << 8) | d[1]);
    uint16_t y = (uint16_t)(((d[2] & 0x0F) << 8) | d[3]);
    int ev = d[0] >> 6, id = d[2] >> 4;
    if (!s_td_down) {
        s_td_down = true;
        s_td_down_us = now;
        s_td_samples = 1;
        s_td.downs++;
        printf("TOUCH down t=%lld x=%u y=%u st=0x%02X ev=%d id=%d int=%d intf=+%lu\n",
               now / 1000, x, y, st, ev, id, gpio_get_level(AOS_PIN_TOUCH_INT),
               (unsigned long)td_int_delta());
        printf("BRINGUP touch %u %u\n", x, y);
        draw_number(W / 2 - 64, H / 2 + 40, x, RGB(255, 255, 255), RGB(0, 0, 0));
        draw_number(W / 2 - 64, H / 2 + 70, y, RGB(255, 255, 255), RGB(0, 0, 0));
        fill_rect(x - 3, y - 3, x + 3, y + 3, RGB(0, 255, 255));
    } else {
        s_td_samples++;
        if (s_td_moves && (x != s_td_x || y != s_td_y)) {
            printf("TOUCH move t=%lld x=%u y=%u st=0x%02X ev=%d\n", now / 1000, x, y, st, ev);
        }
    }
    s_td_x = x;
    s_td_y = y;
}

static void td_stat(bool reset)
{
    printf("TOUCH stat: polls %lu, failed %lu (0x02 %lu, 0x03 %lu; immediate retry ok %lu), "
           "downs %lu, ups %lu (forced %lu), held over a failure %lu, 0x02 outside 1..5 %lu; "
           "INT falls %lu rises %lu; poll %d ms, %d kHz\n",
           (unsigned long)s_td.polls, (unsigned long)s_td.errs, (unsigned long)s_td.err02,
           (unsigned long)s_td.err03, (unsigned long)s_td.retry_ok, (unsigned long)s_td.downs,
           (unsigned long)s_td.ups, (unsigned long)s_td.forced_up, (unsigned long)s_td.held,
           (unsigned long)s_td.rejected, (unsigned long)s_td_int_falls,
           (unsigned long)s_td_int_rises, s_td_poll_ms, s_td_clk_khz);
    if (reset) {
        memset(&s_td, 0, sizeof(s_td));
    }
}

/* Read-only: one byte at a time, as the factory code reads. */
static void td_regs(void)
{
    static const uint8_t regs[] = {
        0x00, 0x01, 0x02, 0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89,
        0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAF,
    };
    printf("TOUCH regs (read-only):");
    for (size_t i = 0; i < sizeof(regs); i++) {
        uint8_t v = 0;
        esp_err_t e = s_tdev ? td_read(regs[i], &v, 1, NULL) : ESP_ERR_INVALID_STATE;
        if (e == ESP_OK) {
            printf(" %02X=%02X", regs[i], v);
        } else {
            printf(" %02X=err(0x%x)", regs[i], e);
        }
    }
    printf("\n");
}

/* Writes the touch controller's runtime registers after a reset of the panel
 * and the controller (they share GPIO17). Nothing else is written. */
static void td_init(const char *how)
{
    static const uint8_t drv[][2] = {   /* esp_lcd_touch_ft5x06 1.1.1, touch_ft5x06_init() */
        { 0x80, 70 }, { 0x81, 60 }, { 0x82, 16 }, { 0x83, 60 }, { 0x84, 10 },
        { 0x85, 20 }, { 0x87, 2 }, { 0x88, 12 }, { 0x89, 40 },
    };
    bool ws = how && !strcmp(how, "ws");
    if (!how || (!ws && strcmp(how, "drv"))) {
        printf("TOUCH tinit: ws or drv\n");
        return;
    }
    if (!s_panel || !s_tdev) {
        printf("TOUCH tinit: no panel or no touch device\n");
        return;
    }
    if (s_td_down) {
        td_release(esp_timer_get_time(), " (tinit)");
    }
    xSemaphoreTake(s_panel_lock, portMAX_DELAY);
    aos_board_panel_hw_reset();
    xSemaphoreGive(s_panel_lock);
    aos_board_display_brightness(60);
    vTaskDelay(pdMS_TO_TICKS(300));     /* the FT3168 answers a few hundred ms after reset */
    printf("TOUCH tinit %s: panel and touch reset through GPIO17;", how);
    if (ws) {
        uint8_t w[2] = { 0x00, 0x00 };
        esp_err_t e = i2c_master_transmit(s_tdev, w, 2, -1);
        printf(" 00<-00 %s", esp_err_to_name(e));
    } else {
        for (size_t i = 0; i < sizeof(drv) / sizeof(drv[0]); i++) {
            esp_err_t e = i2c_master_transmit(s_tdev, drv[i], 2, -1);
            printf(" %02X<-%u %s", drv[i][0], drv[i][1], esp_err_to_name(e));
        }
    }
    printf("\n");
    td_stat(true);
    td_regs();
}

static void live_line(void)
{
    aos_imu_sample_t s;
    aos_board_vbat_t v;
    bool imu = aos_board_imu_read(&s) && s.valid;
    bool adc = aos_board_vbat_read(&v) && v.valid;
    printf("BRINGUP live: imu %s %.2f %.2f %.2f g; battery pin %d mV, scaled %d mV; usb host %s\n",
           imu ? "ok" : "--", imu ? s.ax : 0, imu ? s.ay : 0, imu ? s.az : 0,
           adc ? v.pin_mv : -1, adc ? v.vbat_mv : -1,
           usb_serial_jtag_is_connected() ? "yes" : "no");
    if (s_tdev) {
        td_stat(false);
    }
}

static void run_command(char *line)
{
    char *arg = strchr(line, ' ');
    if (arg) {
        *arg++ = 0;
        while (*arg == ' ') arg++;
    }
    if (!strcmp(line, "help")) {
        help();
    } else if (!strcmp(line, "status")) {
        summary();
        step_memory(11);
        live_line();
    } else if (!strcmp(line, "display")) {
        if (s_panel) step5_display(); else printf("BRINGUP display: no panel\n");
    } else if (!strcmp(line, "sdmount")) {
        sd_mount_and_describe();
    } else if (!strcmp(line, "sdtest")) {
        cmd_sdtest();
    } else if (!strcmp(line, "stress")) {
        cmd_stress(arg);
    } else if (!strcmp(line, "sdclean")) {
        cmd_sdclean();
    } else if (!strcmp(line, "sleep")) {
        deep_sleep_now();
    } else if (!strcmp(line, "tstat")) {
        td_stat(arg && !strcmp(arg, "reset"));
        return;
    } else if (!strcmp(line, "tregs")) {
        td_regs();
        return;
    } else if (!strcmp(line, "tpoll")) {
        int v = arg ? atoi(arg) : 0;
        if (v >= 10 && v <= 200) s_td_poll_ms = v;
        printf("TOUCH poll %d ms (10..200; the tick is 10 ms)\n", s_td_poll_ms);
        return;
    } else if (!strcmp(line, "tclk")) {
        int v = arg ? atoi(arg) : 0;
        if (v >= 100 && v <= 400) {
            s_td_clk_khz = v;
            td_dev_open();
        }
        printf("TOUCH I2C %d kHz (100..400)\n", s_td_clk_khz);
        return;
    } else if (!strcmp(line, "tmoves")) {
        s_td_moves = !(arg && !strcmp(arg, "off"));
        printf("TOUCH moves %s\n", s_td_moves ? "logged" : "not logged");
        return;
    } else if (!strcmp(line, "tinit")) {
        td_init(arg);
    } else if (line[0]) {
        printf("BRINGUP: unknown command '%s' (help)\n", line);
        return;
    } else {
        return;
    }
    if (s_panel) {
        draw_targets();
    }
}

/* The console's input: the USB-Serial-JTAG driver, with the console's output
 * moved onto it too (the two must not share the port's FIFO otherwise). */
static bool console_input_start(void)
{
    usb_serial_jtag_driver_config_t cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    if (usb_serial_jtag_driver_install(&cfg) != ESP_OK) {
        return false;
    }
    usb_serial_jtag_vfs_use_driver();
    return true;
}

static void console_poll(void)
{
    static char line[48];
    static size_t len;
    uint8_t c;
    while (usb_serial_jtag_read_bytes(&c, 1, 0) > 0) {
        if (c == '\r' || c == '\n') {
            if (len) {
                line[len] = 0;
                printf("\n");
                len = 0;
                run_command(line);
            }
        } else if ((c == 8 || c == 127) && len) {
            len--;
            printf("\b \b");
        } else if (c >= ' ' && c < 127 && len + 1 < sizeof(line)) {
            line[len++] = (char)c;
            putchar(c);
        }
        fflush(stdout);
    }
}

void app_main(void)
{
    aos_board_gpio_safe_init();
    ESP_LOGI(TAG, "safe GPIO state applied before any driver");
    printf("\nBRINGUP start: PocketOS bring-up image for the %s\n", AOS_BOARD_NAME);
    s_flush_done = xSemaphoreCreateBinary();
    s_panel_lock = xSemaphoreCreateMutex();

    step1_boot_and_memory();
    aos_board_init();               /* I2C bus, IMU, battery ADC */
    bool console_in = console_input_start();
    report(0, "usb_console", R_PASS, "this line arrived over USB-Serial-JTAG; host seen: %s; commands %s",
           usb_serial_jtag_is_connected() ? "yes" : "no", console_in ? "enabled" : "UNAVAILABLE");
    step3_i2c_scan();
    step4_imu();
    step5_display();
    step6_touch_init();
    step7_battery_adc();
    sd_mount_and_describe();        /* read-only: never formats, writes nothing */
    report(9, "display_sd", R_SKIP, "not run at boot: it writes to the card. Type stress");
    step_memory(11);
    report(10, "deep_sleep", R_INFO, "hold BOOT for 3 s, or type sleep (BOOT wakes it)");
    summary();
    help();

    if (s_panel) {
        draw_targets();
    }
    if (s_touch) {
        td_start();     /* the instrumented reader replaces the driver's read */
    }
    int64_t last_print = 0, boot_down_since = 0;
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(s_td_poll_ms));
        int64_t now = esp_timer_get_time();

        if (console_in) {
            console_poll();
        }

        td_poll();

        if (now - last_print > 10000000) {
            last_print = now;
            live_line();
        }

        if (gpio_get_level(AOS_PIN_BOOT_BUTTON) == 0) {
            if (!boot_down_since) {
                boot_down_since = now;
            } else if (now - boot_down_since > 3000000) {
                deep_sleep_now();
            }
        } else {
            boot_down_since = 0;
        }
    }
}
