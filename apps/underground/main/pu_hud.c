/*
 * Pocket Underground - the racing HUD (see pu_hud.h)
 *
 * Development look (Phase 2): the developer font and flat panels. Phase 3
 * gives it the game's own font and gauges; the layout rules stay.
 */
#include "pu_hud.h"

#include <stdio.h>
#include <string.h>

#define C_TEXT   PU_HEX(0xF2ECFF)
#define C_DIM    PU_HEX(0x8A7FA8)
#define C_SHADOW PU_HEX(0x05030A)
#define C_PANEL  PU_HEX(0x120A22)
#define C_ACCENT PU_HEX(0xFF3C9A)
#define C_CYAN   PU_HEX(0x36E2FF)
#define C_AMBER  PU_HEX(0xFFB43C)
#define C_RED    PU_HEX(0xFF3838)
#define C_GREEN  PU_HEX(0x4CFF7A)

void pu_hud_time(char *out, int cap, float t)
{
    if (!(t > 0.0f)) {
        snprintf(out, (size_t)cap, "-:--.-");
        return;
    }
    int ds = (int)(t * 10.0f);
    snprintf(out, (size_t)cap, "%d:%02d.%d", ds / 600, (ds / 10) % 60, ds % 10);
}

static void panel(pu_surface_t *s, int x, int y, int w, int h)
{
    pu_shade(s, x, y, w, h, C_PANEL);
    pu_shade(s, x, y, w, h, C_PANEL);          /* 75 %: readable over the road */
}

static void rev_bar(pu_surface_t *s, const pu_race_t *r, int x, int y, int w, int h)
{
    const int N = 24;
    float redline = r->spec.redline_rpm;
    float f = PU_CLAMP(r->car.rpm / redline, 0.0f, 1.05f);
    int lit = (int)(f * (float)N + 0.5f);
    int bw = w / N;
    for (int i = 0; i < N; i++) {
        float at = (float)(i + 1) / (float)N;
        uint16_t on = at > 0.92f ? C_RED : at > 0.75f ? C_AMBER : C_GREEN;
        uint16_t off = pu_mix565(on, C_PANEL, 200);
        int bh = h / 2 + (h / 2) * i / N;                 /* the blocks grow towards the red */
        pu_rect(s, x + i * bw, y + h - bh, bw - 1, bh, i < lit ? on : off);
    }
}

