/*
 * Pocket Underground - the race's artwork (see pu_art.h)
 *
 * The packed pixel art is read from the card; the painted development
 * artwork of Phase 2 stays as the fallback for a pack that is missing or
 * damaged. It is original and deliberately plain.
 */
#include "pu_art.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- painting helpers --------------------------------------------------------- */

static bool keep(pu_art_t *a, pu_mem_t *mem, void *p)
{
    if (!p) return false;
    if (a->nblk >= PU_ART_BLOCKS) {
        pu_mem_free(mem, p);
        return false;
    }
    a->blk[a->nblk++] = p;
    return true;
}

static bool image_new(pu_art_t *a, pu_mem_t *mem, pu_image_t *im, int w, int h, bool keyed)
{
    memset(im, 0, sizeof *im);
    im->px = (uint16_t *)pu_mem_alloc(mem, (size_t)w * (size_t)h * 2u);
    if (!im->px) return false;
    if (a && !keep(a, mem, im->px)) {
        im->px = NULL;
        return false;
    }
    im->w = w;
    im->h = h;
    im->key = PU_KEY;
    im->has_key = keyed;
    if (keyed) {
        for (int i = 0; i < w * h; i++) im->px[i] = PU_KEY;
    }
    if (a) a->bytes += (size_t)w * (size_t)h * 2u;
    return true;
}

static void canvas(pu_surface_t *s, pu_image_t *im)
{
    pu_surface_init(s, im->px, im->w, im->h, im->w);
}

/* rows y0..y1-1; the left and right edges go from (l0, r0) at the top to (l1, r1) at the bottom */
static void trap(pu_surface_t *s, int y0, int y1, int l0, int r0, int l1, int r1, uint16_t c)
{
    int h = y1 - y0;
    if (h <= 0) return;
    for (int y = y0; y < y1; y++) {
        int t = h > 1 ? (y - y0) * 256 / (h - 1) : 0;
        int l = l0 + (((l1 - l0) * t) >> 8);
        int r = r0 + (((r1 - r0) * t) >> 8);
        pu_rect(s, l, y, r - l, 1, c);
    }
}

static void disc(pu_surface_t *s, int cx, int cy, int r, uint16_t c)
{
    for (int y = -r; y <= r; y++) {
        int w = (int)sqrtf((float)(r * r - y * y));
        pu_rect(s, cx - w, cy + y, 2 * w + 1, 1, c);
    }
}

static void line(pu_surface_t *s, int x0, int y0, int x1, int y1, int t, uint16_t c)
{
    int dx = x1 - x0, dy = y1 - y0;
    int n = PU_MAX(abs(dx), abs(dy));
    if (n == 0) n = 1;
    for (int i = 0; i <= n; i++) {
        int x = x0 + dx * i / n, y = y0 + dy * i / n;
        pu_rect(s, x - t / 2, y - t / 2, t, t, c);
    }
}

static uint16_t shade(uint16_t c, int t256)     /* towards black */
{
    return pu_mix565(c, 0x0000, t256);
}

static uint16_t tint(uint16_t c, int t256)      /* towards white */
{
    return pu_mix565(c, 0xFFFF, t256);
}

static void sprite_set(pu_sprite_t *sp, float w_m, float anchor_x, bool sided)
{
    sp->w_m = w_m;
    sp->h_m = w_m * (float)sp->im.h / (float)sp->im.w;
    sp->anchor_x = anchor_x;
    sp->anchor_y = 1.0f;
    sp->nmip = 1;
    sp->sided = sided;
}

/* ---- cars ------------------------------------------------------------------------ */

typedef struct {
    uint16_t body, stripe, glass, light;
    int      cabin_top, cabin_w;      /* roof line and width at the top, of 96 */
    bool     wing, soft_top, round_lights, roof_sign;
    bool     louvers, light_band;     /* slats over the rear glass; one long tail-light band */
} car_style_t;

static car_style_t style_of(int model)
{
    /* the Chronos: brushed stainless, a low wedge roof, slatted rear glass */
    car_style_t s = { PU_HEX(0xB4B8C0), PU_HEX(0x3A3C42), PU_HEX(0x1A2238), PU_HEX(0x9A1414), 11, 58,
                      false, false, false, false, true, true };
    switch (model) {
    case PU_MODEL_KAIRO_EKR:
        s.louvers = s.light_band = false;
        s.body = PU_HEX(0xE0B820); s.stripe = PU_HEX(0x202020); s.cabin_top = 6; s.cabin_w = 56; s.wing = true;
        break;
    case PU_MODEL_MIZUNO_ROADSTER:
        s.louvers = s.light_band = false;
        s.body = PU_HEX(0x2456C8); s.stripe = PU_HEX(0x1A2A50); s.cabin_top = 14; s.cabin_w = 46; s.soft_top = true;
        break;
    case PU_MODEL_SHINOBI_S13:
        s.louvers = s.light_band = false;
        s.body = PU_HEX(0x8C84AC); s.stripe = PU_HEX(0x48405C); s.cabin_top = 9; s.cabin_w = 52; s.wing = true;
        break;
    case PU_MODEL_TORA_GTR:
        s.louvers = s.light_band = false;
        s.body = PU_HEX(0x3E444E); s.stripe = PU_HEX(0x22262C); s.cabin_top = 8; s.cabin_w = 54; s.wing = true;
        s.round_lights = true;
        break;
    default:
        break;
    }
    return s;
}

