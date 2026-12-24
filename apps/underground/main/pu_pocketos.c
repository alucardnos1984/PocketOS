/*
 * Pocket Underground - the PocketOS backend
 *
 * The only file of the game that includes PocketOS, LVGL or ESP-IDF
 * headers. It is a card module (`underground.so` in <card>/apps) like every
 * other PocketOS game, and in the simulator it is compiled in.
 *
 *   storage   stdio under <card>/games/pocket_underground; no card = no saves
 *   clock     aos_hal_uptime_ms()
 *   input     one transparent LVGL object over the screen for touch, and
 *             aos_hal_imu_read() in the LVGL timer; both are handed to the
 *             worker through a small ring and a sequence-numbered sample
 *   frame     the game runs and draws in a worker on core 0 (Turbo's way,
 *             docs/APP-GUIDE.md section 6.8): each frame is drawn band by
 *             band into a 24-row buffer in internal RAM, and each band is
 *             rotated and byte-swapped straight into one of three portrait
 *             frames in PSRAM. An LVGL timer pushes the newest finished
 *             frame with aos_hal_display_blit(). Where blit is not available
 *             (the simulator) the frame goes through an LVGL canvas.
 *   audio     none: the board has no audio hardware (docs/HARDWARE.md)
 *
 * Threads: the worker owns the game (every pu_game_* call but create and
 * destroy, which run in LVGL's task while the worker is stopped). LVGL's
 * task never touches the game; the worker never touches LVGL or the SPI.
 */
#include "pu_game.h"
#include "pu_platform.h"

#include "aos_hal.h"
#include "aos_icon_ops.h"
#include "aos_ui.h"
#include "lvgl.h"

#if !defined(AOS_SIM) && !defined(AOS_SIM_BUILTIN)
#include "esp_heap_caps.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define PANEL_W 240
#define PANEL_H 536
#define PUSH_MS 16               /* the push timer: 60 frames a second at most */
#define NFB 3                    /* panel frames: one shown, one ready, one drawn */
#define BAND_ROWS 24             /* logical rows per band: 536 x 24 x 2 = 25.7 KB of internal RAM */
#define WORKER_STACK (12 * 1024)
#define WORKER_CORE 0
#define WORKER_PRIO 3            /* below LVGL's 4 (aos_hal.h, aos_hal_worker_start_on) */
#define TOUCH_RING 64
#define GAME_DIR "games/pocket_underground"

typedef enum {
    ORIENT_PORTRAIT = 0,
    ORIENT_LANDSCAPE_LEFT,       /* USB-C on the left: panel (x, y) = (v, 535 - u) */
} orient_t;

enum { FB_FREE = 0, FB_BUSY, FB_READY, FB_SHOWN };

struct pu_file {
    FILE *fp;
};

typedef struct {
    uint8_t  kind;
    int16_t  x, y;
    uint32_t t;
} touch_ev_t;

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

    /* frames */
    uint16_t    *fb[NFB];         /* big-endian portrait frames for blit */
    volatile uint8_t  fb_state[NFB];
    volatile uint32_t fb_seq[NFB];
    uint32_t     seq;
    int          shown;
    uint16_t    *band;            /* internal RAM, BAND_ROWS logical rows */
    uint16_t    *canvas_px;       /* CPU-order copy for the canvas (simulator); NULL until needed */
    bool         blit_ok, blit_known;
    bool         worker;

    /* LVGL -> worker */
    touch_ev_t   ring[TOUCH_RING];
    volatile uint32_t ring_w, ring_r;
    volatile uint32_t imu_seq;    /* odd while being written */
    float        imu_ax, imu_ay, imu_az;
    uint32_t     imu_seen;
    uint32_t     imu_last_ms;
    volatile uint32_t back_req, back_done;
    volatile bool suspend_req;
    volatile bool hidden;

    /* worker -> LVGL */
    volatile int  game_state;
    volatile bool want_exit;
    volatile uint32_t blit_ms;

    char         root_path[160];
    bool         storage;
    bool         closing;
    uint32_t     last_yield_ms;
} pu_app_t;

static inline void barrier(void)
{
    __sync_synchronize();
}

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

static int p_seek(void *u, pu_file_t *f, uint32_t off)
{
    (void)u;
    return fseek(f->fp, (long)off, SEEK_SET) == 0 ? 0 : -1;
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
        a->plat.file_seek = p_seek;
        a->plat.file_remove = p_remove;
        a->plat.file_rename = p_rename;
        a->plat.file_exists = p_exists;
        a->plat.make_dir = p_mkdir;
    }
}

