/*
 * Pocket Underground - the PocketOS backend
 *
 * The only file of the game that includes PocketOS, LVGL or ESP-IDF
 * headers. It is a card module (`underground.so` in <card>/apps) like every
 * other PocketOS game, and in the simulator it is compiled in.
 *
 *   storage   stdio under <card>/games/pocket_underground; no card = no saves
 *   clock     aos_hal_uptime_ms()
 *   input     one transparent LVGL object over the screen for touch;
 *             aos_hal_imu_read() for the accelerometer, every frame
 *   frame     the core draws a logical surface (landscape 536 x 240 by
 *             default); present() turns it onto the portrait panel in one
 *             pass, rotating and byte-swapping, then aos_hal_display_blit()
 *             pushes it. Where blit is not available (the simulator) the same
 *             buffer goes through an LVGL canvas.
 *   audio     none: the board has no audio hardware (docs/HARDWARE.md)
 *
 * Phase 1 renders in the LVGL timer. The race (Phase 2) moves the render
 * into a worker on core 0, as Turbo does (docs/APP-GUIDE.md section 6.8).
 */
#include "pu_game.h"
#include "pu_platform.h"

#include "aos_hal.h"
#include "aos_icon_ops.h"
#include "aos_ui.h"
#include "lvgl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define PANEL_W 240
#define PANEL_H 536
#define FRAME_MS 33              /* the timer's period: 30 frames a second at most */
#define GAME_DIR "games/pocket_underground"

typedef enum {
    ORIENT_PORTRAIT = 0,
    ORIENT_LANDSCAPE_LEFT,       /* USB-C on the left: panel (x, y) = (v, 535 - u) */
} orient_t;

struct pu_file {
    FILE *fp;
};

typedef struct {
    aos_app_t   *self;
    lv_obj_t    *root;
    lv_obj_t    *touch;
    lv_obj_t    *canvas;
    lv_timer_t  *timer;

    pu_platform_t plat;
    pu_game_t   *game;
    orient_t     orient;
    int          lw, lh;          /* the logical surface */
    uint16_t    *logical;
    pu_surface_t surf;
    uint16_t    *panel[2];        /* big-endian frames for blit; [0] is the canvas's in fallback */
    int          cur;
    bool         use_blit;
    bool         blit_known;

    char         root_path[160];
    bool         storage;
    bool         want_exit;
    bool         closing;
    uint32_t     last_present_ms;
} pu_app_t;

/* ---- the platform ------------------------------------------------------- */

static uint32_t p_time(void *u)
{
    (void)u;
    return (uint32_t)aos_hal_uptime_ms();
}

static void *p_alloc(void *u, size_t n)
{
    (void)u;
    return calloc(1, n);
}

static void p_release(void *u, void *p)
{
    (void)u;
    free(p);
}

static void p_log(void *u, const char *line)
{
    (void)u;
    aos_hal_log("underground", "%s", line);
}

static void join(const pu_app_t *a, const char *rel, char *out, size_t cap)
{
    snprintf(out, cap, "%s/%s", a->root_path, rel);
}

static pu_file_t *p_open(void *u, const char *rel, const char *mode)
{
    pu_app_t *a = (pu_app_t *)u;
    char path[256];
    join(a, rel, path, sizeof path);
    FILE *fp = fopen(path, mode);
    if (!fp) return NULL;
    pu_file_t *f = (pu_file_t *)malloc(sizeof *f);
    if (!f) {
        fclose(fp);
        return NULL;
    }
    f->fp = fp;
    return f;
}

static size_t p_read(void *u, pu_file_t *f, void *buf, size_t n)
{
    (void)u;
    return fread(buf, 1, n, f->fp);
}

static size_t p_write(void *u, pu_file_t *f, const void *buf, size_t n)
{
    (void)u;
    return fwrite(buf, 1, n, f->fp);
}

