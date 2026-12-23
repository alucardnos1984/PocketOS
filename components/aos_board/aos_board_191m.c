/*
 * PocketOS - Board layer for the Waveshare ESP32-S3-Touch-AMOLED-1.91-M V2.
 *
 * Replaces the inherited 1.8" layer (AXP2101 PMU, PCF85063A RTC, TCA9554
 * expander), none of which exists on this board. The aos_board.h API keeps
 * its names and meaning; what the hardware cannot do is answered honestly:
 * "not present", ESP_ERR_NOT_SUPPORTED, NAN.
 *
 * Battery: there is no fuel gauge and no charger control. The cell's
 * voltage reaches GPIO1 through a 100k/100k divider; that is all the
 * firmware can know. The board cannot tell whether a cell is connected
 * (with USB only, the pin reads the charger's output), so the build says
 * so: CONFIG_AOS_BOARD_BATTERY_FITTED. Until it is set, nothing ever acts
 * on the voltage. See docs/PHASE42-BOARD-SUPPORT-PLAN.md, 4.5 to 4.7.
 */
#include "aos_board.h"
#include "aos_board_hw.h"
#include "aos_board_pins.h"

#include "esp_log.h"
#include "esp_check.h"
#include "esp_sleep.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "driver/usb_serial_jtag.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include <math.h>
#include <string.h>

static const char *TAG = "aos_board";

/* defined in qmi8658.c */
bool aos_imu_start(i2c_master_bus_handle_t bus);

/* The outputs this file drives, checked against the forbidden pins. */
AOS_PIN_ASSERT_USABLE_OUTPUT(17);   /* AOS_PIN_LCD_TP_RESET */
AOS_PIN_ASSERT_USABLE_OUTPUT(6);    /* AOS_PIN_LCD_CS       */
_Static_assert(AOS_PIN_LCD_TP_RESET == 17 && AOS_PIN_LCD_CS == 6,
               "update the assertions above with the pin map");

/* --------------------------------------------------------------------------
 * Safe GPIO initialisation
 * -------------------------------------------------------------------------- */
static bool s_gpio_safe;

