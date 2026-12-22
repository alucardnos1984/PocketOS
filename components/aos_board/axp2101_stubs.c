/*
 * PocketOS - The AXP2101 functions, on a board that has no AXP2101.
 *
 * The firmware exports these names to modules (aos_symbols.c). No module
 * in apps/ or faces/ imports any of them, but the symbol table is part of
 * the build compatibility identifier, so they stay until the next planned
 * contract change removes them (docs/CPP_MODULE_SDK.md). Every one reports
 * "not present": init fails, readings are -1, 0 or NAN, setters return
 * ESP_ERR_NOT_SUPPORTED, and nothing touches the I2C bus.
 */
#include "axp2101.h"

#include <math.h>

esp_err_t axp2101_init(axp2101_t *pmu, i2c_master_bus_handle_t bus)
{
    (void)bus;
    if (pmu) {
        pmu->dev = NULL;
        pmu->ready = false;
    }
    return ESP_ERR_NOT_FOUND;
}

int   axp2101_battery_percent(axp2101_t *pmu)  { (void)pmu; return -1; }
float axp2101_battery_voltage(axp2101_t *pmu)  { (void)pmu; return NAN; }
float axp2101_vbus_voltage(axp2101_t *pmu)     { (void)pmu; return NAN; }
float axp2101_system_voltage(axp2101_t *pmu)   { (void)pmu; return NAN; }
float axp2101_die_temperature(axp2101_t *pmu)  { (void)pmu; return NAN; }
float axp2101_ts_voltage(axp2101_t *pmu)       { (void)pmu; return 0.0f; }
float axp2101_ts_temperature(axp2101_t *pmu)   { (void)pmu; return NAN; }
bool  axp2101_is_charging(axp2101_t *pmu)      { (void)pmu; return false; }
bool  axp2101_is_vbus_present(axp2101_t *pmu)  { (void)pmu; return false; }
bool  axp2101_battery_present(axp2101_t *pmu)  { (void)pmu; return false; }

axp2101_chg_state_t axp2101_charge_state(axp2101_t *pmu) { (void)pmu; return AXP2101_CHG_IDLE; }

const char *axp2101_charge_state_name(axp2101_chg_state_t state)
{
    (void)state;
    return "no PMU";
}

esp_err_t axp2101_charge_current_set(axp2101_t *pmu, int ma)        { (void)pmu; (void)ma; return ESP_ERR_NOT_SUPPORTED; }
int       axp2101_charge_current_ma(axp2101_t *pmu)                 { (void)pmu; return -1; }
esp_err_t axp2101_precharge_current_set(axp2101_t *pmu, int ma)     { (void)pmu; (void)ma; return ESP_ERR_NOT_SUPPORTED; }
int       axp2101_precharge_current_ma(axp2101_t *pmu)              { (void)pmu; return -1; }
esp_err_t axp2101_termination_current_set(axp2101_t *pmu, int ma)   { (void)pmu; (void)ma; return ESP_ERR_NOT_SUPPORTED; }
int       axp2101_termination_current_ma(axp2101_t *pmu)            { (void)pmu; return -1; }
esp_err_t axp2101_charge_target_set(axp2101_t *pmu, int mv)         { (void)pmu; (void)mv; return ESP_ERR_NOT_SUPPORTED; }
int       axp2101_charge_target_mv(axp2101_t *pmu)                  { (void)pmu; return -1; }
esp_err_t axp2101_vbus_current_limit_set(axp2101_t *pmu, int ma)    { (void)pmu; (void)ma; return ESP_ERR_NOT_SUPPORTED; }
int       axp2101_vbus_current_limit_ma(axp2101_t *pmu)             { (void)pmu; return -1; }
esp_err_t axp2101_charging_enable(axp2101_t *pmu, bool on)          { (void)pmu; (void)on; return ESP_ERR_NOT_SUPPORTED; }

esp_err_t axp2101_low_battery_levels_set(axp2101_t *pmu, int warn_pct, int shutdown_pct)
{
    (void)pmu; (void)warn_pct; (void)shutdown_pct;
    return ESP_ERR_NOT_SUPPORTED;
}

void axp2101_low_battery_levels_get(axp2101_t *pmu, int *warn_pct, int *shutdown_pct)
{
    (void)pmu;
    if (warn_pct)     *warn_pct = -1;
    if (shutdown_pct) *shutdown_pct = -1;
}

esp_err_t axp2101_poweroff_voltage_set(axp2101_t *pmu, int mv) { (void)pmu; (void)mv; return ESP_ERR_NOT_SUPPORTED; }
int       axp2101_poweroff_voltage_mv(axp2101_t *pmu)          { (void)pmu; return -1; }

esp_err_t axp2101_irq_enable(axp2101_t *pmu, uint32_t mask) { (void)pmu; (void)mask; return ESP_ERR_NOT_SUPPORTED; }
uint32_t  axp2101_irq_read_clear(axp2101_t *pmu)            { (void)pmu; return 0; }

esp_err_t axp2101_power_key_timing_set(axp2101_t *pmu, int on_ms, int irq_ms, int off_ms)
{
    (void)pmu; (void)on_ms; (void)irq_ms; (void)off_ms;
    return ESP_ERR_NOT_SUPPORTED;
}

void axp2101_power_key_timing_get(axp2101_t *pmu, int *on_ms, int *irq_ms, int *off_ms)
{
    (void)pmu;
    if (on_ms)  *on_ms = -1;
    if (irq_ms) *irq_ms = -1;
    if (off_ms) *off_ms = -1;
}

uint8_t     axp2101_power_on_source(axp2101_t *pmu)        { (void)pmu; return 0; }
uint8_t     axp2101_power_off_source(axp2101_t *pmu)       { (void)pmu; return 0; }
const char *axp2101_power_on_source_name(uint8_t bits)     { (void)bits; return "no PMU"; }
const char *axp2101_power_off_source_name(uint8_t bits)    { (void)bits; return "no PMU"; }

const char *axp2101_rail_name(axp2101_rail_t rail)                     { (void)rail; return "none"; }
bool        axp2101_rail_is_enabled(axp2101_t *pmu, axp2101_rail_t r)  { (void)pmu; (void)r; return false; }
int         axp2101_rail_voltage_mv(axp2101_t *pmu, axp2101_rail_t r)  { (void)pmu; (void)r; return -1; }
esp_err_t   axp2101_rail_enable(axp2101_t *pmu, axp2101_rail_t r, bool on)
{
    (void)pmu; (void)r; (void)on;
    return ESP_ERR_NOT_SUPPORTED;
}

void      axp2101_dump(axp2101_t *pmu)                                    { (void)pmu; }
int       axp2101_register_read(axp2101_t *pmu, uint8_t reg)              { (void)pmu; (void)reg; return -1; }
esp_err_t axp2101_register_write(axp2101_t *pmu, uint8_t reg, uint8_t v)  { (void)pmu; (void)reg; (void)v; return ESP_ERR_NOT_SUPPORTED; }
void      axp2101_shutdown(axp2101_t *pmu)                                { (void)pmu; }
