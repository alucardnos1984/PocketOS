/*
 * Pocket Underground - surface primitives and the developer font
 */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("O2")
#endif
#include "pu_gfx.h"

#include <string.h>

#define PU_MIN_I(a, b) ((a) < (b) ? (a) : (b))
#define PU_MAX_I(a, b) ((a) > (b) ? (a) : (b))
#define PU_CLAMP_I(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))

void pu_surface_init(pu_surface_t *s, uint16_t *px, int w, int h, int stride)
{
    s->px = px;
    s->w = w;
    s->h = h;
    s->stride = stride;
    s->by0 = 0;
    s->by1 = h;
    pu_surface_unclip(s);
}

void pu_surface_band(pu_surface_t *s, uint16_t *rows, int w, int h, int y0, int y1)
{
    y0 = PU_CLAMP_I(y0, 0, h);
    y1 = PU_CLAMP_I(y1, y0, h);
    /* px is where row 0 would be; only rows [y0, y1) are ever addressed */
    s->px = (uint16_t *)(void *)((uintptr_t)rows - (uintptr_t)y0 * (uintptr_t)w * 2u);
    s->w = w;
    s->h = h;
    s->stride = w;
    s->by0 = y0;
    s->by1 = y1;
    pu_surface_unclip(s);
}

void pu_surface_unclip(pu_surface_t *s)
{
    s->cx0 = 0;
    s->cy0 = s->by0;
    s->cx1 = s->w;
    s->cy1 = s->by1;
}

void pu_surface_clip(pu_surface_t *s, int x0, int y0, int x1, int y1)
{
    s->cx0 = x0 < 0 ? 0 : x0;
    s->cy0 = y0 < s->by0 ? s->by0 : y0;
    s->cx1 = x1 > s->w ? s->w : x1;
    s->cy1 = y1 > s->by1 ? s->by1 : y1;
    if (s->cx1 < s->cx0) s->cx1 = s->cx0;
    if (s->cy1 < s->cy0) s->cy1 = s->cy0;
}

static bool clip_rect(const pu_surface_t *s, int *x, int *y, int *w, int *h)
{
    int x0 = *x, y0 = *y, x1 = *x + *w, y1 = *y + *h;
    if (x0 < s->cx0) x0 = s->cx0;
    if (y0 < s->cy0) y0 = s->cy0;
    if (x1 > s->cx1) x1 = s->cx1;
    if (y1 > s->cy1) y1 = s->cy1;
    if (x1 <= x0 || y1 <= y0) return false;
    *x = x0;
    *y = y0;
    *w = x1 - x0;
    *h = y1 - y0;
    return true;
}

static void fill_row(uint16_t *p, int n, uint16_t c)
{
    if ((c >> 8) == (c & 0xFF)) {
        memset(p, c & 0xFF, (size_t)n * 2u);
        return;
    }
    uint32_t c2 = (uint32_t)c | ((uint32_t)c << 16);
    if (((uintptr_t)p & 2u) && n > 0) {
        *p++ = c;
        n--;
    }
    uint32_t *q = (uint32_t *)(void *)p;
    for (int i = 0; i < n / 2; i++) q[i] = c2;
    if (n & 1) p[n - 1] = c;
}

void pu_rect(pu_surface_t *s, int x, int y, int w, int h, uint16_t c)
{
    if (!clip_rect(s, &x, &y, &w, &h)) return;
    for (int r = 0; r < h; r++) fill_row(s->px + (size_t)(y + r) * s->stride + x, w, c);
}

void pu_fill(pu_surface_t *s, uint16_t c)
{
    pu_rect(s, s->cx0, s->cy0, s->cx1 - s->cx0, s->cy1 - s->cy0, c);
}

void pu_hline(pu_surface_t *s, int x, int y, int w, uint16_t c)
{
    pu_rect(s, x, y, w, 1, c);
}

