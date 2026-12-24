/*
 * Pocket Underground - the race on screen (see pu_render.h)
 */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("O2")
#endif
#include "pu_render.h"

#include <math.h>
#include <string.h>

#define DRAW_SEGS   160              /* 800 m ahead */
#define MAX_DRAW    640
#define FOG_STEPS   8
#define NEAR_Z      0.8f
#define CAM_BACK    6.5f             /* the camera behind the car, m */
#define FOG_START   120.0f
#define FOG_END     780.0f

enum { D_SPRITE = 0, D_WALL };

typedef struct {
    uint8_t  type;
    uint8_t  fog;                    /* 0..FOG_STEPS */
    bool     flip;
    int16_t  clip;                   /* rows >= clip hidden */
    union {
        struct {
            const pu_image_t *im;
            int16_t dx, dy, dw, dh;
        } s;
        struct {
            int16_t xn, ynb, ynt, xf, yfb, yft;
            uint16_t color;
        } w;
    } u;
} draw_t;

typedef struct {
    int16_t seg;                     /* -1: no road on this row */
    int16_t cx, hw;
    uint8_t zone, parity, fog, start;
} row_t;

typedef struct {
    float x, y, z, scale;            /* world x and y of the near edge, depth, F / z */
    float X, Y;                      /* on screen */
    int   clip;
    int   seg;
    bool  ok;
    bool  cut;                       /* moved up to NEAR_Z: its props are behind the camera */
} proj_t;

/* the road's colours per zone, segment parity and fog step */
typedef struct {
    uint16_t ground, rumble, road, lane, edge;
} pal_t;

struct pu_render {
    pu_art_t art;
    int      max_w, max_h;
    row_t   *rows;
    draw_t  *draws;
    int      ndraw;
    proj_t   proj[DRAW_SEGS + 2];
    int      nproj;
    pal_t    pal[PU_ZONE_COUNT][2][FOG_STEPS + 1];
    uint16_t fog_color;
    uint16_t fog_mix[FOG_STEPS + 1];        /* fog256 for each step */
    /* this frame */
    int      w, h, hy;
    float    F;
    int      sky_off, skyline_off, sky_bottom, skyline_bottom;
    int      car_x, car_y, car_w, car_h, car_frame;
    pu_render_stats_t st;
};

/* ---- palettes ----------------------------------------------------------------------- */

static void palettes(pu_render_t *r)
{
    static const uint32_t BASE[PU_ZONE_COUNT][2][5] = {
        /* ground, rumble, road, lane, edge;  light then dark segments */
        [PU_ZONE_DOWNTOWN] = { { 0x3A3448, 0xE8E0E8, 0x2E2A38, 0xE8E0D0, 0xD8D0C8 },
                               { 0x332E40, 0xC02848, 0x2A2634, 0x2A2634, 0xD8D0C8 } },
        [PU_ZONE_HARBOR]   = { { 0x2E3238, 0xE0B830, 0x2C2C34, 0xE8E0D0, 0xD8D0C8 },
                               { 0x282C32, 0x1E1E22, 0x28282F, 0x28282F, 0xD8D0C8 } },
        [PU_ZONE_HIGHWAY]  = { { 0x1C2A22, 0xD8D8D8, 0x302C36, 0xF0E8D8, 0xF0E8D8 },
                               { 0x18241E, 0x707078, 0x2B2831, 0x2B2831, 0xF0E8D8 } },
    };
    r->fog_color = PU_HEX(0x3A1A4A);
    for (int f = 0; f <= FOG_STEPS; f++) {
        int t = f * 230 / FOG_STEPS;             /* never all the way: the far road stays a hint */
        r->fog_mix[f] = (uint16_t)t;
        for (int z = 0; z < PU_ZONE_COUNT; z++) {
            for (int p = 0; p < 2; p++) {
                const uint32_t *b = BASE[z][p];
                pal_t *o = &r->pal[z][p][f];
                o->ground = pu_mix565(PU_HEX(b[0]), r->fog_color, t);
                o->rumble = pu_mix565(PU_HEX(b[1]), r->fog_color, t);
                o->road = pu_mix565(PU_HEX(b[2]), r->fog_color, t);
                o->lane = pu_mix565(PU_HEX(b[3]), r->fog_color, t);
                o->edge = pu_mix565(PU_HEX(b[4]), r->fog_color, t);
            }
        }
    }
}