/* A rear three-quarter-ish view in a 96 x 64 box (or w x h, scaled from it). */
static void paint_rear(pu_surface_t *s, const car_style_t *st, int frame, int W, int H)
{
    /* coordinates are in a 96 x 64 design space */
#define X(v) ((v) * W / 96)
#define Y(v) ((v) * H / 64)
    int lean = (frame - 1) * 5;         /* the roof moves against the turn */
    uint16_t body = st->body, dark = shade(body, 90), darker = shade(body, 150);
    /* shadow */
    pu_rect(s, X(6), Y(57), X(84), Y(6), PU_HEX(0x08060C));
    pu_rect(s, X(2), Y(59), X(92), Y(3), PU_HEX(0x08060C));
    /* tyres */
    pu_rect(s, X(8), Y(44), X(15), Y(16), PU_HEX(0x121214));
    pu_rect(s, X(73), Y(44), X(15), Y(16), PU_HEX(0x121214));
    pu_rect(s, X(10), Y(47), X(11), Y(1) + 1, PU_HEX(0x2A2A2E));
    pu_rect(s, X(75), Y(47), X(11), Y(1) + 1, PU_HEX(0x2A2A2E));
    /* the side we see in a turn */
    if (frame == 0) trap(s, Y(22), Y(50), X(86), X(93), X(86), X(94), darker);
    if (frame == 2) trap(s, Y(22), Y(50), X(3), X(10), X(2), X(10), darker);
    /* body and bumper */
    pu_rect(s, X(6), Y(22), X(84), Y(24), body);
    pu_rect(s, X(4), Y(38), X(88), Y(13), dark);
    pu_rect(s, X(4), Y(36), X(88), Y(3), st->stripe);
    pu_rect(s, X(8), Y(22), X(80), Y(2), tint(body, 70));          /* the boot lid's edge */
    /* cabin and rear window */
    int ct = st->cabin_top, cw = st->cabin_w;
    trap(s, Y(ct), Y(23), X(48 - cw / 2 + lean), X(48 + cw / 2 + lean), X(12), X(84), st->soft_top ? PU_HEX(0x141418) : dark);
    trap(s, Y(ct + 3), Y(21), X(48 - cw / 2 + 5 + lean), X(48 + cw / 2 - 5 + lean), X(19), X(77), st->glass);
    pu_rect(s, X(48 - cw / 2 + 9 + lean), Y(ct + 5), X(10), Y(2), PU_HEX(0x4A5A80));     /* a reflection */
    if (st->louvers) {
        for (int k = 0; k < 4; k++) pu_rect(s, X(19 + lean / 2), Y(ct + 5 + k * 3), X(58), Y(1) + 1, PU_HEX(0x0C0E14));
    }
    if (st->roof_sign) pu_rect(s, X(40 + lean), Y(ct - 5), X(16), Y(5), PU_HEX(0xF0D040));
    /* tail lights (the brake glow is drawn over them at run time) */
    if (st->round_lights) {
        disc(s, X(17), Y(30), X(5), st->light);
        disc(s, X(29), Y(30), X(5), st->light);
        disc(s, X(67), Y(30), X(5), st->light);
        disc(s, X(79), Y(30), X(5), st->light);
    } else if (st->light_band) {
        pu_rect(s, X(8), Y(27), X(80), Y(8), st->light);
        for (int k = 0; k < 9; k++) pu_rect(s, X(10 + k * 9), Y(27), X(1) + 1, Y(8), PU_HEX(0x101014));
        pu_rect(s, X(36), Y(27), X(24), Y(8), PU_HEX(0x202228));   /* the grille between the lamps */
    } else {
        pu_rect(s, X(9), Y(27), X(22), Y(7), st->light);
        pu_rect(s, X(65), Y(27), X(22), Y(7), st->light);
        pu_rect(s, X(10), Y(28), X(6), Y(2), PU_HEX(0xE0A030));            /* indicators */
        pu_rect(s, X(80), Y(28), X(6), Y(2), PU_HEX(0xE0A030));
    }
    /* plate and exhaust */
    pu_rect(s, X(38), Y(39), X(20), Y(7), PU_HEX(0xD8D6C8));
    pu_rect(s, X(41), Y(41), X(14), Y(2) + 1, PU_HEX(0x303040));
    disc(s, X(25), Y(51), X(3), PU_HEX(0x1C1C1C));
    disc(s, X(25), Y(51), X(2) > 0 ? X(2) - 1 : 0, PU_HEX(0x505058));
    if (st->wing) {
        pu_rect(s, X(14), Y(17), X(4), Y(6), darker);
        pu_rect(s, X(78), Y(17), X(4), Y(6), darker);
        pu_rect(s, X(6 + lean / 2), Y(14), X(84), Y(4), darker);
    }
#undef X
#undef Y
}

bool pu_art_paint_car(pu_sprite_t *out, pu_mem_t *mem, int model, int frame)
{
    memset(out, 0, sizeof *out);
    if (!image_new(NULL, mem, &out->im, 96, 64, true)) return false;
    pu_surface_t s;
    canvas(&s, &out->im);
    car_style_t st = style_of(model);
    paint_rear(&s, &st, frame, 96, 64);
    const pu_car_spec_t *spec = pu_car_factory(model);
    sprite_set(out, spec->width_m * 1.12f * PU_CAR_VIS, 0.5f, false);   /* the box is a little wider than the body */
    return true;
}

static const uint32_t TRAFFIC_RGB[PU_TRAFFIC_COLORS] = { 0x5A6070, 0x7A2028, 0x2A5A48, 0xC8C4B8 };

static bool paint_traffic(pu_art_t *a, pu_mem_t *mem, int kind, int color)
{
    pu_sprite_t *sp = &a->traffic[kind][color];
    if (!image_new(a, mem, &sp->im, 80, 56, true)) return false;
    pu_surface_t s;
    canvas(&s, &sp->im);
    car_style_t st = { PU_HEX(TRAFFIC_RGB[color]), PU_HEX(0x202024), PU_HEX(0x182030), PU_HEX(0x901010), 9, 54,
                       false, false, false, false, false, false };
    if (kind == 1) {
        /* a van: tall and square */
        st.cabin_top = 0;
        st.cabin_w = 80;
        st.glass = PU_HEX(0x141A26);
    } else if (kind == 2) {
        /* a taxi */
        st.body = PU_HEX(0xE8B818);
        st.roof_sign = true;
        st.cabin_top = 12;
    }
    paint_rear(&s, &st, 1, 80, 56);
    sprite_set(sp, (kind == 1 ? 1.85f : 1.70f) * 1.12f * PU_CAR_VIS, 0.5f, false);
    return true;
}

/* ---- props -------------------------------------------------------------------------- */

static bool paint_lamp(pu_art_t *a, pu_mem_t *mem, pu_sprite_t *sp, uint16_t glow)
{
    if (!image_new(a, mem, &sp->im, 40, 128, true)) return false;
    pu_surface_t s;
    canvas(&s, &sp->im);
    pu_rect(&s, 3, 10, 3, 118, PU_HEX(0x3A3848));          /* the pole */
    pu_rect(&s, 2, 120, 5, 8, PU_HEX(0x2A2834));
    pu_rect(&s, 3, 8, 30, 3, PU_HEX(0x3A3848));            /* the arm, towards the road */
    pu_rect(&s, 26, 10, 12, 4, PU_HEX(0x50505C));
    pu_rect(&s, 27, 14, 10, 3, glow);
    pu_rect(&s, 24, 17, 16, 2, pu_mix565(glow, PU_HEX(0x302040), 128));
    sprite_set(sp, 2.6f, 4.0f / 40.0f, true);
    return true;
}

