/*
 * PocketOS - the Minimal lock screen (Beta 1.1).
 *
 * The one lock screen built into the firmware (docs/LOCKSCREEN.md): black, a
 * small lock at the top, a large digital clock in the middle, the date under
 * it, the power line near the bottom ("USB Powered" or the battery's
 * percentage, aos_shell_power.c) and "swipe up to unlock" at the foot.
 *
 * Kind to the always-on mode: nearly the whole screen stays black, which on
 * AMOLED is a pixel switched off. Dimmed, the hint goes, the rest turns grey,
 * and everything moves a few pixels every minute (pixel shift) so no pixel
 * stays lit in the same place for hours. Nothing animates: the host calls
 * refresh() once a minute while dimmed, and this redraws only when the
 * minute or the power line changes.
 *
 * It keeps the id "minimal" of the AmoledOS face it replaces, so a saved
 * choice of it still finds it.
 */
#include "aos_watchface.h"
#include "aos_theme.h"
#include "aos_i18n.h"
#include "aos_hal.h"
#include "aos_shell.h"

#include <stdio.h>
#include <string.h>

#define TIME_SCALE      420     /* 48 px digits at 1.64x: "00:00" ~210 px */
#define POWER_EVERY_MS  10000   /* the power line is read this often, lit */

/* The pixel shift's path: eight places within 4 px of the centre, one per
 * minute, so each comes back every eight minutes. */
static const int8_t SHIFT[8][2] = {
    { 0, 0 }, { 3, -2 }, { -3, 2 }, { 2, 3 }, { -2, -3 }, { 4, 1 }, { -4, -1 }, { 1, -4 },
};

typedef struct {
    lv_obj_t *root;
    lv_obj_t *wall;         /* the lock wallpaper, NULL without one */
    uint32_t  gen;          /* Personalization's generation last applied */
    lv_obj_t *box;          /* everything, moved as one by the pixel shift */
    lv_obj_t *lock;
    lv_obj_t *time;
    lv_obj_t *ampm;
    lv_obj_t *date;
    lv_obj_t *power;
    lv_obj_t *hint;
    bool      aod;
    int       last_min;     /* minute of the day last drawn, -1 = none */
    char      last_power[40];
    uint64_t  power_at;
} lockscreen_t;

/* A padlock made of two objects: the shackle (a rounded outline) and the
 * body over its lower half. No bitmap and no font glyph: LVGL's symbol set
 * has no lock. */
