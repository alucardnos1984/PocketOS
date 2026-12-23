/*
 * PocketOS - the launcher (Beta 1.1, docs/LAUNCHER.md).
 *
 * Two pages in one frame:
 *   the home      the PocketOS name, the favourite and the recently used
 *                 apps when there are any, and the eight category tiles;
 *   a category    a list of its apps, its name at the top as the way back,
 *                 sliding in over the home.
 * aos_ui.c slides and hides the frame aos_launcher_create() returns and never
 * looks inside it.
 *
 * The apps are the registered ones (built in, and the card's modules), in
 * the category aos_shell_categories.c gives each, sorted by their
 * descriptor's order and then by name. An app whose category is hidden (it
 * needs a speaker the board lacks, or the card's categories.txt hides it)
 * is in no list.
 *
 * Inherited from AmoledOS and removed in Beta 1.1 (D-19): the grid and
 * honeycomb styles, menu.txt's order and folders and the folder icons. Their
 * exported names stay as stubs (aos_launcher_compat.c), so the card modules'
 * compatibility identifier does not change.
 *
 * A long press on an app, in a list or in the favourites, pins or unpins it.
 */
#include "aos_ui.h"
#include "aos_theme.h"
#include "aos_hal.h"
#include "aos_i18n.h"
#include "aos_internal.h"
#include "aos_shell.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* The list was laid out for a 368 px wide screen: 40 px left, a 66 px icon,
 * a 20 px gap and the 28 px font left a 94 px name column on the 1.91-M's
 * 240 px, and LVGL broke the names inside words ("Activit / y", "Stopw /
 * atch"). Below 300 px the list uses a 52 px icon, smaller margins and the
 * 20 px font on one line: a 152 px column. Wider screens keep the original
 * layout. */
#define LIST_NARROW     (AOS_SCREEN_W < 300)
#define ROW_H           (LIST_NARROW ? 72 : 92)
#define ICON_LIST       (LIST_NARROW ? 52 : 66)
#define LIST_PAD_LEFT   (LIST_NARROW ? 14 : 40)
#define LIST_ROW_W      (AOS_SCREEN_W - (LIST_NARROW ? 24 : 40))
#define LIST_GAP        (LIST_NARROW ? 12 : 20)
#define LIST_TEXT_W     (LIST_ROW_W - ICON_LIST - LIST_GAP - (LIST_NARROW ? 0 : 20))

/* --------------------------------------------------------------------------
 * The ends of a list fade
 *
 * Opacity only, on the row's children. transform_* and opa_layered make LVGL
 * draw the object into a layer of its own (a buffer, a memset, a composite):
 * the first version did that to whole rows and froze the board the moment
 * the menu opened (task_wdt on taskLVGL). Plain opacity is multiplied into
 * each draw and costs nothing. It is written only when it changes:
 * lv_obj_set_style_opa() invalidates even when given the same value, and
 * with every row invalidated on every scroll event LVGL's invalid-area
 * buffer overflowed and the whole screen was repainted on each frame.
 * -------------------------------------------------------------------------- */

static void apply_falloff(lv_obj_t *row, int32_t distance, int32_t fade_span)
{
    int32_t opa = LV_OPA_COVER;
    if (distance > 0) {
        int32_t over = distance > fade_span ? fade_span : distance;
        opa = LV_OPA_COVER - (LV_OPA_COVER - 40) * over / fade_span;
    }
    uint32_t count = lv_obj_get_child_count(row);
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *child = lv_obj_get_child(row, i);
        if (lv_obj_get_style_opa(child, 0) == (lv_opa_t)opa) {
            continue;
        }
        lv_obj_set_style_opa(child, (lv_opa_t)opa, 0);
    }
}

