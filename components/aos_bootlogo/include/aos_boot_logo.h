/*
 * PocketOS - the boot logo.
 *
 * "PocketOS" on black, read in landscape with the USB-C port on the left,
 * from the moment the panel is first lit until the interface is built. The
 * logo is stored already turned into the panel's portrait frame
 * (tools/gen_boot_logo.py), so nothing rotates: not the display, not LVGL,
 * not the interface after it.
 *
 * Firmware-internal. This component is not in tools/gen_symbols.py's
 * library list, so nothing here is lent to modules.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Covers the screen with the logo. Call with the LVGL lock held; a second
 * call while it is shown does nothing. */
void aos_boot_logo_show(lv_obj_t *screen);

/* Removes it and frees its objects. Call with the LVGL lock held, once the
 * interface covers the screen; safe when it is not shown. */
void aos_boot_logo_hide(void);

/* The shortest time the logo stays on the glass (1.0.0-beta.3,
 * docs/BOOT-LOGO.md "Timing"), counted from the moment it is lit. */
#define AOS_BOOT_LOGO_MIN_MS 2000

/* The panel has just been lit on the logo: the minimum time counts from
 * here. Call once, after the brightness comes up; does nothing if the logo
 * was not shown. */
void aos_boot_logo_mark_visible(void);

/* True from aos_boot_logo_show() until aos_boot_logo_hide(). A plain flag,
 * safe to read from any task without the LVGL lock: the touch code reads it
 * to drop every touch while the logo is up. */
bool aos_boot_logo_active(void);

/* Blocks the calling task until the logo has been visible for min_ms, and
 * returns how many milliseconds it waited. Returns 0 at once when that time
 * has already gone by, or when the logo was never shown or never lit. Call
 * WITHOUT the LVGL lock: the LVGL task, the touch task and everything else
 * keep running while it sleeps. */
uint32_t aos_boot_logo_hold(uint32_t min_ms);

#ifdef __cplusplus
}
#endif
