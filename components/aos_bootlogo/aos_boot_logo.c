/*
 * PocketOS - the boot logo (see aos_boot_logo.h).
 *
 * One black layer the size of the screen and one image per word. The images
 * are A8 masks in flash: LVGL draws them straight from there in the image's
 * recolour, so the only RAM is the three objects, freed by
 * aos_boot_logo_hide().
 *
 * Since 1.0.0-beta.3 the logo has a minimum time on the glass,
 * AOS_BOOT_LOGO_MIN_MS from the moment the panel is lit: main.c sleeps out
 * what is left of it with aos_boot_logo_hold() just before it builds the
 * interface, so the start-up work before that point runs behind the logo
 * and a start-up slower than the minimum waits for nothing.
 */
#include "aos_boot_logo.h"
#include "aos_boot_logo_data.h"

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static lv_obj_t *s_logo;
/* Read by the touch code from its own task, so a flag and not s_logo. */
static volatile bool s_active;
/* esp_timer time at which the panel was lit on the logo; 0 = not yet. */
static int64_t s_visible_us;

void aos_boot_logo_show(lv_obj_t *screen)
{
    if (s_logo || !screen) {
        return;
    }
    /* Drawn for the 240 x 536 panel; on any other size it stays centred. */
    lv_display_t *disp = lv_obj_get_display(screen);
    int32_t dx = (lv_display_get_horizontal_resolution(disp) - AOS_BOOT_LOGO_PANEL_W) / 2;
    int32_t dy = (lv_display_get_vertical_resolution(disp) - AOS_BOOT_LOGO_PANEL_H) / 2;

    s_logo = lv_obj_create(screen);
    lv_obj_remove_style_all(s_logo);
    lv_obj_set_size(s_logo, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_logo, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_logo, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_logo, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    for (size_t i = 0; i < sizeof(s_boot_logo_parts) / sizeof(s_boot_logo_parts[0]); i++) {
        const aos_boot_logo_part_t *part = &s_boot_logo_parts[i];
        lv_obj_t *img = lv_image_create(s_logo);
        /* No theme styles: a radius would send the mask down the slower
         * per-pixel clipping path. */
        lv_obj_remove_style_all(img);
        lv_image_set_src(img, part->image);
        lv_obj_set_pos(img, part->x + dx, part->y + dy);
        lv_obj_set_style_image_recolor(img, lv_color_hex(part->color), 0);
        lv_obj_set_style_image_recolor_opa(img, LV_OPA_COVER, 0);
    }
    s_active = true;
}

void aos_boot_logo_hide(void)
{
    if (s_logo) {
        lv_obj_delete(s_logo);
        s_logo = NULL;
    }
    s_active = false;
}

void aos_boot_logo_mark_visible(void)
{
    if (s_active && s_visible_us == 0) {
        s_visible_us = esp_timer_get_time();
    }
}

bool aos_boot_logo_active(void)
{
    return s_active;
}

uint32_t aos_boot_logo_hold(uint32_t min_ms)
{
    if (!s_active || s_visible_us == 0) {
        return 0;
    }
    const int64_t until = s_visible_us + (int64_t)min_ms * 1000;
    const int64_t start = esp_timer_get_time();
    int64_t now = start;
    /* vTaskDelay() rounds down to whole ticks: loop until the clock says the
     * time is up, so the minimum is never cut short. */
    while (now < until) {
        TickType_t ticks = pdMS_TO_TICKS((uint32_t)((until - now + 999) / 1000));
        vTaskDelay(ticks ? ticks : 1);
        now = esp_timer_get_time();
    }
    return (uint32_t)((now - start) / 1000);
}