static void list_scroll_cb(lv_event_t *event)
{
    lv_obj_t *cont = lv_event_get_target(event);
    lv_area_t cont_area;
    lv_obj_get_coords(cont, &cont_area);
    const int32_t top    = cont_area.y1;
    const int32_t bottom = cont_area.y2;

    uint32_t count = lv_obj_get_child_count(cont);
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *child = lv_obj_get_child(cont, i);
        lv_area_t area;
        lv_obj_get_coords(child, &area);
        int32_t center = (area.y1 + area.y2) / 2;
        int32_t distance = 0;
        if (center < top + ROW_H) {
            distance = (top + ROW_H) - center;
        } else if (center > bottom - ROW_H) {
            distance = center - (bottom - ROW_H);
        }
        apply_falloff(child, distance, ROW_H + 40);
    }
}

/* --------------------------------------------------------------------------
 * The launcher's state
 *
 * One launcher exists at a time, so its pieces are file statics, cleared when
 * the frame is deleted. The open category is kept apart from them: the
 * launcher is rebuilt when an app arrives or the card changes, and a category
 * an app was opened from has to be open again when that app closes.
 * -------------------------------------------------------------------------- */

static lv_obj_t *s_frame;
static lv_obj_t *s_top;                 /* the home */
static lv_obj_t *s_folder_page;         /* the open category's page, or NULL */
static int       s_open_cat = -1;       /* survives a rebuild */
static uint32_t  s_lists_built;         /* aos_shell_lists_generation() the home shows */

#define PAGE_ANIM_MS    220

static void open_category(int cat, bool animate);
static void rebuild_home_async(void *unused);

static void open_cb(lv_event_t *event)
{
    const char *id = (const char *)lv_event_get_user_data(event);
    aos_hal_activity();
    aos_ui_open(id);
}

/* A long press pins or unpins the app. LVGL still sends CLICKED after a long
 * press, so the apps open on SHORT_CLICKED. */
static void pin_cb(lv_event_t *event)
{
    const char *id = (const char *)lv_event_get_user_data(event);
    aos_hal_activity();
    switch (aos_shell_favorite_toggle(id)) {
    case AOS_SHELL_FAV_ADDED:
        aos_ui_toast(_("Added to favourites"), 1400);
        break;
    case AOS_SHELL_FAV_REMOVED:
        aos_ui_toast(_("Removed from favourites"), 1400);
        break;
    case AOS_SHELL_FAV_FULL:
        aos_ui_toast(_("Favourites are full: unpin one first"), 2000);
        return;
    default:
        return;
    }
    /* Not from inside the event: the object pressed may be on the home that
     * is about to be rebuilt. */
    lv_async_call(rebuild_home_async, NULL);
}

static void back_cb(lv_event_t *event)
{
    (void)event;
    aos_hal_activity();
    aos_launcher_close_folder(true);
}

