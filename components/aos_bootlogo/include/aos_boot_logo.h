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

#ifdef __cplusplus
}
#endif
