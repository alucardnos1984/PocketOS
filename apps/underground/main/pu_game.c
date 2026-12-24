/*
 * Pocket Underground - the game's top level (see pu_game.h)
 *
 * The state machine, the fixed-timestep loop, storage, settings, the
 * starting career, the input test scene and (Phase 2) the test drive: a
 * race on the development track with any factory car. The career screens
 * (Phase 5) plug in as further states.
 */
#include "pu_game.h"
#include "pu_hud.h"
#include "pu_json.h"
#include "pu_profile.h"
#include "pu_race.h"
#include "pu_render.h"
#include "pu_save.h"
#include "pu_util.h"

#include <stdio.h>
#include <string.h>

#define SIM_HZ        60
#define SIM_DT        (1.0f / SIM_HZ)
#define MAX_STEPS     5          /* per frame; beyond that the game slows down instead of spiralling */
#define WORK_CAP      4096u      /* scratch for saves and config files */
#define JSON_TOKENS   96

/* ---- palette (development artwork) ---- */
#define C_BG0     PU_HEX(0x0B0618)
#define C_BG1     PU_HEX(0x2A0E4A)
#define C_TEXT    PU_HEX(0xF2ECFF)
#define C_DIM     PU_HEX(0x8A7FA8)
#define C_SHADOW  PU_HEX(0x05030A)
#define C_ACCENT  PU_HEX(0xFF3C9A)
#define C_CYAN    PU_HEX(0x36E2FF)
#define C_AMBER   PU_HEX(0xFFB43C)
#define C_PANEL   PU_HEX(0x1A1030)
#define C_PANEL_HI PU_HEX(0x3A1E66)
#define C_RED     PU_HEX(0xFF3838)
#define C_GREEN   PU_HEX(0x4CFF7A)

typedef struct {
    int x, y, w, h;
} rect_t;

typedef struct {
    char label[28];
    char value[16];
    bool enabled;
    int  action;
} item_t;

#define MAX_ITEMS 8

enum {
    A_NONE = 0,
    A_CONTINUE, A_NEW, A_INPUT_TEST, A_CONTROLS, A_EXIT,
    A_YES, A_NO,
    A_BACK,
    A_SENS, A_DEAD, A_SMOOTH, A_INVERT, A_CALIBRATE, A_OVERLAY,
    A_RESUME, A_QUIT_RACE,
    A_TEST_DRIVE, A_TD_CAR, A_TD_NOS, A_TD_TRAFFIC, A_TD_COND, A_TD_LOOK, A_TD_WEATHER, A_TD_START,
    A_GRAPHICS,
    A_RESTART, A_RACE_AGAIN,
};

/* Looks to try in the test drive until the garage fits parts (Phase 6). */
#define LOOKS 5
static const char *const LOOK_NAME[LOOKS] = { "STOCK", "STREET", "TUNER", "WIDEBODY", "DAMAGED" };
static const pu_look_t LOOKS_SET[LOOKS] = {
    { 0, 0, 0, 0, 0, 0 },
    { 1, 1, 1, 0, 0, 0 },
    { 2, 1, 2, 0, 0x1E50D8, 0x30E0FF },
    { 3, 2, 3, 0, 0xE6E4EA, 0xFF2A9A },
    { 0, 0, 0, 2, 0, 0 },
};

struct pu_game {
    const pu_platform_t *plat;
    pu_mem_t      mem;
    pu_game_cfg_t cfg;

    pu_state_t state;
    uint32_t   state_ms;           /* when the state was entered */
    bool       exit_requested;

    pu_input_t in;
    pu_tilt_t  tilt;
    uint32_t   last_accel_ms;

    pu_settings_t settings;
    bool          settings_dirty;
    pu_career_t   career;
    bool          has_career;
    bool          career_dirty;
    pu_save_result_t career_load;
    pu_save_info_t   career_info;
    uint32_t      play_ms_accum;

    uint8_t *work;                 /* WORK_CAP bytes */
    pu_json_tok_t *tok;            /* JSON_TOKENS */

    /* timing */
    bool     started;
    uint32_t last_frame_ms;
    float    acc;
    uint32_t sec_t0, sec_frames, sec_work, sec_max;
    uint32_t sec_gap_sum;
    pu_game_stats_t st;
    uint32_t present_ms;

    /* layout of the last surface */
    int sw, sh, u;
    int pressed;                   /* item under the finger, -1 */

    /* input test */
    bool     paused;
    uint32_t nos_count;
    uint32_t nos_flash_ms;
    float    road_z;               /* scroll phase of the dev road */
    float    road_x;               /* the dev car's lateral position, -1..1 */

    char     toast[48];
    uint32_t toast_until;

    /* the test drive and the race */
    pu_race_cfg_t td;
    pu_figures_t  td_fig;
    float         td_kw;
    uint8_t       td_look;         /* LOOKS_SET: parts and paint to try (development) */
    pu_race_t    *race;
    pu_render_t  *ren;
    bool          results;         /* the finish panel is up */
    uint32_t      finish_ms;
    bool          nos_pending;     /* a double tap since the last step */
    char          msg[24];
    uint16_t      msg_color;
    uint32_t      msg_until;

    /* the frame in progress (pu_game_begin .. pu_game_end) */
    uint32_t frame_t0, frame_gap;
};

/* ---- small helpers ------------------------------------------------------ */

static uint32_t now_ms(const pu_game_t *g)
{
    return g->plat->time_ms(g->plat->user);
}

static void toast(pu_game_t *g, const char *msg)
{
    snprintf(g->toast, sizeof g->toast, "%s", msg);
    g->toast_until = now_ms(g) + 2500;
}

static void sfx(pu_game_t *g, pu_sfx_t s)
{
    if (g->plat->sfx) g->plat->sfx(g->plat->user, s);
}

static bool in_rect(const rect_t *r, int x, int y)
{
    return x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h;
}

static rect_t pause_button(const pu_game_t *g)
{
    int s = 20 * g->u;
    rect_t r = { g->sw - s - 2 * g->u, 2 * g->u, s, s };
    return r;
}

static void message(pu_game_t *g, const char *text, uint16_t color, uint32_t ms)
{
    snprintf(g->msg, sizeof g->msg, "%s", text);
    g->msg_color = color;
    g->msg_until = now_ms(g) + ms;
}

/* ---- the race's lifetime ------------------------------------------------ */

static void race_unload(pu_game_t *g)
{
    if (g->ren) pu_render_destroy(g->ren, &g->mem);
    g->ren = NULL;
    if (g->race) {
        pu_race_free(g->race, &g->mem);
        pu_mem_free(&g->mem, g->race);
    }
    g->race = NULL;
    g->st.race_bytes = 0;
}

static bool storage(const pu_game_t *g);

static bool race_load(pu_game_t *g)
{
    race_unload(g);
    size_t before = g->mem.live_bytes;
    g->race = (pu_race_t *)pu_mem_alloc(&g->mem, sizeof *g->race);
    bool ok = g->race && pu_race_init(g->race, &g->mem, &g->td);
    if (ok) {
        int m = PU_MAX(g->sw, g->sh);
        pu_render_cfg_t rc;
        memset(&rc, 0, sizeof rc);
        rc.model = g->td.model;
        rc.look = LOOKS_SET[g->td_look % LOOKS];
        rc.quality = (uint8_t)PU_MIN(g->settings.effects, PU_GFX_COUNT - 1);
        rc.rain = g->td.wet;
        g->ren = pu_render_create(&g->mem, storage(g) ? g->plat : NULL, m, m, &rc);
        ok = g->ren != NULL;
    }
    if (!ok) {
        if (g->race && !g->race->track.seg) {
            pu_mem_free(&g->mem, g->race);
            g->race = NULL;
        }
        race_unload(g);
        pu_logf(g->plat, "race: not enough memory");
        return false;
    }
    g->st.race_bytes = (uint32_t)(g->mem.live_bytes - before);
    pu_logf(g->plat, "race: %s, %d segments, %d props, %lu B", g->race->track.name, g->race->track.nseg,
            g->race->track.nprop, (unsigned long)g->st.race_bytes);
    g->results = false;
    g->nos_pending = false;
    g->msg[0] = 0;
    return true;
}