static int p_close(void *u, pu_file_t *f)
{
    (void)u;
    int r = fflush(f->fp);
    if (fclose(f->fp) != 0) r = -1;
    free(f);
    return r == 0 ? 0 : -1;
}

static bool p_exists(void *u, const char *rel)
{
    pu_app_t *a = (pu_app_t *)u;
    char path[256];
    struct stat st;
    join(a, rel, path, sizeof path);
    return stat(path, &st) == 0;
}

static int p_remove(void *u, const char *rel)
{
    pu_app_t *a = (pu_app_t *)u;
    char path[256];
    struct stat st;
    join(a, rel, path, sizeof path);
    if (stat(path, &st) != 0) return 0;
    return remove(path) == 0 ? 0 : -1;
}

static int p_rename(void *u, const char *from, const char *to)
{
    pu_app_t *a = (pu_app_t *)u;
    char pa[256], pb[256];
    join(a, from, pa, sizeof pa);
    join(a, to, pb, sizeof pb);
    return rename(pa, pb) == 0 ? 0 : -1;
}

static int mkdir_abs(const char *path)
{
    struct stat st;
    if (stat(path, &st) == 0) return 0;
    return mkdir(path, 0777) == 0 ? 0 : -1;
}

static int p_mkdir(void *u, const char *rel)
{
    pu_app_t *a = (pu_app_t *)u;
    char path[256];
    join(a, rel, path, sizeof path);
    return mkdir_abs(path);
}

static uint32_t p_entropy(void *u)
{
    (void)u;
    uint32_t e = (uint32_t)aos_hal_uptime_ms() * 2654435761u;
    aos_imu_t imu;
    if (aos_hal_imu_read(&imu)) {
        /* the accelerometer's last bits are noise */
        e ^= (uint32_t)(int32_t)(imu.ax * 1000000.0f);
        e ^= (uint32_t)(int32_t)(imu.az * 1000000.0f) << 11;
    }
    return e;
}

static void p_request_exit(void *u)
{
    ((pu_app_t *)u)->want_exit = true;
}

static void platform_init(pu_app_t *a)
{
    memset(&a->plat, 0, sizeof a->plat);
    a->plat.user = a;
    a->plat.time_ms = p_time;
    a->plat.alloc = p_alloc;
    a->plat.release = p_release;
    a->plat.log = p_log;
    a->plat.entropy = p_entropy;
    a->plat.request_exit = p_request_exit;

    const char *card = aos_hal_path_sd_root();
    a->storage = false;
    if (card) {
        char games[160];
        snprintf(games, sizeof games, "%s/games", card);
        snprintf(a->root_path, sizeof a->root_path, "%s/%s", card, GAME_DIR);
        a->storage = mkdir_abs(games) == 0 && mkdir_abs(a->root_path) == 0;
    }
    if (a->storage) {
        a->plat.file_open = p_open;
        a->plat.file_read = p_read;
        a->plat.file_write = p_write;
        a->plat.file_close = p_close;
        a->plat.file_remove = p_remove;
        a->plat.file_rename = p_rename;
        a->plat.file_exists = p_exists;
        a->plat.make_dir = p_mkdir;
    }
}

/* ---- presenting the frame ----------------------------------------------- */

static inline uint16_t bswap16(uint16_t c)
{
    return (uint16_t)((c >> 8) | (c << 8));
}

/* The logical surface onto a portrait 240 x 536 buffer, in 8-row tiles so
 * the reads of each tile stay in the same cache lines. swap: big-endian
 * for the panel, CPU order for an LVGL canvas. */