pu_render_t *pu_render_create(pu_mem_t *mem, int max_w, int max_h, int model)
{
    pu_render_t *r = (pu_render_t *)pu_mem_alloc(mem, sizeof *r);
    if (!r) return NULL;
    r->max_w = max_w;
    r->max_h = max_h;
    r->rows = (row_t *)pu_mem_alloc(mem, sizeof(row_t) * (size_t)max_h);
    r->draws = (draw_t *)pu_mem_alloc(mem, sizeof(draw_t) * MAX_DRAW);
    if (!r->rows || !r->draws || !pu_art_load(&r->art, mem, model)) {
        pu_render_destroy(r, mem);
        return NULL;
    }
    palettes(r);
    return r;
}

void pu_render_destroy(pu_render_t *r, pu_mem_t *mem)
{
    if (!r) return;
    pu_art_free(&r->art, mem);
    pu_mem_free(mem, r->rows);
    pu_mem_free(mem, r->draws);
    pu_mem_free(mem, r);
}

size_t pu_render_bytes(const pu_render_t *r)
{
    return sizeof *r + r->art.bytes + sizeof(row_t) * (size_t)r->max_h + sizeof(draw_t) * MAX_DRAW;
}

void pu_render_stats(const pu_render_t *r, pu_render_stats_t *out)
{
    *out = r->st;
}

/* ---- the projection pass -------------------------------------------------------------- */

static int clampi(float v, int lo, int hi)
{
    if (!(v == v)) return lo;
    if (v < (float)lo) return lo;
    if (v > (float)hi) return hi;
    return (int)v;
}

static int fog_step(float z)
{
    float f = (z - FOG_START) / (FOG_END - FOG_START);
    return clampi(f * (float)FOG_STEPS + 0.5f, 0, FOG_STEPS);
}

static draw_t *push(pu_render_t *r)
{
    if (r->ndraw >= MAX_DRAW) {
        r->st.dropped++;
        return NULL;
    }
    return &r->draws[r->ndraw++];
}

static void push_sprite(pu_render_t *r, const pu_sprite_t *sp, float X, float Y, float scale, int clip, int fog,
                        bool flip)
{
    if (!sp->im.px) return;
    float w = sp->w_m * scale, h = sp->h_m * scale;
    if (w < 1.0f || h < 1.0f) return;
    float ax = flip ? 1.0f - sp->anchor_x : sp->anchor_x;
    float x0 = X - ax * w;
    if (x0 > (float)r->w || x0 + w < 0.0f || Y - h > (float)clip || Y - h > (float)r->h) return;
    if (w > 4.0f * (float)r->w || h > 4.0f * (float)r->h) return;      /* right on the camera */
    draw_t *d = push(r);
    if (!d) return;
    d->type = D_SPRITE;
    d->fog = (uint8_t)fog;
    d->flip = flip;
    d->clip = (int16_t)PU_CLAMP(clip, 0, r->h);
    d->u.s.im = &sp->im;
    d->u.s.dx = (int16_t)clampi(x0, -32000, 32000);
    d->u.s.dy = (int16_t)clampi(Y - h, -32000, 32000);
    d->u.s.dw = (int16_t)clampi(w + 0.5f, 1, 32000);
    d->u.s.dh = (int16_t)clampi(h + 0.5f, 1, 32000);
}