static bool paint_tower(pu_art_t *a, pu_mem_t *mem, pu_sprite_t *sp, int variant)
{
    static const int H[3] = { 176, 232, 144 };
    static const uint32_t WALL[3] = { 0x1C1630, 0x141C2C, 0x241A2A };
    static const uint32_t CROWN[3] = { 0xFF3C9A, 0x36E2FF, 0xFFB43C };
    int h = H[variant % 3];
    if (!image_new(a, mem, &sp->im, 96, h, true)) return false;
    pu_surface_t s;
    canvas(&s, &sp->im);
    uint16_t wall = PU_HEX(WALL[variant % 3]);
    pu_rect(&s, 0, 8, 96, h - 8, wall);
    pu_rect(&s, 0, 8, 6, h - 8, shade(wall, 80));
    pu_rect(&s, 6, 4, 84, 4, PU_HEX(CROWN[variant % 3]));
    pu_rect(&s, 44, 0, 3, 4, PU_HEX(0x606070));
    pu_rng_t r;
    pu_rng_seed(&r, 1000u + (unsigned)variant, 2);
    for (int y = 14; y < h - 24; y += 9) {
        for (int x = 10; x < 88; x += 9) {
            uint32_t k = pu_rng_below(&r, 10);
            uint16_t c = k < 4 ? PU_HEX(0x2A2840) : k < 7 ? PU_HEX(0xE8C068) : k < 9 ? PU_HEX(0x88C8E8) : PU_HEX(0xF0E8D8);
            pu_rect(&s, x, y, 6, 5, c);
        }
    }
    /* a shop front with a neon edge */
    pu_rect(&s, 6, h - 20, 84, 20, PU_HEX(0x0E0C16));
    pu_rect(&s, 10, h - 16, 76, 10, PU_HEX(0x302848));
    pu_rect(&s, 6, h - 21, 84, 2, PU_HEX(CROWN[(variant + 1) % 3]));
    sprite_set(sp, 15.0f, 0.5f, false);
    return true;
}

static bool paint_neon(pu_art_t *a, pu_mem_t *mem, pu_sprite_t *sp, int variant)
{
    static const uint32_t C[3] = { 0xFF3C9A, 0x36E2FF, 0xFFB43C };
    if (!image_new(a, mem, &sp->im, 48, 80, true)) return false;
    pu_surface_t s;
    canvas(&s, &sp->im);
    uint16_t c = PU_HEX(C[variant % 3]);
    pu_rect(&s, 22, 36, 4, 44, PU_HEX(0x302C3A));
    pu_rect(&s, 2, 2, 44, 34, PU_HEX(0x120E1C));
    pu_frame(&s, 2, 2, 44, 34, 2, c);
    for (int i = 0; i < 3; i++) pu_rect(&s, 8, 9 + i * 8, 20 + ((variant + i) % 3) * 6, 3, tint(c, 60));
    sprite_set(sp, 3.0f, 0.5f, false);
    return true;
}

static bool paint_palm(pu_art_t *a, pu_mem_t *mem, pu_sprite_t *sp)
{
    if (!image_new(a, mem, &sp->im, 64, 112, true)) return false;
    pu_surface_t s;
    canvas(&s, &sp->im);
    for (int y = 24; y < 112; y++) {
        int x = 30 + (int)(4.0f * sinf((float)y * 0.03f));
        pu_rect(&s, x, y, 5, 1, (y / 6) & 1 ? PU_HEX(0x3A2A20) : PU_HEX(0x4A3828));
    }
    uint16_t leaf = PU_HEX(0x1E4A30), leaf2 = PU_HEX(0x2A6A40);
    line(&s, 32, 24, 4, 40, 4, leaf);
    line(&s, 32, 24, 60, 38, 4, leaf);
    line(&s, 32, 24, 10, 10, 4, leaf2);
    line(&s, 32, 24, 56, 8, 4, leaf2);
    line(&s, 32, 22, 34, 2, 4, leaf);
    line(&s, 32, 26, 18, 48, 3, leaf2);
    line(&s, 32, 26, 48, 50, 3, leaf2);
    sprite_set(sp, 4.5f, 33.0f / 64.0f, false);
    return true;
}

static bool paint_container(pu_art_t *a, pu_mem_t *mem, pu_sprite_t *sp, int variant)
{
    static const uint32_t C[3] = { 0x8A2A22, 0x245A78, 0x2E6A3A };
    if (!image_new(a, mem, &sp->im, 80, 72, true)) return false;
    pu_surface_t s;
    canvas(&s, &sp->im);
    for (int k = 0; k < 2; k++) {
        uint16_t c = PU_HEX(C[(variant + k) % 3]);
        int y = k == 0 ? 36 : 0;
        pu_rect(&s, 0, y, 80, 36, c);
        for (int x = 3; x < 78; x += 5) pu_rect(&s, x, y + 3, 2, 30, shade(c, 70));
        pu_rect(&s, 0, y, 80, 2, tint(c, 50));
    }
    sprite_set(sp, 6.5f, 0.5f, false);
    return true;
}

static bool paint_crane(pu_art_t *a, pu_mem_t *mem, pu_sprite_t *sp)
{
    if (!image_new(a, mem, &sp->im, 112, 160, true)) return false;
    pu_surface_t s;
    canvas(&s, &sp->im);
    uint16_t c = PU_HEX(0x8A6A20), d = PU_HEX(0x4A3A18);
    line(&s, 30, 160, 40, 30, 4, c);
    line(&s, 70, 160, 60, 30, 4, c);
    for (int y = 40; y < 160; y += 20) line(&s, 32 + (160 - y) / 14, y, 68 - (160 - y) / 14, y + 18, 2, d);
    pu_rect(&s, 4, 24, 108, 8, c);
    pu_rect(&s, 90, 32, 2, 50, PU_HEX(0x505058));
    pu_rect(&s, 84, 82, 14, 8, PU_HEX(0x3A3A44));
    pu_rect(&s, 54, 18, 6, 6, PU_HEX(0xFF3838));              /* the warning light */
    sprite_set(sp, 22.0f, 0.45f, false);
    return true;
}

static bool paint_chevron(pu_art_t *a, pu_mem_t *mem, pu_sprite_t *sp)
{
    if (!image_new(a, mem, &sp->im, 32, 48, true)) return false;
    pu_surface_t s;
    canvas(&s, &sp->im);
    pu_rect(&s, 14, 28, 4, 20, PU_HEX(0x404048));
    pu_rect(&s, 0, 0, 32, 28, PU_HEX(0xE8E0D0));
    uint16_t r = PU_HEX(0xD02020);
    for (int k = 0; k < 2; k++) {
        int x = 6 + k * 11;
        line(&s, x, 5, x + 8, 14, 4, r);
        line(&s, x + 8, 14, x, 23, 4, r);
    }
    sprite_set(sp, 1.6f, 0.5f, true);         /* arrows point right: mirrored on the right side */
    return true;
}

