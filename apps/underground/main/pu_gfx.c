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

void pu_blit(pu_surface_t *s, const pu_image_t *im, int sx, int sy, int sw, int sh,
             int dx, int dy, int dw, int dh, int clip_y, uint16_t fog, int fog256, bool flip)
{
    if (!im || !im->px || dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0) return;
    int x0 = PU_MAX_I(dx, s->cx0), x1 = PU_MIN_I(dx + dw, s->cx1);
    int y0 = PU_MAX_I(dy, s->cy0), y1 = PU_MIN_I(dy + dh, s->cy1);
    if (clip_y < y1) y1 = clip_y;
    if (x1 <= x0 || y1 <= y0) return;
    /* 16.16 steps through the source */
    uint32_t us = ((uint32_t)sw << 16) / (uint32_t)dw;
    uint32_t vs = ((uint32_t)sh << 16) / (uint32_t)dh;
    uint32_t u0 = (uint32_t)(x0 - dx) * us + (us >> 1);
    uint32_t v = (uint32_t)(y0 - dy) * vs + (vs >> 1);
    const uint16_t key = im->key;
    const bool keyed = im->has_key;
    const int n = x1 - x0;
    for (int y = y0; y < y1; y++, v += vs) {
        int row = sy + (int)(v >> 16);
        if (row >= sy + sh) row = sy + sh - 1;
        const uint16_t *src = im->px + (size_t)row * (size_t)im->w + sx;
        uint16_t *d = s->px + (size_t)y * (size_t)s->stride + x0;
        uint32_t u = u0;
        if (fog256 <= 0) {
            if (!flip) {
                for (int i = 0; i < n; i++, u += us) {
                    uint16_t c = src[u >> 16];
                    if (!keyed || c != key) d[i] = c;
                }
            } else {
                const uint16_t *e = src + sw - 1;
                for (int i = 0; i < n; i++, u += us) {
                    uint16_t c = e[-(int)(u >> 16)];
                    if (!keyed || c != key) d[i] = c;
                }
            }
        } else {
            for (int i = 0; i < n; i++, u += us) {
                int col = (int)(u >> 16);
                uint16_t c = flip ? src[sw - 1 - col] : src[col];
                if (!keyed || c != key) d[i] = pu_mix565(c, fog, fog256);
            }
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