/* ---- memory ------------------------------------------------------------- */

static void *psram_alloc(size_t n)
{
#if !defined(AOS_SIM) && !defined(AOS_SIM_BUILTIN)
    void *p = heap_caps_malloc(n ? n : 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : malloc(n ? n : 1);
#else
    return malloc(n ? n : 1);
#endif
}

static void *internal_alloc(size_t n)
{
#if !defined(AOS_SIM) && !defined(AOS_SIM_BUILTIN)
    return heap_caps_malloc(n ? n : 1, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
#else
    return malloc(n ? n : 1);
#endif
}

/* ---- the worker: the game and its frames --------------------------------- */

static inline uint16_t bswap16(uint16_t c)
{
    return (uint16_t)((c >> 8) | (c << 8));
}

/* Logical rows [y0, y1) from the band onto the big-endian portrait frame. */
static void band_out(const pu_app_t *a, uint16_t *dst, int y0, int y1)
{
    const uint16_t *band = a->band;
    const int LW = a->lw;
    const int n = y1 - y0;
    if (a->orient == ORIENT_PORTRAIT) {
        uint16_t *d = dst + (size_t)y0 * PANEL_W;
        for (int i = 0; i < n * PANEL_W; i++) d[i] = bswap16(band[i]);
        return;
    }
    /* landscape, USB-C left: panel (x, y) shows logical (u = 535 - y, v = x);
     * the band's rows are panel columns y0 .. y1 */
    for (int py = 0; py < PANEL_H; py++) {
        const uint16_t *s = band + (PANEL_H - 1 - py);
        uint16_t *d = dst + (size_t)py * PANEL_W + y0;
        for (int k = 0; k < n; k++) d[k] = bswap16(s[(size_t)k * LW]);
    }
}

static int free_fb(const pu_app_t *a)
{
    for (int i = 0; i < NFB; i++) {
        if (a->fb_state[i] == FB_FREE) return i;
    }
    return -1;
}

/* What LVGL's task handed over since the last frame. */
static void take_input(pu_app_t *a)
{
    uint32_t w = a->ring_w;
    barrier();
    while (a->ring_r != w) {
        const touch_ev_t *e = &a->ring[a->ring_r % TOUCH_RING];
        pu_game_touch_at(a->game, (pu_touch_kind_t)e->kind, e->x, e->y, e->t);
        barrier();
        a->ring_r++;
    }
    uint32_t s1 = a->imu_seq;
    if (s1 != a->imu_seen && !(s1 & 1u)) {
        barrier();
        float ax = a->imu_ax, ay = a->imu_ay, az = a->imu_az;
        barrier();
        if (a->imu_seq == s1) {
            a->imu_seen = s1;
            pu_game_accel(a->game, ax, ay, az);
        }
    }
    while (a->back_done != a->back_req) {
        pu_game_back(a->game);
        a->back_done++;
    }
    if (a->suspend_req) {
        a->suspend_req = false;
        pu_game_suspend(a->game);
    }
}

static void worker_yield(pu_app_t *a)
{
    uint32_t now = (uint32_t)aos_hal_uptime_ms();
    if (now - a->last_yield_ms > 1000u) {
        /* once a second, one tick off the core keeps the idle task fed
         * (Turbo: aos_hal_worker_sleep(10) is one 100 Hz tick) */
        aos_hal_worker_sleep(10);
        a->last_yield_ms = (uint32_t)aos_hal_uptime_ms();
    }
}

static void worker_fn(void *arg)
{
    pu_app_t *a = (pu_app_t *)arg;
    a->last_yield_ms = (uint32_t)aos_hal_uptime_ms();
    while (!aos_hal_worker_should_stop()) {
        if (a->hidden || a->want_exit) {
            if (a->suspend_req) take_input(a);
            aos_hal_worker_sleep(20);
            continue;
        }
        int i = free_fb(a);
        if (i < 0) {
            aos_hal_worker_sleep(10);
            a->last_yield_ms = (uint32_t)aos_hal_uptime_ms();
            continue;
        }
        a->fb_state[i] = FB_BUSY;
        take_input(a);
        pu_game_note_present_ms(a->game, a->blit_ms);
        bool go = pu_game_begin(a->game, a->lw, a->lh);
        for (int y0 = 0; y0 < a->lh; y0 += BAND_ROWS) {
            int y1 = y0 + BAND_ROWS < a->lh ? y0 + BAND_ROWS : a->lh;
            pu_surface_t bs;
            pu_surface_band(&bs, a->band, a->lw, a->lh, y0, y1);
            pu_game_draw(a->game, &bs);
            band_out(a, a->fb[i], y0, y1);
        }
        pu_game_end(a->game);
        pu_game_stats_t st;
        pu_game_stats(a->game, &st);
        a->game_state = st.state;
        a->fb_seq[i] = ++a->seq;
        barrier();
        a->fb_state[i] = FB_READY;
        if (!go) a->want_exit = true;
        worker_yield(a);
    }
}

/* ---- LVGL's side: pushing frames, reading the IMU ------------------------- */

static void canvas_show(pu_app_t *a, int i)
{
    if (!a->canvas_px) {
        a->canvas_px = (uint16_t *)psram_alloc((size_t)PANEL_W * PANEL_H * 2u);
        if (!a->canvas_px) return;
        lv_canvas_set_buffer(a->canvas, a->canvas_px, PANEL_W, PANEL_H, LV_COLOR_FORMAT_RGB565);
        lv_obj_remove_flag(a->canvas, LV_OBJ_FLAG_HIDDEN);
    }
    const uint16_t *s = a->fb[i];
    for (size_t k = 0; k < (size_t)PANEL_W * PANEL_H; k++) a->canvas_px[k] = bswap16(s[k]);
    lv_obj_invalidate(a->canvas);
}

static void push_frame(pu_app_t *a)
{
    int best = -1;
    uint32_t bs = 0;
    for (int i = 0; i < NFB; i++) {
        if (a->fb_state[i] == FB_READY && (best < 0 || a->fb_seq[i] > bs)) {
            best = i;
            bs = a->fb_seq[i];
        }
    }
    if (best < 0) return;
    barrier();
    /* older ready frames are dropped */
    for (int i = 0; i < NFB; i++) {
        if (i != best && a->fb_state[i] == FB_READY) a->fb_state[i] = FB_FREE;
    }
    uint32_t t0 = (uint32_t)aos_hal_uptime_ms();
    bool ok = (a->blit_known && !a->blit_ok) ? false : aos_hal_display_blit(0, 0, PANEL_W, PANEL_H, a->fb[best]);
    if (!a->blit_known) {
        a->blit_known = true;
        a->blit_ok = ok;
        aos_hal_log("underground", "frames go %s", ok ? "straight to the panel" : "through LVGL");
    }
    if (!ok) canvas_show(a, best);
    a->blit_ms = (uint32_t)aos_hal_uptime_ms() - t0;
    /* the frame just queued stays untouched until the next one replaces it */
    if (a->shown >= 0 && a->shown != best) a->fb_state[a->shown] = FB_FREE;
    a->fb_state[best] = FB_SHOWN;
    a->shown = best;
}

static void read_imu(pu_app_t *a)
{
    uint32_t now = (uint32_t)aos_hal_uptime_ms();
    if (now - a->imu_last_ms < 15u) return;
    a->imu_last_ms = now;
    aos_imu_t imu;
    if (!aos_hal_imu_read(&imu)) return;
    a->imu_seq++;               /* odd: being written */
    barrier();
    a->imu_ax = imu.ax;
    a->imu_ay = imu.ay;
    a->imu_az = imu.az;
    barrier();
    a->imu_seq++;
}

static void frame_cb(lv_timer_t *t)
{
    pu_app_t *a = (pu_app_t *)lv_timer_get_user_data(t);
    if (!a || a->closing) return;
    if (a->want_exit) {
        /* aos_ui_back() destroys the app: after this call 'a' no longer exists */
        a->closing = true;
        aos_ui_back();
        return;
    }
    read_imu(a);
    push_frame(a);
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
    pu_touch_kind_t kind;
    switch (code) {
    case LV_EVENT_PRESSED: kind = PU_TOUCH_DOWN; break;
    case LV_EVENT_PRESSING: kind = PU_TOUCH_MOVE; break;
    case LV_EVENT_RELEASED: kind = PU_TOUCH_UP; break;
    case LV_EVENT_PRESS_LOST: kind = PU_TOUCH_CANCEL; break;
    default: return;
    }
    lv_indev_t *indev = lv_indev_active();
    lv_point_t pt = { 0, 0 };
    if (indev) lv_indev_get_point(indev, &pt);
    lv_area_t area;
    lv_obj_get_coords(a->root, &area);
    int lx, ly;
    to_logical(a, pt.x - area.x1, pt.y - area.y1, &lx, &ly);
    uint32_t used = a->ring_w - a->ring_r;
    /* a full ring drops moves, never a press or a release */
    if (used >= TOUCH_RING || (kind == PU_TOUCH_MOVE && used >= TOUCH_RING - 8)) return;
    touch_ev_t *ev = &a->ring[a->ring_w % TOUCH_RING];
    ev->kind = (uint8_t)kind;
    ev->x = (int16_t)lx;
    ev->y = (int16_t)ly;
    ev->t = (uint32_t)aos_hal_uptime_ms();
    barrier();
    a->ring_w++;
}

/* ---- the app ------------------------------------------------------------ */

static void free_all(pu_app_t *a)
{
    for (int i = 0; i < NFB; i++) {
        free(a->fb[i]);
        a->fb[i] = NULL;
    }
    free(a->band);
    free(a->canvas_px);
    a->band = a->canvas_px = NULL;
}

static void *ug_create(aos_app_t *self, lv_obj_t *root)
{
    pu_app_t *a = (pu_app_t *)calloc(1, sizeof *a);
    if (!a) return NULL;
    a->self = self;
    a->root = root;
    a->shown = -1;
    a->orient = ORIENT_LANDSCAPE_LEFT;
    a->lw = a->orient == ORIENT_PORTRAIT ? PANEL_W : PANEL_H;
    a->lh = a->orient == ORIENT_PORTRAIT ? PANEL_H : PANEL_W;

    uint32_t hi = 0, hp = 0;
    aos_hal_heap_info(&hi, &hp);
    aos_hal_log("underground", "opening | internal %u B, psram %u B", (unsigned)hi, (unsigned)hp);

    const size_t frame_bytes = (size_t)PANEL_W * PANEL_H * 2u;
    bool ok = true;
    for (int i = 0; i < NFB; i++) {
        a->fb[i] = (uint16_t *)psram_alloc(frame_bytes);
        if (a->fb[i]) memset(a->fb[i], 0, frame_bytes);
        ok = ok && a->fb[i];
    }
    a->band = (uint16_t *)internal_alloc((size_t)PANEL_H * BAND_ROWS * 2u);
    if (!ok || !a->band) {
        aos_hal_log("underground", "not enough memory for the frames");
        free_all(a);
        free(a);
        return NULL;
    }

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
    a->game_state = PU_ST_BOOT;

    lv_obj_set_style_bg_color(root, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);

    /* the canvas gets a buffer only if blit turns out not to work */
    a->canvas = lv_canvas_create(root);
    lv_obj_set_size(a->canvas, PANEL_W, PANEL_H);
    lv_obj_set_pos(a->canvas, 0, 0);
    lv_image_set_antialias(a->canvas, false);
    lv_obj_remove_flag(a->canvas, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(a->canvas, LV_OBJ_FLAG_HIDDEN);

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

    if (!aos_hal_worker_start_on("underground", worker_fn, a, WORKER_STACK, WORKER_CORE, WORKER_PRIO)) {
        aos_hal_log("underground", "no worker");
        pu_game_destroy(a->game);
        free_all(a);
        free(a);
        return NULL;
    }
    a->worker = true;
    a->timer = lv_timer_create(frame_cb, PUSH_MS, a);
    aos_hal_heap_info(&hi, &hp);
    aos_hal_log("underground", "ready: %dx%d %s, card %s | internal %u B, psram %u B", a->lw, a->lh,
                a->orient == ORIENT_PORTRAIT ? "portrait" : "landscape", a->storage ? a->root_path : "absent",
                (unsigned)hi, (unsigned)hp);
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
    if (a->worker) aos_hal_worker_stop();      /* waits for it: the game is ours again */
    a->worker = false;
    pu_game_destroy(a->game);                  /* saves what is unsaved */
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
    if (!a) return;
    a->suspend_req = true;          /* the worker pauses the race and saves */
    a->hidden = true;
}

static void ug_show(aos_app_t *self, void *inst)
{
    (void)self;
    pu_app_t *a = (pu_app_t *)inst;
    if (a) a->hidden = false;
}

static bool ug_back(aos_app_t *self, void *inst)
{
    (void)self;
    pu_app_t *a = (pu_app_t *)inst;
    if (!a || !a->game) return false;
    /* the same answer pu_game_back() gives, from the state the worker
     * published: on the title, back leaves the game */
    int st = a->game_state;
    if (st == PU_ST_TITLE || st == PU_ST_BOOT || st == PU_ST_EXIT) return false;
    a->back_req++;
    return true;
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
    app->show    = ug_show;
    app->back    = ug_back;
    return true;
}

AOS_APP_ENTRY(ug_init);