static void td_figures(pu_game_t *g)
{
    pu_car_spec_t spec;
    pu_race_spec(&g->td, &spec);
    pu_car_measure(&spec, &g->td_fig);
    g->td_kw = g->td_fig.peak_kw;
}

/* ---- storage ------------------------------------------------------------ */

static bool storage(const pu_game_t *g)
{
    return g->cfg.storage && g->plat->file_open;
}

static long read_text(pu_game_t *g, const char *path)
{
    if (!storage(g) || !g->plat->file_exists(g->plat->user, path)) return -1;
    pu_file_t *f = g->plat->file_open(g->plat->user, path, "rb");
    if (!f) return -1;
    size_t n = g->plat->file_read(g->plat->user, f, g->work, WORK_CAP - 1);
    g->plat->file_close(g->plat->user, f);
    g->work[n] = 0;
    return (long)n;
}

/* config/controls.json: the developer's defaults for this device. */
static void load_controls_json(pu_game_t *g, pu_tilt_cfg_t *tilt, pu_touch_cfg_t *touch)
{
    long n = read_text(g, "config/controls.json");
    if (n <= 0) return;
    pu_json_t doc;
    if (pu_json_parse(&doc, (const char *)g->work, (size_t)n, g->tok, JSON_TOKENS) < 0) {
        pu_logf(g->plat, "controls.json: %s at line %d", doc.err ? doc.err : "?", doc.err_line);
        return;
    }
    int t = pu_json_get(&doc, 0, "tilt");
    if (t >= 0) {
        char axis[4];
        if (pu_json_get_str(&doc, t, "axis", axis, sizeof axis)) {
            if (axis[0] == 'x') tilt->lat_axis = 0;
            else if (axis[0] == 'y') tilt->lat_axis = 1;
            else if (axis[0] == 'z') tilt->lat_axis = 2;
        }
        tilt->lat_sign = (int8_t)(pu_json_get_int(&doc, t, "sign", tilt->lat_sign) < 0 ? -1 : 1);
        tilt->full_lock_deg = pu_json_get_num(&doc, t, "full_lock_deg", tilt->full_lock_deg);
        tilt->dead_zone_deg = pu_json_get_num(&doc, t, "dead_zone_deg", tilt->dead_zone_deg);
        tilt->max_steer = pu_json_get_num(&doc, t, "max_steer", tilt->max_steer);
        tilt->smoothing = pu_json_get_num(&doc, t, "smoothing", tilt->smoothing);
        pu_tilt_cfg_sanitize(tilt);
    }
    int k = pu_json_get(&doc, 0, "touch");
    if (k >= 0) {
        touch->brake_delay_ms = (uint16_t)PU_CLAMP(pu_json_get_int(&doc, k, "brake_delay_ms", touch->brake_delay_ms), 0, 250);
        touch->tap_max_ms = (uint16_t)PU_CLAMP(pu_json_get_int(&doc, k, "tap_max_ms", touch->tap_max_ms), 80, 400);
        touch->dtap_gap_ms = (uint16_t)PU_CLAMP(pu_json_get_int(&doc, k, "dtap_gap_ms", touch->dtap_gap_ms), 120, 600);
        touch->slop_px = (uint16_t)PU_CLAMP(pu_json_get_int(&doc, k, "slop_px", touch->slop_px), 2, 60);
    }
}

static void apply_settings(pu_game_t *g)
{
    pu_input_t keep = g->in;
    pu_input_init(&g->in, &g->settings.touch);
    g->in.mode = keep.mode;
    g->in.pz_x = keep.pz_x;
    g->in.pz_y = keep.pz_y;
    g->in.pz_w = keep.pz_w;
    g->in.pz_h = keep.pz_h;
    float roll = g->tilt.roll_deg;
    pu_tilt_init(&g->tilt, &g->settings.tilt);
    g->tilt.roll_deg = roll;
    g->tilt.zero_deg = g->settings.tilt_calibrated ? g->settings.tilt_zero_deg : 0.0f;
}

static void save_settings(pu_game_t *g)
{
    if (!storage(g)) return;
    uint8_t buf[96];
    uint32_t len = pu_settings_write(&g->settings, buf, sizeof buf);
    g->settings.seq++;
    pu_save_result_t r = pu_save_write(g->plat, PU_SETTINGS_PATH, PU_SAVE_KIND_SETTINGS,
                                       PU_SETTINGS_SCHEMA, g->settings.seq, buf, len,
                                       g->work, WORK_CAP);
    if (r != PU_SAVE_OK) {
        pu_logf(g->plat, "settings save: %s", pu_save_result_name(r));
        toast(g, "SETTINGS NOT SAVED");
    }
    g->settings_dirty = false;
}

static void save_career(pu_game_t *g)
{
    if (!g->has_career) return;
    g->career.playtime_s += g->play_ms_accum / 1000u;
    g->play_ms_accum %= 1000u;
    g->career_dirty = false;
    if (!storage(g)) return;
    uint8_t *buf = g->work + WORK_CAP / 2;          /* payload in the top half */
    uint32_t len = pu_career_write(&g->career, buf, WORK_CAP / 2);
    if (!len) {
        toast(g, "SAVE FAILED");
        return;
    }
    g->career.seq++;
    pu_save_result_t r = pu_save_write(g->plat, PU_CAREER_PATH, PU_SAVE_KIND_CAREER, PU_CAREER_SCHEMA,
                                       g->career.seq, buf, len, g->work, WORK_CAP / 2);
    if (r != PU_SAVE_OK) {
        pu_logf(g->plat, "career save: %s", pu_save_result_name(r));
        toast(g, "SAVE FAILED: CHECK THE CARD");
    }
}

static void load_all(pu_game_t *g)
{
    pu_tilt_cfg_t tilt = g->cfg.tilt_default;
    pu_touch_cfg_t touch;
    pu_touch_cfg_default(&touch);
    if (storage(g)) {
        g->plat->make_dir(g->plat->user, "saves");
        g->plat->make_dir(g->plat->user, "config");
        load_controls_json(g, &tilt, &touch);
    }
    pu_settings_default(&g->settings, &tilt);
    g->settings.touch = touch;

    if (storage(g)) {
        pu_save_info_t info;
        pu_save_result_t r = pu_save_read(g->plat, PU_SETTINGS_PATH, PU_SAVE_KIND_SETTINGS,
                                          g->work, WORK_CAP, &info);
        if (r == PU_SAVE_OK) {
            pu_settings_t s = g->settings;
            if (pu_settings_read(&s, info.schema, g->work, info.len)) {
                s.seq = info.seq;
                g->settings = s;
            }
        }
        r = pu_save_read(g->plat, PU_CAREER_PATH, PU_SAVE_KIND_CAREER, g->work, WORK_CAP, &g->career_info);
        g->career_load = r;
        if (r == PU_SAVE_OK) {
            if (pu_career_read(&g->career, g->career_info.schema, g->work, g->career_info.len)) {
                g->career.seq = g->career_info.seq;
                g->has_career = true;
                if (g->career_info.source == PU_SAVE_FROM_BAK) toast(g, "SAVE RESTORED FROM BACKUP");
            } else {
                g->career_load = PU_SAVE_CORRUPT;
            }
        }
        if (g->career_load == PU_SAVE_CORRUPT) toast(g, "SAVE DAMAGED: NOT LOADED");
        pu_logf(g->plat, "career: %s%s", pu_save_result_name(g->career_load),
                g->has_career ? "" : " (no career)");
    } else {
        g->career_load = PU_SAVE_NO_STORAGE;
    }
    apply_settings(g);
}

/* ---- states ------------------------------------------------------------- */

