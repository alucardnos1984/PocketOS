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
#define MAX_DRAW    960
#define FOG_STEPS   PU_FOG_STEPS
#define NEAR_Z      0.8f
#define CAM_BACK    6.5f             /* the camera behind the car, m */
#define FOG_START   120.0f
#define FOG_END     780.0f
#define TEX_PPM     8.0f             /* road and ground texels per metre */
#define WALL_PPM    17.0f            /* barrier texels per metre */
#define ZONE_W      10               /* segments each side over which the road's zones blend */
#define ZONE_BG_W   30               /* ... and the sky's */
#define U_OFF       0x40000000u      /* keeps texture coordinates positive; a multiple of every width */
#define MAX_PART    64

enum { D_SPRITE = 0, D_WALL, D_GLOW, D_LIT };

typedef struct {
    uint8_t  type;
    uint8_t  fog;                    /* 0..FOG_STEPS */
    bool     flip;
    uint8_t  k;                      /* lights: strength */
    int16_t  clip;                   /* rows >= clip hidden */
    int16_t  dx, dy, dw, dh;
    uint16_t color;
    union {
        const pu_image_t *im;
        const pu_mask_t  *m;
        struct {
            int16_t xn, ynb, ynt, xf, yfb, yft, un, uf;
        } w;
    } u;
} draw_t;