static bool paint_gantry(pu_art_t *a, pu_mem_t *mem, pu_sprite_t *sp)
{
    if (!image_new(a, mem, &sp->im, 256, 96, true)) return false;
    pu_surface_t s;
    canvas(&s, &sp->im);
    uint16_t steel = PU_HEX(0x34344A);
    pu_rect(&s, 6, 20, 8, 76, steel);
    pu_rect(&s, 242, 20, 8, 76, steel);
    pu_rect(&s, 0, 14, 256, 26, PU_HEX(0x16121E));
    pu_frame(&s, 0, 14, 256, 26, 2, PU_HEX(0xFF3C9A));
    for (int i = 0; i < 16; i++) pu_rect(&s, 8 + i * 15, 4, 8, 8, (i & 1) ? PU_HEX(0xF0F0F0) : PU_HEX(0x202020));
    pu_text(&s, 128, 20, "UNDERGROUND", 2, PU_HEX(0x36E2FF), PU_HEX(0x103050), PU_ALIGN_CENTER);
    for (int i = 0; i < 5; i++) disc(&s, 96 + i * 16, 46, 4, PU_HEX(0x501010));
    sprite_set(sp, 2.0f * (6.0f + 2.0f), 0.5f, false);
    return true;
}

static bool paint_billboard(pu_art_t *a, pu_mem_t *mem, pu_sprite_t *sp, int variant)
{
    if (!image_new(a, mem, &sp->im, 96, 72, true)) return false;
    pu_surface_t s;
    canvas(&s, &sp->im);
    pu_rect(&s, 20, 44, 4, 28, PU_HEX(0x302C3A));
    pu_rect(&s, 72, 44, 4, 28, PU_HEX(0x302C3A));
    uint16_t bg = variant & 1 ? PU_HEX(0x1A2A5A) : PU_HEX(0x4A1440);
    pu_rect(&s, 0, 0, 96, 46, bg);
    pu_frame(&s, 0, 0, 96, 46, 2, PU_HEX(0xE8E0D0));
    pu_text(&s, 48, 8, variant & 1 ? "MIDNIGHT" : "NEON", 2, PU_HEX(0xF2ECFF), PU_HEX(0x05030A), PU_ALIGN_CENTER);
    pu_text(&s, 48, 28, variant & 1 ? "RADIO 88" : "AUTO PARTS", 1, PU_HEX(0xFFB43C), PU_HEX(0x05030A), PU_ALIGN_CENTER);
    sprite_set(sp, 8.0f, 0.5f, false);
    return true;
}

/* ---- the background ------------------------------------------------------------------ */

static bool paint_sky(pu_art_t *a, pu_mem_t *mem)
{
    const int W = 768, H = 112;
    if (!image_new(a, mem, &a->sky, W, H, false)) return false;
    pu_surface_t s;
    canvas(&s, &a->sky);
    pu_vgrad(&s, 0, 0, W, H, PU_HEX(0x070418), PU_HEX(0x4A1E5A));
    pu_rng_t r;
    pu_rng_seed(&r, 42, 9);
    for (int i = 0; i < 160; i++) {
        int x = (int)pu_rng_below(&r, (uint32_t)W), y = (int)pu_rng_below(&r, (uint32_t)(H * 2 / 3));
        uint16_t c = pu_rng_below(&r, 4) ? PU_HEX(0x8078A0) : PU_HEX(0xE8E0FF);
        pu_rect(&s, x, y, 1, 1, c);
    }
    disc(&s, 600, 26, 12, PU_HEX(0xE8DCC8));
    disc(&s, 605, 23, 10, PU_HEX(0x0E0A24));                     /* a crescent */
    /* the far city, flat and faded */
    for (int x = 0; x < W;) {
        int bw = 10 + (int)pu_rng_below(&r, 26);
        int bh = 10 + (int)pu_rng_below(&r, 34);
        pu_rect(&s, x, H - bh, bw, bh, PU_HEX(0x2A1438));
        x += bw;
    }
    return true;
}

static bool paint_skyline(pu_art_t *a, pu_mem_t *mem)
{
    const int W = 768, H = 80;
    if (!image_new(a, mem, &a->skyline, W, H, true)) return false;
    pu_surface_t s;
    canvas(&s, &a->skyline);
    pu_rng_t r;
    pu_rng_seed(&r, 77, 4);
    for (int x = 0; x < W;) {
        int bw = 16 + (int)pu_rng_below(&r, 34);
        int bh = 20 + (int)pu_rng_below(&r, 58);
        if (x + bw > W) bw = W - x;
        uint16_t c = PU_HEX(0x120A20);
        pu_rect(&s, x, H - bh, bw, bh, c);
        for (int y = H - bh + 4; y < H - 3; y += 5) {
            for (int wx = x + 3; wx < x + bw - 3; wx += 4) {
                uint32_t k = pu_rng_below(&r, 12);
                if (k < 2) pu_rect(&s, wx, y, 2, 2, PU_HEX(0xE8B860));
                else if (k < 3) pu_rect(&s, wx, y, 2, 2, PU_HEX(0x60B8E0));
            }
        }
        if (pu_rng_below(&r, 5) == 0) pu_rect(&s, x + 2, H - bh - 2, bw - 4, 2, pu_rng_below(&r, 2) ? PU_HEX(0xFF3C9A) : PU_HEX(0x36E2FF));
        x += bw + (int)pu_rng_below(&r, 6);
    }
    return true;
}

/* ---- the fallback: everything painted by code ------------------------------------------- */