static void enter(pu_game_t *g, pu_state_t st)
{
    if (g->state == PU_ST_CONTROLS && st != PU_ST_CONTROLS && g->settings_dirty) save_settings(g);
    if ((g->state == PU_ST_CAREER || g->state == PU_ST_INPUT_TEST) && g->career_dirty) save_career(g);
    if (g->state == PU_ST_RACE && st != PU_ST_RACE) race_unload(g);
    g->state = st;
    g->state_ms = now_ms(g);
    g->pressed = -1;
    g->paused = false;
    g->results = false;
    if (st == PU_ST_TEST_SETUP) td_figures(g);
    if (st == PU_ST_INPUT_TEST || st == PU_ST_RACE) {
        pu_input_set_mode(&g->in, PU_INPUT_RACE);
        g->nos_count = 0;
        g->road_x = 0;
    } else {
        pu_input_set_mode(&g->in, PU_INPUT_MENU);
    }
    if (st == PU_ST_EXIT) {
        g->exit_requested = true;
        if (g->plat->request_exit) g->plat->request_exit(g->plat->user);
    }
}

static void item(item_t *it, const char *label, const char *value, bool enabled, int action)
{
    snprintf(it->label, sizeof it->label, "%s", label);
    snprintf(it->value, sizeof it->value, "%s", value ? value : "");
    it->enabled = enabled;
    it->action = action;
}

static const char *sens_name(float full_lock)
{
    if (full_lock >= 30.0f) return "LOW";
    if (full_lock >= 20.0f) return "MEDIUM";
    return "HIGH";
}

/* The items of the current screen and the area they are laid out in. */
static int screen_items(const pu_game_t *g, item_t *it, rect_t *area)
{
    const int u = g->u;
    bool wide = g->sw > g->sh;
    int n = 0;
    int top = 30 * u;                  /* below a screen's header */
    *area = (rect_t){ 8 * u, top, g->sw - 16 * u, g->sh - top - 6 * u };

    switch (g->state) {
    case PU_ST_TITLE:
        if (wide) *area = (rect_t){ g->sw / 2 + 4 * u, 14 * u, g->sw / 2 - 12 * u, g->sh - 24 * u };
        else *area = (rect_t){ 12 * u, g->sh * 45 / 100, g->sw - 24 * u, g->sh * 50 / 100 };
        item(&it[n++], "CONTINUE", NULL, g->has_career, A_CONTINUE);
        item(&it[n++], "NEW CAREER", NULL, true, A_NEW);
        item(&it[n++], "TEST DRIVE", NULL, true, A_TEST_DRIVE);
        item(&it[n++], "INPUT TEST", NULL, true, A_INPUT_TEST);
        item(&it[n++], "CONTROLS", NULL, true, A_CONTROLS);
        item(&it[n++], "EXIT", NULL, true, A_EXIT);
        break;
    case PU_ST_CONFIRM_NEW:
        *area = (rect_t){ g->sw / 2 - 50 * u, g->sh - 50 * u, 100 * u, 44 * u };
        item(&it[n++], "YES, START OVER", NULL, true, A_YES);
        item(&it[n++], "NO", NULL, true, A_NO);
        break;
    case PU_ST_CAREER:
        *area = (rect_t){ 8 * u, g->sh - 22 * u, wide ? 70 * u : g->sw - 16 * u, 16 * u };
        item(&it[n++], "BACK", NULL, true, A_BACK);
        break;
    case PU_ST_CONTROLS: {
        char v[16];
        item(&it[n++], "SENSITIVITY", sens_name(g->settings.tilt.full_lock_deg), true, A_SENS);
        snprintf(v, sizeof v, "%d DEG", (int)(g->settings.tilt.dead_zone_deg + 0.5f));
        item(&it[n++], "DEAD ZONE", v, true, A_DEAD);
        snprintf(v, sizeof v, "%d%%", (int)(g->settings.tilt.smoothing * 100.0f + 0.5f));
        item(&it[n++], "SMOOTHING", v, true, A_SMOOTH);
        item(&it[n++], "INVERT STEERING", g->settings.tilt.lat_sign < 0 ? "OFF" : "ON", true, A_INVERT);
        item(&it[n++], "CALIBRATE: HOLD LEVEL", g->settings.tilt_calibrated ? "SET" : "-", true, A_CALIBRATE);
        item(&it[n++], "DEVELOPER OVERLAY", g->settings.dev_overlay ? "ON" : "OFF", true, A_OVERLAY);
        item(&it[n++], "GRAPHICS", pu_gfx_quality_name(g->settings.effects), true, A_GRAPHICS);
        item(&it[n++], "BACK", NULL, true, A_BACK);
        break;
    }
    case PU_ST_INPUT_TEST:
        if (!g->paused) return 0;
        *area = (rect_t){ g->sw / 2 - 60 * u, g->sh / 2 - 30 * u, 120 * u, 66 * u };
        item(&it[n++], "RESUME", NULL, true, A_RESUME);
        item(&it[n++], "CALIBRATE TILT", NULL, true, A_CALIBRATE);
        item(&it[n++], "QUIT TO TITLE", NULL, true, A_QUIT_RACE);
        break;
    case PU_ST_TEST_SETUP: {
        char v[16];
        if (wide) *area = (rect_t){ g->sw / 2 - 4 * u, top, g->sw / 2 - 4 * u, g->sh - top - 6 * u };
        item(&it[n++], "CAR", pu_car_factory(g->td.model)->name, true, A_TD_CAR);
        item(&it[n++], "NOS KIT", g->td.nos_kit ? "ON" : "OFF", true, A_TD_NOS);
        item(&it[n++], "TRAFFIC", g->td.traffic ? "ON" : "OFF", true, A_TD_TRAFFIC);
        snprintf(v, sizeof v, "%d%%", (int)(g->td.condition * 100.0f + 0.5f));
        item(&it[n++], "CONDITION", v, true, A_TD_COND);
        item(&it[n++], "LOOK", LOOK_NAME[g->td_look], true, A_TD_LOOK);
        item(&it[n++], "WEATHER", g->td.wet ? "RAIN" : "DRY", true, A_TD_WEATHER);
        item(&it[n++], "START", NULL, true, A_TD_START);
        item(&it[n++], "BACK", NULL, true, A_BACK);
        break;
    }
    case PU_ST_RACE:
        if (g->results) {
            *area = (rect_t){ g->sw / 2 + 8 * u, g->sh / 2 + 4 * u, g->sw / 2 - 16 * u, 38 * u };
            item(&it[n++], "RACE AGAIN", NULL, true, A_RACE_AGAIN);
            item(&it[n++], "QUIT TO TITLE", NULL, true, A_QUIT_RACE);
            break;
        }
        if (!g->paused) return 0;
        *area = (rect_t){ g->sw / 2 - 60 * u, g->sh / 2 - 34 * u, 120 * u, 82 * u };
        item(&it[n++], "RESUME", NULL, true, A_RESUME);
        item(&it[n++], "RESTART", NULL, true, A_RESTART);
        item(&it[n++], "CALIBRATE TILT", NULL, true, A_CALIBRATE);
        item(&it[n++], "QUIT TO TITLE", NULL, true, A_QUIT_RACE);
        break;
    default:
        break;
    }
    return n;
}

static rect_t item_rect(const rect_t *area, int n, int i, int u)
{
    int gap = 3 * u;
    int h = n > 0 ? (area->h - gap * (n - 1)) / n : 0;
    if (h > 16 * u) h = 16 * u;
    rect_t r = { area->x, area->y + i * (h + gap), area->w, h };
    return r;
}

static int item_at(const pu_game_t *g, int x, int y)
{
    item_t it[MAX_ITEMS];
    rect_t area;
    int n = screen_items(g, it, &area);
    for (int i = 0; i < n; i++) {
        rect_t r = item_rect(&area, n, i, g->u);
        if (in_rect(&r, x, y)) return it[i].enabled ? i : -1;
    }
    return -1;
}