void pu_frame(pu_surface_t *s, int x, int y, int w, int h, int t, uint16_t c)
{
    pu_rect(s, x, y, w, t, c);
    pu_rect(s, x, y + h - t, w, t, c);
    pu_rect(s, x, y + t, t, h - 2 * t, c);
    pu_rect(s, x + w - t, y + t, t, h - 2 * t, c);
}

uint16_t pu_mix565(uint16_t a, uint16_t b, int t)
{
    if (t <= 0) return a;
    if (t >= 256) return b;
    int ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31;
    int br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
    int r = ar + (((br - ar) * t) >> 8);
    int g = ag + (((bg - ag) * t) >> 8);
    int bl = ab + (((bb - ab) * t) >> 8);
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

void pu_vgrad(pu_surface_t *s, int x, int y, int w, int h, uint16_t top, uint16_t bottom)
{
    if (h <= 0) return;
    int r0 = s->cy0 - y > 0 ? s->cy0 - y : 0;
    int r1 = s->cy1 - y < h ? s->cy1 - y : h;
    for (int r = r0; r < r1; r++) {
        int t = h > 1 ? r * 256 / (h - 1) : 0;
        pu_rect(s, x, y + r, w, 1, pu_mix565(top, bottom, t));
    }
}

uint16_t pu_add565(uint16_t a, uint16_t b)
{
    uint32_t r = (uint32_t)(a & 0xF800) + (b & 0xF800);
    uint32_t g = (uint32_t)(a & 0x07E0) + (b & 0x07E0);
    uint32_t bl = (uint32_t)(a & 0x001F) + (b & 0x001F);
    if (r > 0xF800) r = 0xF800;
    if (g > 0x07E0) g = 0x07E0;
    if (bl > 0x001F) bl = 0x001F;
    return (uint16_t)(r | g | bl);
}

uint16_t pu_scale565(uint16_t c, int k)
{
    if (k >= 256) return c;
    if (k <= 0) return 0;
    uint32_t r = ((uint32_t)(c >> 11) * (uint32_t)k) >> 8;
    uint32_t g = ((uint32_t)((c >> 5) & 63) * (uint32_t)k) >> 8;
    uint32_t b = ((uint32_t)(c & 31) * (uint32_t)k) >> 8;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

/* the rectangle of the destination a blit touches, and its 16.16 steps */
typedef struct {
    int x0, x1, y0, y1;
    uint32_t us, vs, u0, v0;
} span_t;

static bool blit_span(const pu_surface_t *s, int sw, int sh, int dx, int dy, int dw, int dh, int clip_y, span_t *o)
{
    if (dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0) return false;
    o->x0 = PU_MAX_I(dx, s->cx0);
    o->x1 = PU_MIN_I(dx + dw, s->cx1);
    o->y0 = PU_MAX_I(dy, s->cy0);
    o->y1 = PU_MIN_I(dy + dh, s->cy1);
    if (clip_y < o->y1) o->y1 = clip_y;
    if (o->x1 <= o->x0 || o->y1 <= o->y0) return false;
    o->us = ((uint32_t)sw << 16) / (uint32_t)dw;
    o->vs = ((uint32_t)sh << 16) / (uint32_t)dh;
    o->u0 = (uint32_t)(o->x0 - dx) * o->us + (o->us >> 1);
    o->v0 = (uint32_t)(o->y0 - dy) * o->vs + (o->vs >> 1);
    return true;
}

void pu_blit(pu_surface_t *s, const pu_image_t *im, int sx, int sy, int sw, int sh,
             int dx, int dy, int dw, int dh, int clip_y, uint16_t fog, int fog256, bool flip)
{
    span_t sp;
    if (!pu_image_ok(im) || !blit_span(s, sw, sh, dx, dy, dw, dh, clip_y, &sp)) return;
    const uint16_t key = im->key;
    const bool keyed = im->has_key;
    const int n = sp.x1 - sp.x0;
    uint32_t v = sp.v0;
    for (int y = sp.y0; y < sp.y1; y++, v += sp.vs) {
        int row = sy + (int)(v >> 16);
        if (row >= sy + sh) row = sy + sh - 1;
        size_t base = (size_t)row * (size_t)im->w + (size_t)sx;
        uint16_t *d = s->px + (size_t)y * (size_t)s->stride + sp.x0;
        uint32_t u = sp.u0;
        if (im->idx) {
            /* palette images: index 0 is the hole when keyed */
            const uint8_t *src = im->idx + base;
            const uint16_t *pal = im->pal;
            for (int i = 0; i < n; i++, u += sp.us) {
                int col = (int)(u >> 16);
                uint8_t k = flip ? src[sw - 1 - col] : src[col];
                if (keyed && k == 0) continue;
                uint16_t c = pal[k];
                d[i] = fog256 > 0 ? pu_mix565(c, fog, fog256) : c;
            }
            continue;
        }
        const uint16_t *src = im->px + base;
        if (im->alpha) {
            const uint8_t *al = im->alpha + base;
            for (int i = 0; i < n; i++, u += sp.us) {
                int col = (int)(u >> 16);
                if (flip) col = sw - 1 - col;
                int a = al[col];
                if (a == 0) continue;
                uint16_t c = src[col];
                if (fog256 > 0) c = pu_mix565(c, fog, fog256);
                d[i] = a >= 255 ? c : pu_mix565(d[i], c, a + (a >> 7));
            }
            continue;
        }
        if (fog256 <= 0) {
            if (!flip) {
                for (int i = 0; i < n; i++, u += sp.us) {
                    uint16_t c = src[u >> 16];
                    if (!keyed || c != key) d[i] = c;
                }
            } else {
                const uint16_t *e = src + sw - 1;
                for (int i = 0; i < n; i++, u += sp.us) {
                    uint16_t c = e[-(int)(u >> 16)];
                    if (!keyed || c != key) d[i] = c;
                }
            }
        } else {
            for (int i = 0; i < n; i++, u += sp.us) {
                int col = (int)(u >> 16);
                uint16_t c = flip ? src[sw - 1 - col] : src[col];
                if (!keyed || c != key) d[i] = pu_mix565(c, fog, fog256);
            }
        }
    }
}

void pu_blit_add(pu_surface_t *s, const pu_image_t *im, int dx, int dy, int dw, int dh, int k256, int clip_y)
{
    span_t sp;
    if (!im || !im->px || k256 <= 0 || !blit_span(s, im->w, im->h, dx, dy, dw, dh, clip_y, &sp)) return;
    const int n = sp.x1 - sp.x0;
    uint32_t v = sp.v0;
    for (int y = sp.y0; y < sp.y1; y++, v += sp.vs) {
        const uint16_t *src = im->px + (size_t)(v >> 16) * (size_t)im->w;
        uint16_t *d = s->px + (size_t)y * (size_t)s->stride + sp.x0;
        uint32_t u = sp.u0;
        for (int i = 0; i < n; i++, u += sp.us) {
            uint16_t c = src[u >> 16];
            if (!c) continue;
            d[i] = pu_add565(d[i], k256 >= 256 ? c : pu_scale565(c, k256));
        }
    }
}

void pu_blit_mask(pu_surface_t *s, const pu_mask_t *m, int dx, int dy, int dw, int dh, uint16_t color,
                  int k256, pu_blend_t mode, int clip_y)
{
    span_t sp;
    if (!m || !m->a || k256 <= 0 || !blit_span(s, m->w, m->h, dx, dy, dw, dh, clip_y, &sp)) return;
    const int n = sp.x1 - sp.x0;
    uint32_t v = sp.v0;
    /* 32 steps of the colour, so the inner loop has no multiply for the add */
    uint16_t steps[33];
    for (int i = 0; i <= 32; i++) steps[i] = pu_scale565(color, i * 8);
    for (int y = sp.y0; y < sp.y1; y++, v += sp.vs) {
        const uint8_t *src = m->a + (size_t)(v >> 16) * (size_t)m->w;
        uint16_t *d = s->px + (size_t)y * (size_t)s->stride + sp.x0;
        uint32_t u = sp.u0;
        for (int i = 0; i < n; i++, u += sp.us) {
            int a = (src[u >> 16] * k256) >> 8;
            if (a <= 0) continue;
            if (mode == PU_BLEND_ADD) d[i] = pu_add565(d[i], steps[a >> 3]);
            else d[i] = pu_mix565(d[i], color, a + (a >> 7));
        }
    }
}

void pu_shade(pu_surface_t *s, int x, int y, int w, int h, uint16_t c)
{
    if (!clip_rect(s, &x, &y, &w, &h)) return;
    /* (a & ~low bits) >> 1 per channel, plus c's half: an exact 50 % mix */
    const uint16_t m = 0xF7DE;
    uint16_t ch = (uint16_t)((c & m) >> 1);
    for (int r = 0; r < h; r++) {
        uint16_t *p = s->px + (size_t)(y + r) * s->stride + x;
        for (int i = 0; i < w; i++) p[i] = (uint16_t)(((p[i] & m) >> 1) + ch);
    }
}

/* ---- the font ------------------------------------------------------------
 * Original 5x7 glyphs for ' ' (32) to '_' (95), drawn here as text so they
 * stay editable; lower case is drawn as upper case. Phase 3 replaces this
 * with the game's own pixel font for everything the player reads; this one
 * stays for the developer overlay. */

static const char *const GLYPHS[64] = {
    /*   */ "....." "....." "....." "....." "....." "....." ".....",
    /* ! */ "..#.." "..#.." "..#.." "..#.." "..#.." "....." "..#..",
    /* " */ ".#.#." ".#.#." "....." "....." "....." "....." ".....",
    /* # */ ".#.#." ".#.#." "#####" ".#.#." "#####" ".#.#." ".#.#.",
    /* $ */ "..#.." ".####" "#.#.." ".###." "..#.#" "####." "..#..",
    /* % */ "##..#" "##..#" "...#." "..#.." ".#..." "#..##" "#..##",
    /* & */ ".##.." "#..#." "#.#.." ".#..." "#.#.#" "#..#." ".##.#",
    /* ' */ "..#.." "..#.." ".#..." "....." "....." "....." ".....",
    /* ( */ "...#." "..#.." ".#..." ".#..." ".#..." "..#.." "...#.",
    /* ) */ ".#..." "..#.." "...#." "...#." "...#." "..#.." ".#...",
    /* * */ "....." "..#.." "#.#.#" ".###." "#.#.#" "..#.." ".....",
    /* + */ "....." "..#.." "..#.." "#####" "..#.." "..#.." ".....",
    /* , */ "....." "....." "....." "....." "..##." "..#.." ".#...",
    /* - */ "....." "....." "....." "#####" "....." "....." ".....",
    /* . */ "....." "....." "....." "....." "....." ".##.." ".##..",
    /* / */ "....#" "....#" "...#." "..#.." ".#..." "#...." "#....",
    /* 0 */ ".###." "#...#" "#..##" "#.#.#" "##..#" "#...#" ".###.",
    /* 1 */ "..#.." ".##.." "..#.." "..#.." "..#.." "..#.." ".###.",
    /* 2 */ ".###." "#...#" "....#" "...#." "..#.." ".#..." "#####",
    /* 3 */ "#####" "...#." "..#.." "...#." "....#" "#...#" ".###.",
    /* 4 */ "...#." "..##." ".#.#." "#..#." "#####" "...#." "...#.",
    /* 5 */ "#####" "#...." "####." "....#" "....#" "#...#" ".###.",
    /* 6 */ "..##." ".#..." "#...." "####." "#...#" "#...#" ".###.",
    /* 7 */ "#####" "....#" "...#." "..#.." ".#..." ".#..." ".#...",
    /* 8 */ ".###." "#...#" "#...#" ".###." "#...#" "#...#" ".###.",
    /* 9 */ ".###." "#...#" "#...#" ".####" "....#" "...#." ".##..",
    /* : */ "....." ".##.." ".##.." "....." ".##.." ".##.." ".....",
    /* ; */ "....." ".##.." ".##.." "....." ".##.." "..#.." ".#...",
    /* < */ "...#." "..#.." ".#..." "#...." ".#..." "..#.." "...#.",
    /* = */ "....." "....." "#####" "....." "#####" "....." ".....",
    /* > */ ".#..." "..#.." "...#." "....#" "...#." "..#.." ".#...",
    /* ? */ ".###." "#...#" "....#" "...#." "..#.." "....." "..#..",
    /* @ */ ".###." "#...#" "....#" ".##.#" "#.#.#" "#.#.#" ".###.",
    /* A */ ".###." "#...#" "#...#" "#####" "#...#" "#...#" "#...#",
    /* B */ "####." "#...#" "#...#" "####." "#...#" "#...#" "####.",
    /* C */ ".###." "#...#" "#...." "#...." "#...." "#...#" ".###.",
    /* D */ "###.." "#..#." "#...#" "#...#" "#...#" "#..#." "###..",
    /* E */ "#####" "#...." "#...." "####." "#...." "#...." "#####",
    /* F */ "#####" "#...." "#...." "####." "#...." "#...." "#....",
    /* G */ ".###." "#...#" "#...." "#.###" "#...#" "#...#" ".####",
    /* H */ "#...#" "#...#" "#...#" "#####" "#...#" "#...#" "#...#",
    /* I */ ".###." "..#.." "..#.." "..#.." "..#.." "..#.." ".###.",
    /* J */ "..###" "...#." "...#." "...#." "...#." "#..#." ".##..",
    /* K */ "#...#" "#..#." "#.#.." "##..." "#.#.." "#..#." "#...#",
    /* L */ "#...." "#...." "#...." "#...." "#...." "#...." "#####",
    /* M */ "#...#" "##.##" "#.#.#" "#.#.#" "#...#" "#...#" "#...#",
    /* N */ "#...#" "#...#" "##..#" "#.#.#" "#..##" "#...#" "#...#",
    /* O */ ".###." "#...#" "#...#" "#...#" "#...#" "#...#" ".###.",
    /* P */ "####." "#...#" "#...#" "####." "#...." "#...." "#....",
    /* Q */ ".###." "#...#" "#...#" "#...#" "#.#.#" "#..#." ".##.#",
    /* R */ "####." "#...#" "#...#" "####." "#.#.." "#..#." "#...#",
    /* S */ ".####" "#...." "#...." ".###." "....#" "....#" "####.",
    /* T */ "#####" "..#.." "..#.." "..#.." "..#.." "..#.." "..#..",
    /* U */ "#...#" "#...#" "#...#" "#...#" "#...#" "#...#" ".###.",
    /* V */ "#...#" "#...#" "#...#" "#...#" "#...#" ".#.#." "..#..",
    /* W */ "#...#" "#...#" "#...#" "#.#.#" "#.#.#" "#.#.#" ".#.#.",
    /* X */ "#...#" "#...#" ".#.#." "..#.." ".#.#." "#...#" "#...#",
    /* Y */ "#...#" "#...#" ".#.#." "..#.." "..#.." "..#.." "..#..",
    /* Z */ "#####" "....#" "...#." "..#.." ".#..." "#...." "#####",
    /* [ */ ".###." ".#..." ".#..." ".#..." ".#..." ".#..." ".###.",
    /* \ */ "#...." "#...." ".#..." "..#.." "...#." "....#" "....#",
    /* ] */ ".###." "...#." "...#." "...#." "...#." "...#." ".###.",
    /* ^ */ "..#.." ".#.#." "#...#" "....." "....." "....." ".....",
    /* _ */ "....." "....." "....." "....." "....." "....." "#####",
};

static uint8_t s_bits[64][PU_FONT_H];
static bool s_font_ready;

static void font_init(void)
{
    for (int g = 0; g < 64; g++) {
        for (int r = 0; r < PU_FONT_H; r++) {
            uint8_t b = 0;
            for (int c = 0; c < PU_FONT_W; c++) {
                if (GLYPHS[g][r * PU_FONT_W + c] == '#') b |= (uint8_t)(0x10 >> c);
            }
            s_bits[g][r] = b;
        }
    }
    s_font_ready = true;
}

static int glyph_index(unsigned char ch)
{
    if (ch >= 'a' && ch <= 'z') ch = (unsigned char)(ch - 32);
    if (ch < 32 || ch > 95) ch = '?';
    return ch - 32;
}

int pu_text_width(const char *str, int scale)
{
    int n = (int)strlen(str);
    if (n == 0) return 0;
    return (n * PU_FONT_ADV - 1) * scale;
}

static void glyph(pu_surface_t *s, int x, int y, int g, int scale, uint16_t c)
{
    for (int r = 0; r < PU_FONT_H; r++) {
        uint8_t b = s_bits[g][r];
        if (!b) continue;
        for (int col = 0; col < PU_FONT_W; col++) {
            if (b & (0x10 >> col)) pu_rect(s, x + col * scale, y + r * scale, scale, scale, c);
        }
    }
}

int pu_text(pu_surface_t *s, int x, int y, const char *str, int scale,
            uint16_t color, uint16_t shadow, pu_align_t align)
{
    if (!s_font_ready) font_init();
    if (scale < 1) scale = 1;
    int w = pu_text_width(str, scale);
    if (align == PU_ALIGN_CENTER) x -= w / 2;
    else if (align == PU_ALIGN_RIGHT) x -= w;
    /* whole lines outside the clip cost nothing: frames are drawn in bands */
    if (y >= s->cy1 || y + (PU_FONT_H + 1) * scale <= s->cy0 || x >= s->cx1 || x + w + scale <= s->cx0) return w;
    int cx = x;
    for (const unsigned char *p = (const unsigned char *)str; *p; p++) {
        int g = glyph_index(*p);
        if (g != 0) {
            if (shadow != color) glyph(s, cx + scale, y + scale, g, scale, shadow);
            glyph(s, cx, y, g, scale, color);
        }
        cx += PU_FONT_ADV * scale;
    }
    return w;
}

/* ---- the game's font -------------------------------------------------------- */

#define UI_W 10

static uint16_t s_ui[64][PU_UI_H];     /* rows, bit 9 = the left column */
static uint8_t  s_ui_x0[64], s_ui_w[64];
static bool     s_ui_ready;

static bool dot(int g, int r, int c)
{
    if (r < 0 || r >= PU_FONT_H || c < 0 || c >= PU_FONT_W) return false;
    return (s_bits[g][r] & (0x10 >> c)) != 0;
}

/* EPX (Scale2x): each dot becomes four, and a corner takes its two
 * neighbours' value where they agree, which rounds the diagonals. */
static void ui_init(void)
{
    if (!s_font_ready) font_init();
    for (int g = 0; g < 64; g++) {
        uint16_t *o = s_ui[g];
        memset(o, 0, sizeof s_ui[g]);
        for (int r = 0; r < PU_FONT_H; r++) {
            for (int c = 0; c < PU_FONT_W; c++) {
                bool p = dot(g, r, c), A = dot(g, r - 1, c), B = dot(g, r, c + 1), C = dot(g, r, c - 1),
                     D = dot(g, r + 1, c);
                bool e1 = p, e2 = p, e3 = p, e4 = p;
                if (C == A && C != D && A != B) e1 = A;
                if (A == B && A != C && B != D) e2 = B;
                if (D == C && D != B && C != A) e3 = C;
                if (B == D && B != A && D != C) e4 = D;
                int x = c * 2;
                if (e1) o[r * 2] |= (uint16_t)(0x200 >> x);
                if (e2) o[r * 2] |= (uint16_t)(0x200 >> (x + 1));
                if (e3) o[r * 2 + 1] |= (uint16_t)(0x200 >> x);
                if (e4) o[r * 2 + 1] |= (uint16_t)(0x200 >> (x + 1));
            }
        }
        uint16_t all = 0;
        for (int r = 0; r < PU_UI_H; r++) all |= o[r];
        int x0 = 0, x1 = UI_W - 1;
        if (all) {
            while (!(all & (0x200 >> x0))) x0++;
            while (!(all & (0x200 >> x1))) x1--;
            s_ui_x0[g] = (uint8_t)x0;
            s_ui_w[g] = (uint8_t)(x1 - x0 + 1);
        } else {
            s_ui_x0[g] = 0;
            s_ui_w[g] = 6;              /* the space */
        }
    }
    s_ui_ready = true;
}

int pu_ui_scale(int scale)
{
    return scale < 2 ? 1 : scale / 2;
}

int pu_ui_text_width(const char *str, int scale)
{
    if (!s_ui_ready) ui_init();
    int k = pu_ui_scale(scale), w = 0;
    for (const unsigned char *p = (const unsigned char *)str; *p; p++) w += (s_ui_w[glyph_index(*p)] + 2) * k;
    return w > 0 ? w - 2 * k : 0;
}

static void ui_glyph(pu_surface_t *s, int x, int y, int g, int k, const uint16_t *row_c, int dx, int dy)
{
    for (int r = 0; r < PU_UI_H; r++) {
        uint16_t b = s_ui[g][r];
        if (!b) continue;
        int c = 0;
        while (c < UI_W) {
            if (!(b & (0x200 >> c))) {
                c++;
                continue;
            }
            int c0 = c;
            while (c < UI_W && (b & (0x200 >> c))) c++;
            /* one run of dots, one rectangle */
            pu_rect(s, x + (c0 - s_ui_x0[g]) * k + dx, y + r * k + dy, (c - c0) * k, k, row_c[r]);
        }
    }
}

int pu_ui_text(pu_surface_t *s, int x, int y, const char *str, int scale, uint16_t color, uint16_t outline,
               pu_align_t align)
{
    if (!s_ui_ready) ui_init();
    int k = pu_ui_scale(scale);
    int w = pu_ui_text_width(str, scale);
    if (align == PU_ALIGN_CENTER) x -= w / 2;
    else if (align == PU_ALIGN_RIGHT) x -= w;
    if (y - k >= s->cy1 || y + (PU_UI_H + 2) * k <= s->cy0 || x - k >= s->cx1 || x + w + 2 * k <= s->cx0) return w;
    /* light at the top, the colour itself below the middle */
    uint16_t face[PU_UI_H], dark[PU_UI_H];
    for (int r = 0; r < PU_UI_H; r++) {
        int t = r < PU_UI_H / 2 ? (PU_UI_H / 2 - r) * 110 / (PU_UI_H / 2) : 0;
        face[r] = r >= PU_UI_H - 2 ? pu_mix565(color, 0x0000, 40) : pu_mix565(color, 0xFFFF, t);
        dark[r] = outline;
    }
    bool edge = outline != color;
    int cx = x;
    for (const unsigned char *p = (const unsigned char *)str; *p; p++) {
        int g = glyph_index(*p);
        if (g != 0 && edge) {
            /* the outline: the glyph moved one pixel each way, and a drop shadow */
            ui_glyph(s, cx, y, g, k, dark, -k, 0);
            ui_glyph(s, cx, y, g, k, dark, k, 0);
            ui_glyph(s, cx, y, g, k, dark, 0, -k);
            ui_glyph(s, cx, y, g, k, dark, 0, k);
            ui_glyph(s, cx, y, g, k, dark, k, k);
        }
        cx += (s_ui_w[g] + 2) * k;
    }
    cx = x;
    for (const unsigned char *p = (const unsigned char *)str; *p; p++) {
        int g = glyph_index(*p);
        if (g != 0) ui_glyph(s, cx, y, g, k, face, 0, 0);
        cx += (s_ui_w[g] + 2) * k;
    }
    return w;
}