static bool paint_props(pu_art_t *a, pu_mem_t *mem, const bool *packed)
{
    bool ok = true;
    if (!packed[PU_PROP_LAMP]) {
        ok = ok && paint_lamp(a, mem, &a->prop[PU_PROP_LAMP][0], PU_HEX(0xF0E8D0));
        ok = ok && paint_lamp(a, mem, &a->prop[PU_PROP_LAMP][1], PU_HEX(0xF0E8D0));
        ok = ok && paint_lamp(a, mem, &a->prop[PU_PROP_LAMP][2], PU_HEX(0xFFB040));
        ok = ok && paint_lamp(a, mem, &a->prop[PU_PROP_LAMP][3], PU_HEX(0xC8F0FF));
        a->nvar[PU_PROP_LAMP] = 4;
    }
    if (!packed[PU_PROP_TOWER]) {
        for (int v = 0; v < 3 && ok; v++) ok = paint_tower(a, mem, &a->prop[PU_PROP_TOWER][v], v);
        a->nvar[PU_PROP_TOWER] = 3;
    }
    if (!packed[PU_PROP_NEON]) {
        for (int v = 0; v < 3 && ok; v++) ok = paint_neon(a, mem, &a->prop[PU_PROP_NEON][v], v);
        a->nvar[PU_PROP_NEON] = 3;
    }
    if (!packed[PU_PROP_PALM]) {
        ok = ok && paint_palm(a, mem, &a->prop[PU_PROP_PALM][0]);
        a->nvar[PU_PROP_PALM] = 1;
    }
    if (!packed[PU_PROP_CONTAINER]) {
        for (int v = 0; v < 3 && ok; v++) ok = paint_container(a, mem, &a->prop[PU_PROP_CONTAINER][v], v);
        a->nvar[PU_PROP_CONTAINER] = 3;
    }
    if (!packed[PU_PROP_CRANE]) {
        ok = ok && paint_crane(a, mem, &a->prop[PU_PROP_CRANE][0]);
        a->nvar[PU_PROP_CRANE] = 1;
    }
    if (!packed[PU_PROP_CHEVRON]) {
        ok = ok && paint_chevron(a, mem, &a->prop[PU_PROP_CHEVRON][0]);
        a->nvar[PU_PROP_CHEVRON] = 1;
    }
    if (!packed[PU_PROP_GANTRY]) {
        ok = ok && paint_gantry(a, mem, &a->prop[PU_PROP_GANTRY][0]);
        a->nvar[PU_PROP_GANTRY] = 1;
    }
    if (!packed[PU_PROP_BILLBOARD]) {
        for (int v = 0; v < 2 && ok; v++) ok = paint_billboard(a, mem, &a->prop[PU_PROP_BILLBOARD][v], v);
        a->nvar[PU_PROP_BILLBOARD] = 2;
    }
    a->nvar[PU_PROP_BARRIER] = 0;        /* drawn as walls, not sprites */
    return ok;
}

/* ---- reading packs ------------------------------------------------------------------------ */

static const char *const MODEL_NAME[PU_MODEL_COUNT] = { "chronos", "kairo", "mizuno", "shinobi", "tora" };

const char *pu_art_model_name(int model)
{
    return model >= 0 && model < PU_MODEL_COUNT ? MODEL_NAME[model] : MODEL_NAME[0];
}

/* the renderer's F / CAM_BACK at PU_ART_REF_W: the race views' pixels per (drawn) metre */
#define PX_M ((float)PU_ART_REF_W * 0.43f / 6.5f)

static void *read_kept(pu_art_t *a, pu_pack_t *pk, pu_mem_t *mem, const char *id, const pu_pack_entry_t **e)
{
    void *m = pu_pack_read_id(pk, mem, id, e);
    if (!m || !keep(a, mem, m)) return NULL;
    a->bytes += (*e)->size;
    return m;
}

/* the levels of an IDX8 or IDX8MIP entry, which stay in its block */
static int idx_levels(const pu_pack_entry_t *e, uint8_t *blob, pu_image_t *lv, int max)
{
    const uint16_t *pal = (const uint16_t *)(const void *)blob;
    const uint8_t *p = blob + 512;
    int n = e->fmt == PU_FMT_IDX8MIP ? e->extra : 1;
    int w = e->w, h = e->h, k = 0;
    for (int l = 0; l < n && w > 0 && h > 0; l++) {
        if (k < max) {
            pu_image_t *im = &lv[k++];
            memset(im, 0, sizeof *im);
            im->idx = p;
            im->pal = pal;
            im->w = w;
            im->h = h;
            im->has_key = (e->flags & PU_PACK_FLAG_KEY) != 0;
        }
        p += (size_t)w * (size_t)h;
        w /= 2;
        h /= 2;
    }
    return k;
}

static int read_idx(pu_art_t *a, pu_pack_t *pk, pu_mem_t *mem, const char *id, pu_image_t *lv, int max)
{
    const pu_pack_entry_t *e;
    uint8_t *b = (uint8_t *)read_kept(a, pk, mem, id, &e);
    if (!b || (e->fmt != PU_FMT_IDX8 && e->fmt != PU_FMT_IDX8MIP)) return 0;
    return idx_levels(e, b, lv, max);
}

static uint16_t meta_color(int x, int y)
{
    /* tools/art/envart.py col_meta(): x = R << 7 | G >> 1, y = B */
    return PU_RGB((x >> 7) & 255, (x & 127) << 1, y & 255);
}

/* one prop: "p/lamp0" and its "p/lamp0/m" (wm: width in cm, ax: anchor in 1/1000,
 * head: the light in 1/1000 of the image, col: its colour) */
static bool read_prop(pu_art_t *a, pu_pack_t *pk, pu_mem_t *mem, pu_sprite_t *sp, const char *id, bool sided)
{
    memset(sp, 0, sizeof *sp);
    pu_image_t lv[PU_SPRITE_MIPS];
    int n = read_idx(a, pk, mem, id, lv, PU_SPRITE_MIPS);
    if (n <= 0) return false;
    char mid[PU_PACK_ID_LEN + 16];
    snprintf(mid, sizeof mid, "%s/m", id);
    const pu_pack_entry_t *e;
    void *m = pu_pack_read_id(pk, mem, mid, &e);
    int x = 0, y = 0;
    bool ok = m && pu_pack_point(m, e->size, "wm", &x, &y) && x > 0;
    if (ok) {
        sp->im = lv[0];
        for (int l = 1; l < n; l++) sp->mip[l - 1] = lv[l];
        sp->nmip = (uint8_t)n;
        sp->w_m = (float)x / 100.0f;
        sp->h_m = sp->w_m * (float)lv[0].h / (float)lv[0].w;
        sp->anchor_x = pu_pack_point(m, e->size, "ax", &x, &y) ? (float)x / 1000.0f : 0.5f;
        sp->anchor_y = 1.0f;
        sp->sided = sided;
        int cx = 0, cy = 0;
        if (pu_pack_point(m, e->size, "col", &cx, &cy)) {
            sp->glow = true;
            sp->glow_col = meta_color(cx, cy);
            sp->glow_k = 255;
            sp->glow_x = 0.5f;
            sp->glow_y = 0.32f;
            if (pu_pack_point(m, e->size, "head", &x, &y)) {
                sp->glow_x = (float)x / 1000.0f;
                sp->glow_y = (float)y / 1000.0f;
            }
        }
    }
    pu_mem_free(mem, m);
    return ok;
}