static void calibrate(pu_game_t *g)
{
    pu_tilt_calibrate(&g->tilt);
    g->settings.tilt_zero_deg = g->tilt.zero_deg;
    g->settings.tilt_calibrated = true;
    g->settings_dirty = true;
    toast(g, "TILT CENTRE SET");
}

static void activate(pu_game_t *g, int action)
{
    pu_tilt_cfg_t *t = &g->settings.tilt;
    sfx(g, action == A_BACK || action == A_NO ? PU_SFX_MENU_BACK : PU_SFX_MENU_OK);
    switch (action) {
    case A_CONTINUE:
        if (g->has_career) enter(g, PU_ST_CAREER);
        break;
    case A_NEW:
        if (g->has_career || g->career_load == PU_SAVE_CORRUPT) {
            enter(g, PU_ST_CONFIRM_NEW);
            break;
        }
        /* nothing to overwrite: start at once */
        /* fall through */
    case A_YES: {
        uint32_t seed = g->plat->entropy ? g->plat->entropy(g->plat->user) : now_ms(g);
        uint32_t keep_seq = g->career.seq;
        pu_career_new(&g->career, seed);
        g->career.seq = keep_seq;             /* stays above any older copy on the card */
        g->has_career = true;
        g->career_load = PU_SAVE_OK;
        g->career_dirty = true;
        save_career(g);
        enter(g, PU_ST_CAREER);
        break;
    }
    case A_NO:
    case A_BACK:
        enter(g, PU_ST_TITLE);
        break;
    case A_INPUT_TEST:
        enter(g, PU_ST_INPUT_TEST);
        break;
    case A_CONTROLS:
        enter(g, PU_ST_CONTROLS);
        break;
    case A_EXIT:
        enter(g, PU_ST_EXIT);
        break;
    case A_SENS:
        t->full_lock_deg = t->full_lock_deg >= 30.0f ? 24.0f : t->full_lock_deg >= 20.0f ? 16.0f : 32.0f;
        g->settings_dirty = true;
        break;
    case A_DEAD:
        t->dead_zone_deg = t->dead_zone_deg >= 3.5f ? 0.0f : t->dead_zone_deg + 2.0f;
        g->settings_dirty = true;
        break;
    case A_SMOOTH:
        t->smoothing = t->smoothing >= 0.65f ? 0.0f : t->smoothing + 0.25f;
        if (t->smoothing > 0.2f && t->smoothing < 0.3f) t->smoothing = 0.25f;
        g->settings_dirty = true;
        break;
    case A_INVERT:
        t->lat_sign = (int8_t)-t->lat_sign;
        g->settings_dirty = true;
        break;
    case A_TEST_DRIVE:
        enter(g, PU_ST_TEST_SETUP);
        break;
    case A_TD_CAR:
        g->td.model = (g->td.model + 1) % PU_MODEL_COUNT;
        td_figures(g);
        break;
    case A_TD_NOS:
        g->td.nos_kit = !g->td.nos_kit;
        td_figures(g);
        break;
    case A_TD_TRAFFIC:
        g->td.traffic = !g->td.traffic;
        break;
    case A_TD_COND:
        g->td.condition = g->td.condition < 0.99f ? 1.0f : 0.65f;
        td_figures(g);
        break;
    case A_TD_LOOK:
        g->td_look = (uint8_t)((g->td_look + 1) % LOOKS);
        break;
    case A_TD_WEATHER:
        g->td.wet = !g->td.wet;
        break;
    case A_GRAPHICS:
        g->settings.effects = (uint8_t)((g->settings.effects + 1) % PU_GFX_COUNT);
        g->settings_dirty = true;
        break;
    case A_TD_START:
        if (race_load(g)) enter(g, PU_ST_RACE);
        else toast(g, "NOT ENOUGH MEMORY");
        break;
    case A_RESTART:
    case A_RACE_AGAIN:
        if (g->race) {
            pu_race_restart(g->race);
            g->paused = false;
            g->results = false;
            g->nos_pending = false;
            g->msg[0] = 0;
            pu_input_set_mode(&g->in, PU_INPUT_RACE);
        }
        break;
    case A_CALIBRATE:
        calibrate(g);
        if (g->state == PU_ST_INPUT_TEST || g->state == PU_ST_RACE) {
            g->paused = false;
            pu_input_set_mode(&g->in, PU_INPUT_RACE);
        }
        break;
    case A_OVERLAY:
        g->settings.dev_overlay = !g->settings.dev_overlay;
        g->settings_dirty = true;
        break;
    case A_RESUME:
        g->paused = false;
        pu_input_set_mode(&g->in, PU_INPUT_RACE);
        break;
    case A_QUIT_RACE:
        enter(g, PU_ST_TITLE);
        break;
    default:
        break;
    }
    if (g->state == PU_ST_CONTROLS) {
        /* the filter follows the settings at once, keeping the centre */
        float zero = g->tilt.zero_deg;
        apply_settings(g);
        g->tilt.zero_deg = zero;
    }
}

static void handle_events(pu_game_t *g)
{
    pu_event_t e;
    while (pu_input_pop(&g->in, &e)) {
        switch (e.kind) {
        case PU_EV_PRESS:
            g->pressed = item_at(g, e.x, e.y);
            break;
        case PU_EV_RELEASE:
            g->pressed = -1;
            break;
        case PU_EV_TAP: {
            g->pressed = -1;
            int i = item_at(g, e.x, e.y);
            if (i >= 0) {
                item_t it[MAX_ITEMS];
                rect_t area;
                screen_items(g, it, &area);
                activate(g, it[i].action);
            }
            break;
        }
        case PU_EV_PAUSE:
            if ((g->state == PU_ST_INPUT_TEST || (g->state == PU_ST_RACE && !g->results)) && !g->paused) {
                g->paused = true;
                pu_input_set_mode(&g->in, PU_INPUT_MENU);
            }
            break;
        case PU_EV_NOS:
            if (g->state == PU_ST_INPUT_TEST && !g->paused) {
                g->nos_count++;
                g->nos_flash_ms = now_ms(g);
                sfx(g, PU_SFX_NOS);
            }
            if (g->state == PU_ST_RACE && !g->paused && !g->results) g->nos_pending = true;
            break;
        default:
            break;
        }
    }
}

static void race_events(pu_game_t *g)
{
    pu_race_t *r = g->race;
    uint32_t ev = r->events;
    r->events = 0;
    char line[24];
    if (ev & PU_RACE_EV_COUNT_TICK) sfx(g, PU_SFX_COUNTDOWN);
    if (ev & PU_RACE_EV_GO) {
        message(g, "GO!", PU_HEX(0x4CFF7A), 900);
        sfx(g, PU_SFX_GO);
    }
    if (ev & PU_RACE_EV_LAP) {
        if (r->lap >= r->track.laps) snprintf(line, sizeof line, "FINAL LAP");
        else snprintf(line, sizeof line, "LAP %d", r->lap);
        message(g, line, PU_HEX(0xF2ECFF), 1500);
    }
    if (ev & PU_RACE_EV_BEST_LAP) message(g, "BEST LAP!", PU_HEX(0x36E2FF), 1500);
    if (ev & PU_RACE_EV_FINISH) {
        message(g, "FINISH!", PU_HEX(0xFFB43C), 2500);
        g->finish_ms = now_ms(g);
        sfx(g, PU_SFX_VICTORY);
    }
    if (ev & PU_RACE_EV_NOS) sfx(g, PU_SFX_NOS);
    if (ev & PU_RACE_EV_NOS_NO_KIT) message(g, "NO NOS KIT", PU_HEX(0xFFB43C), 1200);
    if (ev & PU_RACE_EV_NOS_EMPTY) message(g, "NOS EMPTY", PU_HEX(0xFFB43C), 1200);
    if (ev & PU_RACE_EV_CRASH) sfx(g, PU_SFX_COLLISION);
}

