/* aos_shell_packages_ui.c - Settings > Personalization > Packages
 * (Beta 1.1, docs/PACKAGES.md).
 *
 * The list of the card's personalization packages, each with its type and
 * version, or why it cannot be used; and a package's own page with a
 * preview before anything is applied: the picture, the clock in the font,
 * the animation running, or what a theme sets. Applying and stopping go
 * through aos_shell_packages.c, which checks everything again.
 *
 * Everything a preview opens (a decoded picture, a font, the frames) is
 * freed when its page closes, after the objects showing it are gone. */

#include "aos_shell.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aos_hal.h"
#include "aos_i18n.h"
#include "aos_theme.h"
#include "aos_ui.h"
#include "lvgl.h"

#define LIST_MAX    24

static struct {
    lv_obj_t        *list;          /* the page's list, inside Settings */
    aos_shell_pkg_t *pkgs;
    int              count;
    int              skipped;
    lv_obj_t        *detail;        /* a package's page, over Settings */
    int              sel;
    /* what the preview holds, freed on close */
    const void      *pic;
    lv_font_t       *font;
    lv_obj_t        *font_label;
    aos_shell_pkg_anim_t *anim;
    lv_obj_t        *anim_img;
    lv_timer_t      *anim_timer;
    int              anim_frame;
} s_pk;

static void list_fill(void);

/* ------------------------------------------------------------------------ */

