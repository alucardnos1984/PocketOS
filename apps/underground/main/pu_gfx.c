/*
 * Pocket Underground - surface primitives and the developer font
 */
#include "pu_gfx.h"

#include <string.h>

void pu_surface_init(pu_surface_t *s, uint16_t *px, int w, int h, int stride)
{
    s->px = px;
    s->w = w;
    s->h = h;
    s->stride = stride;
    pu_surface_unclip(s);
}

void pu_surface_unclip(pu_surface_t *s)
{
    s->cx0 = 0;
    s->cy0 = 0;
    s->cx1 = s->w;
    s->cy1 = s->h;
}

void pu_surface_clip(pu_surface_t *s, int x0, int y0, int x1, int y1)
{
    s->cx0 = x0 < 0 ? 0 : x0;
    s->cy0 = y0 < 0 ? 0 : y0;
    s->cx1 = x1 > s->w ? s->w : x1;
    s->cy1 = y1 > s->h ? s->h : y1;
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
    for (int r = 0; r < h; r++) {
        int t = h > 1 ? r * 256 / (h - 1) : 0;
        pu_rect(s, x, y + r, w, 1, pu_mix565(top, bottom, t));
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