static void race_step(pu_game_t *g, uint32_t t)
{
    pu_race_t *r = g->race;
    pu_race_input_t ri;
    ri.steer = pu_tilt_steer(&g->tilt);
    ri.brake = pu_input_brake(&g->in);
    ri.nos = g->nos_pending;
    g->nos_pending = false;
    if (g->results) {
        ri.steer = 0;
        ri.brake = false;
        ri.nos = false;
    }
    pu_race_step(r, &ri, SIM_DT);
    race_events(g);
    if (r->phase == PU_RACE_FINISHED && !g->results && t - g->finish_ms > 2500u) {
        g->results = true;
        pu_input_set_mode(&g->in, PU_INPUT_MENU);
    }
}

static void step(pu_game_t *g, uint32_t t)
{
    pu_input_update(&g->in, t);
    handle_events(g);
    if (g->state == PU_ST_RACE && g->race && !g->paused) race_step(g, t);
    if (g->state == PU_ST_CAREER || g->state == PU_ST_INPUT_TEST) {
        g->play_ms_accum += 1000u / SIM_HZ;
        if (g->has_career) g->career_dirty = true;
    }
    if (g->state == PU_ST_INPUT_TEST && !g->paused) {
        float speed = pu_input_brake(&g->in) ? 0.3f : 1.0f;
        g->road_z += SIM_DT * 6.0f * speed;
        if (g->road_z > 1.0f) g->road_z -= 1.0f;
        g->road_x += pu_tilt_steer(&g->tilt) * SIM_DT * 1.6f * speed;
        g->road_x = PU_CLAMP(g->road_x, -1.0f, 1.0f);
    }
}

/* ---- drawing ------------------------------------------------------------ */

static void draw_items(pu_game_t *g, pu_surface_t *s)
{
    item_t it[MAX_ITEMS];
    rect_t area;
    int n = screen_items(g, it, &area);
    const int u = g->u;
    for (int i = 0; i < n; i++) {
        rect_t r = item_rect(&area, n, i, u);
        uint16_t bg = g->pressed == i ? C_PANEL_HI : C_PANEL;
        pu_rect(s, r.x, r.y, r.w, r.h, bg);
        pu_rect(s, r.x, r.y, 2 * u > 2 ? 3 : 2, r.h, it[i].enabled ? C_ACCENT : C_DIM);
        int ts = r.h >= 14 * u ? u : (u > 1 ? u - 1 : 1);
        if (ts < 1) ts = 1;
        int ty = r.y + (r.h - PU_FONT_H * ts) / 2;
        pu_ui_text(s, r.x + 6 * u, ty, it[i].label, ts, it[i].enabled ? C_TEXT : C_DIM, C_SHADOW, PU_ALIGN_LEFT);
        if (it[i].value[0])
            pu_ui_text(s, r.x + r.w - 5 * u, ty, it[i].value, ts, C_CYAN, C_SHADOW, PU_ALIGN_RIGHT);
    }
}

static void draw_header(pu_game_t *g, pu_surface_t *s, const char *title)
{
    const int u = g->u;
    pu_vgrad(s, 0, 0, s->w, s->h, C_BG1, C_BG0);
    pu_ui_text(s, 8 * u, 8 * u, title, 2 * u, C_TEXT, PU_HEX(0x6A1450), PU_ALIGN_LEFT);
    pu_rect(s, 8 * u, 8 * u + PU_FONT_LINE * 2 * u, s->w - 16 * u, u, C_ACCENT);
}

static void draw_title(pu_game_t *g, pu_surface_t *s)
{
    const int u = g->u;
    bool wide = s->w > s->h;
    pu_vgrad(s, 0, 0, s->w, s->h, C_BG1, C_BG0);
    /* a skyline in silhouette, development artwork */
    pu_rng_t r;
    pu_rng_seed(&r, 88, 1);
    int base = wide ? s->h * 72 / 100 : s->h * 40 / 100;
    for (int x = 0; x < s->w;) {
        int bw = pu_rng_range(&r, 8, 22) * u / 2 + 2;
        int bh = pu_rng_range(&r, 10, 60) * u;
        pu_rect(s, x, base - bh, bw, bh, PU_HEX(0x140A26));
        for (int wy = base - bh + 3 * u; wy < base - 2 * u; wy += 4 * u) {
            for (int wx = x + u; wx < x + bw - u; wx += 3 * u) {
                if (pu_rng_below(&r, 5) == 0) pu_rect(s, wx, wy, u, u, pu_rng_below(&r, 2) ? C_AMBER : C_CYAN);
            }
        }
        x += bw + u;
    }
    pu_rect(s, 0, base, s->w, s->h - base, C_BG0);
    pu_rect(s, 0, base, s->w, u, C_ACCENT);

    int colw = wide ? s->w / 2 : s->w;
    int ts = colw / (11 * PU_FONT_ADV + 6);
    if (ts > 5) ts = 5;
    if (ts < 1) ts = 1;
    int cx = colw / 2;
    int ty = wide ? s->h / 2 - PU_FONT_LINE * ts - 6 * u : s->h * 12 / 100;
    pu_ui_text(s, cx, ty, "POCKET", ts, C_TEXT, C_ACCENT, PU_ALIGN_CENTER);
    pu_ui_text(s, cx, ty + PU_FONT_LINE * ts, "UNDERGROUND", ts, C_CYAN, PU_HEX(0x1A3A80), PU_ALIGN_CENTER);
    pu_ui_text(s, cx, ty + 2 * PU_FONT_LINE * ts + 2 * u, "DEVELOPMENT BUILD", u, C_DIM, C_SHADOW, PU_ALIGN_CENTER);
    draw_items(g, s);
    if (!storage(g)) {
        pu_ui_text(s, s->w / 2, s->h - 9 * u, "NO MICROSD: PROGRESS WILL NOT BE SAVED", u > 1 ? u - 1 : 1,
                C_AMBER, C_SHADOW, PU_ALIGN_CENTER);
    }
}

static void draw_confirm(pu_game_t *g, pu_surface_t *s)
{
    const int u = g->u;
    draw_header(g, s, "NEW CAREER");
    int y = 40 * u;
    pu_ui_text(s, s->w / 2, y, "START A NEW CAREER?", u, C_TEXT, C_SHADOW, PU_ALIGN_CENTER);
    pu_ui_text(s, s->w / 2, y + 12 * u, "YOUR SAVED PROGRESS", u, C_AMBER, C_SHADOW, PU_ALIGN_CENTER);
    pu_ui_text(s, s->w / 2, y + 22 * u, "WILL BE REPLACED.", u, C_AMBER, C_SHADOW, PU_ALIGN_CENTER);
    draw_items(g, s);
}

static void draw_career(pu_game_t *g, pu_surface_t *s)
{
    const int u = g->u;
    draw_header(g, s, "GARAGE");
    const pu_career_t *c = &g->career;
    const pu_owned_car_t *car = &c->cars[c->current_car];
    char line[48];
    int x = 10 * u, y = 34 * u, dy = 12 * u;
    snprintf(line, sizeof line, "CAR   %s", pu_car_name(car->model));
    pu_ui_text(s, x, y, line, u, C_TEXT, C_SHADOW, PU_ALIGN_LEFT);
    snprintf(line, sizeof line, "COND  %u%%", (unsigned)car->condition);
    pu_ui_text(s, x, y + dy, line, u, car->condition < 70 ? C_AMBER : C_GREEN, C_SHADOW, PU_ALIGN_LEFT);
    snprintf(line, sizeof line, "CASH  $%ld", (long)c->cash);
    pu_ui_text(s, x, y + 2 * dy, line, u, C_GREEN, C_SHADOW, PU_ALIGN_LEFT);
    snprintf(line, sizeof line, "REP   %ld  STREET ROOKIE", (long)c->rep);
    pu_ui_text(s, x, y + 3 * dy, line, u, C_CYAN, C_SHADOW, PU_ALIGN_LEFT);
    uint32_t pt = c->playtime_s + g->play_ms_accum / 1000u;
    snprintf(line, sizeof line, "TIME  %lu:%02lu", (unsigned long)(pt / 60u), (unsigned long)(pt % 60u));
    pu_ui_text(s, x, y + 4 * dy, line, u, C_DIM, C_SHADOW, PU_ALIGN_LEFT);
    pu_ui_text(s, s->w - 8 * u, s->h - 18 * u, "THE CAREER STARTS IN A LATER PHASE", u > 1 ? u - 1 : 1, C_DIM,
            C_SHADOW, PU_ALIGN_RIGHT);
    draw_items(g, s);
}