static void push_wall(pu_render_t *r, const proj_t *a, const proj_t *b, float x, float height, uint16_t color,
                      int fog)
{
    draw_t *d = push(r);
    if (!d) return;
    d->type = D_WALL;
    d->fog = (uint8_t)fog;
    d->flip = false;
    d->clip = (int16_t)PU_CLAMP(a->clip, 0, r->h);
    d->u.w.xn = (int16_t)clampi(a->X + x * a->scale, -32000, 32000);
    d->u.w.ynb = (int16_t)clampi(a->Y, -32000, 32000);
    d->u.w.ynt = (int16_t)clampi(a->Y - height * a->scale, -32000, 32000);
    d->u.w.xf = (int16_t)clampi(b->X + x * b->scale, -32000, 32000);
    d->u.w.yfb = (int16_t)clampi(b->Y, -32000, 32000);
    d->u.w.yft = (int16_t)clampi(b->Y - height * b->scale, -32000, 32000);
    d->u.w.color = pu_mix565(color, r->fog_color, r->fog_mix[fog]);
}

static float rel_dist(const pu_track_t *t, float d)
{
    if (!t->loop) return d;
    float L = t->length;
    d = fmodf(d, L);
    if (d < 0) d += L;
    return d;
}

void pu_render_prepare(pu_render_t *r, const pu_race_t *race, int w, int h)
{
    const pu_track_t *t = &race->track;
    if (h > r->max_h) h = r->max_h;
    r->w = w;
    r->h = h;
    r->F = (float)w * 0.43f;
    float shake = race->shake > 0 ? race->shake * 3.0f * sinf(race->race_t * 70.0f) : 0.0f;
    r->hy = (int)((float)h * 0.42f + shake);
    const float F = r->F;
    const float HY = (float)r->hy;
    const float cam_above = ((float)h - 8.0f - HY) * CAM_BACK / F;
    const float cam_s = race->s - CAM_BACK;
    const float cam_y = race->cam_h + cam_above;
    const float cam_x = race->cam_x;
    memset(&r->st, 0, sizeof r->st);
    r->ndraw = 0;

    for (int y = 0; y < h; y++) r->rows[y].seg = -1;

    float frac;
    int base = pu_track_seg_at(t, cam_s, &frac);
    float x = 0, dx = -t->seg[base].curve * PU_SEG_LEN * PU_SEG_LEN * frac;
    int maxy = h;
    int n_ok = 0;

    /* near edges of DRAW_SEGS + 1 segments */
    for (int n = 0; n <= DRAW_SEGS; n++) {
        proj_t *p = &r->proj[n];
        int i = base + n;
        if (i >= t->nseg) {
            if (!t->loop) {
                p->ok = false;
                break;
            }
            i -= t->nseg;
        }
        const pu_seg_t *sg = &t->seg[i];
        float z = ((float)n - frac) * PU_SEG_LEN;
        p->seg = i;
        p->x = x;
        p->y = sg->y;
        p->z = z;
        p->ok = z > NEAR_Z;
        p->cut = false;
        float zz = z > NEAR_Z ? z : NEAR_Z;
        p->scale = F / zz;
        p->X = (float)w * 0.5f + (x - cam_x) * p->scale;
        p->Y = HY - (sg->y - cam_y) * p->scale;
        p->clip = maxy;
        x += dx;
        dx += sg->curve * PU_SEG_LEN * PU_SEG_LEN;
        n_ok = n + 1;

        if (n == 0) continue;
        /* the road between edge n - 1 (near) and n (far) */
        proj_t *a = &r->proj[n - 1];
        if (!p->ok) continue;
        if (!a->ok) {
            /* the near edge is behind the camera: cut the segment at NEAR_Z */
            float k = (NEAR_Z - a->z) / (p->z - a->z);
            a->x += (p->x - a->x) * k;
            a->y += (p->y - a->y) * k;
            a->z = NEAR_Z;
            a->scale = F / NEAR_Z;
            a->X = (float)w * 0.5f + (a->x - cam_x) * a->scale;
            a->Y = HY - (a->y - cam_y) * a->scale;
            a->ok = true;
            a->cut = true;
        }
        float Y1 = a->Y, Y2 = p->Y;
        int top = clampi(ceilf(Y2), 0, h);
        int bot = clampi(ceilf(Y1), 0, h);
        if (bot > maxy) bot = maxy;
        if (top < bot && Y1 - Y2 > 0.01f) {
            const pu_seg_t *as = &t->seg[a->seg];
            float hw1 = as->half_w * a->scale, hw2 = as->half_w * p->scale;
            int fog = fog_step(a->z);
            for (int y = top; y < bot; y++) {
                float k = (Y1 - (float)y) / (Y1 - Y2);
                row_t *rw = &r->rows[y];
                rw->seg = (int16_t)a->seg;
                rw->cx = (int16_t)clampi(a->X + (p->X - a->X) * k, -32000, 32000);
                rw->hw = (int16_t)clampi(hw1 + (hw2 - hw1) * k, 0, 32000);
                rw->zone = as->zone;
                rw->parity = (uint8_t)((a->seg >> 1) & 1);
                rw->fog = (uint8_t)fog;
                rw->start = (as->flags & PU_SEG_START) ? (uint8_t)(1 + (k > 0.5f)) : 0;
                r->st.rows++;
            }
            if (top < maxy) maxy = top;
        }
    }
    r->nproj = n_ok;
    r->st.segs = (uint32_t)n_ok;

    /* traffic, bucketed by the segment it is in */
    int8_t head[DRAW_SEGS + 1];
    int8_t next[PU_MAX_TRAFFIC];
    float  sub[PU_MAX_TRAFFIC];
    memset(head, -1, sizeof head);
    for (int k = 0; k < race->ntraffic; k++) {
        float d = rel_dist(t, race->traffic[k].s - cam_s) + frac * PU_SEG_LEN;
        int n = (int)(d / PU_SEG_LEN);
        if (n < 0 || n >= n_ok - 1 || n >= DRAW_SEGS) {
            next[k] = -1;
            continue;
        }
        sub[k] = d / PU_SEG_LEN - (float)n;
        /* farther first within a segment */
        int8_t *pp = &head[n];
        while (*pp >= 0 && sub[*pp] > sub[k]) pp = &next[*pp];
        next[k] = *pp;
        *pp = (int8_t)k;
    }

    /* the draw list, far to near */
    for (int n = n_ok - 2; n >= 0; n--) {
        const proj_t *a = &r->proj[n], *b = &r->proj[n + 1];
        if (!a->ok || !b->ok) continue;
        int fog = fog_step(a->z);
        for (int k = head[n]; k >= 0; k = next[k]) {
            const pu_traffic_t *tr = &race->traffic[k];
            float s = sub[k];
            float wx = a->x + (b->x - a->x) * s;
            float wy = a->y + (b->y - a->y) * s;
            float z = a->z + (b->z - a->z) * s;
            if (z < NEAR_Z * 2.0f) continue;
            float sc = F / z;
            float X = (float)w * 0.5f + (wx + tr->x - cam_x) * sc;
            float Y = HY - (wy - cam_y) * sc;
            const pu_sprite_t *sp = &r->art.traffic[tr->kind % PU_TRAFFIC_KINDS][tr->color % PU_TRAFFIC_COLORS];
            push_sprite(r, sp, X, Y, sc, a->clip, fog_step(z), false);
        }
        const pu_seg_t *sg = &t->seg[a->seg];
        for (int q = 0; q < sg->nprop && !a->cut; q++) {
            const pu_prop_t *pr = &t->prop[sg->prop0 + q];
            if (pr->kind == PU_PROP_BARRIER) {
                push_wall(r, a, b, pr->x, 0.9f, r->art.wall[(a->seg >> 1) & 1], fog);
                continue;
            }
            int nv = r->art.nvar[pr->kind];
            if (nv <= 0) continue;
            const pu_sprite_t *sp = &r->art.prop[pr->kind][pr->variant % nv];
            bool flip = sp->sided && pr->x > 0;
            push_sprite(r, sp, a->X + pr->x * a->scale, a->Y, a->scale, a->clip, fog, flip);
        }
    }
    r->st.draws = (uint32_t)r->ndraw;

    /* the player's car */
    int frame = race->steer_vis < -0.3f ? 0 : race->steer_vis > 0.3f ? 2 : 1;
    const pu_sprite_t *car = &r->art.car[frame];
    float sc = F / CAM_BACK;
    float ground = HY - (race->cam_h - cam_y) * sc;
    float bob = race->phase == PU_RACE_RUNNING ? sinf(race->race_t * 23.0f) * PU_MIN(1.0f, race->car.v / 30.0f) * 0.8f : 0.0f;
    r->car_w = (int)(car->w_m * sc + 0.5f);
    r->car_h = (int)(car->h_m * sc + 0.5f);
    r->car_x = (int)((float)w * 0.5f + (race->car.x - cam_x) * sc) - r->car_w / 2;
    r->car_y = (int)(ground + bob) - r->car_h;
    r->car_frame = frame;

    /* the background's offsets: it turns with the road */
    int sw = r->art.sky.w > 0 ? r->art.sky.w : 1, kw = r->art.skyline.w > 0 ? r->art.skyline.w : 1;
    r->sky_off = (int)fmodf(race->bg_x * F * 0.35f, (float)sw);
    if (r->sky_off < 0) r->sky_off += sw;
    r->skyline_off = (int)fmodf(race->bg_x * F * 0.8f, (float)kw);
    if (r->skyline_off < 0) r->skyline_off += kw;
    r->sky_bottom = r->hy + 4;
    r->skyline_bottom = r->hy + 6;
}

