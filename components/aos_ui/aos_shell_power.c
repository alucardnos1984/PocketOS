/*
 * PocketOS - the power line (see aos_shell.h).
 *
 * One place decides what the status bar and the lock screen say about power,
 * so the two cannot disagree and no design can say something else:
 *
 *   no battery configured     the board can only be running from USB (or
 *                             the 5 V pin): "USB Powered", never a
 *                             percentage. The 1.91-M's battery pin then
 *                             reads the charger's output, not a cell.
 *   battery, USB plugged      "USB Powered" as well: on USB the pin reads
 *                             the charger, and the HAL gives no percentage.
 *   battery, on battery       the percentage.
 *
 * Charging is shown only where the hardware reports it: a PMU's charger
 * state. The 1.91-M has no charge-status signal, so it never claims
 * charging, and nothing here infers it from the voltage.
 */
#include "aos_shell.h"
#include "aos_hal.h"
#include "aos_i18n.h"

#include <stdio.h>
#include <string.h>

/* The boards whose charger state is read from a PMU, not guessed. */
static bool charge_state_verified(void)
{
#if defined(CONFIG_AOS_BOARD_WAVESHARE_AMOLED_1_91M) || !defined(ESP_PLATFORM)
    return false;
#else
    return true;
#endif
}

void aos_shell_power_get(aos_shell_power_t *out)
{
    if (!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->percent = -1;

    aos_battery_t b;
    if (!aos_hal_battery_read(&b)) {
        out->kind = AOS_SHELL_POWER_UNKNOWN;
        return;
    }
    aos_power_info_t pi;
    bool have_pi = aos_hal_power_info(&pi);
    bool fitted = have_pi && pi.battery_present;

    if (!fitted || b.usb_present) {
        out->kind = AOS_SHELL_POWER_USB;
        return;
    }
    if (b.percent < 0 || b.percent > 100) {
        out->kind = AOS_SHELL_POWER_UNKNOWN;
        return;
    }
    out->kind = AOS_SHELL_POWER_BATTERY;
    out->percent = b.percent;
    out->charging_known = charge_state_verified();
    out->charging = out->charging_known && b.charging;
    int warn = (have_pi && pi.warn_pct > 0) ? pi.warn_pct : 15;
    out->low = b.percent <= warn;
}

void aos_shell_power_text(const aos_shell_power_t *p, char *out, size_t len)
{
    if (!out || !len) {
        return;
    }
    if (!p) {
        out[0] = '\0';
        return;
    }
    switch (p->kind) {
    case AOS_SHELL_POWER_USB:
        snprintf(out, len, "%s", _("Corriente USB"));
        break;
    case AOS_SHELL_POWER_BATTERY:
        if (p->charging_known && p->charging) {
            snprintf(out, len, "%d%% %s", p->percent, _("cargando"));
        } else {
            snprintf(out, len, "%d%%", p->percent);
        }
        break;
    default:
        out[0] = '\0';
        break;
    }
}