static void draw_controls(pu_game_t *g, pu_surface_t *s)
{
    const int u = g->u;
    draw_header(g, s, "CONTROLS");
    /* the live steering value, so calibration can be checked */
    rect_t b = { s->w - 70 * u, 10 * u, 60 * u, 5 * u };
    pu_rect(s, b.x, b.y, b.w, b.h, C_PANEL);
    int mx = b.x + b.w / 2 + (int)(pu_tilt_steer(&g->tilt) * (float)(b.w / 2 - u));
    pu_rect(s, b.x + b.w / 2, b.y - u, 1, b.h + 2 * u, C_DIM);
    pu_rect(s, mx - u, b.y - u, 2 * u, b.h + 2 * u, C_CYAN);
    draw_items(g, s);
}

static void draw_input_test(pu_game_t *g, pu_surface_t *s)
{
    const int u = g->u;
    const int W = s->w, H = s->h;
    int hor = H * 38 / 100;
    pu_vgrad(s, 0, 0, W, hor, PU_HEX(0x12052A), PU_HEX(0x4A1A6A));
    /* the development road: one strip per row, perspective by 1/depth */
    float steer = pu_tilt_steer(&g->tilt);
    for (int y = hor; y < H; y++) {
        float d = (float)(y - hor + 1) / (float)(H - hor);      /* 0 far .. 1 near */
        float z = 1.0f / (d + 0.05f);
        int stripe = ((int)(z * 1.5f + g->road_z * 2.0f)) & 1;
        int half = (int)(d * (float)W * 0.42f);
        int cx = W / 2 - (int)(g->road_x * (float)half * 0.9f) - (int)(steer * (1.0f - d) * (float)W * 0.08f);
        pu_rect(s, 0, y, W, 1, stripe ? PU_HEX(0x0C1A10) : PU_HEX(0x10241A));
        int rw = half / 10 + 1;
        pu_rect(s, cx - half - rw, y, rw, 1, stripe ? C_RED : C_TEXT);
        pu_rect(s, cx + half, y, rw, 1, stripe ? C_RED : C_TEXT);
        pu_rect(s, cx - half, y, 2 * half, 1, stripe ? PU_HEX(0x34303C) : PU_HEX(0x3A3644));
        if (stripe) pu_rect(s, cx - rw / 3, y, rw / 2 + 1, 1, PU_HEX(0xD8D0C0));
    }
    /* the player's car as a placeholder block, braking lights on the brake */
    int cw = W / 7, ch = cw / 2;
    int cx = W / 2 + (int)(steer * (float)u * 6.0f);
    int cy = H - ch - 6 * u;
    pu_rect(s, cx - cw / 2, cy, cw, ch, PU_HEX(0xB8BCC8));
    pu_rect(s, cx - cw / 2 + cw / 8, cy - ch / 3, cw * 3 / 4, ch / 3, PU_HEX(0x8A90A0));
    uint16_t lamp = pu_input_brake(&g->in) ? C_RED : PU_HEX(0x501010);
    pu_rect(s, cx - cw / 2 + u, cy + ch / 3, cw / 5, ch / 4, lamp);
    pu_rect(s, cx + cw / 2 - u - cw / 5, cy + ch / 3, cw / 5, ch / 4, lamp);
    uint32_t t = now_ms(g);
    if (t - g->nos_flash_ms < 600 && g->nos_count) {
        pu_rect(s, cx - cw / 4, cy + ch, cw / 8, 3 * u, C_CYAN);
        pu_rect(s, cx + cw / 8, cy + ch, cw / 8, 3 * u, C_CYAN);
    }

    /* HUD: steering bar, brake lamp, NOS counter, pause button */
    rect_t bar = { W / 2 - 50 * u, 6 * u, 100 * u, 5 * u };
    pu_rect(s, bar.x, bar.y, bar.w, bar.h, C_PANEL);
    pu_rect(s, bar.x + bar.w / 2, bar.y - u, 1, bar.h + 2 * u, C_DIM);
    int mx = bar.x + bar.w / 2 + (int)(steer * (float)(bar.w / 2 - u));
    pu_rect(s, mx - u, bar.y - u, 2 * u, bar.h + 2 * u, C_CYAN);
    pu_ui_text(s, 4 * u, 4 * u, pu_input_brake(&g->in) ? "BRAKE" : "", u, C_RED, C_SHADOW, PU_ALIGN_LEFT);
    char line[40];
    snprintf(line, sizeof line, "NOS %lu", (unsigned long)g->nos_count);
    pu_ui_text(s, 4 * u, 14 * u, line, u, t - g->nos_flash_ms < 600 ? C_CYAN : C_DIM, C_SHADOW, PU_ALIGN_LEFT);
    rect_t pb = pause_button(g);
    pu_rect(s, pb.x, pb.y, pb.w, pb.h, C_PANEL);
    pu_rect(s, pb.x + pb.w * 3 / 10, pb.y + pb.h / 4, pb.w / 7 + 1, pb.h / 2, C_TEXT);
    pu_rect(s, pb.x + pb.w * 6 / 10, pb.y + pb.h / 4, pb.w / 7 + 1, pb.h / 2, C_TEXT);
    pu_ui_text(s, W / 2, H - 9 * u, "TILT: STEER  HOLD: BRAKE  DOUBLE TAP: NOS", u > 1 ? u - 1 : 1, C_DIM,
            C_SHADOW, PU_ALIGN_CENTER);

    if (g->paused) {
        pu_shade(s, 0, 0, W, H, C_BG0);
        pu_ui_text(s, W / 2, H / 2 - 44 * u, "PAUSED", 2 * u, C_TEXT, C_ACCENT, PU_ALIGN_CENTER);
        draw_items(g, s);
    }
}