/* ---- the band ----------------------------------------------------------------------------- */

static void span(pu_surface_t *s, int y, int x0, int x1, uint16_t c)
{
    if (x0 < s->cx0) x0 = s->cx0;
    if (x1 > s->cx1) x1 = s->cx1;
    if (x1 > x0) pu_rect(s, x0, y, x1 - x0, 1, c);
}

static void copy_wrap(uint16_t *d, const pu_image_t *im, int row, int off, int x0, int x1, bool keyed)
{
    const uint16_t *src = im->px + (size_t)row * (size_t)im->w;
    int iw = im->w;
    int u = (off + x0) % iw;
    for (int x = x0; x < x1; x++) {
        uint16_t c = src[u];
        if (!keyed || c != PU_KEY) d[x] = c;
        if (++u >= iw) u = 0;
    }
}

static void background_row(const pu_render_t *r, pu_surface_t *s, int y)
{
    uint16_t *d = s->px + (size_t)y * (size_t)s->stride;
    const pu_image_t *sky = &r->art.sky, *sl = &r->art.skyline;
    if (!sky->px) {
        span(s, y, 0, r->w, r->fog_color);
        return;
    }
    int sy = y - (r->sky_bottom - sky->h);
    if (y >= r->sky_bottom) {
        span(s, y, 0, r->w, r->fog_color);
    } else {
        if (sy < 0) sy = 0;
        copy_wrap(d, sky, sy, r->sky_off, s->cx0, s->cx1, false);
    }
    int ky = y - (r->skyline_bottom - sl->h);
    if (sl->px && ky >= 0 && ky < sl->h) copy_wrap(d, sl, ky, r->skyline_off, s->cx0, s->cx1, true);
}