static void present_into(const pu_app_t *a, uint16_t *dst, bool swap)
{
    const uint16_t *src = a->logical;
    if (a->orient == ORIENT_PORTRAIT) {
        size_t n = (size_t)PANEL_W * PANEL_H;
        if (!swap) {
            memcpy(dst, src, n * 2u);
        } else {
            for (size_t i = 0; i < n; i++) dst[i] = bswap16(src[i]);
        }
        return;
    }
    /* landscape, USB-C left: panel (x, y) shows logical (u = 535 - y, v = x) */
    const int LW = a->lw;          /* 536 */
    for (int y0 = 0; y0 < PANEL_H; y0 += 8) {
        int rows = PANEL_H - y0 < 8 ? PANEL_H - y0 : 8;
        for (int x = 0; x < PANEL_W; x++) {
            const uint16_t *s = src + (size_t)x * LW + (PANEL_H - 1 - y0);
            uint16_t *d = dst + (size_t)y0 * PANEL_W + x;
            for (int k = 0; k < rows; k++) {
                uint16_t c = s[-k];
                d[(size_t)k * PANEL_W] = swap ? bswap16(c) : c;
            }
        }
    }
}

static void present(pu_app_t *a)
{
    uint32_t t0 = (uint32_t)aos_hal_uptime_ms();
    if (!a->blit_known || a->use_blit) {
        uint16_t *buf = a->panel[a->cur];
        present_into(a, buf, true);
        bool ok = aos_hal_display_blit(0, 0, PANEL_W, PANEL_H, buf);
        if (!a->blit_known) {
            a->blit_known = true;
            a->use_blit = ok;
            if (ok) {
                /* the canvas is not needed: the panel shows our frames */
                lv_obj_add_flag(a->canvas, LV_OBJ_FLAG_HIDDEN);
            }
            aos_hal_log("underground", "frames go %s", ok ? "straight to the panel" : "through LVGL");
        }
        if (ok) {
            a->cur ^= 1;          /* the one just queued stays untouched until the next blit */
            a->last_present_ms = (uint32_t)aos_hal_uptime_ms() - t0;
            return;
        }
    }
    /* the simulator, or a board without blit: an LVGL canvas over panel[0] */
    present_into(a, a->panel[0], false);
    lv_obj_invalidate(a->canvas);
    a->last_present_ms = (uint32_t)aos_hal_uptime_ms() - t0;
}

/* ---- the timer ---------------------------------------------------------- */

static void frame_cb(lv_timer_t *t)
{
    pu_app_t *a = (pu_app_t *)lv_timer_get_user_data(t);
    if (!a || a->closing) return;
    if (a->want_exit) {
        /* aos_ui_back() destroys the app: after this call 'a' no longer exists */
        a->want_exit = false;
        a->closing = true;
        aos_ui_back();
        return;
    }
    aos_imu_t imu;
    if (aos_hal_imu_read(&imu)) pu_game_accel(a->game, imu.ax, imu.ay, imu.az);
    pu_game_note_present_ms(a->game, a->last_present_ms);
    if (!pu_game_frame(a->game, &a->surf)) a->want_exit = true;
    present(a);
}

/* ---- touch -------------------------------------------------------------- */

static void to_logical(const pu_app_t *a, int px, int py, int *lx, int *ly)
{
    if (a->orient == ORIENT_PORTRAIT) {
        *lx = px;
        *ly = py;
    } else {
        *lx = (PANEL_H - 1) - py;
        *ly = px;
    }
}

static void touch_cb(lv_event_t *e)
{
    pu_app_t *a = (pu_app_t *)lv_event_get_user_data(e);
    if (!a || a->closing || !a->game) return;
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_active();
    lv_point_t pt = { 0, 0 };
    if (indev) lv_indev_get_point(indev, &pt);
    lv_area_t area;
    lv_obj_get_coords(a->root, &area);
    int lx, ly;
    to_logical(a, pt.x - area.x1, pt.y - area.y1, &lx, &ly);
    pu_touch_kind_t kind;
    switch (code) {
    case LV_EVENT_PRESSED: kind = PU_TOUCH_DOWN; break;
    case LV_EVENT_PRESSING: kind = PU_TOUCH_MOVE; break;
    case LV_EVENT_RELEASED: kind = PU_TOUCH_UP; break;
    case LV_EVENT_PRESS_LOST: kind = PU_TOUCH_CANCEL; break;
    default: return;
    }
    pu_game_touch(a->game, kind, lx, ly);
}

