/* aos_shell_personal.c - PocketOS Personalization: wallpapers, the clock
 * colour and the 12/24-hour clock (docs/PERSONALIZATION.md).
 *
 * Wallpapers are pictures on the microSD, in pocketos/wallpapers/. Nothing
 * here writes to the card. A wallpaper is checked before it is decoded:
 *
 *   - the name: letters, digits, space, '.', '_', '-'; under 48 characters;
 *     no leading dot; ending .jpg, .jpeg, .png or .bmp. No '/', so no path
 *     can leave the folder;
 *   - the file: a regular file of at most 1 MB;
 *   - the picture: its header read by LVGL's decoders, at most the screen's
 *     size (240 x 536). A smaller one is centred on black.
 *
 * A wallpaper that passes is decoded ONCE into a screen-sized RGB565 buffer
 * (257 KB, PSRAM on the board) and kept, so neither screen decodes from
 * the card while drawing: the JPEG decoder streams, and pointing an image
 * at the file would re-read it on every frame (aos_app_photos.c measured
 * 2.9 s a frame). Lock and home share the buffer when they use the same
 * file. Anything that fails (no card, a missing or bad file, no memory)
 * leaves that screen on black; the saved choice is kept, so the wallpaper
 * comes back when the card does. */

#include "aos_shell.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>

#include "aos_hal.h"
#include "aos_i18n.h"
#include "aos_theme.h"
#include "lvgl.h"
#include "src/misc/cache/instance/lv_image_cache.h"   /* lv_image_cache_drop() */

#define WP_DIR_REL      "pocketos/wallpapers"
#define WP_FILE_MAX     (1024 * 1024)
#define SENTINEL        0xF81Fu         /* RGB565 magenta: "nothing drawn here" */

static const char *const PREF_KEY[AOS_SHELL_WP_COUNT] = { "wp_lock", "wp_home" };

typedef struct {
    char           name[AOS_SHELL_WP_NAME];    /* the file this holds, "" = none */
    lv_image_dsc_t dsc;
    uint8_t       *pixels;
    bool           tried;                      /* loaded or failed: do not retry */
    char           why[64];                    /* why it failed, for Settings */
} wp_slot_t;

static wp_slot_t s_wp[AOS_SHELL_WP_COUNT];
static uint32_t  s_generation = 1;

/* The images on screen showing a wallpaper. Before a buffer is freed they
 * are pointed at the new one (or hidden), so none is ever drawn from freed
 * memory, not even the lock screen waiting hidden under Settings. */
#define LIVE_MAX 6
static struct {
    lv_obj_t      *pic;
    aos_shell_wp_t which;
} s_live[LIVE_MAX];

/* --------------------------------------------------------------------------
 * The clock colour and the 12/24-hour clock
 * -------------------------------------------------------------------------- */

static const struct {
    const char *name;
    uint32_t    rgb;
} COLORS[] = {
    { N_("Blanco"),   0xFFFFFF },
    { N_("Rojo"),     0xFF3B30 },
    { N_("Ámbar"),    0xFF9F0A },
    { N_("Verde"),    0x30D158 },
    { N_("Azul"),     0x0A84FF },
    { N_("Violeta"),  0xBF5AF2 },
};
#define COLOR_COUNT ((int)(sizeof(COLORS) / sizeof(COLORS[0])))

int aos_shell_clock_color_count(void)
{
    return COLOR_COUNT;
}

int aos_shell_clock_color_index(void)
{
    int32_t v = 0, rgb = 0;
    aos_hal_pref_get_i32("lockcol", &v);
    if (v == -1 && aos_hal_pref_get_i32("lockrgb", &rgb)) {
        return -1;                      /* a theme's own colour */
    }
    return (v >= 0 && v < COLOR_COUNT) ? (int)v : 0;
}

