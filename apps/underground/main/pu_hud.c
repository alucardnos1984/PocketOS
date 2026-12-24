/*
 * Pocket Underground - the racing HUD (see pu_hud.h)
 *
 * The game's own font and panels (pu_ui.h). Nothing smaller than the
 * 14-pixel font: the panel is small and the player glances at it.
 */
#include "pu_hud.h"

#include "pu_ui.h"

#include <stdio.h>
#include <string.h>

#define C_TEXT   PU_UI_C_TEXT
#define C_DIM    PU_UI_C_DIM
#define C_SHADOW PU_UI_C_SHADOW
#define C_PANEL  PU_UI_C_PANEL
#define C_ACCENT PU_UI_C_PINK
#define C_CYAN   PU_UI_C_CYAN
#define C_AMBER  PU_UI_C_AMBER
#define C_RED    PU_UI_C_RED
#define C_GREEN  PU_UI_C_GREEN

void pu_hud_time(char *out, int cap, float t)
{
    if (!(t > 0.0f)) {
        snprintf(out, (size_t)cap, "-:--.-");
        return;
    }
    int ds = (int)(t * 10.0f);
    snprintf(out, (size_t)cap, "%d:%02d.%d", ds / 600, (ds / 10) % 60, ds % 10);
}

void pu_hud_draw(pu_surface_t *s, const pu_race_t *r, const pu_hud_cfg_t *c)
{
    const int u = c->u;
    const int W = s->w, H = s->h;
    const int line = PU_UI_LINE * u / 2;           /* one row of the 14-pixel font, and air */
    char txt[32], t2[16];

    /* ---- top left: lap and times ---- */
    int lw = 84 * u, lh = 6 * u + 3 * line - 2 * u;
    pu_ui_panel(s, 2 * u, 2 * u, lw, lh, u, C_ACCENT);
    int lx = 6 * u, ly = 5 * u, rx = 2 * u + lw - 6 * u;
    snprintf(txt, sizeof txt, "LAP %d/%d", PU_MIN(r->lap, (int)r->track.laps), (int)r->track.laps);
    pu_ui_text(s, lx, ly, txt, 2, C_TEXT, C_SHADOW, PU_ALIGN_LEFT);
    pu_hud_time(txt, sizeof txt, r->phase == PU_RACE_FINISHED ? r->race_t : r->lap_t);
    pu_ui_text(s, rx, ly, txt, 2, C_CYAN, C_SHADOW, PU_ALIGN_RIGHT);
    pu_ui_text(s, lx, ly + line, "BEST", 2, C_DIM, C_SHADOW, PU_ALIGN_LEFT);
    pu_hud_time(t2, sizeof t2, r->best_lap);
    pu_ui_text(s, rx, ly + line, t2, 2, C_TEXT, C_SHADOW, PU_ALIGN_RIGHT);
    pu_ui_text(s, lx, ly + 2 * line, "RACE", 2, C_DIM, C_SHADOW, PU_ALIGN_LEFT);
    pu_hud_time(t2, sizeof t2, r->race_t);
    pu_ui_text(s, rx, ly + 2 * line, t2, 2, C_TEXT, C_SHADOW, PU_ALIGN_RIGHT);

    /* ---- top centre: the lap's progress, the track's name at the start ---- */
    int pw = 110 * u, px = (W - pw) / 2, py = 4 * u;
    pu_rect(s, px - u, py - u, pw + 2 * u, 4 * u, pu_mix565(C_PANEL, 0x0000, 100));
    pu_rect(s, px, py, pw, 2 * u, pu_mix565(C_DIM, C_PANEL, 150));
    float prog = r->phase == PU_RACE_FINISHED ? 1.0f : pu_race_lap_progress(r);
    pu_rect(s, px, py, (int)((float)pw * prog), 2 * u, C_ACCENT);
    pu_rect(s, px, py, (int)((float)pw * prog), PU_MAX(1, u / 2), pu_mix565(C_ACCENT, 0xFFFF, 120));
    for (int k = 0; k < r->track.ncheck; k++) {
        int cx = px + (int)((float)pw * (float)r->track.checkpoints[k] / (float)r->track.nseg);
        pu_rect(s, cx, py - u, u, 4 * u, k < r->next_check ? C_CYAN : C_DIM);
    }
    if (r->phase == PU_RACE_COUNTDOWN || r->race_t < 4.0f)
        pu_ui_text(s, W / 2, py + 5 * u, r->track.name, 2, C_TEXT, C_SHADOW, PU_ALIGN_CENTER);

    /* ---- the pause button ---- */
    pu_ui_panel(s, c->pause_x, c->pause_y, c->pause_w, c->pause_h, u, 0);
    pu_rect(s, c->pause_x + c->pause_w * 3 / 10, c->pause_y + c->pause_h / 4, c->pause_w / 7 + 1, c->pause_h / 2, C_TEXT);
    pu_rect(s, c->pause_x + c->pause_w * 6 / 10, c->pause_y + c->pause_h / 4, c->pause_w / 7 + 1, c->pause_h / 2, C_TEXT);

    /* ---- bottom right: revs, speed, gear ---- */
    int bw = 88 * u, bh = 40 * u;
    int bx = W - bw - 3 * u, by = H - bh - 3 * u;
    pu_ui_panel(s, bx, by, bw, bh, u, C_CYAN);
    float revs = PU_CLAMP(r->car.rpm / r->spec.redline_rpm, 0.0f, 1.0f);
    pu_ui_meter(s, bx + 4 * u, by + 4 * u, bw - 10 * u, 5 * u, revs, 20, C_GREEN, 0.80f,
                revs > 0.92f ? C_RED : C_AMBER);
    float v = pu_kmh(r->car.v);
    if (c->mph) v *= 0.621371f;
    snprintf(txt, sizeof txt, "%d", (int)(v + 0.5f));
    int gx = bx + bw - 20 * u, gy = by + 12 * u, gw = 16 * u, gh = 16 * u;
    pu_ui_text(s, gx - 7 * u, by + 11 * u, txt, 3 * u, C_TEXT, C_SHADOW, PU_ALIGN_RIGHT);
    snprintf(txt, sizeof txt, "%d", r->car.gear);
    uint16_t gc = r->car.shift_t > 0 ? C_AMBER : (r->car.rpm > r->spec.redline_rpm - 400.0f ? C_RED : C_CYAN);
    pu_rect(s, gx, gy, gw, gh, pu_mix565(gc, C_PANEL, 215));
    pu_frame(s, gx, gy, gw, gh, PU_MAX(1, u / 2), gc);
    pu_ui_text(s, gx + gw / 2 + 1, gy + (gh - PU_UI_H * pu_ui_scale(4)) / 2 + u / 2, txt, 4, gc, C_SHADOW,
               PU_ALIGN_CENTER);
    pu_ui_text(s, gx + gw / 2, gy + gh + 2 * u, c->mph ? "MPH" : "KMH", 2, C_DIM, C_SHADOW, PU_ALIGN_CENTER);

    /* ---- bottom left: NOS and boost ---- */
    bool boost = r->spec.boost_bar > 0.0f;
    int nx = 3 * u, nh = boost || r->offroad ? 6 * u + 2 * line - 2 * u : 6 * u + line - 2 * u;
    int ny = H - nh - 3 * u, nw = 76 * u;
    bool burning = r->car.nos_t > 0;
    pu_ui_panel(s, nx, ny, nw, nh, u, burning ? C_CYAN : PU_UI_C_VIOLET);
    int tx = nx + 4 * u, ty = ny + 4 * u;
    if (r->spec.nos_kw > 0.0f) {
        float f = r->spec.nos_capacity_s > 0 ? r->car.nos_left_s / r->spec.nos_capacity_s : 0.0f;
        pu_ui_text(s, tx, ty, burning ? "NOS!" : "NOS", 2, burning ? C_CYAN : C_TEXT, C_SHADOW, PU_ALIGN_LEFT);
        int mx = tx + 22 * u;
        pu_ui_meter(s, mx, ty + u, nx + nw - 5 * u - mx, PU_UI_H - 2 * u, f, 10,
                    burning ? PU_HEX(0xB0E8FF) : C_CYAN, 2.0f, C_CYAN);
    } else {
        pu_ui_text(s, tx, ty, "NO NOS KIT", 2, C_DIM, C_SHADOW, PU_ALIGN_LEFT);
    }
    if (boost) {
        int b100 = (int)(r->car.boost * 100.0f + 0.5f);
        snprintf(txt, sizeof txt, "%d.%02d", b100 / 100, b100 % 100);
        pu_ui_text(s, tx, ty + line, "BOOST", 2, C_AMBER, C_SHADOW, PU_ALIGN_LEFT);
        pu_ui_text(s, nx + nw - 5 * u, ty + line, txt, 2, C_TEXT, C_SHADOW, PU_ALIGN_RIGHT);
    } else if (r->offroad) {
        pu_ui_text(s, tx, ty + line, "OFF ROAD", 2, C_AMBER, C_SHADOW, PU_ALIGN_LEFT);
    }

    /* ---- the centre: countdown and messages ---- */
    if (r->phase == PU_RACE_COUNTDOWN) {
        int n = (int)(r->countdown + 0.999f);
        snprintf(txt, sizeof txt, "%d", PU_CLAMP(n, 1, 3));
        pu_ui_text(s, W / 2, H / 2 - 34 * u, txt, 8 * u, C_AMBER, PU_HEX(0x4A0A20), PU_ALIGN_CENTER);
    } else if (c->message && c->message[0]) {
        pu_ui_text(s, W / 2, H / 2 - 26 * u, c->message, 4 * u, c->message_color, C_SHADOW, PU_ALIGN_CENTER);
    }
}