static void road_row(const pu_render_t *r, pu_surface_t *s, int y, const row_t *rw, int lanes)
{
    const pal_t *p = &r->pal[rw->zone][rw->parity][rw->fog];
    int cx = rw->cx, hw = rw->hw;
    int rum = PU_MAX(1, hw / 9);
    int xl = cx - hw, xr = cx + hw;
    span(s, y, s->cx0, xl - rum, p->ground);
    span(s, y, xl - rum, xl, p->rumble);
    span(s, y, xr, xr + rum, p->rumble);
    span(s, y, xr + rum, s->cx1, p->ground);
    if (rw->start) {
        int cell = PU_MAX(2, hw / 7);
        uint16_t c0 = pu_mix565(0xFFFF, r->fog_color, r->fog_mix[rw->fog]);
        uint16_t c1 = pu_mix565(0x1082, r->fog_color, r->fog_mix[rw->fog]);
        for (int x = xl, k = 0; x < xr; x += cell, k++) {
            bool white = ((k + rw->start) & 1) != 0;
            span(s, y, x, PU_MIN(x + cell, xr), white ? c0 : c1);
        }
        return;
    }
    span(s, y, xl, xr, p->road);
    int ew = PU_MAX(1, hw / 70);
    span(s, y, xl + ew, xl + 2 * ew, p->edge);
    span(s, y, xr - 2 * ew, xr - ew, p->edge);
    if (!rw->parity && lanes > 1) {
        int lw = PU_MAX(1, hw / 55);
        for (int k = 1; k < lanes; k++) {
            int lx = xl + 2 * hw * k / lanes;
            span(s, y, lx - lw / 2, lx - lw / 2 + lw, p->lane);
        }
    }
}