uint32_t aos_shell_clock_rgb(void)
{
    int index = aos_shell_clock_color_index();
    if (index < 0) {
        int32_t rgb = 0;
        aos_hal_pref_get_i32("lockrgb", &rgb);
        return (uint32_t)rgb & 0xFFFFFFu;
    }
    return COLORS[index].rgb;
}

void aos_shell_clock_rgb_set(uint32_t rgb)
{
    rgb &= 0xFFFFFFu;
    for (int i = 0; i < COLOR_COUNT; i++) {
        if (COLORS[i].rgb == rgb) {
            aos_shell_clock_color_set(i);   /* one of the six: its swatch */
            return;
        }
    }
    aos_hal_pref_set_i32("lockrgb", (int32_t)rgb);
    aos_hal_pref_set_i32("lockcol", -1);
    s_generation++;
}

uint32_t aos_shell_clock_color_at(int index)
{
    return (index >= 0 && index < COLOR_COUNT) ? COLORS[index].rgb : COLORS[0].rgb;
}

const char *aos_shell_clock_color_name(int index)
{
    return _((index >= 0 && index < COLOR_COUNT) ? COLORS[index].name : COLORS[0].name);
}

void aos_shell_clock_color_set(int index)
{
    if (index < 0 || index >= COLOR_COUNT) {
        return;
    }
    aos_hal_pref_set_i32("lockcol", index);
    s_generation++;
}

bool aos_shell_clock_24h(void)
{
    int32_t v = 1;
    aos_hal_pref_get_i32("clock24", &v);
    return v != 0;
}

void aos_shell_clock_24h_set(bool on)
{
    aos_hal_pref_set_i32("clock24", on ? 1 : 0);
    s_generation++;
}

uint32_t aos_shell_personal_generation(void)
{
    return s_generation;
}

/* --------------------------------------------------------------------------
 * Wallpapers
 * -------------------------------------------------------------------------- */

bool aos_shell_wallpaper_name_ok(const char *name)
{
    if (!name || !name[0] || name[0] == '.') {
        return false;
    }
    size_t len = strnlen(name, AOS_SHELL_WP_NAME);
    if (len >= AOS_SHELL_WP_NAME) {
        return false;
    }
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)name[i];
        if (!(isalnum(c) || c == ' ' || c == '.' || c == '_' || c == '-')) {
            return false;
        }
    }
    const char *dot = strrchr(name, '.');
    return dot && (strcasecmp(dot, ".jpg") == 0 || strcasecmp(dot, ".jpeg") == 0 ||
                   strcasecmp(dot, ".png") == 0 || strcasecmp(dot, ".bmp") == 0);
}

static bool wp_dir(char *out, size_t len)
{
    const char *root = aos_hal_path_sd_root();
    if (!root) {
        return false;
    }
    snprintf(out, len, "%s/" WP_DIR_REL, root);
    return true;
}

static int name_cmp(const void *a, const void *b)
{
    return strcasecmp((const char *)a, (const char *)b);
}

int aos_shell_wallpaper_list(char (*names)[AOS_SHELL_WP_NAME], int max)
{
    char dir_path[160];
    if (!names || max <= 0 || !wp_dir(dir_path, sizeof(dir_path))) {
        return 0;
    }
    DIR *dir = opendir(dir_path);
    if (!dir) {
        return 0;
    }
    int n = 0;
    struct dirent *e;
    while (n < max && (e = readdir(dir)) != NULL) {
        if (aos_shell_wallpaper_name_ok(e->d_name)) {
            size_t len = strnlen(e->d_name, AOS_SHELL_WP_NAME - 1);   /* checked above */
            memcpy(names[n], e->d_name, len);
            names[n][len] = '\0';
            n++;
        }
    }
    closedir(dir);
    qsort(names, (size_t)n, AOS_SHELL_WP_NAME, name_cmp);
    return n;
}