static lv_obj_t *make_lock(lv_obj_t *parent)
{
    lv_obj_t *lock = lv_obj_create(parent);
    lv_obj_remove_style_all(lock);
    lv_obj_set_size(lock, 20, 24);

    lv_obj_t *shackle = lv_obj_create(lock);
    lv_obj_remove_style_all(shackle);
    lv_obj_set_size(shackle, 12, 16);
    lv_obj_align(shackle, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_radius(shackle, 6, 0);
    lv_obj_set_style_border_width(shackle, 2, 0);
    lv_obj_set_style_border_color(shackle, AOS_C_DIM, 0);
    lv_obj_set_style_border_opa(shackle, LV_OPA_COVER, 0);

    lv_obj_t *body = lv_obj_create(lock);
    lv_obj_remove_style_all(body);
    lv_obj_set_size(body, 20, 13);
    lv_obj_align(body, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_radius(body, 3, 0);
    lv_obj_set_style_bg_color(body, AOS_C_DIM, 0);
    lv_obj_set_style_bg_opa(body, LV_OPA_COVER, 0);
    return lock;
}

/* The time's colour: the owner's choice lit, grey dimmed. */
static lv_color_t time_color(const lockscreen_t *ls)
{
    return ls->aod ? lv_color_hex(0x9A9A9A)
                   : lv_color_hex(aos_shell_clock_color_at(aos_shell_clock_color_index()));
}

/* Dimmed the wallpaper goes: lit pixels cost power on AMOLED. */
static void show_wall(lockscreen_t *ls)
{
    if (!ls->aod && aos_shell_wallpaper_image(AOS_SHELL_WP_LOCK)) {
        lv_obj_remove_flag(ls->wall, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(ls->wall, LV_OBJ_FLAG_HIDDEN);
    }
}

/* Personalization changed (Settings or the portal): the colour, the 12/24
 * hour clock and the wallpaper are applied on the next refresh. */
static void apply_personal(lockscreen_t *ls)
{
    ls->gen = aos_shell_personal_generation();
    if (!ls->wall) {
        ls->wall = aos_shell_wallpaper_add(ls->root, AOS_SHELL_WP_LOCK);
    }
    if (ls->wall) {
        /* dimmed it stays black: lit pixels cost power on AMOLED */
        show_wall(ls);
    }
    lv_obj_set_style_text_color(ls->time, time_color(ls), 0);
    ls->last_min = -1;                  /* redraw the time (12/24 h) */
}

static void *create(lv_obj_t *root)
{
    lockscreen_t *ls = lv_malloc_zeroed(sizeof(lockscreen_t));
    if (!ls) {
        return NULL;
    }
    ls->last_min = -1;
    ls->root = root;

    ls->box = lv_obj_create(root);
    lv_obj_remove_style_all(ls->box);
    lv_obj_set_size(ls->box, lv_pct(100), lv_pct(100));
    lv_obj_remove_flag(ls->box, LV_OBJ_FLAG_SCROLLABLE);

    ls->lock = make_lock(ls->box);
    lv_obj_align(ls->lock, LV_ALIGN_TOP_MID, 0, 40);

    ls->time = aos_label_scaled(ls->box, "--:--", aos_font_huge, AOS_C_TEXT, TIME_SCALE);
    lv_obj_align(ls->time, LV_ALIGN_CENTER, 0, -40);
    ls->ampm = aos_label(ls->box, "", aos_font_body, AOS_C_DIM);
    lv_obj_add_flag(ls->ampm, LV_OBJ_FLAG_HIDDEN);

    ls->date = aos_label(ls->box, "", aos_font_body, AOS_C_DIM);
    lv_obj_align(ls->date, LV_ALIGN_CENTER, 0, 34);

    ls->power = aos_label(ls->box, "", aos_font_small, AOS_C_DIM);
    lv_obj_align(ls->power, LV_ALIGN_BOTTOM_MID, 0, -76);

    char hint[64];
    snprintf(hint, sizeof(hint), LV_SYMBOL_UP "  %s", _("Desliza hacia arriba para desbloquear"));
    ls->hint = aos_label(ls->box, hint, aos_font_small, lv_color_hex(0x636366));
    lv_obj_set_width(ls->hint, AOS_SCREEN_W - 24);
    lv_label_set_long_mode(ls->hint, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_align(ls->hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(ls->hint, LV_ALIGN_BOTTOM_MID, 0, -28);

    /* the host takes the touch: swipes and the wake */
    aos_make_decorative(ls->box);
    apply_personal(ls);                 /* under everything else */
    return ls;
}

static void shift_to(lockscreen_t *ls, int step)
{
    int i = step & 7;
    lv_obj_set_pos(ls->box, SHIFT[i][0], SHIFT[i][1]);
}

static void set_aod(void *ctx, bool aod)
{
    lockscreen_t *ls = (lockscreen_t *)ctx;
    if (!ls) {
        return;
    }
    ls->aod = aod;
    lv_obj_set_style_text_color(ls->time, time_color(ls), 0);
    if (ls->wall) {
        show_wall(ls);
    }
    lv_obj_set_style_text_color(ls->date, aod ? lv_color_hex(0x5A5A5E) : AOS_C_DIM, 0);
    lv_obj_set_style_text_color(ls->power, aod ? lv_color_hex(0x5A5A5E) : AOS_C_DIM, 0);
    lv_obj_set_style_opa(ls->lock, aod ? LV_OPA_50 : LV_OPA_COVER, 0);
    if (aod) {
        lv_obj_add_flag(ls->hint, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(ls->hint, LV_OBJ_FLAG_HIDDEN);
        shift_to(ls, 0);                /* lit: back in its place */
    }
    ls->power_at = 0;                   /* read it on the next refresh */
}

static void draw_power(lockscreen_t *ls)
{
    aos_shell_power_t pw;
    aos_shell_power_get(&pw);
    char text[32], line[40];
    aos_shell_power_text(&pw, text, sizeof(text));
    if (pw.kind == AOS_SHELL_POWER_USB) {
        snprintf(line, sizeof(line), LV_SYMBOL_USB "  %s", text);
    } else if (pw.kind == AOS_SHELL_POWER_BATTERY && pw.charging_known && pw.charging) {
        snprintf(line, sizeof(line), LV_SYMBOL_CHARGE " %s", text);
    } else {
        snprintf(line, sizeof(line), "%s", text);
    }
    if (strcmp(line, ls->last_power) != 0) {
        memcpy(ls->last_power, line, sizeof(ls->last_power));
        lv_label_set_text(ls->power, line);
    }
    bool red = pw.kind == AOS_SHELL_POWER_BATTERY && pw.low && !ls->aod;
    lv_obj_set_style_text_color(ls->power, red ? AOS_C_RED
                                : ls->aod ? lv_color_hex(0x5A5A5E) : AOS_C_DIM, 0);
}

static void refresh(void *ctx, const struct tm *now)
{
    lockscreen_t *ls = (lockscreen_t *)ctx;
    if (!ls) {
        return;
    }
    if (ls->gen != aos_shell_personal_generation()) {
        apply_personal(ls);
    }
    uint64_t ms = aos_hal_uptime_ms();
    if (ls->power_at == 0 || ms - ls->power_at >= POWER_EVERY_MS || ls->aod) {
        ls->power_at = ms ? ms : 1;
        draw_power(ls);
    }

    int minute = now->tm_hour * 60 + now->tm_min;
    if (minute == ls->last_min) {
        return;                         /* it only changes once a minute */
    }
    ls->last_min = minute;

    char buf[32];
    bool h24 = aos_shell_clock_24h();
    if (h24) {
        snprintf(buf, sizeof(buf), "%02d:%02d", now->tm_hour, now->tm_min);
        lv_obj_add_flag(ls->ampm, LV_OBJ_FLAG_HIDDEN);
    } else {
        int h = now->tm_hour % 12;
        snprintf(buf, sizeof(buf), "%d:%02d", h ? h : 12, now->tm_min);
        lv_label_set_text(ls->ampm, now->tm_hour < 12 ? "AM" : "PM");
        lv_obj_remove_flag(ls->ampm, LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text(ls->time, buf);
    lv_obj_align(ls->time, LV_ALIGN_CENTER, 0, -40);
    if (!h24) {
        lv_obj_align(ls->ampm, LV_ALIGN_CENTER, 0, -88);
    }

    snprintf(buf, sizeof(buf), "%s %d %s",
             aos_day_name(now->tm_wday), now->tm_mday, aos_month_name(now->tm_mon));
    lv_label_set_text(ls->date, buf);
    lv_obj_align(ls->date, LV_ALIGN_CENTER, 0, 34);

    if (ls->aod) {
        shift_to(ls, minute);
    }
}

static void destroy(void *ctx)
{
    lv_free(ctx);
}

void aos_face_minimal_get(aos_watchface_t *face)
{
    face->id      = "minimal";
    face->name    = N_("Minima");
    face->create  = create;
    face->refresh = refresh;
    face->set_aod = set_aod;
    face->destroy = destroy;
}