static void draw_wall(const pu_render_t *r, pu_surface_t *s, const draw_t *d)
{
    int xn = d->u.w.xn, xf = d->u.w.xf;
    int x0 = PU_MIN(xn, xf), x1 = PU_MAX(xn, xf) + 1;
    if (x1 <= s->cx0 || x0 >= s->cx1) return;
    int den = xf - xn;
    int clip = PU_MIN((int)d->clip, s->cy1);
    uint16_t c = d->u.w.color;
    uint16_t top_c = pu_mix565(c, 0xFFFF, 60);
    for (int x = PU_MAX(x0, s->cx0); x < PU_MIN(x1, s->cx1); x++) {
        int yb, yt;
        if (den == 0) {
            yb = PU_MAX(d->u.w.ynb, d->u.w.yfb);
            yt = PU_MIN(d->u.w.ynt, d->u.w.yft);
        } else {
            int k = (x - xn) * 256 / den;
            yb = d->u.w.ynb + (((d->u.w.yfb - d->u.w.ynb) * k) >> 8);
            yt = d->u.w.ynt + (((d->u.w.yft - d->u.w.ynt) * k) >> 8);
        }
        if (yb > clip) yb = clip;
        int a = PU_MAX(yt, s->cy0), b = PU_MIN(yb, s->cy1);
        if (b <= a) continue;
        uint16_t *p = s->px + (size_t)a * (size_t)s->stride + x;
        for (int y = a; y < b; y++, p += s->stride) *p = y == yt ? top_c : c;   /* the lit top edge */
    }
    (void)r;
}