static void live_update(aos_shell_wp_t which)
{
    wp_slot_t *s = &s_wp[which];
    for (int i = 0; i < LIVE_MAX; i++) {
        if (!s_live[i].pic || s_live[i].which != which) {
            continue;
        }
        lv_obj_t *box = lv_obj_get_parent(s_live[i].pic);
        lv_image_set_src(s_live[i].pic, NULL);
        if (s->pixels) {
            lv_image_set_src(s_live[i].pic, &s->dsc);
            lv_obj_remove_flag(box, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(box, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void live_forget_cb(lv_event_t *e)
{
    lv_obj_t *pic = lv_event_get_target(e);
    for (int i = 0; i < LIVE_MAX; i++) {
        if (s_live[i].pic == pic) {
            s_live[i].pic = NULL;
        }
    }
}

static void slot_free(wp_slot_t *s)
{
    lv_image_cache_drop(&s->dsc);
    /* the other screen may be showing the same pixels */
    for (int i = 0; i < AOS_SHELL_WP_COUNT; i++) {
        if (&s_wp[i] != s && s_wp[i].pixels == s->pixels) {
            s->pixels = NULL;
        }
    }
    free(s->pixels);
    s->pixels = NULL;
    memset(&s->dsc, 0, sizeof(s->dsc));
}

/* Decode name into s; false with s->why set when it cannot be shown. */
static bool slot_load(wp_slot_t *s, const char *name)
{
    s->why[0] = '\0';
    bool from_pkg = aos_shell_pkg_is_ref(name);    /* docs/PACKAGES.md */
    if (!from_pkg && !aos_shell_wallpaper_name_ok(name)) {
        snprintf(s->why, sizeof(s->why), "%s", _("nombre no válido"));
        return false;
    }
    /* the same file already decoded for the other screen */
    for (int i = 0; i < AOS_SHELL_WP_COUNT; i++) {
        if (&s_wp[i] != s && s_wp[i].pixels && strcmp(s_wp[i].name, name) == 0) {
            s->pixels = s_wp[i].pixels;
            s->dsc = s_wp[i].dsc;
            return true;
        }
    }
    char dir_path[160];
    char path[288];
    if (from_pkg) {
        if (!aos_shell_pkg_picture_path(name, path, sizeof(path), s->why, sizeof(s->why))) {
            return false;
        }
    } else if (!wp_dir(dir_path, sizeof(dir_path))) {
        snprintf(s->why, sizeof(s->why), "%s", _("no hay tarjeta"));
        return false;
    } else {
        snprintf(path, sizeof(path), "%s/%s", dir_path, name);
    }
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
        snprintf(s->why, sizeof(s->why), "%s", _("no está en la tarjeta"));
        return false;
    }
    if (st.st_size <= 0 || st.st_size > WP_FILE_MAX) {
        snprintf(s->why, sizeof(s->why), "%s", _("más de 1 MB"));
        return false;
    }

    char lv_path[296];
    snprintf(lv_path, sizeof(lv_path), "A:%s", path);
    lv_image_header_t header = { 0 };
    if (lv_image_decoder_get_info(lv_path, &header) != LV_RESULT_OK ||
        header.w == 0 || header.h == 0) {
        snprintf(s->why, sizeof(s->why), "%s", _("no es una imagen válida"));
        return false;
    }
    if (header.w > AOS_SCREEN_W || header.h > AOS_SCREEN_H) {
        snprintf(s->why, sizeof(s->why), _("más grande que %dx%d"),
                 AOS_SCREEN_W, AOS_SCREEN_H);
        return false;
    }

    size_t bytes = (size_t)AOS_SCREEN_W * AOS_SCREEN_H * 2u;
    uint8_t *px = malloc(bytes);
    if (!px) {
        snprintf(s->why, sizeof(s->why), "%s", _("no hay memoria"));
        return false;
    }

    /* Decoded once, through a throwaway canvas, as the photo viewer does. */
    lv_obj_t *canvas = lv_canvas_create(lv_layer_sys());
    lv_obj_add_flag(canvas, LV_OBJ_FLAG_HIDDEN);
    lv_canvas_set_buffer(canvas, px, AOS_SCREEN_W, AOS_SCREEN_H, LV_COLOR_FORMAT_RGB565);
    lv_canvas_fill_bg(canvas, lv_color_hex(0x000000), LV_OPA_COVER);

    /* It must really decode: a picture that does not (a damaged file, or a
     * PNG whose decode does not fit in memory) draws nothing and says
     * nothing, and black would be saved as the wallpaper. So its area is
     * filled with a sentinel first, and checked afterwards. */
    int32_t x = (AOS_SCREEN_W - (int32_t)header.w) / 2;
    int32_t y = (AOS_SCREEN_H - (int32_t)header.h) / 2;
    uint16_t *px16 = (uint16_t *)px;
    for (int32_t r = y; r < y + (int32_t)header.h; r++) {
        for (int32_t c = x; c < x + (int32_t)header.w; c++) {
            px16[r * AOS_SCREEN_W + c] = SENTINEL;
        }
    }
    lv_layer_t layer;
    lv_canvas_init_layer(canvas, &layer);
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = lv_path;
    lv_area_t where = { x, y, x + (int32_t)header.w - 1, y + (int32_t)header.h - 1 };
    lv_draw_image(&layer, &d, &where);
    lv_canvas_finish_layer(canvas, &layer);
    lv_obj_delete(canvas);
    lv_image_cache_drop(lv_path);       /* the decoder's copy is not needed */

    /* and what a transparent part left of the sentinel goes back to black */
    bool drawn = false;
    for (int32_t r = y; r < y + (int32_t)header.h; r++) {
        for (int32_t c = x; c < x + (int32_t)header.w; c++) {
            uint16_t *q = &px16[r * AOS_SCREEN_W + c];
            if (*q == SENTINEL) {
                *q = 0;
            } else {
                drawn = true;
            }
        }
    }
    if (!drawn) {
        free(px);
        snprintf(s->why, sizeof(s->why), "%s", _("no se pudo decodificar"));
        return false;
    }

    s->pixels = px;
    memset(&s->dsc, 0, sizeof(s->dsc));
    s->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    s->dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    s->dsc.header.w = AOS_SCREEN_W;
    s->dsc.header.h = AOS_SCREEN_H;
    s->dsc.header.stride = AOS_SCREEN_W * 2;
    s->dsc.data_size = (uint32_t)bytes;
    s->dsc.data = px;
    return true;
}

const char *aos_shell_wallpaper_get(aos_shell_wp_t which)
{
    static char name[AOS_SHELL_WP_COUNT][AOS_SHELL_WP_NAME];
    if (which < 0 || which >= AOS_SHELL_WP_COUNT) {
        return "";
    }
    if (!aos_hal_pref_get_str(PREF_KEY[which], name[which], AOS_SHELL_WP_NAME)) {
        name[which][0] = '\0';
    }
    return name[which];
}

const void *aos_shell_wallpaper_image(aos_shell_wp_t which)
{
    if (which < 0 || which >= AOS_SHELL_WP_COUNT) {
        return NULL;
    }
    wp_slot_t *s = &s_wp[which];
    const char *want = aos_shell_wallpaper_get(which);
    if (strcmp(s->name, want) != 0) {
        wp_slot_t old = *s;
        memset(s, 0, sizeof(*s));
        live_update(which);
        *s = old;
        slot_free(s);
        snprintf(s->name, sizeof(s->name), "%s", want);
        s->tried = false;
        s->why[0] = '\0';
        s_generation++;                 /* changed from outside (the portal) */
    }
    if (!s->name[0]) {
        return NULL;
    }
    if (!s->tried) {
        s->tried = true;
        if (!slot_load(s, s->name)) {
            aos_hal_log("wallpaper", "%s: %s, black instead", s->name, s->why);
        }
        live_update(which);
    }
    return s->pixels ? &s->dsc : NULL;
}

const char *aos_shell_wallpaper_problem(aos_shell_wp_t which)
{
    if (which < 0 || which >= AOS_SHELL_WP_COUNT) {
        return "";
    }
    aos_shell_wallpaper_image(which);
    return s_wp[which].why;
}

bool aos_shell_wallpaper_set(aos_shell_wp_t which, const char *name,
                             char *why, size_t why_len)
{
    if (why && why_len) {
        why[0] = '\0';
    }
    if (which < 0 || which >= AOS_SHELL_WP_COUNT) {
        return false;
    }
    if (!name || !name[0]) {
        aos_hal_pref_erase(PREF_KEY[which]);
        wp_slot_t old = s_wp[which];
        memset(&s_wp[which], 0, sizeof(s_wp[which]));
        live_update(which);             /* off the old pixels first */
        s_wp[which] = old;
        slot_free(&s_wp[which]);
        s_wp[which].name[0] = '\0';
        s_wp[which].why[0] = '\0';
        s_wp[which].tried = false;
        s_generation++;
        return true;
    }
    if (s_wp[which].pixels && strcmp(s_wp[which].name, name) == 0) {
        aos_hal_pref_set_str(PREF_KEY[which], name);
        return true;
    }
    /* decode first: a picture that cannot be shown is not saved */
    wp_slot_t trial;
    memset(&trial, 0, sizeof(trial));
    if (!slot_load(&trial, name)) {
        if (why && why_len) {
            snprintf(why, why_len, "%s", trial.why);
        }
        aos_hal_log("wallpaper", "%s refused: %s", name, trial.why);
        return false;
    }
    wp_slot_t old = s_wp[which];
    s_wp[which] = trial;
    snprintf(s_wp[which].name, sizeof(s_wp[which].name), "%s", name);
    s_wp[which].tried = true;
    live_update(which);                 /* onto the new pixels first */
    lv_image_cache_drop(&s_wp[which].dsc);
    /* then the old ones go, unless the other screen still uses them */
    bool shared = false;
    for (int i = 0; i < AOS_SHELL_WP_COUNT; i++) {
        if (s_wp[i].pixels == old.pixels) {
            shared = true;
        }
    }
    if (!shared) {
        free(old.pixels);
    }
    aos_hal_pref_set_str(PREF_KEY[which], name);
    s_generation++;
    return true;
}

/* The wallpaper as the bottom layer of parent, under a veil that keeps white
 * text readable on a bright picture. Hidden while there is none; it shows
 * by itself when one is chosen later. */
lv_obj_t *aos_shell_wallpaper_add(lv_obj_t *parent, aos_shell_wp_t which)
{
    if (which < 0 || which >= AOS_SHELL_WP_COUNT) {
        return NULL;
    }
    const void *img = aos_shell_wallpaper_image(which);
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, AOS_SCREEN_W, AOS_SCREEN_H);
    lv_obj_set_pos(box, 0, 0);
    lv_obj_add_flag(box, LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_FLOATING);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *pic = lv_image_create(box);
    if (img) {
        lv_image_set_src(pic, img);
    } else {
        lv_obj_add_flag(box, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_set_pos(pic, 0, 0);
    int slot = -1;
    for (int i = 0; i < LIVE_MAX && slot < 0; i++) {
        if (!s_live[i].pic) {
            slot = i;
        }
    }
    if (slot < 0) {
        lv_obj_delete(box);     /* untracked, it could outlive its pixels */
        return NULL;
    }
    s_live[slot].pic = pic;
    s_live[slot].which = which;
    lv_obj_add_event_cb(pic, live_forget_cb, LV_EVENT_DELETE, NULL);
    lv_obj_t *veil = lv_obj_create(box);
    lv_obj_remove_style_all(veil);
    lv_obj_set_size(veil, AOS_SCREEN_W, AOS_SCREEN_H);
    lv_obj_set_style_bg_color(veil, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(veil, LV_OPA_40, 0);
    lv_obj_move_to_index(box, 0);
    return box;
}