typedef struct {
    int16_t  seg;                    /* -1: no road on this row */
    int16_t  cx, hw;
    uint8_t  pn;                     /* the projected segment: palette and zone mix */
    uint8_t  parity, fog, start;
    uint8_t  lvl;                    /* texture level; 255 = too far for texture */
    uint8_t  tv;                     /* texture row at level 0 */
    uint32_t ustep;                  /* level-0 texels per pixel, 16.16 */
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

typedef struct {
    uint8_t za, zb;                  /* this zone and the one it blends with */
    uint16_t t;                      /* 0..256: how much of zb */
} zmix_t;

enum { P_SMOKE = 0, P_DUST, P_SPARK };

typedef struct {
    float    x, y, vx, vy, size, grow, t, life;
    uint16_t color;
    uint8_t  type, k;
} part_t;

struct pu_render {
    pu_art_t        art;
    pu_render_cfg_t cfg;
    int      max_w, max_h;
    row_t   *rows;
    draw_t  *draws;
    uint16_t *skyrow;                /* the sky's colour per row */
    uint16_t *wall_pal;              /* (FOG_STEPS + 1) x 256, or NULL */
    int      ndraw;
    proj_t   proj[DRAW_SEGS + 2];
    pal_t    segpal[DRAW_SEGS + 2];
    zmix_t   segmix[DRAW_SEGS + 2];
    int      nproj;
    pal_t    pal[PU_ZONE_COUNT][2][FOG_STEPS + 1];
    uint16_t fog_color;
    uint16_t fog_mix[FOG_STEPS + 1];        /* fog256 for each step */
    /* this frame */
    int      w, h, hy;
    float    F, cam_above;
    int      sky_off, skyline_off, sky_bottom, skyline_bottom;
    zmix_t   bg;
    float    t;                      /* the race clock, for the effects */
    /* the player's car */
    int      car_x, car_y, car_w, car_h, car_frame;
    float    car_k;                  /* the art's scale on screen */
    int      ug_k, lit_k, flame_k, flame_f, pop_k, brake_k;
    int      nexh;
    int16_t  exh[4][2], tyre[2][2];
    /* effects */
    part_t   part[MAX_PART];
    int      npart;
    float    acc_smoke, acc_spark;
    float    last_t, prev_shift, pop_t;
    bool     prev_brake;
    uint32_t rng;
    int      speed_k;
    pu_render_stats_t st;
};

static const uint8_t BAYER[4][4] = {
    { 8, 136, 40, 168 }, { 200, 72, 232, 104 }, { 56, 184, 24, 152 }, { 248, 120, 216, 88 },
};

const char *pu_gfx_quality_name(int q)
{
    static const char *const N[PU_GFX_COUNT] = { "LOW", "MEDIUM", "HIGH" };
    return q >= 0 && q < PU_GFX_COUNT ? N[q] : N[1];
}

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

static bool pow2(int v)
{
    return v > 0 && (v & (v - 1)) == 0;
}

pu_render_t *pu_render_create(pu_mem_t *mem, const pu_platform_t *plat, int max_w, int max_h,
                              const pu_render_cfg_t *cfg)
{
    pu_render_t *r = (pu_render_t *)pu_mem_alloc(mem, sizeof *r);
    if (!r) return NULL;
    memset(r, 0, sizeof *r);
    r->cfg = *cfg;
    if (r->cfg.quality >= PU_GFX_COUNT) r->cfg.quality = PU_GFX_MEDIUM;
    r->max_w = max_w;
    r->max_h = max_h;
    palettes(r);
    r->rows = (row_t *)pu_mem_alloc(mem, sizeof(row_t) * (size_t)max_h);
    r->draws = (draw_t *)pu_mem_alloc(mem, sizeof(draw_t) * MAX_DRAW);
    r->skyrow = (uint16_t *)pu_mem_alloc(mem, sizeof(uint16_t) * (size_t)max_h);
    pu_art_cfg_t ac;
    memset(&ac, 0, sizeof ac);
    ac.model = cfg->model;
    ac.look = cfg->look;
    ac.textures = r->cfg.quality >= PU_GFX_MEDIUM;
    ac.fog_color = r->fog_color;
    ac.fog_mix = r->fog_mix;
    if (!r->rows || !r->draws || !r->skyrow || !pu_art_load(&r->art, mem, plat, &ac)) {
        pu_render_destroy(r, mem);
        return NULL;
    }
    /* the textures must tile by masking */
    for (int z = 0; z < PU_ZONE_COUNT; z++) {
        pu_zone_art_t *za = &r->art.zone[z];
        if (za->nroad && (!pow2(za->road[0].w) || !pow2(za->road[0].h))) za->nroad = 0;
        if (za->nground && (!pow2(za->ground[0].w) || !pow2(za->ground[0].h))) za->nground = 0;
    }
    const pu_image_t *wt = &r->art.wall_tex;
    if (r->cfg.quality >= PU_GFX_MEDIUM && wt->idx && pow2(wt->w)) {
        r->wall_pal = (uint16_t *)pu_mem_alloc(mem, (FOG_STEPS + 1) * 256 * sizeof(uint16_t));
        if (r->wall_pal) {
            for (int f = 0; f <= FOG_STEPS; f++)
                for (int i = 0; i < 256; i++)
                    r->wall_pal[f * 256 + i] = pu_mix565(wt->pal[i], r->fog_color, r->fog_mix[f]);
        }
    }
    r->rng = 0x9E3779B9u ^ (uint32_t)cfg->model;
    return r;
}

void pu_render_destroy(pu_render_t *r, pu_mem_t *mem)
{
    if (!r) return;
    pu_art_free(&r->art, mem);
    pu_mem_free(mem, r->rows);
    pu_mem_free(mem, r->draws);
    pu_mem_free(mem, r->skyrow);
    pu_mem_free(mem, r->wall_pal);
    pu_mem_free(mem, r);
}

size_t pu_render_bytes(const pu_render_t *r)
{
    return sizeof *r + r->art.bytes + (sizeof(row_t) + 2u) * (size_t)r->max_h + sizeof(draw_t) * MAX_DRAW +
           (r->wall_pal ? (FOG_STEPS + 1) * 512u : 0u);
}

void pu_render_stats(const pu_render_t *r, pu_render_stats_t *out)
{
    *out = r->st;
}

const pu_art_t *pu_render_art(const pu_render_t *r)
{
    return &r->art;
}

/* ---- small helpers ------------------------------------------------------------------------ */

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

static uint32_t hash32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

static float hashf(uint32_t x)
{
    return (float)(hash32(x) >> 8) * (1.0f / 16777216.0f);
}

static float frnd(pu_render_t *r)
{
    r->rng ^= r->rng << 13;
    r->rng ^= r->rng >> 17;
    r->rng ^= r->rng << 5;
    return (float)(r->rng >> 8) * (1.0f / 16777216.0f);
}

static float fracf(float v)
{
    return v - floorf(v);
}

static int16_t i16(float v)
{
    return (int16_t)clampi(v, -32000, 32000);
}

/* How a segment blends into a neighbouring zone: the share of the other
 * zone among the segments within w of it, so the change is a ramp. */
static zmix_t zone_mix(const pu_track_t *t, int seg, int w)
{
    zmix_t m;
    int own = t->seg[seg].zone, other = own, cnt = 0, tot = 0;
    for (int d = -w; d <= w; d++) {
        int i = seg + d;
        if (t->loop) {
            i %= t->nseg;
            if (i < 0) i += t->nseg;
        } else if (i < 0 || i >= t->nseg) {
            continue;
        }
        int z = t->seg[i].zone;
        tot++;
        if (z != own) {
            if (other == own) other = z;
            if (z == other) cnt++;
        }
    }
    m.za = (uint8_t)own;
    m.zb = (uint8_t)other;
    m.t = (uint16_t)(tot ? cnt * 256 / tot : 0);
    return m;
}

static pal_t pal_mix(const pal_t *a, const pal_t *b, int t)
{
    if (t <= 0) return *a;
    pal_t o;
    o.ground = pu_mix565(a->ground, b->ground, t);
    o.rumble = pu_mix565(a->rumble, b->rumble, t);
    o.road = pu_mix565(a->road, b->road, t);
    o.lane = pu_mix565(a->lane, b->lane, t);
    o.edge = pu_mix565(a->edge, b->edge, t);
    return o;
}

/* ---- the draw list ------------------------------------------------------------------------- */

static draw_t *push(pu_render_t *r)
{
    if (r->ndraw >= MAX_DRAW) {
        r->st.dropped++;
        return NULL;
    }
    return &r->draws[r->ndraw++];
}

static void push_light(pu_render_t *r, int type, const void *what, float x0, float y0, float w, float h,
                       uint16_t color, int k, int clip)
{
    if (k <= 0 || w < 1.0f || h < 1.0f) return;
    if (x0 > (float)r->w || x0 + w < 0.0f || y0 > (float)r->h || y0 + h < 0.0f) return;
    if (w > 3.0f * (float)r->w || h > 3.0f * (float)r->h) return;
    draw_t *d = push(r);
    if (!d) return;
    d->type = (uint8_t)type;
    d->fog = 0;
    d->flip = false;
    d->k = (uint8_t)PU_MIN(k, 255);
    d->clip = (int16_t)PU_CLAMP(clip, 0, r->h);
    d->dx = i16(x0);
    d->dy = i16(y0);
    d->dw = (int16_t)clampi(w + 0.5f, 1, 32000);
    d->dh = (int16_t)clampi(h + 0.5f, 1, 32000);
    d->color = color;
    if (type == D_GLOW) d->u.m = (const pu_mask_t *)what;
    else d->u.im = (const pu_image_t *)what;
}

/* A sprite, and with glow_m > 0 its light: a pool on the road, the wet
 * road's reflection (HIGH) and the halo round the lamp. */
static void push_sprite(pu_render_t *r, const pu_sprite_t *sp, float X, float Y, float scale, int clip, int fog,
                        bool flip, float glow_m)
{
    if (!pu_image_ok(&sp->im)) return;
    float w = sp->w_m * scale, h = sp->h_m * scale;
    if (w < 1.0f || h < 1.0f) return;
    float ax = flip ? 1.0f - sp->anchor_x : sp->anchor_x;
    float x0 = X - ax * w, y0 = Y - sp->anchor_y * h;
    if (x0 > (float)r->w || x0 + w < 0.0f || y0 > (float)clip || y0 > (float)r->h) return;
    /* a car's shadow reaches a little below its ground point */
    clip += (int)((1.0f - sp->anchor_y) * h + 1.0f);
    if (w > 4.0f * (float)r->w || h > 4.0f * (float)r->h) return;      /* right on the camera */
    const int q = r->cfg.quality;
    const int unfog = 256 - r->fog_mix[fog];
    bool lights = glow_m > 0.0f && sp->glow && q >= PU_GFX_MEDIUM && r->art.glow.a;
    float gx = 0, gy = 0;
    if (lights) {
        gx = x0 + (flip ? 1.0f - sp->glow_x : sp->glow_x) * w;
        gy = y0 + sp->glow_y * h;
        float wet = r->cfg.rain ? 1.5f : 1.0f;
        /* the pool of light on the road: a flat ellipse at the lamp's foot */
        float pw = glow_m * 2.6f * scale;
        float ph = pw * r->cam_above * scale / r->F;
        push_light(r, D_GLOW, &r->art.glow, gx - pw * 0.5f, Y - ph * 0.5f, pw, ph, sp->glow_col,
                   (int)((q >= PU_GFX_HIGH ? 70.0f : 55.0f) * wet) * unfog >> 8, clip);
        if (q >= PU_GFX_HIGH && r->art.streak.a && Y > gy) {
            /* the reflection: as far below the road as the light is above it */
            float sw = PU_MAX(2.0f, 0.55f * scale);
            float sh = (Y - gy) * (r->cfg.rain ? 1.15f : 0.8f);
            push_light(r, D_GLOW, &r->art.streak, gx - sw * 0.5f, Y, sw, sh, sp->glow_col,
                       (int)(95.0f * wet) * unfog >> 8, clip + (int)sh);
        }
    }
    draw_t *d = push(r);
    if (!d) return;
    int dw = clampi(w + 0.5f, 1, 32000);
    d->type = D_SPRITE;
    d->fog = (uint8_t)fog;
    d->flip = flip;
    d->k = 0;
    d->clip = (int16_t)PU_CLAMP(clip, 0, r->h);
    d->u.im = pu_sprite_level(sp, dw);
    d->dx = i16(x0);
    d->dy = i16(y0);
    d->dw = (int16_t)dw;
    d->dh = (int16_t)clampi(h + 0.5f, 1, 32000);
    d->color = 0;
    if (sp->lit.px) {
        float k = w / (float)sp->im.w;
        float lx = flip ? x0 + w - (sp->lit_x * w + (float)sp->lit.w * k) : x0 + sp->lit_x * w;
        push_light(r, D_LIT, &sp->lit, lx, y0 + sp->lit_y * h, (float)sp->lit.w * k, (float)sp->lit.h * k, 0,
                   200 * unfog >> 8, clip);
    }
    if (lights) {
        float gw = glow_m * scale;
        push_light(r, D_GLOW, &r->art.glow, gx - gw * 0.5f, gy - gw * 0.5f, gw, gw, sp->glow_col,
                   sp->glow_k * (q >= PU_GFX_HIGH ? 200 : 160) / 256 * unfog >> 8, clip);
    }
}

static void push_wall(pu_render_t *r, const proj_t *a, const proj_t *b, float x, float height, uint16_t color,
                      int fog, float cam_s)
{
    draw_t *d = push(r);
    if (!d) return;
    d->type = D_WALL;
    d->fog = (uint8_t)fog;
    d->flip = false;
    d->k = 0;
    d->clip = (int16_t)PU_CLAMP(a->clip, 0, r->h);
    d->u.w.xn = i16(a->X + x * a->scale);
    d->u.w.ynb = i16(a->Y);
    d->u.w.ynt = i16(a->Y - height * a->scale);
    d->u.w.xf = i16(b->X + x * b->scale);
    d->u.w.yfb = i16(b->Y);
    d->u.w.yft = i16(b->Y - height * b->scale);
    int un = (int)floorf((cam_s + a->z) * WALL_PPM);
    d->u.w.un = (int16_t)(un & 1023);
    d->u.w.uf = (int16_t)((un & 1023) + (int)((b->z - a->z) * WALL_PPM));
    d->color = pu_mix565(color, r->fog_color, r->fog_mix[fog]);
    d->dx = d->dy = d->dw = d->dh = 0;
}

static float rel_dist(const pu_track_t *t, float d)
{
    if (!t->loop) return d;
    float L = t->length;
    d = fmodf(d, L);
    if (d < 0) d += L;
    return d;
}

/* ---- the effects' motion ---------------------------------------------------------------- */

static void spawn(pu_render_t *r, int type, float x, float y, float side)
{
    if (r->npart >= MAX_PART) return;
    const int q = r->cfg.quality;
    int cap = q == PU_GFX_LOW ? 12 : q == PU_GFX_MEDIUM ? 36 : MAX_PART;
    if (r->npart >= cap) return;
    part_t *p = &r->part[r->npart++];
    float k = r->car_k;
    memset(p, 0, sizeof *p);
    p->type = (uint8_t)type;
    p->x = x + (frnd(r) - 0.5f) * 6.0f * k;
    p->y = y;
    if (type == P_SPARK) {
        p->vx = side * (80.0f + 160.0f * frnd(r)) * k;
        p->vy = -(40.0f + 140.0f * frnd(r)) * k;
        p->size = (2.0f + 2.0f * frnd(r)) * k + 1.0f;
        p->life = 0.22f + 0.25f * frnd(r);
        p->color = frnd(r) < 0.5f ? PU_HEX(0xFFD878) : PU_HEX(0xFF9030);
        p->k = 255;
        return;
    }
    p->vx = side * (12.0f + 30.0f * frnd(r)) * k;
    p->vy = (22.0f + 40.0f * frnd(r)) * k;          /* left behind: towards the camera */
    p->size = (7.0f + 4.0f * frnd(r)) * k;
    p->grow = (38.0f + 40.0f * frnd(r)) * k;
    p->life = 0.55f + 0.45f * frnd(r);
    p->color = type == P_DUST ? PU_HEX(0x6A5A44) : PU_HEX(0xC4C0CC);
    p->k = type == P_DUST ? 170 : 150;
}

static void effects_step(pu_render_t *r, const pu_race_t *race, float dt)
{
    const pu_car_state_t *c = &race->car;
    const int q = r->cfg.quality;
    /* move and age */
    for (int i = 0; i < r->npart;) {
        part_t *p = &r->part[i];
        p->t += dt;
        if (p->t >= p->life) {
            *p = r->part[--r->npart];
            continue;
        }
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        p->size += p->grow * dt;
        if (p->type == P_SPARK) p->vy += 650.0f * r->car_k * dt;
        else p->vx *= 1.0f - 1.5f * dt;
        i++;
    }
    if (dt <= 0.0f) return;
    /* tyre smoke: wheelspin, a slide, or the verge */
    float smoke = PU_MAX(c->wheelspin, c->drift);
    bool dust = race->offroad && c->v > 5.0f;
    if (dust) smoke = PU_MAX(smoke, 0.5f);
    if (smoke > 0.15f) {
        float rate = (q == PU_GFX_LOW ? 10.0f : q == PU_GFX_MEDIUM ? 24.0f : 40.0f) * smoke * (1.0f + c->drift);
        r->acc_smoke += rate * dt;
        while (r->acc_smoke >= 1.0f) {
            r->acc_smoke -= 1.0f;
            int side = (r->rng & 1) ? 1 : 0;
            spawn(r, dust ? P_DUST : P_SMOKE, (float)r->tyre[side][0], (float)r->tyre[side][1], side ? 1.0f : -1.0f);
            frnd(r);
        }
    } else {
        r->acc_smoke = 0.0f;
    }
    /* sparks just after a hit */
    if (race->crash_cool > 0.3f) {
        r->acc_spark += (q == PU_GFX_LOW ? 25.0f : 70.0f) * dt;
        while (r->acc_spark >= 1.0f) {
            r->acc_spark -= 1.0f;
            float side = frnd(r) < 0.5f ? -1.0f : 1.0f;
            float x = (float)r->car_x + (side < 0 ? 0.12f : 0.88f) * (float)r->car_w;
            spawn(r, P_SPARK, x, (float)r->car_y + (float)r->car_h * 0.72f, side);
        }
    } else {
        r->acc_spark = 0.0f;
    }
    /* turbo pops: a flame from the exhaust when the throttle shuts on boost */
    bool turbo = race->spec.boost_bar > 0.0f;
    if (turbo && c->shift_t > 0.0f && r->prev_shift <= 0.0f && c->rpm > race->spec.redline_rpm * 0.55f) r->pop_t = 0.14f;
    if (turbo && race->brake_vis && !r->prev_brake && c->rpm > race->spec.redline_rpm * 0.6f) r->pop_t = 0.12f;
    if (r->pop_t > 0.0f) r->pop_t -= dt;
}

/* ---- the projection pass -------------------------------------------------------------- */

static void car_points(pu_render_t *r)
{
    const pu_car_frame_t *cf = &r->art.carf[r->car_frame];
    float k = r->car_k;
    r->nexh = 0;
    if (r->art.car_packed) {
        for (int i = 0; i < cf->npt && r->nexh < 4; i++) {
            if (strncmp(cf->pt[i].name, "exh", 3) == 0) {
                r->exh[r->nexh][0] = (int16_t)(r->car_x + (int)((float)cf->pt[i].x * k + 0.5f));
                r->exh[r->nexh][1] = (int16_t)(r->car_y + (int)((float)cf->pt[i].y * k + 0.5f));
                r->nexh++;
            }
        }
        int x, y;
        for (int s = 0; s < 2; s++) {
            if (pu_carart_point(cf, s ? "tyre_r" : "tyre_l", &x, &y)) {
                r->tyre[s][0] = (int16_t)(r->car_x + (int)((float)x * k));
                r->tyre[s][1] = (int16_t)(r->car_y + (int)((float)y * k));
            } else {
                r->tyre[s][0] = (int16_t)(r->car_x + r->car_w * (s ? 80 : 16) / 96);
                r->tyre[s][1] = (int16_t)(r->car_y + r->car_h * 15 / 16);
            }
        }
        return;
    }
    /* the painted car: twin pipes and its box's corners */
    for (int i = 0; i < 2; i++) {
        r->exh[i][0] = (int16_t)(r->car_x + r->car_w * (i ? 71 : 25) / 96);
        r->exh[i][1] = (int16_t)(r->car_y + r->car_h * 51 / 64);
    }
    r->nexh = 2;
    for (int s = 0; s < 2; s++) {
        r->tyre[s][0] = (int16_t)(r->car_x + r->car_w * (s ? 82 : 6) / 96);
        r->tyre[s][1] = (int16_t)(r->car_y + r->car_h);
    }
}

static void sky_rows(pu_render_t *r)
{
    const pu_zone_art_t *A = &r->art.zone[r->bg.za], *B = &r->art.zone[r->bg.zb];
    uint16_t st[4];
    for (int i = 0; i < 4; i++) st[i] = pu_mix565(A->sky[i], B->sky[i], r->bg.t);
    float hy = (float)r->hy;
    const float at[4] = { 0.0f, hy * 0.45f, hy * 0.86f, hy + 4.0f };
    for (int y = 0; y < r->h; y++) {
        float fy = (float)y;
        uint16_t c = st[3];
        for (int i = 0; i < 3; i++) {
            if (fy < at[i + 1]) {
                float t = (fy - at[i]) / (at[i + 1] - at[i]);
                c = pu_mix565(st[i], st[i + 1], clampi(t * 256.0f, 0, 256));
                break;
            }
        }
        r->skyrow[y] = c;
    }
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
    const bool textured = r->cfg.quality >= PU_GFX_MEDIUM && r->art.zones_packed;
    r->cam_above = cam_above;
    uint32_t keep_particles = r->st.particles;
    memset(&r->st, 0, sizeof r->st);
    r->st.particles = keep_particles;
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
        const pu_seg_t *as = &t->seg[a->seg];
        int fog = fog_step(a->z);
        int parity = (a->seg >> 1) & 1;
        zmix_t mx = zone_mix(t, a->seg, ZONE_W);
        r->segmix[n - 1] = mx;
        r->segpal[n - 1] = pal_mix(&r->pal[mx.za][parity][fog], &r->pal[mx.zb][parity][fog], mx.t);
        float Y1 = a->Y, Y2 = p->Y;
        int top = clampi(ceilf(Y2), 0, h);
        int bot = clampi(ceilf(Y1), 0, h);
        if (bot > maxy) bot = maxy;
        if (top < bot && Y1 - Y2 > 0.01f) {
            float hw1 = as->half_w * a->scale, hw2 = as->half_w * p->scale;
            for (int y = top; y < bot; y++) {
                float k = (Y1 - (float)y) / (Y1 - Y2);
                row_t *rw = &r->rows[y];
                rw->seg = (int16_t)a->seg;
                rw->cx = i16(a->X + (p->X - a->X) * k);
                rw->hw = (int16_t)clampi(hw1 + (hw2 - hw1) * k, 0, 32000);
                rw->pn = (uint8_t)(n - 1);
                rw->parity = (uint8_t)parity;
                rw->fog = (uint8_t)fog;
                rw->start = (as->flags & PU_SEG_START) ? (uint8_t)(1 + (k > 0.5f)) : 0;
                rw->lvl = 255;
                if (textured) {
                    /* screen rows are linear in 1 / z: so is the scale */
                    float sc = a->scale + (p->scale - a->scale) * k;
                    if (sc < 0.01f) sc = 0.01f;
                    float us = TEX_PPM / sc;
                    rw->tv = (uint8_t)((int32_t)((cam_s + F / sc) * TEX_PPM) & 255);
                    rw->ustep = (uint32_t)(PU_MIN(us, 8.0f) * 65536.0f);
                    rw->lvl = us <= 1.0f ? 0 : us <= 2.0f ? 1 : us <= 4.0f ? 2 : 255;
                }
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
            int kind = tr->kind % PU_TRAFFIC_KINDS;
            int nc = r->art.ntcol[kind] ? r->art.ntcol[kind] : 1;
            const pu_sprite_t *sp = &r->art.traffic[kind][tr->color % nc];
            push_sprite(r, sp, X, Y, sc, a->clip, fog_step(z), false, 0.0f);
        }
        const pu_seg_t *sg = &t->seg[a->seg];
        for (int q = 0; q < sg->nprop && !a->cut; q++) {
            const pu_prop_t *pr = &t->prop[sg->prop0 + q];
            if (pr->kind == PU_PROP_BARRIER) {
                push_wall(r, a, b, pr->x, 0.9f, r->art.wall[(a->seg >> 1) & 1], fog, cam_s);
                continue;
            }
            int nv = r->art.nvar[pr->kind];
            if (nv <= 0) continue;
            const pu_sprite_t *sp = &r->art.prop[pr->kind][pr->variant % nv];
            bool flip = sp->sided && pr->x > 0;
            float glow = pr->kind == PU_PROP_LAMP ? 2.4f : pr->kind == PU_PROP_NEON ? sp->w_m * 1.5f : 0.0f;
            push_sprite(r, sp, a->X + pr->x * a->scale, a->Y, a->scale, a->clip, fog, flip, glow);
        }
    }
    r->st.draws = (uint32_t)r->ndraw;

    /* the player's car: five views by how hard it turns */
    float sv = race->steer_vis;
    int frame = sv < -0.65f ? 0 : sv < -0.25f ? 1 : sv <= 0.25f ? 2 : sv <= 0.65f ? 3 : 4;
    const pu_sprite_t *car = &r->art.car[frame];
    float sc = F / CAM_BACK;
    float ground = HY - (race->cam_h - cam_y) * sc;
    float bob = race->phase == PU_RACE_RUNNING ? sinf(race->race_t * 23.0f) * PU_MIN(1.0f, race->car.v / 30.0f) * 0.8f : 0.0f;
    if (r->art.car_packed && w == PU_ART_REF_W) {
        r->car_w = car->im.w;            /* 1:1, as drawn */
        r->car_h = car->im.h;
    } else {
        r->car_w = (int)(car->w_m * sc + 0.5f);
        r->car_h = (int)(car->h_m * sc + 0.5f);
    }
    float X = (float)w * 0.5f + (race->car.x - cam_x) * sc;
    r->car_x = (int)floorf(X - car->anchor_x * (float)r->car_w + 0.5f);
    r->car_y = (int)floorf(ground + bob - car->anchor_y * (float)r->car_h + 0.5f);
    r->car_frame = frame;
    r->car_k = car->im.w > 0 ? (float)r->car_w / (float)car->im.w : 1.0f;
    car_points(r);

    /* the effects: their clock is the race's, so a paused race stands still */
    float dt = race->race_t - r->last_t;
    if (dt < 0.0f || dt > 0.25f) dt = 0.0f;
    r->last_t = race->race_t;
    r->t = race->race_t;
    effects_step(r, race, dt);
    r->prev_shift = race->car.shift_t;
    r->prev_brake = race->brake_vis;
    r->st.particles = (uint32_t)r->npart;
    const float tt = race->race_t;
    const int q = r->cfg.quality;
    r->lit_k = race->brake_vis ? 256 : 92;
    r->ug_k = r->cfg.look.neon && r->art.carf[frame].ug.a ? 190 + (int)(22.0f * sinf(tt * 6.0f)) : 0;
    r->flame_k = race->car.nos_t > 0.0f ? 200 + (int)(56.0f * sinf(tt * 55.0f)) : 0;
    r->flame_f = (int)(tt * 24.0f) & (PU_FLAME_FRAMES - 1);
    r->pop_k = r->pop_t > 0.0f ? (int)(256.0f * PU_MIN(1.0f, r->pop_t / 0.12f)) : 0;
    r->brake_k = race->brake_vis && q >= PU_GFX_HIGH ? 120 : 0;
    float vkmh = pu_kmh(race->car.v);
    bool nos = race->car.nos_t > 0.0f;
    r->speed_k = 0;
    if (q >= PU_GFX_HIGH && (nos || vkmh > 190.0f)) r->speed_k = nos ? 210 : clampi((vkmh - 190.0f) * 5.0f, 0, 120);
    else if (q == PU_GFX_MEDIUM && nos) r->speed_k = 150;

    /* the background: it turns with the road, and changes with the zone */
    r->bg = zone_mix(t, base, ZONE_BG_W);
    int sw, kw;
    if (r->art.zones_packed) {
        sw = r->art.zone[0].far.w;
        kw = r->art.zone[0].mid.w;
        sky_rows(r);
    } else {
        sw = r->art.sky.w;
        kw = r->art.skyline.w;
    }
    if (sw <= 0) sw = 1;
    if (kw <= 0) kw = 1;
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

/* a keyed palette layer across the row, wrapping; zones crossfade by dithering */
static void layer_row(uint16_t *d, const pu_image_t *A, const pu_image_t *B, int t, int row, int off, int x0,
                      int x1, int y)
{
    if (!A->idx || row < 0 || row >= A->h) return;
    int iw = A->w;
    int u = (off + x0) % iw;
    const uint8_t *ra = A->idx + (size_t)row * (size_t)iw;
    const uint16_t *pa = A->pal;
    bool mix = t > 0 && B && B != A && B->idx && B->w == iw && B->h == A->h;
    if (mix && t >= 256) {
        ra = B->idx + (size_t)row * (size_t)iw;
        pa = B->pal;
        mix = false;
    }
    if (!mix) {
        for (int x = x0; x < x1; x++) {
            uint8_t k = ra[u];
            if (k) d[x] = pa[k];
            if (++u >= iw) u = 0;
        }
        return;
    }
    const uint8_t *rb = B->idx + (size_t)row * (size_t)iw;
    const uint8_t *by = BAYER[y & 3];
    for (int x = x0; x < x1; x++) {
        bool useb = t > by[x & 3];
        uint8_t k = useb ? rb[u] : ra[u];
        if (k) d[x] = useb ? B->pal[k] : pa[k];
        if (++u >= iw) u = 0;
    }
}

static void background_row(const pu_render_t *r, pu_surface_t *s, int y)
{
    uint16_t *d = s->px + (size_t)y * (size_t)s->stride;
    if (r->art.zones_packed) {
        uint16_t c = r->skyrow[y < r->h ? y : r->h - 1];
        for (int x = s->cx0; x < s->cx1; x++) d[x] = c;
        const pu_zone_art_t *A = &r->art.zone[r->bg.za], *B = &r->art.zone[r->bg.zb];
        layer_row(d, &A->far, &B->far, r->bg.t, y - (r->sky_bottom - A->far.h), r->sky_off, s->cx0, s->cx1, y);
        layer_row(d, &A->mid, &B->mid, r->bg.t, y - (r->skyline_bottom - A->mid.h), r->skyline_off, s->cx0, s->cx1, y);
        return;
    }
    const pu_image_t *sky = &r->art.sky, *sl = &r->art.skyline;
    if (!pu_image_ok(sky)) {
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

/* one texture over [x0, x1) of a road row; the zones crossfade by dithering */
static void tex_span(const pu_render_t *r, uint16_t *d, int x0, int x1, const row_t *rw, bool road, int y)
{
    if (x1 <= x0) return;
    const zmix_t *mx = &r->segmix[rw->pn];
    const pu_zone_art_t *za = &r->art.zone[mx->za], *zb = &r->art.zone[mx->zb];
    int na = road ? za->nroad : za->nground, nb = road ? zb->nroad : zb->nground;
    int t = mx->t;
    if (nb <= 0 || mx->zb == mx->za) t = 0;
    if (na <= 0 || rw->lvl >= na) {
        /* too far for the texture (or none): its average */
        uint16_t c = road ? za->road_avg : za->ground_avg;
        if (t > 0) c = pu_mix565(c, road ? zb->road_avg : zb->ground_avg, t);
        if (na <= 0) c = road ? r->segpal[rw->pn].road : r->segpal[rw->pn].ground;
        else c = pu_mix565(c, r->fog_color, r->fog_mix[rw->fog]);
        for (int x = x0; x < x1; x++) d[x] = c;
        return;
    }
    const int lvl = rw->lvl;
    const pu_image_t *ta = road ? &za->road[lvl] : &za->ground[lvl];
    const uint16_t *pa = (road ? za->road_pal : za->ground_pal) + (size_t)rw->fog * 256u;
    const uint8_t *ra = ta->idx + (size_t)((rw->tv >> lvl) & (ta->h - 1)) * (size_t)ta->w;
    const uint32_t ma = (uint32_t)ta->w - 1u;
    const int sh = 16 + lvl;
    const uint32_t du = rw->ustep;
    uint32_t u = U_OFF + (uint32_t)((int64_t)(x0 - rw->cx) * (int64_t)du);
    if (t <= 0) {
        for (int x = x0; x < x1; x++, u += du) d[x] = pa[ra[(u >> sh) & ma]];
        return;
    }
    int lb = PU_MIN(lvl, nb - 1);
    const pu_image_t *tb = road ? &zb->road[lb] : &zb->ground[lb];
    const uint16_t *pb = (road ? zb->road_pal : zb->ground_pal) + (size_t)rw->fog * 256u;
    const uint8_t *rb = tb->idx + (size_t)((rw->tv >> lb) & (tb->h - 1)) * (size_t)tb->w;
    const uint32_t mb = (uint32_t)tb->w - 1u;
    const int shb = 16 + lb;
    const uint8_t *by = BAYER[y & 3];
    for (int x = x0; x < x1; x++, u += du) {
        if (t > by[x & 3]) d[x] = pb[rb[(u >> shb) & mb]];
        else d[x] = pa[ra[(u >> sh) & ma]];
    }
}

static void road_row(const pu_render_t *r, pu_surface_t *s, int y, const row_t *rw, int lanes)
{
    const pal_t *p = &r->segpal[rw->pn];
    int cx = rw->cx, hw = rw->hw;
    int rum = PU_MAX(1, hw / 9);
    int xl = cx - hw, xr = cx + hw;
    bool tex = r->art.zones_packed && r->cfg.quality >= PU_GFX_MEDIUM && !rw->start && rw->lvl != 255;
    if (tex) {
        uint16_t *d = s->px + (size_t)y * (size_t)s->stride;
        int a = PU_CLAMP(xl - rum, s->cx0, s->cx1), b = PU_CLAMP(xl, s->cx0, s->cx1);
        int c = PU_CLAMP(xr, s->cx0, s->cx1), e = PU_CLAMP(xr + rum, s->cx0, s->cx1);
        tex_span(r, d, s->cx0, a, rw, false, y);
        tex_span(r, d, b, c, rw, true, y);
        tex_span(r, d, e, s->cx1, rw, false, y);
    } else {
        span(s, y, s->cx0, xl - rum, p->ground);
        span(s, y, xr + rum, s->cx1, p->ground);
    }
    span(s, y, xl - rum, xl, p->rumble);
    span(s, y, xr, xr + rum, p->rumble);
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
    if (!tex) span(s, y, xl, xr, p->road);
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
    uint16_t c = d->color;
    uint16_t top_c = pu_mix565(c, 0xFFFF, 60);
    const pu_image_t *wt = &r->art.wall_tex;
    const uint16_t *wp = r->wall_pal ? r->wall_pal + (size_t)d->fog * 256u : NULL;
    for (int x = PU_MAX(x0, s->cx0); x < PU_MIN(x1, s->cx1); x++) {
        int yb, yt, k = 0;
        if (den == 0) {
            yb = PU_MAX(d->u.w.ynb, d->u.w.yfb);
            yt = PU_MIN(d->u.w.ynt, d->u.w.yft);
        } else {
            k = (x - xn) * 256 / den;
            yb = d->u.w.ynb + (((d->u.w.yfb - d->u.w.ynb) * k) >> 8);
            yt = d->u.w.ynt + (((d->u.w.yft - d->u.w.ynt) * k) >> 8);
        }
        int full = yb - yt;
        if (yb > clip) yb = clip;
        int a = PU_MAX(yt, s->cy0), b = PU_MIN(yb, s->cy1);
        if (b <= a) continue;
        uint16_t *p = s->px + (size_t)a * (size_t)s->stride + x;
        if (wp && full > 0) {
            /* the barrier's texture: columns along the wall, rows down its face */
            int u = (d->u.w.un + (((d->u.w.uf - d->u.w.un) * PU_CLAMP(k, 0, 256)) >> 8)) & (wt->w - 1);
            uint32_t vs = ((uint32_t)wt->h << 16) / (uint32_t)full;
            uint32_t v = (uint32_t)(a - yt) * vs;
            for (int y = a; y < b; y++, p += s->stride, v += vs) {
                int row = (int)(v >> 16);
                if (row >= wt->h) row = wt->h - 1;
                *p = wp[wt->idx[(size_t)row * (size_t)wt->w + (size_t)u]];
            }
            continue;
        }
        for (int y = a; y < b; y++, p += s->stride) *p = y == yt ? top_c : c;   /* the lit top edge */
    }
}

static void add_px(pu_surface_t *s, int x, int y, uint16_t c)
{
    if (x < s->cx0 || x >= s->cx1 || y < s->cy0 || y >= s->cy1) return;
    uint16_t *p = s->px + (size_t)y * (size_t)s->stride + x;
    *p = pu_add565(*p, c);
}

static void flame(const pu_render_t *r, pu_surface_t *s, const pu_image_t *frames, int k256, float size,
                  uint16_t outer, uint16_t inner)
{
    const pu_image_t *im = &frames[r->flame_f];
    float k = r->car_k * size;
    for (int i = 0; i < r->nexh; i++) {
        int ex = r->exh[i][0], ey = r->exh[i][1];
        if (im->px) {
            int fw = (int)((float)im->w * k + 0.5f), fh = (int)((float)im->h * k + 0.5f);
            pu_blit_add(s, im, ex - fw / 2, ey - fh / 4, fw, fh, k256, r->h);
        } else if (r->art.glow.a) {
            int gw = (int)(16.0f * k), gh = (int)(26.0f * k);
            pu_blit_mask(s, &r->art.glow, ex - gw / 2, ey - gh / 4, gw, gh, outer, k256, PU_BLEND_ADD, r->h);
            pu_blit_mask(s, &r->art.glow, ex - gw / 4, ey - gh / 8, gw / 2, gh / 2, inner, k256, PU_BLEND_ADD, r->h);
        }
    }
}

static void player_car(const pu_render_t *r, pu_surface_t *s, const pu_race_t *race)
{
    const pu_sprite_t *car = &r->art.car[r->car_frame];
    const pu_car_frame_t *cf = &r->art.carf[r->car_frame];
    int x = r->car_x, y = r->car_y, w = r->car_w, h = r->car_h;
    float k = r->car_k;
    /* the underglow, on the road under the car */
    if (r->ug_k && cf->ug.a) {
        uint32_t n = r->cfg.look.neon;
        uint16_t c = PU_RGB((n >> 16) & 255, (n >> 8) & 255, n & 255);
        pu_blit_mask(s, &cf->ug, x + (int)((float)cf->ug_x * k), y + (int)((float)cf->ug_y * k),
                     (int)((float)cf->ug.w * k + 0.5f), (int)((float)cf->ug.h * k + 0.5f), c, r->ug_k, PU_BLEND_ADD,
                     r->h);
    }
    /* the brake lights' glow on the road behind */
    if (r->brake_k && r->art.glow.a) {
        int gw = w * 9 / 8, gh = h / 3;
        pu_blit_mask(s, &r->art.glow, x + w / 2 - gw / 2, y + h - gh / 2, gw, gh, PU_HEX(0xFF2010), r->brake_k,
                     PU_BLEND_ADD, r->h);
    }
    pu_blit(s, &car->im, 0, 0, car->im.w, car->im.h, x, y, w, h, r->h, 0, 0, false);
    if (cf->lit.px) {
        pu_blit_add(s, &cf->lit, x + (int)((float)cf->lit_x * k), y + (int)((float)cf->lit_y * k),
                    (int)((float)cf->lit.w * k + 0.5f), (int)((float)cf->lit.h * k + 0.5f), r->lit_k, r->h);
    } else if (!r->art.car_packed && race->brake_vis) {
        uint16_t lit = PU_HEX(0xFF4030), core = PU_HEX(0xFFD0B0);
        pu_rect(s, x + w * 9 / 96, y + h * 27 / 64, w * 22 / 96, h * 7 / 64 + 1, lit);
        pu_rect(s, x + w * 65 / 96, y + h * 27 / 64, w * 22 / 96, h * 7 / 64 + 1, lit);
        pu_rect(s, x + w * 13 / 96, y + h * 29 / 64, w * 12 / 96, h * 3 / 64 + 1, core);
        pu_rect(s, x + w * 69 / 96, y + h * 29 / 64, w * 12 / 96, h * 3 / 64 + 1, core);
    }
    if (r->flame_k) {
        /* the flame lights the road under it */
        if (r->art.glow.a && r->cfg.quality >= PU_GFX_MEDIUM) {
            for (int i = 0; i < r->nexh; i++) {
                int gw = (int)(70.0f * k), gh = (int)(26.0f * k);
                pu_blit_mask(s, &r->art.glow, r->exh[i][0] - gw / 2, y + h - gh / 2 - (int)(4.0f * k), gw, gh,
                             PU_HEX(0x3060FF), r->flame_k / 2, PU_BLEND_ADD, r->h);
            }
        }
        flame(r, s, r->art.flame_nos, r->flame_k, 1.4f, PU_HEX(0x2050FF), PU_HEX(0xA0E0FF));
    }
    else if (r->pop_k) flame(r, s, r->art.flame_turbo, r->pop_k, 0.75f, PU_HEX(0xFF6010), PU_HEX(0xFFE080));
}

static void particles(const pu_render_t *r, pu_surface_t *s)
{
    for (int i = 0; i < r->npart; i++) {
        const part_t *p = &r->part[i];
        int sz = (int)(p->size + 0.5f);
        if (sz < 1) continue;
        int x = (int)p->x - sz / 2, y = (int)p->y - sz / 2;
        if (y >= s->cy1 || y + sz <= s->cy0) continue;
        if (p->type == P_SPARK) {
            pu_blit_mask(s, &r->art.glow, x, y, sz, sz, p->color, 255, PU_BLEND_ADD, r->h);
            continue;
        }
        int k = (int)((float)p->k * (1.0f - p->t / p->life));
        pu_blit_mask(s, &r->art.puff, x, y, sz, sz, p->color, k, PU_BLEND_OVER, r->h);
    }
}

/* streaks flying out from the vanishing point */
static void speed_lines(const pu_render_t *r, pu_surface_t *s)
{
    float cx = (float)r->w * 0.5f, cy = (float)r->hy;
    float R = (float)PU_MAX(r->w, r->h) * 0.62f;
    for (uint32_t i = 0; i < 34; i++) {
        float ang = hashf(i * 3u + 1u) * 6.2831853f;
        float ph = fracf(r->t * 2.4f + hashf(i * 3u + 2u));
        float r0 = R * (0.42f + 0.62f * ph), len = R * (0.05f + 0.12f * ph);
        float dx = cosf(ang), dy = sinf(ang) * 0.55f;
        int k = (int)((float)r->speed_k * (1.0f - ph * 0.5f));
        uint16_t c = pu_scale565(PU_HEX(0xD8E4FF), k), c2 = pu_scale565(PU_HEX(0xD8E4FF), k / 3);
        bool steep = fabsf(dy) > fabsf(dx);
        for (float t = 0.0f; t < len; t += 1.0f) {
            int x = (int)(cx + dx * (r0 + t)), y = (int)(cy + dy * (r0 + t));
            add_px(s, x, y, c);
            if (steep) add_px(s, x + 1, y, c2);
            else add_px(s, x, y + 1, c2);
        }
    }
}

static void rain(const pu_render_t *r, pu_surface_t *s)
{
    const int n = r->cfg.quality == PU_GFX_LOW ? 40 : r->cfg.quality == PU_GFX_MEDIUM ? 80 : 130;
    const uint16_t c = PU_HEX(0xA8B8D8);
    const float W = (float)r->w + 40.0f, H = (float)r->h + 30.0f;
    for (int i = 0; i < n; i++) {
        uint32_t u = (uint32_t)i;
        float spd = 430.0f + 260.0f * hashf(u * 5u + 3u);
        float x0 = fmodf(hashf(u * 5u + 1u) * W - r->t * 70.0f, W);
        if (x0 < 0.0f) x0 += W;
        float y0 = fmodf(hashf(u * 5u + 2u) * H + r->t * spd, H) - 15.0f;
        int len = 6 + i % 5;
        int a = 70 + (i % 3) * 30;
        for (int j = 0; j < len; j++) {
            int x = (int)(x0 - 20.0f - (float)j * 0.3f), y = (int)y0 + j;
            if (x < s->cx0 || x >= s->cx1 || y < s->cy0 || y >= s->cy1) continue;
            uint16_t *p = s->px + (size_t)y * (size_t)s->stride + x;
            *p = pu_mix565(*p, c, a);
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
        if (d->dy >= y1 || d->dy + d->dh <= y0 || d->clip <= y0) continue;
        if (d->type == D_SPRITE) {
            const pu_image_t *im = d->u.im;
            pu_blit(s, im, 0, 0, im->w, im->h, d->dx, d->dy, d->dw, d->dh, d->clip, r->fog_color,
                    r->fog_mix[d->fog], d->flip);
        } else if (d->type == D_GLOW) {
            pu_blit_mask(s, d->u.m, d->dx, d->dy, d->dw, d->dh, d->color, d->k, PU_BLEND_ADD, d->clip);
        } else {
            pu_blit_add(s, d->u.im, d->dx, d->dy, d->dw, d->dh, d->k, d->clip);
        }
    }
    player_car(r, s, race);
    /* smoke rises above the car and flames reach below it: every band */
    particles(r, s);
    if (r->speed_k) speed_lines(r, s);
    if (r->cfg.rain) rain(r, s);
}
