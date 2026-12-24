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
 * RGB565 in CPU order (px), optionally with a coverage plane (alpha, 0..255),
 * or 8-bit palette indices (idx + pal, 256 RGB565 entries). has_key makes
 * the key colour (px) or index 0 (idx) transparent. */
typedef struct {
    uint16_t      *px;
    const uint8_t *alpha;
    const uint8_t *idx;
    const uint16_t *pal;
    int            w, h;
    uint16_t       key;
    bool           has_key;
} pu_image_t;

#define PU_KEY 0xF81Fu     /* magenta: the colour the art never uses */

static inline bool pu_image_ok(const pu_image_t *im)
{
    return im && (im->px || im->idx) && im->w > 0 && im->h > 0;
}

/* Draws the source rectangle (sx, sy, sw, sh) of im scaled to the
 * destination (dx, dy, dw, dh), nearest neighbour. Rows at or below
 * clip_y are not drawn (a hill in front hides them). fog256 > 0 mixes each
 * pixel towards fog. flip mirrors it left to right. Alpha images blend. */
void pu_blit(pu_surface_t *s, const pu_image_t *im, int sx, int sy, int sw, int sh,
             int dx, int dy, int dw, int dh, int clip_y, uint16_t fog, int fog256, bool flip);

/* Additive light: im's px (RGB565) added to the surface, scaled by k256/256,
 * saturating per channel. Black adds nothing. */
void pu_blit_add(pu_surface_t *s, const pu_image_t *im, int dx, int dy, int dw, int dh, int k256, int clip_y);

/* A coverage mask (0..255) drawn in one colour, added or blended over. */
typedef struct {
    const uint8_t *a;
    int w, h;
} pu_mask_t;

typedef enum { PU_BLEND_OVER = 0, PU_BLEND_ADD } pu_blend_t;

void pu_blit_mask(pu_surface_t *s, const pu_mask_t *m, int dx, int dy, int dw, int dh, uint16_t color,
                  int k256, pu_blend_t mode, int clip_y);

uint16_t pu_add565(uint16_t a, uint16_t b);           /* saturating per channel */
uint16_t pu_scale565(uint16_t c, int k256);           /* c * k / 256 */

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

/* ---- the game's font: what the player reads ---------------------------------
 * The same glyphs doubled by EPX (diagonals smoothed, not stair-stepped) to
 * 10x14, spaced by their own width, drawn with a dark outline and a light
 * top so they stay readable over busy art on the AMOLED. 'scale' means what
 * it means to pu_text(), so a call can switch over without moving: scale 2
 * and 3 are 14 px tall, 4 and 5 are 28 px, and so on; scale 1 is 14 px too
 * (7 px text is not readable on the panel). Lines are PU_UI_LINE * (scale / 2). */
#define PU_UI_H    14
#define PU_UI_LINE 18

int  pu_ui_text_width(const char *s, int scale);
int  pu_ui_text(pu_surface_t *s, int x, int y, const char *str, int scale,
                uint16_t color, uint16_t outline, pu_align_t align);
int  pu_ui_scale(int scale);                     /* the font's own scale for a pu_text() scale */

#ifdef __cplusplus
}
#endif

#endif