static void player_effects(const pu_render_t *r, pu_surface_t *s, const pu_race_t *race)
{
    int x = r->car_x, y = r->car_y, w = r->car_w, h = r->car_h;
    /* brake lights: brighter lamps and a glow on the road */
    if (race->brake_vis) {
        uint16_t lit = PU_HEX(0xFF4030), core = PU_HEX(0xFFD0B0);
        pu_rect(s, x + w * 9 / 96, y + h * 27 / 64, w * 22 / 96, h * 7 / 64 + 1, lit);
        pu_rect(s, x + w * 65 / 96, y + h * 27 / 64, w * 22 / 96, h * 7 / 64 + 1, lit);
        pu_rect(s, x + w * 13 / 96, y + h * 29 / 64, w * 12 / 96, h * 3 / 64 + 1, core);
        pu_rect(s, x + w * 69 / 96, y + h * 29 / 64, w * 12 / 96, h * 3 / 64 + 1, core);
    }
    float t = race->race_t;
    /* NOS: twin blue flames from the exhaust */
    if (race->car.nos_t > 0) {
        int fl = (int)(h * (0.20f + 0.08f * sinf(t * 60.0f)));
        int fx = x + w * 25 / 96;
        int fy = y + h * 51 / 64;
        pu_rect(s, fx - w / 24, fy, w / 12 + 1, fl, PU_HEX(0x3070FF));
        pu_rect(s, fx - w / 48, fy, w / 24 + 1, fl * 2 / 3, PU_HEX(0xB0E8FF));
        int fx2 = x + w * 71 / 96;
        pu_rect(s, fx2 - w / 24, fy, w / 12 + 1, fl, PU_HEX(0x3070FF));
        pu_rect(s, fx2 - w / 48, fy, w / 24 + 1, fl * 2 / 3, PU_HEX(0xB0E8FF));
    }
    /* tyre smoke: wheelspin, a slide, or grass */
    float smoke = PU_MAX(race->car.wheelspin, race->car.drift);
    if (race->offroad && race->car.v > 5.0f) smoke = PU_MAX(smoke, 0.5f);
    if (smoke > 0.15f) {
        uint16_t c = race->offroad ? PU_HEX(0x5A5040) : PU_HEX(0xB8B4C0);
        int n = 2 + (int)(smoke * 4.0f);
        for (int i = 0; i < n; i++) {
            float ph = t * 9.0f + (float)i * 1.7f;
            int px = (i & 1) ? x + w * 82 / 96 : x + w * 6 / 96;
            px += (int)(sinf(ph) * (float)w * 0.06f);
            int py = y + h - (int)((float)h * 0.1f * (float)(i / 2));
            int sz = w / 10 + i * 2;
            pu_shade(s, px - sz / 2, py - sz, sz, sz, c);
        }
    }
    /* sparks just after a hit */
    if (race->crash_cool > 0.3f) {
        uint32_t k = (uint32_t)(t * 1000.0f);
        for (int i = 0; i < 14; i++) {
            k = k * 1103515245u + 12345u;
            int sx = x + (int)((k >> 8) % (uint32_t)PU_MAX(1, w));
            int sy = y + h / 3 + (int)((k >> 20) % (uint32_t)PU_MAX(1, h / 2));
            pu_rect(s, sx, sy, 2, 2, (k & 1) ? PU_HEX(0xFFE060) : PU_HEX(0xFF8020));
        }
    }
}

void pu_render_band(const pu_render_t *r, pu_surface_t *s, const pu_race_t *race)
{
    pu_surface_unclip(s);
    int y0 = s->cy0, y1 = PU_MIN(s->cy1, r->h);
    int lanes = race->track.lanes;
    for (int y = y0; y < y1; y++) {
        const row_t *rw = &r->rows[y];
        if (rw->seg < 0) background_row(r, s, y);
        else road_row(r, s, y, rw, lanes);
    }
    for (int i = 0; i < r->ndraw; i++) {
        const draw_t *d = &r->draws[i];
        if (d->type == D_WALL) {
            int top = PU_MIN(d->u.w.ynt, d->u.w.yft), bot = PU_MAX(d->u.w.ynb, d->u.w.yfb);
            if (bot < y0 || top >= y1) continue;
            draw_wall(r, s, d);
            continue;
        }
        if (d->u.s.dy >= y1 || d->u.s.dy + d->u.s.dh <= y0 || d->clip <= y0) continue;
        const pu_image_t *im = d->u.s.im;
        pu_blit(s, im, 0, 0, im->w, im->h, d->u.s.dx, d->u.s.dy, d->u.s.dw, d->u.s.dh, d->clip, r->fog_color,
                r->fog_mix[d->fog], d->flip);
    }
    if (r->car_y < y1 && r->car_y + r->car_h > y0) {
        const pu_image_t *im = &r->art.car[r->car_frame].im;
        pu_blit(s, im, 0, 0, im->w, im->h, r->car_x, r->car_y, r->car_w, r->car_h, r->h, 0, 0, false);
    }
    /* smoke rises above the car and flames reach below it: every band */
    player_effects(r, s, race);
}
