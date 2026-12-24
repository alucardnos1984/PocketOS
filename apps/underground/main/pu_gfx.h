/*
 * Pocket Underground - the software surface and its primitives
 *
 * The core draws into a pu_surface_t: RGB565 in the CPU's byte order, any
 * size the backend chooses. Layout code asks the surface for its size and
 * never assumes one (docs/ARCHITECTURE.md, "Logical coordinates"). The
 * backend converts the finished frame to whatever the panel wants
 * (PocketOS: rotated to the portrait panel and byte-swapped, in one pass).
 */
#ifndef PU_GFX_H
#define PU_GFX_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t *px;
    int w, h;
    int stride;            /* in pixels */
    /* clip rectangle, [cx0, cx1) x [cy0, cy1) */
    int cx0, cy0, cx1, cy1;
    /* the rows that have memory behind them: all of them, or one band */
    int by0, by1;
} pu_surface_t;

#define PU_RGB(r, g, b) \
    ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xF8) >> 3)))
#define PU_HEX(rgb) PU_RGB(((rgb) >> 16) & 0xFF, ((rgb) >> 8) & 0xFF, (rgb) & 0xFF)

void pu_surface_init(pu_surface_t *s, uint16_t *px, int w, int h, int stride);
/* A band: rows [y0, y1) of a w x h frame, held in 'rows' ((y1 - y0) * w
 * pixels). Drawing uses frame coordinates and touches only the band, so
 * the same drawing code makes a whole frame or a frame band by band. */
void pu_surface_band(pu_surface_t *s, uint16_t *rows, int w, int h, int y0, int y1);
void pu_surface_clip(pu_surface_t *s, int x0, int y0, int x1, int y1);   /* intersects with the surface (band) */
void pu_surface_unclip(pu_surface_t *s);

void pu_fill(pu_surface_t *s, uint16_t c);
void pu_rect(pu_surface_t *s, int x, int y, int w, int h, uint16_t c);
void pu_frame(pu_surface_t *s, int x, int y, int w, int h, int t, uint16_t c);
void pu_hline(pu_surface_t *s, int x, int y, int w, uint16_t c);
void pu_vgrad(pu_surface_t *s, int x, int y, int w, int h, uint16_t top, uint16_t bottom);
/* 50 % blend of a rectangle towards c (a dim overlay for pause panels) */
void pu_shade(pu_surface_t *s, int x, int y, int w, int h, uint16_t c);

uint16_t pu_mix565(uint16_t a, uint16_t b, int t256);   /* t256: 0 = a, 256 = b */

/* ---- images ----------------------------------------------------------------
 * RGB565 in CPU order; 'key' is the transparent colour when has_key. */
typedef struct {
    uint16_t *px;
    int       w, h;
    uint16_t  key;
    bool      has_key;
} pu_image_t;

#define PU_KEY 0xF81Fu     /* magenta: the colour the art never uses */

/* Draws the source rectangle (sx, sy, sw, sh) of im scaled to the
 * destination (dx, dy, dw, dh), nearest neighbour. Rows at or below
 * clip_y are not drawn (a hill in front hides them). fog256 > 0 mixes each
 * pixel towards fog. flip mirrors it left to right. */
void pu_blit(pu_surface_t *s, const pu_image_t *im, int sx, int sy, int sw, int sh,
             int dx, int dy, int dw, int dh, int clip_y, uint16_t fog, int fog256, bool flip);

/* ---- the developer font: 5x7 glyphs on a 6x9 cell, scaled by integers ---- */

#define PU_FONT_W 5
#define PU_FONT_H 7
#define PU_FONT_ADV 6
#define PU_FONT_LINE 9

typedef enum { PU_ALIGN_LEFT = 0, PU_ALIGN_CENTER, PU_ALIGN_RIGHT } pu_align_t;

int  pu_text_width(const char *s, int scale);
/* Draws s with its top-left (or top-centre / top-right) at x, y. A 1-pixel
 * drop shadow in shadow unless shadow == color. Returns the width drawn. */
int  pu_text(pu_surface_t *s, int x, int y, const char *str, int scale,
             uint16_t color, uint16_t shadow, pu_align_t align);

#ifdef __cplusplus
}
#endif

#endif