static const struct {
    uint8_t     kind;
    const char *id;
    uint8_t     n;
    bool        sided;
} PACKED_PROPS[] = {
    { PU_PROP_LAMP, "p/lamp", 4, true },        /* the arm reaches over the road */
    { PU_PROP_TOWER, "p/tower", 4, false },
    { PU_PROP_NEON, "p/neon", 5, false },
    { PU_PROP_PALM, "p/palm", 2, false },
    { PU_PROP_CONTAINER, "p/cont", 3, false },
    { PU_PROP_CRANE, "p/crane", 1, false },
    { PU_PROP_CHEVRON, "p/chev", 1, true },     /* the arrows point right */
    { PU_PROP_GANTRY, "p/gantry", 1, false },
    { PU_PROP_BILLBOARD, "p/bill", 3, false },
    { PU_PROP_WAREHOUSE, "p/wareh", 3, false },
};

static const char *const ZONE_ID[PU_ZONE_COUNT] = { "down", "harb", "high" };

static uint16_t *fog_pal(pu_art_t *a, pu_mem_t *mem, const uint16_t *pal, const pu_art_cfg_t *cfg)
{
    uint16_t *o = (uint16_t *)pu_mem_alloc(mem, (PU_FOG_STEPS + 1) * 256 * sizeof(uint16_t));
    if (!keep(a, mem, o)) return NULL;
    a->bytes += (PU_FOG_STEPS + 1) * 256 * sizeof(uint16_t);
    for (int f = 0; f <= PU_FOG_STEPS; f++) {
        int t = cfg->fog_mix ? cfg->fog_mix[f] : 0;
        for (int i = 0; i < 256; i++) o[f * 256 + i] = pu_mix565(pal[i], cfg->fog_color, t);
    }
    return o;
}

static uint16_t average(const pu_image_t *im)
{
    uint32_t r = 0, g = 0, b = 0, n = (uint32_t)im->w * (uint32_t)im->h;
    for (uint32_t i = 0; i < n; i++) {
        uint16_t c = im->pal[im->idx[i]];
        r += c >> 11;
        g += (c >> 5) & 63;
        b += c & 31;
    }
    if (!n) return 0;
    return (uint16_t)(((r / n) << 11) | ((g / n) << 5) | (b / n));
}

static bool read_zone(pu_art_t *a, pu_pack_t *pk, pu_mem_t *mem, int z, const pu_art_cfg_t *cfg)
{
    pu_zone_art_t *za = &a->zone[z];
    char id[PU_PACK_ID_LEN];
    snprintf(id, sizeof id, "sky/%s", ZONE_ID[z]);
    const pu_pack_entry_t *e;
    void *m = pu_pack_read_id(pk, mem, id, &e);
    if (!m) return false;
    bool ok = true;
    for (int i = 0; i < 4 && ok; i++) {
        char nm[4] = { 's', (char)('0' + i), 0, 0 };
        int x, y;
        ok = pu_pack_point(m, e->size, nm, &x, &y);
        if (ok) za->sky[i] = meta_color(x, y);
    }
    pu_mem_free(mem, m);
    snprintf(id, sizeof id, "bg/%s/far", ZONE_ID[z]);
    ok = ok && read_idx(a, pk, mem, id, &za->far, 1) == 1;
    snprintf(id, sizeof id, "bg/%s/mid", ZONE_ID[z]);
    ok = ok && read_idx(a, pk, mem, id, &za->mid, 1) == 1;
    if (ok && cfg->textures) {
        snprintf(id, sizeof id, "road/%s", ZONE_ID[z]);
        za->nroad = (uint8_t)read_idx(a, pk, mem, id, za->road, PU_ZONE_TEX_MIPS);
        snprintf(id, sizeof id, "gnd/%s", ZONE_ID[z]);
        za->nground = (uint8_t)read_idx(a, pk, mem, id, za->ground, PU_ZONE_TEX_MIPS);
        if (za->nroad) {
            za->road_pal = fog_pal(a, mem, za->road[0].pal, cfg);
            za->road_avg = average(&za->road[za->nroad - 1]);
            if (!za->road_pal) za->nroad = 0;
        }
        if (za->nground) {
            za->ground_pal = fog_pal(a, mem, za->ground[0].pal, cfg);
            za->ground_avg = average(&za->ground[za->nground - 1]);
            if (!za->ground_pal) za->nground = 0;
        }
    }
    return ok;
}

static void read_env(pu_art_t *a, pu_mem_t *mem, const pu_platform_t *plat, const pu_art_cfg_t *cfg, bool *packed)
{
    pu_pack_t pk;
    a->status.env = pu_pack_open(&pk, plat, mem, "assets/env.pua");
    if (a->status.env != PU_PACK_OK) return;
    for (size_t i = 0; i < sizeof PACKED_PROPS / sizeof PACKED_PROPS[0]; i++) {
        int k = PACKED_PROPS[i].kind, n = 0;
        for (int v = 0; v < PACKED_PROPS[i].n && v < PU_ART_VARIANTS; v++) {
            char id[PU_PACK_ID_LEN + 8];
            snprintf(id, sizeof id, "%s%d", PACKED_PROPS[i].id, v);
            if (!read_prop(a, &pk, mem, &a->prop[k][n], id, PACKED_PROPS[i].sided)) break;
            n++;
        }
        /* all or nothing: a kind's variants are told apart by the track (lamps by zone) */
        packed[k] = n == PACKED_PROPS[i].n;
        a->nvar[k] = packed[k] ? (uint8_t)n : 0;
        if (!packed[k]) memset(a->prop[k], 0, sizeof a->prop[k]);
    }
    bool zones = true;
    for (int z = 0; z < PU_ZONE_COUNT; z++) zones = read_zone(a, &pk, mem, z, cfg) && zones;
    a->zones_packed = zones;
    if (!zones) memset(a->zone, 0, sizeof a->zone);
    if (read_idx(a, &pk, mem, "wall/0", &a->wall_tex, 1) != 1) memset(&a->wall_tex, 0, sizeof a->wall_tex);
    a->status.bad_entries = (uint16_t)(a->status.bad_entries + pk.bad);
    pu_pack_close(&pk, mem);
}

/* Cars stand on their rear tyres: the point a little below where they touch
 * the road is the sprite's ground point, so the player's car and the traffic
 * beside it line up (the packs' own anchor is under the middle of the car). */