static void draw_test_setup(pu_game_t *g, pu_surface_t *s)
{
    const int u = g->u;
    draw_header(g, s, "TEST DRIVE");
    const pu_figures_t *f = &g->td_fig;
    const pu_car_spec_t *b = pu_car_factory(g->td.model);
    char line[40];
    int x = 10 * u, y = 32 * u, dy = 10 * u;
    int ts = u > 1 ? u - 1 : 1;
    int kw = (int)(f->peak_kw + 0.5f);
    snprintf(line, sizeof line, "POWER  %d KW  %d HP", kw, (int)(f->peak_kw * 1.341f + 0.5f));
    pu_ui_text(s, x, y, line, ts, C_TEXT, C_SHADOW, PU_ALIGN_LEFT);
    snprintf(line, sizeof line, "TORQUE %d NM", (int)(f->peak_nm + 0.5f));
    pu_ui_text(s, x, y + dy, line, ts, C_TEXT, C_SHADOW, PU_ALIGN_LEFT);
    snprintf(line, sizeof line, "WEIGHT %d KG  %s", (int)(b->mass_kg + 0.5f),
             b->drive == PU_DRIVE_FWD ? "FWD" : b->drive == PU_DRIVE_RWD ? "RWD" : "AWD");
    pu_ui_text(s, x, y + 2 * dy, line, ts, C_TEXT, C_SHADOW, PU_ALIGN_LEFT);
    int t1 = (int)(f->t_0_100 * 10.0f + 0.5f), tq = (int)(f->t_quarter * 10.0f + 0.5f);
    snprintf(line, sizeof line, "0-100  %d.%d S", t1 / 10, t1 % 10);
    pu_ui_text(s, x, y + 3 * dy, line, ts, C_CYAN, C_SHADOW, PU_ALIGN_LEFT);
    snprintf(line, sizeof line, "1/4 MI %d.%d S", tq / 10, tq % 10);
    pu_ui_text(s, x, y + 4 * dy, line, ts, C_CYAN, C_SHADOW, PU_ALIGN_LEFT);
    snprintf(line, sizeof line, "TOP    %d KM/H", (int)(f->top_kmh + 0.5f));
    pu_ui_text(s, x, y + 5 * dy, line, ts, C_CYAN, C_SHADOW, PU_ALIGN_LEFT);
    snprintf(line, sizeof line, "100-0  %d M", (int)(f->brake_100_m + 0.5f));
    pu_ui_text(s, x, y + 6 * dy, line, ts, C_CYAN, C_SHADOW, PU_ALIGN_LEFT);
    pu_ui_text(s, x, s->h - 14 * u, "HARBOR LOOP  4.1 KM  2 LAPS", ts, C_DIM, C_SHADOW, PU_ALIGN_LEFT);
    pu_ui_text(s, x, s->h - 8 * u, "DEVELOPMENT TRACK, TEMPORARY ART", ts, C_DIM, C_SHADOW, PU_ALIGN_LEFT);
    draw_items(g, s);
}

static void draw_results(pu_game_t *g, pu_surface_t *s)
{
    const int u = g->u;
    const pu_race_t *r = g->race;
    pu_shade(s, 0, 0, s->w, s->h, C_BG0);
    pu_ui_text(s, s->w / 2, 10 * u, "FINISH", 3 * u, C_AMBER, C_ACCENT, PU_ALIGN_CENTER);
    char line[40], t[16];
    int x = 14 * u, y = s->h / 2 - 14 * u, dy = 11 * u;
    pu_hud_time(t, sizeof t, r->race_t);
    snprintf(line, sizeof line, "TOTAL     %s", t);
    pu_ui_text(s, x, y, line, u, C_TEXT, C_SHADOW, PU_ALIGN_LEFT);
    pu_hud_time(t, sizeof t, r->best_lap);
    snprintf(line, sizeof line, "BEST LAP  %s", t);
    pu_ui_text(s, x, y + dy, line, u, C_CYAN, C_SHADOW, PU_ALIGN_LEFT);
    snprintf(line, sizeof line, "TOP SPEED %d %s", (int)((g->settings.units_mph ? r->top_speed * 0.621371f : r->top_speed) + 0.5f),
             g->settings.units_mph ? "MPH" : "KM/H");
    pu_ui_text(s, x, y + 2 * dy, line, u, C_TEXT, C_SHADOW, PU_ALIGN_LEFT);
    snprintf(line, sizeof line, "HITS      %lu", (unsigned long)r->collisions);
    pu_ui_text(s, x, y + 3 * dy, line, u, r->collisions ? C_AMBER : C_GREEN, C_SHADOW, PU_ALIGN_LEFT);
    draw_items(g, s);
}

static void draw_race(pu_game_t *g, pu_surface_t *s)
{
    const int u = g->u;
    if (!g->race || !g->ren) {
        pu_fill(s, C_BG0);
        return;
    }
    pu_render_band(g->ren, s, g->race);
    pu_hud_cfg_t hc;
    memset(&hc, 0, sizeof hc);
    hc.u = u;
    hc.mph = g->settings.units_mph;
    if (g->msg[0] && (int32_t)(g->msg_until - now_ms(g)) > 0) {
        hc.message = g->msg;
        hc.message_color = g->msg_color;
    }
    rect_t pb = pause_button(g);
    hc.pause_x = pb.x;
    hc.pause_y = pb.y;
    hc.pause_w = pb.w;
    hc.pause_h = pb.h;
    if (!g->results) pu_hud_draw(s, g->race, &hc);
    if (g->results) {
        draw_results(g, s);
    } else if (g->paused) {
        pu_shade(s, 0, 0, s->w, s->h, C_BG0);
        pu_ui_text(s, s->w / 2, s->h / 2 - 50 * u, "PAUSED", 2 * u, C_TEXT, C_ACCENT, PU_ALIGN_CENTER);
        draw_items(g, s);
    }
}

static void draw_overlay(pu_game_t *g, pu_surface_t *s)
{
    const int u = g->u;
    int ts = u > 1 ? u - 1 : 1;
    char line[64];
    snprintf(line, sizeof line, "%s %2d FPS %2lu/%2lu MS W%lu P%lu", g->cfg.platform_name ? g->cfg.platform_name : "",
             (int)(g->st.fps + 0.5f), (unsigned long)g->st.frame_ms_avg, (unsigned long)g->st.frame_ms_max,
             (unsigned long)g->st.work_ms_avg, (unsigned long)g->present_ms);
    pu_rect(s, 0, s->h - 8 * ts - 2, pu_text_width(line, ts) + 4, 8 * ts + 2, C_SHADOW);
    pu_text(s, 2, s->h - 8 * ts, line, ts, C_GREEN, C_GREEN, PU_ALIGN_LEFT);
}

static void draw(pu_game_t *g, pu_surface_t *s)
{
    pu_surface_unclip(s);
    switch (g->state) {
    case PU_ST_TITLE: draw_title(g, s); break;
    case PU_ST_CONFIRM_NEW: draw_confirm(g, s); break;
    case PU_ST_CAREER: draw_career(g, s); break;
    case PU_ST_CONTROLS: draw_controls(g, s); break;
    case PU_ST_INPUT_TEST: draw_input_test(g, s); break;
    case PU_ST_TEST_SETUP: draw_test_setup(g, s); break;
    case PU_ST_RACE: draw_race(g, s); break;
    default: pu_fill(s, C_BG0); break;
    }
    if (g->toast[0] && (int32_t)(g->toast_until - now_ms(g)) > 0) {
        const int u = g->u;
        int w = pu_ui_text_width(g->toast, u) + 12 * u;
        int x = (s->w - w) / 2, y = s->h / 2 - 8 * u;
        pu_rect(s, x, y, w, 16 * u, C_PANEL_HI);
        pu_frame(s, x, y, w, 16 * u, u, C_AMBER);
        pu_ui_text(s, s->w / 2, y + 5 * u, g->toast, u, C_TEXT, C_SHADOW, PU_ALIGN_CENTER);
    }
    if (g->settings.dev_overlay) draw_overlay(g, s);
}

/* ---- the public API ----------------------------------------------------- */

pu_game_t *pu_game_create(const pu_platform_t *plat, const pu_game_cfg_t *cfg)
{
    if (!plat || !plat->time_ms || !plat->alloc || !plat->release) return NULL;
    pu_game_t *g = (pu_game_t *)plat->alloc(plat->user, sizeof *g);
    if (!g) return NULL;
    memset(g, 0, sizeof *g);
    g->plat = plat;
    pu_mem_init(&g->mem, plat);
    if (cfg) g->cfg = *cfg;
    else pu_tilt_cfg_default(&g->cfg.tilt_default);
    pu_tilt_cfg_sanitize(&g->cfg.tilt_default);

    g->work = (uint8_t *)pu_mem_alloc(&g->mem, WORK_CAP);
    g->tok = (pu_json_tok_t *)pu_mem_alloc(&g->mem, sizeof(pu_json_tok_t) * JSON_TOKENS);
    if (!g->work || !g->tok) {
        pu_game_destroy(g);
        return NULL;
    }
    pu_input_init(&g->in, NULL);
    g->pressed = -1;
    g->sw = 536;
    g->sh = 240;
    g->u = 2;
    g->state = PU_ST_BOOT;
    g->td.model = PU_MODEL_CHRONOS_D88;
    g->td.condition = 0.65f;
    g->td.nos_kit = true;
    g->td.traffic = true;
    g->td.seed = 1;
    load_all(g);
    if (g->has_career) {
        const pu_owned_car_t *c = &g->career.cars[g->career.current_car];
        g->td.model = PU_CLAMP((int)c->model, 0, PU_MODEL_COUNT - 1);
        g->td.condition = PU_CLAMP((float)c->condition / 100.0f, 0.0f, 1.0f);
    }
    pu_logf(plat, "pocket underground: ready, %lu B in %lu blocks", (unsigned long)g->mem.live_bytes,
            (unsigned long)g->mem.live_blocks);
    return g;
}