/* An app's tap target: SHORT_CLICKED opens it, LONG_PRESSED pins it. */
static lv_obj_t *make_app_cell(lv_obj_t *parent, const aos_app_t *app)
{
    lv_obj_t *cell = lv_obj_create(parent);
    lv_obj_remove_style_all(cell);
    lv_obj_add_flag(cell, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(cell, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_remove_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(cell, open_cb, LV_EVENT_SHORT_CLICKED, (void *)app->desc.id);
    lv_obj_add_event_cb(cell, pin_cb, LV_EVENT_LONG_PRESSED, (void *)app->desc.id);
    return cell;
}

/* --------------------------------------------------------------------------
 * The apps of a category
 * -------------------------------------------------------------------------- */

static int app_cmp(const void *a, const void *b)
{
    const aos_app_t *x = *(const aos_app_t *const *)a;
    const aos_app_t *y = *(const aos_app_t *const *)b;
    if (x->desc.order != y->desc.order) {
        return x->desc.order < y->desc.order ? -1 : 1;
    }
    int c = strcasecmp(_(x->desc.name), _(y->desc.name));
    return c ? c : strcmp(x->desc.id, y->desc.id);
}

/* The registered apps in 'cat', sorted, into out (up to max). With cat < 0
 * nothing is copied; counts, when given, gets every category's total. */
static int category_apps(int cat, const aos_app_t **out, int max, int counts[AOS_SHELL_CAT_COUNT])
{
    int n = 0;
    int total = aos_ui_app_count();
    for (int i = 0; i < total; i++) {
        const aos_app_t *app = aos_ui_app_at(i);
        if (!app || !app->desc.id) {
            continue;
        }
        int c = aos_shell_app_category(app->desc.id);
        if (counts && c >= 0 && c < AOS_SHELL_CAT_COUNT) {
            counts[c]++;
        }
        if (c == cat && out && n < max) {
            out[n++] = app;
        }
    }
    if (out && n > 1) {
        qsort(out, (size_t)n, sizeof(*out), app_cmp);
    }
    return n;
}

/* The app for a saved id, if it is installed and shown in some category. */
static const aos_app_t *shown_app(const char *id)
{
    const aos_app_t *app = aos_ui_app_find(id);
    if (!app || aos_shell_app_category(id) < 0) {
        return NULL;
    }
    return app;
}

/* --------------------------------------------------------------------------
 * A category's page, built a few rows at a time
 *
 * Measured on the board: a row costs ~14 ms to build (the icon, the label,
 * the flex layout). Built all at once, 245 rows held the UI task for over
 * three seconds and the watchdog restarted the watch. So a page builds the
 * rows that can be on screen when it opens, and a timer adds the rest a
 * handful per tick: the screen answers the whole time.
 * -------------------------------------------------------------------------- */

#define FIRST_ROWS      10      /* more than one screen shows */
#define CHUNK_ROWS      4       /* per tick afterwards: ~60 ms on the board */

typedef struct {
    const aos_app_t **apps;     /* our copy */
    int         count;
    int         next;           /* first row not built yet */
    int         category;
    lv_timer_t *timer;
    uint64_t    t0;
} page_t;

static void add_row(lv_obj_t *cont, const aos_app_t *app)
{
    lv_obj_t *row = make_app_cell(cont, app);
    lv_obj_set_size(row, LIST_ROW_W, ROW_H);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, LIST_GAP, 0);

    lv_obj_t *icon = aos_icon_create(row, &app->desc, ICON_LIST);
    lv_obj_set_style_transform_scale(icon, 244, LV_STATE_PRESSED);
    lv_obj_set_style_transform_pivot_x(icon, ICON_LIST / 2, LV_STATE_PRESSED);
    lv_obj_set_style_transform_pivot_y(icon, ICON_LIST / 2, LV_STATE_PRESSED);

    const lv_font_t *font = LIST_NARROW ? aos_font_body : aos_font_title;
    lv_obj_t *label = aos_label(row, _(app->desc.name), font, AOS_C_TEXT);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(label, LIST_TEXT_W);
    if (LIST_NARROW) {
        /* One line: with the height free, DOTS wraps instead of cutting. */
        lv_obj_set_height(label, lv_font_get_line_height(font));
    }
}

static void add_rows(lv_obj_t *cont, page_t *pg, int n)
{
    int end = pg->next + n;
    if (end > pg->count) {
        end = pg->count;
    }
    for (; pg->next < end; pg->next++) {
        add_row(cont, pg->apps[pg->next]);
    }
    /* the fading, with the layout already resolved */
    lv_obj_update_layout(cont);
    lv_obj_send_event(cont, LV_EVENT_SCROLL, NULL);
}

static void page_timer_cb(lv_timer_t *t)
{
    lv_obj_t *cont = (lv_obj_t *)lv_timer_get_user_data(t);
    page_t *pg = (page_t *)lv_obj_get_user_data(cont);
    add_rows(cont, pg, CHUNK_ROWS);
    if (pg->next >= pg->count) {
        lv_timer_delete(t);
        pg->timer = NULL;
        aos_hal_log("ui", "page complete: %d rows, %u ms", pg->count,
                    (unsigned)(aos_hal_uptime_ms() - pg->t0));
    }
}

static void page_deleted_cb(lv_event_t *event)
{
    page_t *pg = (page_t *)lv_event_get_user_data(event);
    if (pg->timer) {
        lv_timer_delete(pg->timer);
    }
    free(pg->apps);
    free(pg);
}

static lv_obj_t *make_category_page(lv_obj_t *parent, int cat)
{
    lv_obj_t *cont = lv_obj_create(parent);
    lv_obj_remove_style_all(cont);
    lv_obj_set_size(cont, AOS_SCREEN_W, AOS_SCREEN_H);
    lv_obj_set_pos(cont, 0, 0);
    lv_obj_set_style_bg_color(cont, AOS_C_BG, 0);
    lv_obj_set_style_bg_opa(cont, LV_OPA_COVER, 0);
    lv_obj_add_flag(cont, LV_OBJ_FLAG_SCROLL_MOMENTUM);
    lv_obj_set_style_clip_corner(cont, true, 0);
    lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(cont, 6, 0);
    lv_obj_set_style_pad_top(cont, 44, 0);
    lv_obj_set_style_pad_bottom(cont, 60, 0);
    lv_obj_set_style_pad_left(cont, LIST_PAD_LEFT, 0);
    lv_obj_set_scroll_dir(cont, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(cont, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(cont, list_scroll_cb, LV_EVENT_SCROLL, NULL);

    /* The name, which also goes back: a row of its own, so the fading
     * treats it like any other. */
    lv_obj_t *head = lv_obj_create(cont);
    lv_obj_remove_style_all(head);
    lv_obj_set_size(head, LIST_ROW_W, 56);
    lv_obj_t *hdr = lv_label_create(head);
    char text[64];
    snprintf(text, sizeof(text), LV_SYMBOL_LEFT "  %s", aos_shell_category_name(cat));
    lv_label_set_text(hdr, text);
    lv_obj_set_style_text_font(hdr, aos_font_title, 0);
    lv_obj_set_style_text_color(hdr, AOS_C_TEXT, 0);
    lv_label_set_long_mode(hdr, LV_LABEL_LONG_DOT);
    lv_obj_set_width(hdr, LIST_ROW_W - 40);
    lv_obj_align(hdr, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_add_flag(hdr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(hdr, 12);
    lv_obj_add_event_cb(hdr, back_cb, LV_EVENT_CLICKED, NULL);

    page_t *pg = calloc(1, sizeof(*pg));
    const aos_app_t **apps = malloc(sizeof(*apps) * AOS_MAX_APPS);
    if (!pg || !apps) {
        free(pg);
        free(apps);
        return cont;                        /* an empty page beats a crash */
    }
    pg->apps = apps;
    pg->count = category_apps(cat, apps, AOS_MAX_APPS, NULL);
    pg->category = cat;
    pg->t0 = aos_hal_uptime_ms();
    lv_obj_set_user_data(cont, pg);
    lv_obj_add_event_cb(cont, page_deleted_cb, LV_EVENT_DELETE, pg);

    if (pg->count == 0) {
        /* no app in it is installed: the card is out, or holds none */
        lv_obj_t *none = aos_label(cont, _("Todavía no hay apps aquí"), aos_font_small, AOS_C_DIM);
        lv_obj_set_width(none, LIST_ROW_W - 20);
        lv_label_set_long_mode(none, LV_LABEL_LONG_MODE_WRAP);
    }
    add_rows(cont, pg, FIRST_ROWS);
    if (pg->next < pg->count) {
        pg->timer = lv_timer_create(page_timer_cb, 1, cont);
    }
    return cont;
}

/* --------------------------------------------------------------------------
 * The home
 * -------------------------------------------------------------------------- */

#define HOME_PAD        10
#define HOME_GAP        10
#define HOME_TOP        (30 + 50)       /* the status bar, then the name */
#define HOME_ICON       44
#define STRIP_COLS      4
#define STRIP_ICON      48
#define STRIP_CELL_H    (STRIP_ICON + 10)
#define STRIP_TITLE_H   24

static void category_cb(lv_event_t *event)
{
    aos_hal_activity();
    open_category((int)(intptr_t)lv_event_get_user_data(event), true);
}

/* "Pocket" in white and "OS" in red, as on the boot logo. */
static void make_wordmark(lv_obj_t *parent)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 34);
    aos_label(row, "Pocket", aos_font_title, AOS_C_TEXT);
    aos_label(row, "OS", aos_font_title, AOS_C_RED);
    aos_make_decorative(row);
}

/* A titled row (or two) of app icons, from y; returns the y under it.
 * Nothing, and y unchanged, without apps. Icons only, like a dock: at 55 px
 * a cell held four letters of a name in the small font ("Stop...", "Calc..."),
 * which said less than the icon. */
static int32_t make_strip(lv_obj_t *home, int32_t y, const char *title,
                          const aos_app_t *const *apps, int n)
{
    if (n <= 0) {
        return y;
    }
    lv_obj_t *t = aos_label(home, title, aos_font_small, AOS_C_DIM);
    lv_obj_set_pos(t, HOME_PAD + 4, y);
    y += STRIP_TITLE_H;

    const int32_t cell_w = (AOS_SCREEN_W - 2 * HOME_PAD) / STRIP_COLS;
    for (int i = 0; i < n; i++) {
        lv_obj_t *cell = make_app_cell(home, apps[i]);
        lv_obj_set_size(cell, cell_w, STRIP_CELL_H);
        lv_obj_set_pos(cell, HOME_PAD + (i % STRIP_COLS) * cell_w,
                       y + (i / STRIP_COLS) * STRIP_CELL_H);
        lv_obj_t *icon = aos_icon_create(cell, &apps[i]->desc, STRIP_ICON);
        lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 0);
        lv_obj_set_style_transform_scale(icon, 240, LV_STATE_PRESSED);
        lv_obj_set_style_transform_pivot_x(icon, STRIP_ICON / 2, LV_STATE_PRESSED);
        lv_obj_set_style_transform_pivot_y(icon, STRIP_ICON / 2, LV_STATE_PRESSED);
    }
    int rows = (n + STRIP_COLS - 1) / STRIP_COLS;
    return y + rows * STRIP_CELL_H + HOME_GAP;
}

static lv_obj_t *make_home(lv_obj_t *parent)
{
    uint64_t t0 = aos_hal_uptime_ms();
    lv_obj_t *home = lv_obj_create(parent);
    lv_obj_remove_style_all(home);
    lv_obj_set_size(home, AOS_SCREEN_W, AOS_SCREEN_H);
    lv_obj_set_pos(home, 0, 0);
    lv_obj_set_style_bg_color(home, AOS_C_BG, 0);
    lv_obj_set_style_bg_opa(home, LV_OPA_COVER, 0);
    lv_obj_set_scrollbar_mode(home, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_dir(home, LV_DIR_VER);
    lv_obj_add_flag(home, LV_OBJ_FLAG_SCROLL_MOMENTUM);
    /* The wallpaper stays put while the strips and tiles scroll over it. */
    lv_obj_t *wp = aos_shell_wallpaper_add(home, AOS_SHELL_WP_HOME);
    if (wp) {
        lv_obj_add_flag(wp, LV_OBJ_FLAG_FLOATING);
    }
    make_wordmark(home);

    /* The favourites and the recent apps, those installed and shown. A
     * recent app that is also a favourite is not repeated. */
    const char *ids[AOS_SHELL_FAV_MAX];
    const aos_app_t *favs[AOS_SHELL_FAV_MAX];
    const aos_app_t *recent[AOS_SHELL_RECENT_MAX];
    int nf = 0, nr = 0;
    int k = aos_shell_favorites(ids, AOS_SHELL_FAV_MAX);
    for (int i = 0; i < k; i++) {
        const aos_app_t *a = shown_app(ids[i]);
        if (a) {
            favs[nf++] = a;
        }
    }
    k = aos_shell_recent(ids, AOS_SHELL_RECENT_MAX);
    for (int i = 0; i < k; i++) {
        const aos_app_t *a = shown_app(ids[i]);
        if (a && !aos_shell_favorite_is(ids[i])) {
            recent[nr++] = a;
        }
    }
    int32_t y = HOME_TOP;
    y = make_strip(home, y, _("Favourites"), favs, nf);
    y = make_strip(home, y, _("Recent"), recent, nr);

    int counts[AOS_SHELL_CAT_COUNT] = { 0 };
    category_apps(-1, NULL, 0, counts);

    /* The tiles keep the size they have on a home with nothing above them,
     * so the strips push them down and the home scrolls. */
    const int32_t tile_w = (AOS_SCREEN_W - 2 * HOME_PAD - HOME_GAP) / 2;
    const int32_t tile_h = (AOS_SCREEN_H - HOME_TOP - HOME_PAD - 3 * HOME_GAP) / 4;
    /* A vector icon where the firmware has one that reads at 44 px; a
     * font glyph for the rest (the Wi-Fi, photos and settings vectors left
     * an empty circle at this size). */
    static const aos_icon_id_t ICON[AOS_SHELL_CAT_COUNT] = {
        AOS_ICON_GAMEPAD, AOS_ICON_CALC, AOS_ICON_NONE, AOS_ICON_NONE,
        AOS_ICON_CLOCK, AOS_ICON_NONE, AOS_ICON_PET, AOS_ICON_NONE,
    };
    static const char *const GLYPH[AOS_SHELL_CAT_COUNT] = {
        "", "", LV_SYMBOL_WIFI, LV_SYMBOL_IMAGE,
        "", LV_SYMBOL_DIRECTORY, "", LV_SYMBOL_SETTINGS,
    };
    for (int cat = 0; cat < AOS_SHELL_CAT_COUNT; cat++) {
        lv_obj_t *tile = lv_obj_create(home);
        lv_obj_remove_style_all(tile);
        lv_obj_set_size(tile, tile_w, tile_h);
        lv_obj_set_pos(tile, HOME_PAD + (cat % 2) * (tile_w + HOME_GAP),
                       y + (cat / 2) * (tile_h + HOME_GAP));
        lv_obj_set_style_radius(tile, 20, 0);
        lv_obj_set_style_bg_color(tile, AOS_C_CARD, 0);
        lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(tile, AOS_C_CARD2, LV_STATE_PRESSED);
        lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(tile, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(tile, 2, 0);
        lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);

        /* the icon goes through the app icon code: same circle, gradient
         * and vector drawing as the apps', and no bitmaps */
        char id[24];
        snprintf(id, sizeof(id), "pocketos.cat%d", cat);
        aos_app_desc_t d = {
            .id = id, .name = "", .icon = GLYPH[cat],
            .icon_vec = ICON[cat],
            .color_a = aos_shell_category_color(cat),
            .color_b = aos_shell_category_color2(cat),
        };
        aos_icon_create(tile, &d, HOME_ICON);
        lv_obj_t *name = aos_label(tile, aos_shell_category_name(cat), aos_font_body, AOS_C_TEXT);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        lv_obj_set_style_max_width(name, tile_w - 12, 0);
        char sub[24];
        snprintf(sub, sizeof(sub), "%d %s", counts[cat], counts[cat] == 1 ? _("app") : _("apps"));
        aos_label(tile, sub, aos_font_small, AOS_C_DIM);

        aos_make_decorative(tile);
        lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(tile, category_cb, LV_EVENT_CLICKED, (void *)(intptr_t)cat);
    }
    /* Room under the last row, as on a home without strips. */
    if (nf || nr) {
        lv_obj_t *end = lv_obj_create(home);
        lv_obj_remove_style_all(end);
        lv_obj_set_size(end, 1, HOME_PAD);
        lv_obj_set_pos(end, 0, y + 4 * tile_h + 3 * HOME_GAP);
    } else {
        lv_obj_remove_flag(home, LV_OBJ_FLAG_SCROLLABLE);
    }
    s_lists_built = aos_shell_lists_generation();
    aos_hal_log("ui", "home built: %d favourites, %d recent, %u ms", nf, nr,
                (unsigned)(aos_hal_uptime_ms() - t0));
    return home;
}

/* The home again, in place, under the category page if one is open. */
static void rebuild_home(void)
{
    if (!s_frame) {
        return;
    }
    if (s_top) {
        lv_obj_delete(s_top);
    }
    s_top = make_home(s_frame);
    lv_obj_move_to_index(s_top, 0);
    if (s_folder_page && lv_obj_get_x(s_folder_page) == 0 &&
        !lv_anim_get(s_folder_page, NULL)) {
        lv_obj_add_flag(s_top, LV_OBJ_FLAG_HIDDEN);
    }
}

static void rebuild_home_async(void *unused)
{
    (void)unused;
    aos_shell_launcher_sync();
}

void aos_shell_launcher_sync(void)
{
    if (s_frame && s_lists_built != aos_shell_lists_generation()) {
        rebuild_home();
    }
}

static void frame_deleted_cb(lv_event_t *event)
{
    (void)event;
    s_frame = NULL;
    s_top = NULL;
    s_folder_page = NULL;
}

lv_obj_t *aos_launcher_create(lv_obj_t *parent, aos_launcher_style_t style)
{
    (void)style;                /* the list is the only style since Beta 1.1 */
    lv_obj_t *frame = lv_obj_create(parent);
    lv_obj_remove_style_all(frame);
    lv_obj_set_size(frame, AOS_SCREEN_W, AOS_SCREEN_H);
    lv_obj_set_pos(frame, 0, 0);
    lv_obj_remove_flag(frame, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(frame, frame_deleted_cb, LV_EVENT_DELETE, NULL);
    s_frame = frame;
    s_folder_page = NULL;
    s_top = make_home(frame);

    /* A category that was open when the launcher went stale opens again,
     * without the animation: it never visibly closed. */
    if (s_open_cat >= 0) {
        open_category(s_open_cat, false);
    }
    return frame;
}

/* --------------------------------------------------------------------------
 * Opening and closing a category
 * -------------------------------------------------------------------------- */

static void anim_x_cb(void *obj, int32_t v)
{
    lv_obj_set_x((lv_obj_t *)obj, v);
}

/* The home stops being drawn once the category covers it. */
static void page_shown_cb(lv_anim_t *a)
{
    (void)a;
    if (s_top && s_folder_page) {
        lv_obj_add_flag(s_top, LV_OBJ_FLAG_HIDDEN);
    }
}

static void page_gone_cb(lv_anim_t *a)
{
    lv_obj_delete((lv_obj_t *)a->var);
}

static void slide_x(lv_obj_t *obj, int32_t from, int32_t to, lv_anim_completed_cb_t done)
{
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, PAGE_ANIM_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, anim_x_cb);
    lv_anim_set_completed_cb(&a, done);
    lv_anim_start(&a);
}

static void open_category(int cat, bool animate)
{
    if (!s_frame || cat < 0 || cat >= AOS_SHELL_CAT_COUNT) {
        s_open_cat = -1;
        return;
    }
    if (s_folder_page) {
        lv_obj_delete(s_folder_page);
        s_folder_page = NULL;
    }
    uint64_t t0 = aos_hal_uptime_ms();
    s_folder_page = make_category_page(s_frame, cat);
    aos_hal_log("ui", "category %d opened, %u ms", cat,
                (unsigned)(aos_hal_uptime_ms() - t0));
    s_open_cat = cat;
    if (animate) {
        lv_obj_remove_flag(s_top, LV_OBJ_FLAG_HIDDEN);
        slide_x(s_folder_page, AOS_SCREEN_W, 0, page_shown_cb);
    } else {
        lv_obj_add_flag(s_top, LV_OBJ_FLAG_HIDDEN);
    }
}

bool aos_launcher_close_folder(bool animate)
{
    s_open_cat = -1;
    if (!s_folder_page) {
        return false;
    }
    lv_obj_t *page = s_folder_page;
    s_folder_page = NULL;
    if (s_top) {
        lv_obj_remove_flag(s_top, LV_OBJ_FLAG_HIDDEN);
    }
    if (animate) {
        lv_anim_delete(page, anim_x_cb);
        slide_x(page, lv_obj_get_x(page), AOS_SCREEN_W, page_gone_cb);
    } else {
        lv_obj_delete(page);
    }
    return true;
}