static void car_anchor(pu_sprite_t *sp, const pu_car_frame_t *cf)
{
    int lx, ly, rx, ry;
    sp->anchor_x = (float)cf->ax / (float)cf->im.w;
    if (pu_carart_point(cf, "tyre_l", &lx, &ly) && pu_carart_point(cf, "tyre_r", &rx, &ry)) {
        float y = (float)(ly + ry) * 0.5f + 6.0f;
        sp->anchor_y = PU_MIN(1.0f, y / (float)cf->im.h);
    } else {
        sp->anchor_y = 0.92f;
    }
}

/* the player's car: five views from car_<model>.pua */
static bool read_car(pu_art_t *a, pu_mem_t *mem, const pu_platform_t *plat, const pu_art_cfg_t *cfg)
{
    static const char *const VIEW[PU_CAR_FRAMES] = { "race/l2", "race/l1", "race/c", "race/r1", "race/r2" };
    char path[40];
    snprintf(path, sizeof path, "assets/car_%s.pua", pu_art_model_name(cfg->model));
    pu_pack_t pk;
    a->status.car = pu_pack_open(&pk, plat, mem, path);
    if (a->status.car != PU_PACK_OK) return false;
    uint32_t paint = pu_carart_paint(&pk, mem, "");   /* the car pack's own "info" */
    bool ok = true;
    for (int f = 0; f < PU_CAR_FRAMES && ok; f++) {
        pu_car_frame_t *cf = &a->carf[f];
        ok = pu_carart_frame(cf, &pk, mem, VIEW[f], &cfg->look, paint);
        if (!ok) break;
        a->bytes += cf->bytes;
        pu_sprite_t *sp = &a->car[f];
        memset(sp, 0, sizeof *sp);
        sp->im = cf->im;
        sp->nmip = 1;
        sp->w_m = (float)cf->im.w / PX_M;
        sp->h_m = (float)cf->im.h / PX_M;
        car_anchor(sp, cf);
    }
    a->status.bad_entries = (uint16_t)(a->status.bad_entries + pk.bad);
    pu_pack_close(&pk, mem);
    if (!ok) {
        for (int f = 0; f < PU_CAR_FRAMES; f++) pu_carart_free(&a->carf[f], mem);
        memset(a->car, 0, sizeof a->car);
        a->status.car = PU_PACK_CORRUPT;
    }
    return ok;
}

/* the far versions of a composed car: halvings with coverage */
static void car_mips(pu_art_t *a, pu_mem_t *mem, pu_sprite_t *sp)
{
    const pu_image_t *prev = &sp->im;
    for (int l = 0; l < 2; l++) {
        pu_image_t *h = &sp->mip[l];
        if (prev->w < 16 || !pu_image_halve(h, prev, mem)) break;
        if (!keep(a, mem, h->px)) {
            memset(h, 0, sizeof *h);
            break;
        }
        a->bytes += (size_t)h->w * (size_t)h->h * 3u;
        sp->nmip++;
        prev = h;
    }
}

static bool read_traffic(pu_art_t *a, pu_mem_t *mem, const pu_platform_t *plat)
{
    static const char *const NAME[PU_TRAFFIC_KINDS] = { "sedan", "van", "taxi" };
    /* 0 = the model's own colour */
    static const uint32_t COLOR[PU_TRAFFIC_KINDS][PU_TRAFFIC_COLORS] = {
        { 0, 0x7A2028, 0x2A5A48, 0xC8C4B8 },
        { 0, 0xE8E4DC, 0x2A3A5A, 0 },
        { 0, 0, 0, 0 },
    };
    static const uint8_t NCOL[PU_TRAFFIC_KINDS] = { 4, 3, 1 };
    pu_pack_t pk;
    a->status.traffic = pu_pack_open(&pk, plat, mem, "assets/traffic.pua");
    if (a->status.traffic != PU_PACK_OK) return false;
    bool ok = true;
    for (int k = 0; k < PU_TRAFFIC_KINDS && ok; k++) {
        uint32_t own = pu_carart_paint(&pk, mem, NAME[k]);
        for (int c = 0; c < NCOL[k] && ok; c++) {
            pu_look_t look;
            memset(&look, 0, sizeof look);
            look.paint = COLOR[k][c];
            pu_car_frame_t *cf = &a->trf[k][c];
            ok = pu_carart_frame(cf, &pk, mem, NAME[k], &look, own);
            if (!ok) break;
            if (c > 0 && cf->blk[1]) {
                /* the lamps are the same in every colour: share the first one's */
                pu_mem_free(mem, cf->blk[1]);
                cf->blk[1] = NULL;
                cf->bytes -= (size_t)cf->lit.w * (size_t)cf->lit.h * 2u;
                memset(&cf->lit, 0, sizeof cf->lit);
            }
            a->bytes += cf->bytes;
            pu_sprite_t *sp = &a->traffic[k][c];
            memset(sp, 0, sizeof *sp);
            sp->im = cf->im;
            sp->nmip = 1;
            sp->w_m = (float)cf->im.w / PX_M;
            sp->h_m = (float)cf->im.h / PX_M;
            car_anchor(sp, cf);
            const pu_car_frame_t *c0 = &a->trf[k][0];
            if (c0->lit.px) {
                sp->lit = c0->lit;
                sp->lit_x = (float)c0->lit_x / (float)cf->im.w;
                sp->lit_y = (float)c0->lit_y / (float)cf->im.h;
            }
            car_mips(a, mem, sp);
        }
        a->ntcol[k] = ok ? NCOL[k] : 0;
    }
    a->status.bad_entries = (uint16_t)(a->status.bad_entries + pk.bad);
    pu_pack_close(&pk, mem);
    if (!ok) {
        for (int k = 0; k < PU_TRAFFIC_KINDS; k++)
            for (int c = 0; c < PU_TRAFFIC_COLORS; c++) pu_carart_free(&a->trf[k][c], mem);
        memset(a->traffic, 0, sizeof a->traffic);
        memset(a->ntcol, 0, sizeof a->ntcol);
        a->status.traffic = PU_PACK_CORRUPT;
    }
    return ok;
}

/* ---- effects ----------------------------------------------------------------------------- */

static bool mask_new(pu_art_t *a, pu_mem_t *mem, pu_mask_t *m, int w, int h)
{
    uint8_t *p = (uint8_t *)pu_mem_alloc(mem, (size_t)w * (size_t)h);
    if (!keep(a, mem, p)) return false;
    a->bytes += (size_t)w * (size_t)h;
    m->a = p;
    m->w = w;
    m->h = h;
    return true;
}