static lv_obj_t *wrap(lv_obj_t *parent, const char *text, const lv_font_t *font,
                      lv_color_t color)
{
    lv_obj_t *l = aos_label(parent, text, font, color);
    lv_obj_set_width(l, lv_pct(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    return l;
}

static lv_obj_t *box(lv_obj_t *parent)
{
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(c, AOS_C_CARD, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(c, 16, 0);
    lv_obj_set_style_pad_all(c, 12, 0);
    lv_obj_set_style_pad_row(c, 4, 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    return c;
}

/* ------------------------------------------------------------------------ */
/* A package's page                                                          */
/* ------------------------------------------------------------------------ */

/* What one package page's preview holds. It belongs to that page and is
 * freed by the page's own delete event: a page deleted asynchronously
 * (after Apply, from inside its button) can never free the next page's. */
typedef struct {
    const void           *pic;
    lv_font_t            *font;
    aos_shell_pkg_anim_t *anim;
} held_t;

static void detail_deleted_cb(lv_event_t *e)
{
    held_t *h = lv_event_get_user_data(e);
    if (s_pk.detail == lv_event_get_target(e)) {
        s_pk.detail = NULL;
    }
    /* LVGL sends this before deleting the children, and nothing is drawn
     * in between: the objects still pointing at these never draw again */
    if (h) {
        aos_shell_pkg_anim_close(h->anim);
        aos_shell_pkg_font_close(h->font);
        aos_shell_pkg_pic_close(h->pic);
        free(h);
    }
}

/* The current page lets go of its preview: the timer stops, the objects let
 * go of the font and the frames, and the page's held_t keeps the rest until
 * the page is deleted. */
static lv_obj_t *detail_release(void)
{
    lv_obj_t *d = s_pk.detail;
    s_pk.detail = NULL;
    if (s_pk.anim_timer) {
        lv_timer_delete(s_pk.anim_timer);
        s_pk.anim_timer = NULL;
    }
    if (s_pk.font_label) {
        lv_obj_set_style_text_font(s_pk.font_label, aos_font_body, 0);
    }
    if (s_pk.anim_img) {
        lv_image_set_src(s_pk.anim_img, NULL);
    }
    s_pk.font_label = NULL;
    s_pk.anim_img = NULL;
    s_pk.pic = NULL;
    s_pk.font = NULL;
    s_pk.anim = NULL;
    return d;
}

static void detail_close(void)
{
    lv_obj_t *d = detail_release();
    if (d) {
        lv_obj_delete_async(d);         /* maybe inside its own callback */
    }
    list_fill();                        /* "In use" may have changed */
}

static void close_cb(lv_event_t *e)
{
    (void)e;
    aos_hal_activity();
    detail_close();
}

static void anim_cb(lv_timer_t *t)
{
    (void)t;
    if (!s_pk.anim || !s_pk.anim_img) {
        return;
    }
    s_pk.anim_frame = (s_pk.anim_frame + 1) % aos_shell_pkg_anim_count(s_pk.anim);
    lv_image_set_src(s_pk.anim_img, aos_shell_pkg_anim_frame(s_pk.anim, s_pk.anim_frame));
}

/* A picture of the package, scaled down to at most max_h high. */
static void preview_picture(lv_obj_t *col, const char *id, const char *file, int32_t max_h)
{
    char path[288], why[80];
    if (s_pk.pic || !aos_shell_pkg_file_path(id, file, path, sizeof(path))) {
        return;                         /* one picture per page */
    }
    s_pk.pic = aos_shell_pkg_pic_open(path, why, sizeof(why));
    if (!s_pk.pic) {
        char line[128];
        snprintf(line, sizeof(line), _("No preview: %s"), why);
        wrap(col, line, aos_font_small, AOS_C_ORANGE);
        return;
    }
    const lv_image_dsc_t *d = s_pk.pic;
    int32_t scale = max_h * 256 / (int32_t)d->header.h;
    if (scale > 256) {
        scale = 256;
    }
    int32_t w = (int32_t)d->header.w * scale / 256, h = (int32_t)d->header.h * scale / 256;
    lv_obj_t *frame = lv_obj_create(col);
    lv_obj_remove_style_all(frame);
    lv_obj_set_size(frame, lv_pct(100), h + 2);
    lv_obj_remove_flag(frame, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *img = lv_image_create(frame);
    lv_image_set_src(img, s_pk.pic);
    lv_obj_set_size(img, w, h);
    lv_image_set_inner_align(img, LV_IMAGE_ALIGN_STRETCH);
    lv_obj_set_style_border_width(img, 1, 0);
    lv_obj_set_style_border_color(img, AOS_C_DIM, 0);
    lv_obj_align(img, LV_ALIGN_TOP_MID, 0, 0);
}

static void preview_font(lv_obj_t *col, const char *id)
{
    char why[80];
    s_pk.font = aos_shell_pkg_font_open(id, why, sizeof(why));
    if (!s_pk.font) {
        char line[128];
        snprintf(line, sizeof(line), _("No preview: %s"), why);
        wrap(col, line, aos_font_small, AOS_C_ORANGE);
        return;
    }
    lv_obj_t *b = box(col);
    lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    s_pk.font_label = aos_label(b, "12:34", s_pk.font, lv_color_hex(aos_shell_clock_rgb()));
}

static void preview_anim(lv_obj_t *col, const char *id)
{
    char why[80];
    s_pk.anim = aos_shell_pkg_anim_open(id, why, sizeof(why));
    if (!s_pk.anim) {
        char line[128];
        snprintf(line, sizeof(line), _("No preview: %s"), why);
        wrap(col, line, aos_font_small, AOS_C_ORANGE);
        return;
    }
    const lv_image_dsc_t *d = aos_shell_pkg_anim_frame(s_pk.anim, 0);
    lv_obj_t *frame = lv_obj_create(col);
    lv_obj_remove_style_all(frame);
    lv_obj_set_size(frame, lv_pct(100), (int32_t)d->header.h);
    lv_obj_remove_flag(frame, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    s_pk.anim_img = lv_image_create(frame);
    lv_image_set_src(s_pk.anim_img, d);
    lv_obj_align(s_pk.anim_img, LV_ALIGN_TOP_MID, 0, 0);
    s_pk.anim_frame = 0;
    s_pk.anim_timer = lv_timer_create(anim_cb, 1000 / (uint32_t)aos_shell_pkg_anim_fps(s_pk.anim),
                                      NULL);
}

static void detail_open(int i);

static void apply_cb(lv_event_t *e)
{
    aos_hal_activity();
    int target = (int)(intptr_t)lv_event_get_user_data(e);
    aos_shell_pkg_t *p = &s_pk.pkgs[s_pk.sel];
    char why[96];
    bool ok;
    if (target < 0) {
        ok = aos_shell_pkg_stop(p);
        aos_ui_toast(ok ? _("No longer used") : _("Could not stop it"), 1600);
    } else {
        ok = aos_shell_pkg_apply(p, (aos_shell_wp_t)target, why, sizeof(why));
        char msg[128];
        if (ok && why[0]) {
            snprintf(msg, sizeof(msg), _("Applied. %s"), why);    /* a note */
        } else if (ok) {
            snprintf(msg, sizeof(msg), "%s", _("Applied"));
        } else {
            snprintf(msg, sizeof(msg), _("Not applied: %s"), why);
        }
        aos_ui_toast(msg, ok && !why[0] ? 1600 : 3000);
    }
    /* rebuilt, so the buttons say what is in use now. This button belongs
     * to the old page: it goes asynchronously, with what it held. */
    lv_obj_t *d = detail_release();
    if (d) {
        lv_obj_delete_async(d);
    }
    detail_open(s_pk.sel);
}

static void action(lv_obj_t *col, const char *text, lv_color_t color, int target)
{
    lv_obj_t *b = aos_button(col, text, color, apply_cb, (void *)(intptr_t)target);
    lv_obj_set_width(b, lv_pct(100));
}

static void detail_open(int i)
{
    held_t *held = calloc(1, sizeof(*held));
    if (!held) {
        aos_ui_toast(_("Not enough memory"), 1600);
        return;
    }
    s_pk.sel = i;
    aos_shell_pkg_t *p = &s_pk.pkgs[i];

    lv_obj_t *d = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(d);
    lv_obj_set_size(d, AOS_SCREEN_W, AOS_SCREEN_H);
    lv_obj_set_style_bg_color(d, AOS_C_BG, 0);
    lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(d, 10, 0);
    lv_obj_set_style_pad_top(d, 36, 0);
    lv_obj_set_style_pad_bottom(d, 24, 0);
    lv_obj_set_style_pad_row(d, 8, 0);
    lv_obj_set_flex_flow(d, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(d, LV_DIR_VER);
    lv_obj_add_flag(d, LV_OBJ_FLAG_CLICKABLE);      /* nothing under it is reached */
    s_pk.detail = d;
    lv_obj_add_event_cb(d, detail_deleted_cb, LV_EVENT_DELETE, held);

    char line[200];
    snprintf(line, sizeof(line), LV_SYMBOL_LEFT " %s", p->name[0] ? p->name : p->id);
    lv_obj_t *h = aos_label(d, line, aos_font_title, AOS_C_TEXT);
    lv_obj_set_size(h, lv_pct(100), lv_font_get_line_height(aos_font_title));
    lv_label_set_long_mode(h, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_add_flag(h, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(h, close_cb, LV_EVENT_CLICKED, NULL);

    /* two short lines, so the preview and the buttons fit the screen */
    snprintf(line, sizeof(line), "%s  %s", aos_shell_pkg_type_name(p->type), p->version);
    wrap(d, line, aos_font_small, AOS_C_DIM);
    if (p->author[0]) {
        snprintf(line, sizeof(line), _("By %s"), p->author);
        wrap(d, line, aos_font_small, AOS_C_DIM);
    }
    if (p->description[0]) {
        wrap(d, p->description, aos_font_small, AOS_C_TEXT);
    }

    if (!p->ok) {
        snprintf(line, sizeof(line), _("This package cannot be used: %s"), p->why);
        wrap(d, line, aos_font_body, AOS_C_ORANGE);
    } else {
        bool used = aos_shell_pkg_in_use(p);
        switch (p->type) {
        case AOS_SHELL_PKG_WALLPAPER:
            preview_picture(d, p->id, p->file, 180);
            aos_label(d, _("Use it on:"), aos_font_small, AOS_C_DIM);
            action(d, _("Lock screen"), AOS_C_ACCENT, AOS_SHELL_WP_LOCK);
            action(d, _("Home screen"), AOS_C_CARD2, AOS_SHELL_WP_HOME);
            break;
        case AOS_SHELL_PKG_FONT:
            preview_font(d, p->id);
            if (!used) {
                action(d, _("Use for the clock"), AOS_C_ACCENT, 0);
            }
            wrap(d, _("For the Minimal lock screen's clock."), aos_font_small, AOS_C_DIM);
            break;
        case AOS_SHELL_PKG_ANIMATION:
            preview_anim(d, p->id);
            if (!used) {
                action(d, _("Use it"), AOS_C_ACCENT, 0);
            }
            wrap(d, _("Behind the Minimal lock screen's clock, only while the screen is "
                      "lit: never when dimmed."), aos_font_small, AOS_C_DIM);
            break;
        case AOS_SHELL_PKG_THEME: {
            lv_obj_t *t = box(d);
            aos_label(t, _("This theme sets:"), aos_font_small, AOS_C_DIM);
            if (p->has_color) {
                lv_obj_t *row = lv_obj_create(t);
                lv_obj_remove_style_all(row);
                lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
                lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
                lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                                      LV_FLEX_ALIGN_CENTER);
                lv_obj_set_style_pad_column(row, 8, 0);
                lv_obj_t *sw = lv_obj_create(row);
                lv_obj_remove_style_all(sw);
                lv_obj_set_size(sw, 18, 18);
                lv_obj_set_style_radius(sw, LV_RADIUS_CIRCLE, 0);
                lv_obj_set_style_bg_color(sw, lv_color_hex(p->color), 0);
                lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, 0);
                snprintf(line, sizeof(line), _("Clock colour #%06X"), (unsigned)p->color);
                lv_obj_t *cl = aos_label(row, line, aos_font_small, AOS_C_TEXT);
                lv_obj_set_flex_grow(cl, 1);
                lv_label_set_long_mode(cl, LV_LABEL_LONG_MODE_WRAP);
            }
            if (p->clock24 >= 0) {
                aos_label(t, p->clock24 ? _("24-hour clock") : _("12-hour clock"),
                          aos_font_small, AOS_C_TEXT);
            }
            if (p->wp_lock[0]) {
                aos_label(t, _("Lock wallpaper"), aos_font_small, AOS_C_TEXT);
            }
            if (p->wp_home[0]) {
                aos_label(t, _("Home wallpaper"), aos_font_small, AOS_C_TEXT);
            }
            if (p->font[0]) {
                snprintf(line, sizeof(line), _("Clock font: %s"), p->font);
                wrap(t, line, aos_font_small, AOS_C_TEXT);
            }
            if (p->animation[0]) {
                snprintf(line, sizeof(line), _("Animated background: %s"), p->animation);
                wrap(t, line, aos_font_small, AOS_C_TEXT);
            }
            if (p->design[0]) {
                snprintf(line, sizeof(line), _("Lock screen design: %s"), p->design);
                wrap(t, line, aos_font_small, AOS_C_TEXT);
            }
            if (p->wp_lock[0]) {
                preview_picture(d, p->id, p->wp_lock, 120);
            } else if (p->wp_home[0]) {
                preview_picture(d, p->id, p->wp_home, 120);
            }
            action(d, used ? _("Apply again") : _("Apply theme"), AOS_C_ACCENT, 0);
            wrap(d, _("Each choice stays until you change it, also after another theme."),
                 aos_font_small, AOS_C_DIM);
            break;
        }
        default:
            break;
        }
        if (used) {
            action(d, _("Stop using"), AOS_C_CARD2, -1);
        }
    }

    /* the page owns what its preview opened */
    held->pic = s_pk.pic;
    held->font = s_pk.font;
    held->anim = s_pk.anim;
}

/* ------------------------------------------------------------------------ */
/* The list                                                                  */
/* ------------------------------------------------------------------------ */

static void row_cb(lv_event_t *e)
{
    aos_hal_activity();
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (i >= 0 && i < s_pk.count && !s_pk.detail) {
        detail_open(i);
    }
}

static void list_fill(void)
{
    if (!s_pk.list) {
        return;
    }
    lv_obj_clean(s_pk.list);
    free(s_pk.pkgs);
    s_pk.pkgs = NULL;
    s_pk.count = 0;
    if (!aos_hal_path_sd_root()) {
        wrap(s_pk.list, _("No card in the device: packages live on the card."),
             aos_font_body, AOS_C_DIM);
        return;
    }
    s_pk.pkgs = malloc(LIST_MAX * sizeof(aos_shell_pkg_t));
    if (!s_pk.pkgs) {
        wrap(s_pk.list, _("Not enough memory to list them."), aos_font_body, AOS_C_ORANGE);
        return;
    }
    s_pk.count = aos_shell_pkg_list(s_pk.pkgs, LIST_MAX, &s_pk.skipped);
    if (s_pk.count == 0) {
        wrap(s_pk.list, _("No packages on this card."), aos_font_body, AOS_C_DIM);
        return;
    }
    for (int i = 0; i < s_pk.count; i++) {
        const aos_shell_pkg_t *p = &s_pk.pkgs[i];
        lv_obj_t *r = box(s_pk.list);
        lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(r, AOS_C_CARD2, LV_STATE_PRESSED);
        lv_obj_add_event_cb(r, row_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
        lv_obj_t *n = aos_label(r, p->name[0] ? p->name : p->id, aos_font_body,
                                p->ok ? AOS_C_TEXT : AOS_C_DIM);
        lv_obj_set_width(n, lv_pct(100));
        lv_label_set_long_mode(n, LV_LABEL_LONG_MODE_DOTS);
        char line[160];
        if (p->ok) {
            snprintf(line, sizeof(line), "%s  %s%s", aos_shell_pkg_type_name(p->type),
                     p->version, aos_shell_pkg_in_use(p) ? _("  - in use") : "");
            wrap(r, line, aos_font_small, aos_shell_pkg_in_use(p) ? AOS_C_GREEN : AOS_C_DIM);
        } else {
            wrap(r, p->why, aos_font_small, AOS_C_ORANGE);
        }
        aos_make_decorative(n);
    }
    if (s_pk.skipped) {
        char line[64];
        snprintf(line, sizeof(line), _("%d more not shown"), s_pk.skipped);
        wrap(s_pk.list, line, aos_font_small, AOS_C_DIM);
    }
}

static void page_deleted_cb(lv_event_t *e)
{
    (void)e;
    s_pk.list = NULL;
    lv_obj_t *d = detail_release();
    if (d) {
        lv_obj_delete(d);               /* its delete event frees the preview */
    }
    free(s_pk.pkgs);
    s_pk.pkgs = NULL;
    s_pk.count = 0;
}

void aos_shell_packages_page(lv_obj_t *parent)
{
    wrap(parent, _("Wallpapers, themes, clock fonts and animated backgrounds, from the "
                   "card's pocketos/packages folder. Tap one to see it before using it."),
         aos_font_small, AOS_C_DIM);
    s_pk.list = lv_obj_create(parent);
    lv_obj_remove_style_all(s_pk.list);
    lv_obj_set_size(s_pk.list, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(s_pk.list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_pk.list, 8, 0);
    lv_obj_remove_flag(s_pk.list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_pk.list, page_deleted_cb, LV_EVENT_DELETE, NULL);
    list_fill();
}

bool aos_shell_packages_page_back(void)
{
    if (s_pk.detail) {
        detail_close();
        return true;
    }
    return false;
}