void aos_board_gpio_safe_init(void)
{
    if (s_gpio_safe) {
        return;
    }
    /* BOOT button: input with pull-up (it also has an external one). */
    gpio_config_t in_pu = {
        .pin_bit_mask = (1ULL << AOS_PIN_BOOT_BUTTON) | (1ULL << AOS_PIN_TOUCH_INT),
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    gpio_config(&in_pu);

    /* The IMU's interrupt lines are strapping pins: inputs, NEVER outputs.
     * INT1 (GPIO45) gets no pull: the QMI8658 drives it push-pull. INT2
     * (GPIO46, unused) keeps the weak pull-down it has from reset, so it is
     * never left floating; gpio_config() would otherwise switch it off. */
    gpio_config_t in_float = {
        .pin_bit_mask = 1ULL << AOS_PIN_IMU_INT1,
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    gpio_config(&in_float);
    gpio_config_t in_pd = in_float;
    in_pd.pin_bit_mask = 1ULL << AOS_PIN_IMU_INT2;
    in_pd.pull_down_en = GPIO_PULLDOWN_ENABLE;
    gpio_config(&in_pd);

    /* Battery divider: no pull of any kind, it would bias the reading. The
     * ADC driver puts the pad in analog mode when the channel is set up. */
    gpio_reset_pin(AOS_PIN_VBAT_ADC);
    gpio_set_pull_mode(AOS_PIN_VBAT_ADC, GPIO_FLOATING);
    gpio_set_direction(AOS_PIN_VBAT_ADC, GPIO_MODE_DISABLE);

    /* Panel chip select high before the SPI bus exists: no stray command. */
    gpio_set_level(AOS_PIN_LCD_CS, 1);
    gpio_config_t cs = {
        .pin_bit_mask = 1ULL << AOS_PIN_LCD_CS,
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    gpio_config(&cs);

    /* Panel and touch reset: released (high). The one reset pulse is given
     * by aos_board_display_new(), right before the panel's init table. */
    gpio_set_level(AOS_PIN_LCD_TP_RESET, 1);
    gpio_config_t rst = cs;
    rst.pin_bit_mask = 1ULL << AOS_PIN_LCD_TP_RESET;
    gpio_config(&rst);

    /* 8, 9, 42 (card), 5/7/18/47/48 (panel data and clock), 39/40 (I2C):
     * left in their reset state until their drivers take them. */
    s_gpio_safe = true;
    ESP_LOGI(TAG, "%s: safe GPIO state applied", AOS_BOARD_NAME);
}

/* --------------------------------------------------------------------------
 * I2C
 * -------------------------------------------------------------------------- */
static i2c_master_bus_handle_t s_i2c;

i2c_master_bus_handle_t aos_board_i2c_bus(void)
{
    if (s_i2c) {
        return s_i2c;
    }
    const i2c_master_bus_config_t cfg = {
        .clk_source        = I2C_CLK_SRC_DEFAULT,
        .i2c_port          = AOS_I2C_PORT,
        .sda_io_num        = AOS_PIN_I2C_SDA,
        .scl_io_num        = AOS_PIN_I2C_SCL,
        .glitch_ignore_cnt = 7,
        /* A backup to the board's own pull-ups (to be confirmed on the
         * schematic of this revision): harmless if they are there. */
        .flags.enable_internal_pullup = true,
    };
    if (i2c_new_master_bus(&cfg, &s_i2c) != ESP_OK) {
        ESP_LOGE(TAG, "I2C bus on %d/%d failed", AOS_PIN_I2C_SDA, AOS_PIN_I2C_SCL);
        s_i2c = NULL;
    }
    return s_i2c;
}

/* --------------------------------------------------------------------------
 * Battery voltage: ADC1 channel 0 on GPIO1
 * -------------------------------------------------------------------------- */
#define VBAT_SAMPLES        32
#define VBAT_NVS_NS         "aos_board"
#define VBAT_NVS_KEY        "vbat_ppm"

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t         s_adc_cali;
static bool                      s_adc_ready;
static int32_t                   s_vbat_ppm = 1000000;
static SemaphoreHandle_t         s_adc_lock;

static void vbat_init(void)
{
    if (s_adc_ready) {
        return;
    }
    s_adc_lock = xSemaphoreCreateMutex();
    adc_oneshot_unit_init_cfg_t unit = { .unit_id = ADC_UNIT_1, .ulp_mode = ADC_ULP_MODE_DISABLE };
    if (adc_oneshot_new_unit(&unit, &s_adc) != ESP_OK) {
        ESP_LOGE(TAG, "ADC1 unit init failed: no battery voltage");
        return;
    }
    adc_oneshot_chan_cfg_t chan = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12 };
    if (adc_oneshot_config_channel(s_adc, ADC_CHANNEL_0, &chan) != ESP_OK) {
        ESP_LOGE(TAG, "ADC1 channel 0 config failed: no battery voltage");
        return;
    }
    adc_cali_curve_fitting_config_t cali = {
        .unit_id  = ADC_UNIT_1,
        .chan     = ADC_CHANNEL_0,
        .atten    = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali, &s_adc_cali) != ESP_OK) {
        s_adc_cali = NULL;
        ESP_LOGW(TAG, "ADC eFuse calibration not available: the voltage is approximate");
    }

    nvs_handle_t h;
    if (nvs_open(VBAT_NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        int32_t ppm;
        if (nvs_get_i32(h, VBAT_NVS_KEY, &ppm) == ESP_OK && ppm > 800000 && ppm < 1200000) {
            s_vbat_ppm = ppm;
        }
        nvs_close(h);
    }
    s_adc_ready = true;
}

bool aos_board_vbat_read(aos_board_vbat_t *out)
{
    if (!out) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    vbat_init();
    if (!s_adc_ready) {
        return false;
    }
    xSemaphoreTake(s_adc_lock, portMAX_DELAY);
    int sum = 0, n = 0;
    for (int i = 0; i < VBAT_SAMPLES; i++) {
        int raw;
        if (adc_oneshot_read(s_adc, ADC_CHANNEL_0, &raw) == ESP_OK) {
            sum += raw;
            n++;
        }
    }
    xSemaphoreGive(s_adc_lock);
    if (n == 0) {
        return false;
    }
    out->raw = sum / n;
    int mv = 0;
    if (s_adc_cali && adc_cali_raw_to_voltage(s_adc_cali, out->raw, &mv) == ESP_OK) {
        out->calibrated = true;
    } else {
        /* Uncalibrated: 12 dB spans about 0..3.1 V over 12 bits. Approximate. */
        mv = out->raw * 3100 / 4095;
    }
    out->pin_mv  = mv;
    out->vbat_mv = (int)lrintf((float)mv * AOS_VBAT_DIVIDER * ((float)s_vbat_ppm / 1e6f));
    out->valid   = true;
    return true;
}

bool aos_board_vbat_correction_set(int32_t ppm)
{
    if (ppm <= 800000 || ppm >= 1200000) {
        return false;
    }
    nvs_handle_t h;
    if (nvs_open(VBAT_NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        return false;
    }
    bool ok = nvs_set_i32(h, VBAT_NVS_KEY, ppm) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    if (ok) {
        s_vbat_ppm = ppm;
    }
    return ok;
}

int32_t aos_board_vbat_correction_get(void)
{
    return s_vbat_ppm;
}

bool aos_board_battery_fitted(void)
{
#if CONFIG_AOS_BOARD_BATTERY_FITTED
    return true;
#else
    return false;
#endif
}

/* A generic single-cell LiPo open-circuit curve, 3.0-4.2 V. Provisional:
 * it is replaced by the supervised discharge log once a cell is approved. */
static int percent_from_mv(int mv)
{
    static const struct { int mv, pct; } curve[] = {
        { 4200, 100 }, { 4100, 90 }, { 4000, 80 }, { 3920, 70 }, { 3850, 60 },
        { 3800, 50 }, { 3750, 40 }, { 3700, 30 }, { 3650, 20 }, { 3550, 10 },
        { 3450, 5 },  { 3300, 0 },
    };
    if (mv >= curve[0].mv) {
        return 100;
    }
    for (unsigned i = 1; i < sizeof(curve) / sizeof(curve[0]); i++) {
        if (mv >= curve[i].mv) {
            int span = curve[i - 1].mv - curve[i].mv;
            return curve[i].pct + (mv - curve[i].mv) * (curve[i - 1].pct - curve[i].pct) / span;
        }
    }
    return 0;
}

/* --------------------------------------------------------------------------
 * Low-voltage handling (provisional thresholds, plan section 4.7)
 * -------------------------------------------------------------------------- */
#define AOS_VBAT_BOOT_MIN_MV    3400

static void __attribute__((noreturn)) deep_sleep_boot_wake_only(void)
{
    aos_board_display_sleep();
    aos_board_imu_power_down();
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    rtc_gpio_pullup_en(AOS_PIN_BOOT_BUTTON);
    rtc_gpio_pulldown_dis(AOS_PIN_BOOT_BUTTON);
    esp_sleep_enable_ext1_wakeup_io(1ULL << AOS_PIN_BOOT_BUTTON, ESP_EXT1_WAKEUP_ANY_LOW);
    ESP_LOGW(TAG, "deep sleep; BOOT wakes it");
    vTaskDelay(pdMS_TO_TICKS(50));
    esp_deep_sleep_start();
}

void aos_board_low_voltage_boot_guard(void)
{
    if (!aos_board_battery_fitted()) {
        return;                 /* nothing to protect, and nothing known */
    }
    aos_board_vbat_t v;
    if (!aos_board_vbat_read(&v) || !v.valid) {
        return;
    }
    if (v.vbat_mv > AOS_VBAT_BOOT_MIN_MV || usb_serial_jtag_is_connected()) {
        return;
    }
    ESP_LOGW(TAG, "battery at %d mV at boot (limit %d): not starting", v.vbat_mv,
             AOS_VBAT_BOOT_MIN_MV);
    deep_sleep_boot_wake_only();
}

/* --------------------------------------------------------------------------
 * aos_board.h
 * -------------------------------------------------------------------------- */
static bool s_init_done;

esp_err_t aos_board_init(void)
{
    if (s_init_done) {
        return ESP_OK;
    }
    aos_board_gpio_safe_init();
    i2c_master_bus_handle_t bus = aos_board_i2c_bus();
    if (!bus) {
        return ESP_ERR_INVALID_STATE;
    }
    vbat_init();
    aos_imu_start(bus);

    aos_board_vbat_t v;
    if (aos_board_vbat_read(&v)) {
        ESP_LOGI(TAG, "battery pin: raw %d, %d mV at the pin, %d mV scaled (%s); battery %s",
                 v.raw, v.pin_mv, v.vbat_mv, v.calibrated ? "calibrated" : "uncalibrated",
                 aos_board_battery_fitted() ? "declared fitted"
                                            : "not fitted: the reading is the charger's output");
    }
    s_init_done = true;
    return ESP_OK;
}

aos_board_variant_t aos_board_variant(void)
{
    return AOS_BOARD_WAVESHARE_191M_V2;
}

const char *aos_board_variant_name(void)
{
    return AOS_BOARD_SHORT_NAME;
}

/* --- PMU: answered from the ADC ------------------------------------------ */
bool aos_board_pmu_read(aos_pmu_state_t *out)
{
    if (!out) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    out->percent = -1;
    aos_board_vbat_t v;
    if (!aos_board_vbat_read(&v) || !v.valid) {
        out->valid = false;
        return false;
    }
    bool fitted = aos_board_battery_fitted();
    /* A USB host is seen by its start-of-frame packets; a plain charger or
     * power bank is not. With no cell fitted the board can only be running
     * from USB, whatever the host check says. */
    bool host = usb_serial_jtag_is_connected();

    out->vbat              = (float)v.vbat_mv / 1000.0f;
    out->vbus              = NAN;
    out->vsys              = NAN;
    out->temperature       = NAN;
    out->board_temperature = NAN;
    out->battery_present   = fitted;                /* declared, not detected */
    out->usb_present       = !fitted || host;
    /* Never claimed. The 1.91-M has no charge-status signal the firmware
     * can read, and a voltage below the charger's float with a data host
     * attached is a guess, not a measurement: Beta 1.1 does not infer
     * charging from voltage (docs/POWER.md, "The power line"). The
     * shell shows the state as unknown instead. */
    out->charging          = false;
    out->charge_state      = 5 /* idle: the AXP2101 enum has no "unknown" */;
    out->percent           = fitted ? percent_from_mv(v.vbat_mv) : -1;
    out->valid             = true;
    return true;
}

void aos_board_pmu_shutdown(void)
{
    /* No PMU, so no true power-off: the closest is deep sleep with BOOT as
     * the only wake source. */
    deep_sleep_boot_wake_only();
}

esp_err_t aos_board_pmu_configure(const aos_pmu_config_t *cfg)
{
    (void)cfg;
    return ESP_ERR_NOT_SUPPORTED;       /* the charger is fixed in hardware */
}

esp_err_t aos_board_pmu_charge_target_set(int mv)
{
    (void)mv;
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t aos_board_pmu_charge_current_set(int ma)
{
    (void)ma;
    return ESP_ERR_NOT_SUPPORTED;
}

bool aos_board_pmu_charger_get(aos_pmu_charger_t *out)
{
    (void)out;
    return false;
}

const char *aos_board_pmu_power_on_reason(void)  { return "no PMU"; }
const char *aos_board_pmu_power_off_reason(void) { return "no PMU"; }
uint32_t    aos_board_pmu_poll_irq(void)         { return 0; }
bool        aos_board_power_key_down(void)       { return false; }

void aos_board_pmu_dump(void)
{
    aos_board_vbat_t v;
    if (aos_board_vbat_read(&v)) {
        ESP_LOGI(TAG, "no PMU on this board; battery pin %d mV, scaled %d mV, correction %ld ppm",
                 v.pin_mv, v.vbat_mv, (long)s_vbat_ppm);
    }
}

int       aos_board_pmu_rail_count(void)                                   { return 0; }
bool      aos_board_pmu_rail_get(int idx, const char **n, bool *on, int *mv) { (void)idx; (void)n; (void)on; (void)mv; return false; }
int       aos_board_pmu_rail_find(const char *name)                        { (void)name; return -1; }
esp_err_t aos_board_pmu_rail_set(int idx, bool on)                         { (void)idx; (void)on; return ESP_ERR_NOT_SUPPORTED; }
int       aos_board_pmu_register_read(uint8_t reg)                         { (void)reg; return -1; }
esp_err_t aos_board_pmu_register_write(uint8_t reg, uint8_t value)         { (void)reg; (void)value; return ESP_ERR_NOT_SUPPORTED; }
float     aos_board_pmu_ts_voltage(void)                                   { return 0.0f; }

/* --- RTC: none on this board --------------------------------------------- */
/* Exported to modules (aos_symbols.c) from the removed pcf85063.c; kept so
 * the symbol table is unchanged. There is no RTC chip to start. */
bool aos_rtc_start(i2c_master_bus_handle_t bus)
{
    (void)bus;
    return false;
}

bool aos_board_rtc_get(struct tm *out)           { (void)out; return false; }
bool aos_board_rtc_set(const struct tm *value)   { (void)value; return false; }
bool aos_board_rtc_alarm_set(int hour, int minute) { (void)hour; (void)minute; return false; }
void aos_board_rtc_alarm_clear(void)             { }
bool aos_board_rtc_present(void)                 { return false; }