/* ---- the app ------------------------------------------------------------ */

static void free_all(pu_app_t *a)
{
    free(a->logical);
    free(a->panel[0]);
    free(a->panel[1]);
    a->logical = a->panel[0] = a->panel[1] = NULL;
}

static void *ug_create(aos_app_t *self, lv_obj_t *root)
{
    pu_app_t *a = (pu_app_t *)calloc(1, sizeof *a);
    if (!a) return NULL;
    a->self = self;
    a->root = root;
    a->orient = ORIENT_LANDSCAPE_LEFT;
    a->lw = a->orient == ORIENT_PORTRAIT ? PANEL_W : PANEL_H;
    a->lh = a->orient == ORIENT_PORTRAIT ? PANEL_H : PANEL_W;

    uint32_t hi = 0, hp = 0;
    aos_hal_heap_info(&hi, &hp);
    aos_hal_log("underground", "opening | internal %u B, psram %u B", (unsigned)hi, (unsigned)hp);

    const size_t frame_bytes = (size_t)PANEL_W * PANEL_H * 2u;
    a->logical = (uint16_t *)malloc(frame_bytes);
    a->panel[0] = (uint16_t *)malloc(frame_bytes);
    a->panel[1] = (uint16_t *)malloc(frame_bytes);
    if (!a->logical || !a->panel[0] || !a->panel[1]) {
        aos_hal_log("underground", "not enough memory for the frames");
        free_all(a);
        free(a);
        return NULL;
    }
    memset(a->logical, 0, frame_bytes);
    memset(a->panel[0], 0, frame_bytes);
    pu_surface_init(&a->surf, a->logical, a->lw, a->lh, a->lw);

    platform_init(a);
    pu_game_cfg_t cfg;
    memset(&cfg, 0, sizeof cfg);
    pu_tilt_cfg_default(&cfg.tilt_default);
    if (a->orient == ORIENT_LANDSCAPE_LEFT) {
        /* UNVERIFIED on the 1.91-M: the IMU's axes against the panel are an
         * open item (docs/HARDWARE.md). Controls > Invert steering flips the
         * sign; config/controls.json can choose another axis. */
        cfg.tilt_default.lat_axis = 0;
        cfg.tilt_default.lat_sign = 1;
    }
    cfg.platform_name = "PocketOS";
    cfg.storage = a->storage;
    a->game = pu_game_create(&a->plat, &cfg);
    if (!a->game) {
        aos_hal_log("underground", "the game did not start");
        free_all(a);
        free(a);
        return NULL;
    }

    lv_obj_set_style_bg_color(root, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);

    a->canvas = lv_canvas_create(root);
    lv_canvas_set_buffer(a->canvas, a->panel[0], PANEL_W, PANEL_H, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_size(a->canvas, PANEL_W, PANEL_H);
    lv_obj_set_pos(a->canvas, 0, 0);
    lv_image_set_antialias(a->canvas, false);
    lv_obj_remove_flag(a->canvas, LV_OBJ_FLAG_CLICKABLE);

    a->touch = lv_obj_create(root);
    lv_obj_remove_style_all(a->touch);
    lv_obj_set_size(a->touch, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(a->touch, 0, 0);
    lv_obj_add_flag(a->touch, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(a->touch, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(a->touch, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(a->touch, touch_cb, LV_EVENT_PRESSED, a);
    lv_obj_add_event_cb(a->touch, touch_cb, LV_EVENT_PRESSING, a);
    lv_obj_add_event_cb(a->touch, touch_cb, LV_EVENT_RELEASED, a);
    lv_obj_add_event_cb(a->touch, touch_cb, LV_EVENT_PRESS_LOST, a);

    a->timer = lv_timer_create(frame_cb, FRAME_MS, a);
    aos_hal_log("underground", "ready: %dx%d %s, card %s", a->lw, a->lh,
                a->orient == ORIENT_PORTRAIT ? "portrait" : "landscape",
                a->storage ? a->root_path : "absent");
    return a;
}

static void ug_destroy(aos_app_t *self, void *inst)
{
    (void)self;
    pu_app_t *a = (pu_app_t *)inst;
    if (!a) return;
    a->closing = true;
    if (a->timer) lv_timer_delete(a->timer);
    a->timer = NULL;
    pu_game_destroy(a->game);         /* saves what is unsaved */
    a->game = NULL;
    /* LVGL objects under root are deleted by the runtime; the canvas must
     * not draw from a freed buffer before that, so hide it now */
    if (a->canvas) lv_obj_add_flag(a->canvas, LV_OBJ_FLAG_HIDDEN);
    free_all(a);
    free(a);
}

static void ug_hide(aos_app_t *self, void *inst)
{
    (void)self;
    pu_app_t *a = (pu_app_t *)inst;
    if (a && a->game) pu_game_suspend(a->game);
}

static bool ug_back(aos_app_t *self, void *inst)
{
    (void)self;
    pu_app_t *a = (pu_app_t *)inst;
    if (!a || !a->game) return false;
    return pu_game_back(a->game);
}

/* The launcher icon: a car seen from behind under a neon strip. */
static const uint8_t UG_ICON[] = {
    AIC_HEADER,
    AIC_RECT(AIC_CENTER,   0, -26, 70,  4, 2,  AIC_C_LIT(0xFF3C9A), 255),
    AIC_RECT(AIC_CENTER,   0,   6, 66, 28, 8,  AIC_C_LIT(0xC8CCD8), 255),
    AIC_RECT(AIC_CENTER,   0,  -8, 44, 14, 5,  AIC_C_LIT(0x2A2F3C), 255),
    AIC_RECT(AIC_CENTER, -22,   8, 14,  6, 2,  AIC_C_LIT(0xFF3838), 255),
    AIC_RECT(AIC_CENTER,  22,   8, 14,  6, 2,  AIC_C_LIT(0xFF3838), 255),
    AIC_RECT(AIC_CENTER,   0,  10, 18,  6, 1,  AIC_C_LIT(0x101418), 255),
    AIC_RECT(AIC_CENTER, -24,  24, 12,  9, 2,  AIC_C_LIT(0x101010), 255),
    AIC_RECT(AIC_CENTER,  24,  24, 12,  9, 2,  AIC_C_LIT(0x101010), 255),
    AIC_RECT(AIC_CENTER,   0,  32, 40,  3, 1,  AIC_C_LIT(0x36E2FF), 200),
    AIC_END
};

static bool ug_init(aos_app_t *app)
{
    app->desc.id       = "aos.underground";
    app->desc.name     = "Pocket Underground";
    app->desc.icon     = LV_SYMBOL_PLAY;
    app->desc.icon_vec = AOS_ICON_NONE;
    aos_icon_set_ops(app, UG_ICON, sizeof UG_ICON);
    app->desc.color_a  = 0x2A0E4A;
    app->desc.color_b  = 0x0B0618;
    app->desc.order    = 158;
    app->desc.flags    = AOS_APP_FLAG_KEEP_AWAKE | AOS_APP_FLAG_FULLSCREEN | AOS_APP_FLAG_NO_SWIPE |
                         AOS_APP_FLAG_LONG_DRAG | AOS_APP_FLAG_PERFORMANCE;

    app->create  = ug_create;
    app->destroy = ug_destroy;
    app->hide    = ug_hide;
    app->back    = ug_back;
    return true;
}

AOS_APP_ENTRY(ug_init);