/* the masks, by code when fx.pua lacks them */
static bool paint_masks(pu_art_t *a, pu_mem_t *mem)
{
    if (!a->glow.a) {
        if (!mask_new(a, mem, &a->glow, 32, 32)) return false;
        uint8_t *p = (uint8_t *)(void *)a->glow.a;
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                float dx = ((float)x - 15.5f) / 16.0f, dy = ((float)y - 15.5f) / 16.0f;
                float r = sqrtf(dx * dx + dy * dy);
                float v = r < 1.0f ? (1.0f - r) * (1.0f - r) : 0.0f;
                p[y * 32 + x] = (uint8_t)(v * 255.0f);
            }
    }
    if (!a->puff.a) {
        if (!mask_new(a, mem, &a->puff, 32, 32)) return false;
        uint8_t *p = (uint8_t *)(void *)a->puff.a;
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                float dx = ((float)x - 15.5f) / 16.0f, dy = ((float)y - 15.5f) / 16.0f;
                float r2 = dx * dx + dy * dy;
                float n = 0.75f + 0.25f * sinf((float)x * 0.9f) * cosf((float)y * 0.7f);
                float v = r2 < 1.0f ? (1.0f - r2) * n : 0.0f;
                p[y * 32 + x] = (uint8_t)(v * 230.0f);
            }
    }
    if (!a->streak.a) {
        if (!mask_new(a, mem, &a->streak, 16, 64)) return false;
        uint8_t *p = (uint8_t *)(void *)a->streak.a;
        for (int y = 0; y < 64; y++)
            for (int x = 0; x < 16; x++) {
                float dx = ((float)x - 7.5f) / 8.0f;
                float t = (float)y / 63.0f;
                float v = (1.0f - dx * dx) * (1.0f - t) * (0.75f + 0.25f * sinf((float)y * 1.3f));
                p[y * 16 + x] = (uint8_t)(v > 0.0f ? v * 255.0f : 0.0f);
            }
    }
    return true;
}

static void read_fx(pu_art_t *a, pu_mem_t *mem, const pu_platform_t *plat)
{
    pu_pack_t pk;
    a->status.fx = pu_pack_open(&pk, plat, mem, "assets/fx.pua");
    if (a->status.fx != PU_PACK_OK) return;
    for (int f = 0; f < PU_FLAME_FRAMES; f++) {
        for (int t = 0; t < 2; t++) {
            char id[PU_PACK_ID_LEN];
            snprintf(id, sizeof id, "%s%d", t ? "turbo" : "nos", f);
            const pu_pack_entry_t *e;
            uint16_t *px = (uint16_t *)read_kept(a, &pk, mem, id, &e);
            if (!px || e->fmt != PU_FMT_ADD565) continue;
            pu_image_t *im = t ? &a->flame_turbo[f] : &a->flame_nos[f];
            memset(im, 0, sizeof *im);
            im->px = px;
            im->w = e->w;
            im->h = e->h;
        }
    }
    static const char *const MASK[3] = { "glow", "puff", "streak" };
    pu_mask_t *dst[3] = { &a->glow, &a->puff, &a->streak };
    for (int i = 0; i < 3; i++) {
        const pu_pack_entry_t *e;
        uint8_t *p = (uint8_t *)read_kept(a, &pk, mem, MASK[i], &e);
        if (!p || e->fmt != PU_FMT_A8) continue;
        dst[i]->a = p;
        dst[i]->w = e->w;
        dst[i]->h = e->h;
    }
    a->status.bad_entries = (uint16_t)(a->status.bad_entries + pk.bad);
    pu_pack_close(&pk, mem);
}

/* ---- loading ---------------------------------------------------------------------------- */

bool pu_art_load(pu_art_t *a, pu_mem_t *mem, const pu_platform_t *plat, const pu_art_cfg_t *cfg)
{
    memset(a, 0, sizeof *a);
    a->status.car = a->status.traffic = a->status.env = a->status.fx = PU_PACK_NO_STORAGE;
    a->fog_color = cfg->fog_color;
    bool packed[PU_PROP_COUNT];
    memset(packed, 0, sizeof packed);
    bool files = plat && plat->file_open;
    if (files) {
        read_env(a, mem, plat, cfg, packed);
        a->car_packed = read_car(a, mem, plat, cfg);
        read_traffic(a, mem, plat);
        read_fx(a, mem, plat);
    }
    bool ok = true;
    if (!a->car_packed) {
        /* three painted frames stand in for the five views */
        static const int FRAME[PU_CAR_FRAMES] = { 0, 0, 1, 2, 2 };
        for (int f = 0; f < PU_CAR_FRAMES && ok; f++) {
            if (f == 1 || f == 4) {
                a->car[f] = a->car[f - 1];
                continue;
            }
            ok = pu_art_paint_car(&a->car[f], mem, cfg->model, FRAME[f]);
            if (ok && !keep(a, mem, a->car[f].im.px)) ok = false;
            if (ok) a->bytes += (size_t)a->car[f].im.w * (size_t)a->car[f].im.h * 2u;
        }
    }
    if (ok && !a->ntcol[0]) {
        for (int k = 0; k < PU_TRAFFIC_KINDS && ok; k++) {
            for (int c = 0; c < PU_TRAFFIC_COLORS && ok; c++) ok = paint_traffic(a, mem, k, c);
            a->ntcol[k] = PU_TRAFFIC_COLORS;
        }
    }
    ok = ok && paint_props(a, mem, packed);
    if (ok && !a->zones_packed) {
        ok = paint_sky(a, mem) && paint_skyline(a, mem);
    }
    ok = ok && paint_masks(a, mem);
    a->wall[0] = PU_HEX(0x8A8494);
    a->wall[1] = PU_HEX(0x6A6474);
    if (!ok) pu_art_free(a, mem);
    return ok;
}

void pu_art_free(pu_art_t *a, pu_mem_t *mem)
{
    for (int f = 0; f < PU_CAR_FRAMES; f++) pu_carart_free(&a->carf[f], mem);
    for (int k = 0; k < PU_TRAFFIC_KINDS; k++)
        for (int c = 0; c < PU_TRAFFIC_COLORS; c++) pu_carart_free(&a->trf[k][c], mem);
    for (int i = 0; i < a->nblk; i++) pu_mem_free(mem, a->blk[i]);
    memset(a, 0, sizeof *a);
}

const pu_image_t *pu_sprite_level(const pu_sprite_t *sp, int dw)
{
    const pu_image_t *best = &sp->im;
    for (int l = 0; l + 1 < sp->nmip; l++) {
        const pu_image_t *m = &sp->mip[l];
        if (m->w < dw || !pu_image_ok(m)) break;
        best = m;
    }
    return best;
}