void pu_game_destroy(pu_game_t *g)
{
    if (!g) return;
    if (g->settings_dirty) save_settings(g);
    if (g->career_dirty) save_career(g);
    race_unload(g);
    pu_mem_free(&g->mem, g->work);
    pu_mem_free(&g->mem, g->tok);
    if (g->mem.live_blocks) pu_logf(g->plat, "pocket underground: %lu blocks still live", (unsigned long)g->mem.live_blocks);
    const pu_platform_t *p = g->plat;
    p->release(p->user, g);
}

static void layout_for(pu_game_t *g, int w, int h)
{
    g->sw = w;
    g->sh = h;
    int m = PU_MIN(w, h);
    g->u = PU_MAX(1, m / 120);
    rect_t pb = pause_button(g);
    pu_input_set_pause_zone(&g->in, pb.x, pb.y, pb.w, pb.h);
}

bool pu_game_begin(pu_game_t *g, int w, int h)
{
    uint32_t t = now_ms(g);
    g->frame_t0 = t;
    if (w != g->sw || h != g->sh || !g->started) layout_for(g, w, h);
    if (!g->started) {
        g->started = true;
        g->last_frame_ms = t;
        g->sec_t0 = t;
        enter(g, PU_ST_TITLE);
    }
    uint32_t gap = t - g->last_frame_ms;
    g->last_frame_ms = t;
    g->frame_gap = gap;
    g->acc += (float)gap / 1000.0f;
    int steps = 0;
    while (g->acc >= SIM_DT && steps < MAX_STEPS) {
        step(g, t);
        g->acc -= SIM_DT;
        steps++;
        g->st.sim_steps++;
    }
    if (g->acc >= SIM_DT) {
        g->st.dropped_steps += (uint32_t)(g->acc / SIM_DT);
        g->acc = 0;
    }
    if (steps == 0) {                         /* events still get handled */
        pu_input_update(&g->in, t);
        handle_events(g);
    }
    if (g->state == PU_ST_RACE && g->race && g->ren) pu_render_prepare(g->ren, g->race, w, h);
    if (g->plat->engine) {
        if (g->state == PU_ST_RACE && g->race && !g->paused && !g->results) {
            const pu_race_t *r = g->race;
            g->plat->engine(g->plat->user, PU_CLAMP(r->car.rpm / r->spec.redline_rpm, 0.0f, 1.0f),
                            r->phase == PU_RACE_RUNNING && !r->brake_vis ? 1.0f : 0.0f);
        } else {
            g->plat->engine(g->plat->user, 0.0f, 0.0f);
        }
    }
    return !g->exit_requested;
}

void pu_game_draw(pu_game_t *g, pu_surface_t *band)
{
    draw(g, band);
}

void pu_game_end(pu_game_t *g)
{
    /* statistics over one second */
    uint32_t t1 = now_ms(g);
    uint32_t gap = g->frame_gap;
    g->st.frames++;
    g->sec_frames++;
    g->sec_work += t1 - g->frame_t0;
    g->sec_gap_sum += gap;
    if (gap > g->sec_max) g->sec_max = gap;
    if (t1 - g->sec_t0 >= 1000) {
        uint32_t span = t1 - g->sec_t0;
        g->st.fps = (float)g->sec_frames * 1000.0f / (float)span;
        g->st.frame_ms_avg = g->sec_gap_sum / g->sec_frames;
        g->st.frame_ms_max = g->sec_max;
        g->st.work_ms_avg = g->sec_work / g->sec_frames;
        g->sec_t0 = t1;
        g->sec_frames = 0;
        g->sec_work = 0;
        g->sec_gap_sum = 0;
        g->sec_max = 0;
    }
}

bool pu_game_frame(pu_game_t *g, pu_surface_t *dst)
{
    bool go = pu_game_begin(g, dst->w, dst->h);
    pu_game_draw(g, dst);
    pu_game_end(g);
    return go;
}

void pu_game_touch(pu_game_t *g, pu_touch_kind_t kind, int x, int y)
{
    if (!g) return;
    pu_input_touch(&g->in, kind, x, y, now_ms(g));
}

void pu_game_touch_at(pu_game_t *g, pu_touch_kind_t kind, int x, int y, uint32_t t_ms)
{
    if (!g) return;
    pu_input_touch(&g->in, kind, x, y, t_ms);
}

void pu_game_accel(pu_game_t *g, float ax, float ay, float az)
{
    if (!g) return;
    uint32_t t = now_ms(g);
    float dt = g->last_accel_ms ? (float)(t - g->last_accel_ms) / 1000.0f : SIM_DT;
    g->last_accel_ms = t;
    pu_tilt_sample(&g->tilt, ax, ay, az, dt);
}

bool pu_game_back(pu_game_t *g)
{
    if (!g) return false;
    switch (g->state) {
    case PU_ST_TITLE:
    case PU_ST_BOOT:
    case PU_ST_EXIT:
        return false;
    case PU_ST_INPUT_TEST:
        g->paused = !g->paused;
        pu_input_set_mode(&g->in, g->paused ? PU_INPUT_MENU : PU_INPUT_RACE);
        return true;
    case PU_ST_RACE:
        if (g->results) {
            enter(g, PU_ST_TITLE);
            return true;
        }
        g->paused = !g->paused;
        pu_input_set_mode(&g->in, g->paused ? PU_INPUT_MENU : PU_INPUT_RACE);
        return true;
    case PU_ST_TEST_SETUP:
        enter(g, PU_ST_TITLE);
        return true;
    default:
        enter(g, PU_ST_TITLE);
        return true;
    }
}

void pu_game_suspend(pu_game_t *g)
{
    if (!g) return;
    if ((g->state == PU_ST_INPUT_TEST || (g->state == PU_ST_RACE && !g->results)) && !g->paused) {
        g->paused = true;
        pu_input_set_mode(&g->in, PU_INPUT_MENU);
    }
    pu_input_touch(&g->in, PU_TOUCH_CANCEL, 0, 0, now_ms(g));
    if (g->settings_dirty) save_settings(g);
    if (g->career_dirty) save_career(g);
}

void pu_game_note_present_ms(pu_game_t *g, uint32_t ms)
{
    if (g) g->present_ms = ms;
}

void pu_game_stats(const pu_game_t *g, pu_game_stats_t *out)
{
    *out = g->st;
    out->mem_live = g->mem.live_bytes;
    out->mem_peak = g->mem.peak_bytes;
    out->mem_blocks = g->mem.live_blocks;
    out->mem_failures = g->mem.failures;
    out->state = (int)g->state;
}

pu_state_t pu_game_state(const pu_game_t *g)
{
    return g->state;
}

void pu_game_debug_goto(pu_game_t *g, pu_state_t st)
{
    if (!g->started) {
        g->started = true;
        g->last_frame_ms = now_ms(g);
        g->sec_t0 = g->last_frame_ms;
    }
    if (st == PU_ST_CAREER && !g->has_career) {
        pu_career_new(&g->career, 1);
        g->has_career = true;
    }
    if (st == PU_ST_RACE) {
        if (g->state != PU_ST_RACE && !race_load(g)) return;
        if (g->state == PU_ST_RACE) {
            pu_race_restart(g->race);
            return;
        }
    }
    enter(g, st);
}