void pu_hud_draw(pu_surface_t *s, const pu_race_t *r, const pu_hud_cfg_t *c)
{
    const int u = c->u;
    const int W = s->w, H = s->h;
    const int small = u > 1 ? u - 1 : 1;
    char line[32];

    /* ---- top left: lap and times ---- */
    panel(s, 2 * u, 2 * u, 64 * u, 34 * u);
    snprintf(line, sizeof line, "LAP %d/%d", PU_MIN(r->lap, (int)r->track.laps), (int)r->track.laps);
    pu_text(s, 5 * u, 5 * u, line, u, C_TEXT, C_SHADOW, PU_ALIGN_LEFT);
    pu_hud_time(line, sizeof line, r->phase == PU_RACE_FINISHED ? r->race_t : r->lap_t);
    pu_text(s, 5 * u, 14 * u, line, u, C_CYAN, C_SHADOW, PU_ALIGN_LEFT);
    char t2[16];
    pu_hud_time(t2, sizeof t2, r->best_lap);
    snprintf(line, sizeof line, "BEST  %s", t2);
    pu_text(s, 5 * u, 24 * u, line, small, C_DIM, C_SHADOW, PU_ALIGN_LEFT);
    pu_hud_time(t2, sizeof t2, r->race_t);
    snprintf(line, sizeof line, "TOTAL %s", t2);
    pu_text(s, 5 * u, 30 * u, line, small, C_DIM, C_SHADOW, PU_ALIGN_LEFT);

    /* ---- top centre: the lap's progress ---- */
    int pw = 110 * u, px = (W - pw) / 2, py = 4 * u;
    pu_rect(s, px, py, pw, 2 * u, pu_mix565(C_DIM, C_PANEL, 150));
    float prog = r->phase == PU_RACE_FINISHED ? 1.0f : pu_race_lap_progress(r);
    pu_rect(s, px, py, (int)((float)pw * prog), 2 * u, C_ACCENT);
    for (int k = 0; k < r->track.ncheck; k++) {
        int cx = px + (int)((float)pw * (float)r->track.checkpoints[k] / (float)r->track.nseg);
        pu_rect(s, cx, py - u, u, 4 * u, k < r->next_check ? C_CYAN : C_DIM);
    }
    pu_text(s, W / 2, py + 4 * u, r->track.name, small, C_DIM, C_SHADOW, PU_ALIGN_CENTER);

    /* ---- the pause button ---- */
    panel(s, c->pause_x, c->pause_y, c->pause_w, c->pause_h);
    pu_rect(s, c->pause_x + c->pause_w * 3 / 10, c->pause_y + c->pause_h / 4, c->pause_w / 7 + 1, c->pause_h / 2, C_TEXT);
    pu_rect(s, c->pause_x + c->pause_w * 6 / 10, c->pause_y + c->pause_h / 4, c->pause_w / 7 + 1, c->pause_h / 2, C_TEXT);

    /* ---- bottom right: revs, speed, gear ---- */
    int bw = 84 * u, bh = 38 * u;
    int bx = W - bw - 3 * u, by = H - bh - 3 * u;
    panel(s, bx, by, bw, bh);
    rev_bar(s, r, bx + 3 * u, by + 3 * u, bw - 6 * u, 7 * u);
    float v = pu_kmh(r->car.v);
    if (c->mph) v *= 0.621371f;
    snprintf(line, sizeof line, "%d", (int)(v + 0.5f));
    pu_text(s, bx + bw - 22 * u, by + 13 * u, line, 3 * u, C_TEXT, C_SHADOW, PU_ALIGN_RIGHT);
    snprintf(line, sizeof line, "%d", r->car.gear);
    uint16_t gc = r->car.shift_t > 0 ? C_AMBER : (r->car.rpm > r->spec.redline_rpm - 400.0f ? C_RED : C_CYAN);
    int gx = bx + bw - 18 * u, gy = by + 13 * u;
    pu_frame(s, gx, gy, 15 * u, 14 * u, u > 1 ? u / 2 : 1, gc);
    pu_text(s, gx + 15 * u / 2 + u / 2, gy + 3 * u + u / 2, line, u, gc, C_SHADOW, PU_ALIGN_CENTER);
    pu_text(s, gx + 15 * u / 2, gy + 17 * u, c->mph ? "MPH" : "KM/H", small, C_DIM, C_SHADOW, PU_ALIGN_CENTER);

    /* ---- bottom left: NOS and boost ---- */
    int nx = 3 * u, ny = H - 24 * u;
    panel(s, nx, ny, 70 * u, 21 * u);
    if (r->spec.nos_kw > 0.0f) {
        float f = r->spec.nos_capacity_s > 0 ? r->car.nos_left_s / r->spec.nos_capacity_s : 0.0f;
        bool burning = r->car.nos_t > 0;
        pu_text(s, nx + 3 * u, ny + 3 * u, burning ? "NOS!" : "NOS", u, burning ? C_CYAN : C_TEXT, C_SHADOW, PU_ALIGN_LEFT);
        int ngx = nx + 26 * u, gw = 40 * u;
        pu_rect(s, ngx, ny + 3 * u, gw, 7 * u, pu_mix565(C_CYAN, C_PANEL, 200));
        pu_rect(s, ngx, ny + 3 * u, (int)((float)gw * PU_CLAMP(f, 0.0f, 1.0f)), 7 * u, burning ? PU_HEX(0xB0E8FF) : C_CYAN);
    } else {
        pu_text(s, nx + 3 * u, ny + 3 * u, "NO NOS KIT", small, C_DIM, C_SHADOW, PU_ALIGN_LEFT);
    }
    if (r->spec.boost_bar > 0.0f) {
        int bar10 = (int)(r->car.boost * 100.0f + 0.5f);
        snprintf(line, sizeof line, "BOOST %d.%02d", bar10 / 100, bar10 % 100);
        pu_text(s, nx + 3 * u, ny + 13 * u, line, small, C_AMBER, C_SHADOW, PU_ALIGN_LEFT);
    } else if (r->offroad) {
        pu_text(s, nx + 3 * u, ny + 13 * u, "OFF ROAD", small, C_AMBER, C_SHADOW, PU_ALIGN_LEFT);
    }

    /* ---- the centre: countdown and messages ---- */
    if (r->phase == PU_RACE_COUNTDOWN) {
        int n = (int)(r->countdown + 0.999f);
        snprintf(line, sizeof line, "%d", PU_CLAMP(n, 1, 3));
        pu_text(s, W / 2, H / 2 - 30 * u, line, 8 * u, C_AMBER, C_ACCENT, PU_ALIGN_CENTER);
    } else if (c->message && c->message[0]) {
        pu_text(s, W / 2, H / 2 - 26 * u, c->message, 3 * u, c->message_color, C_SHADOW, PU_ALIGN_CENTER);
    }
}
