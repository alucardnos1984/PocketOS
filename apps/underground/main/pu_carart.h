/*
 * Pocket Underground - composing a car's sprite from its layers
 *
 * A car pack holds, per view, a base frame and layers: spoilers, body kits,
 * rims and damage as overlays (only the pixels they change), the lamps'
 * light, the underglow's reach and attachment points (exhausts, tyres,
 * lamps). The paint is not baked in: body pixels carry a shade and a sheen,
 * and pu_paint_ramp() turns any colour into the 256 shades they index.
 *
 * pu_carart_frame() reads one view with the chosen parts and paint and
 * leaves one RGB565 + coverage image; everything else is freed. It runs
 * when a race or a garage scene loads, never per frame.
 */
#ifndef PU_CARART_H
#define PU_CARART_H

#include "pu_gfx.h"
#include "pu_pack.h"
#include "pu_util.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PU_CAR_POINTS 16

/* What the car looks like: 0 is stock for every part. */
typedef struct {
    uint8_t  spoiler;        /* 0..3 */
    uint8_t  kit;            /* 0..2 */
    uint8_t  rims;           /* 0..3 */
    uint8_t  damage;         /* 0..2 */
    uint32_t paint;          /* 0xRRGGBB; 0 = the car's own colour */
    uint32_t neon;           /* underglow colour; 0 = none */
} pu_look_t;

typedef struct {
    char    name[8];
    int16_t x, y;
} pu_car_point_t;

typedef struct {
    pu_image_t     im;               /* RGB565 + coverage */
    int            ax, ay;           /* the ground point under the car's middle */
    pu_image_t     lit;              /* the lamps' light (additive), or px NULL */
    int            lit_x, lit_y;
    pu_mask_t      ug;               /* the underglow on the ground, or a NULL */
    int            ug_x, ug_y;
    int            npt;
    pu_car_point_t pt[PU_CAR_POINTS];
    void          *blk[3];
    size_t         bytes;
} pu_car_frame_t;

/* The colour of the car's paint at each shade byte (1..255; 0 is unused). */
void pu_paint_ramp(uint16_t lut[256], uint32_t rgb);

/* The car's own paint from the pack ("info"), or 0. */
uint32_t pu_carart_paint(pu_pack_t *pk, pu_mem_t *mem, const char *prefix);

/* Composes view fid ("race/c", "side", "front", or a traffic model's name).
 * look may be NULL (stock). False if the base frame cannot be read. */
bool pu_carart_frame(pu_car_frame_t *out, pu_pack_t *pk, pu_mem_t *mem, const char *fid, const pu_look_t *look,
                     uint32_t default_paint);
void pu_carart_free(pu_car_frame_t *f, pu_mem_t *mem);

/* A point of the frame ("exh0", "tyre_l", "lamp1", ...), relative to the image. */
bool pu_carart_point(const pu_car_frame_t *f, const char *name, int *x, int *y);

/* Half the size, by a 2x2 box (colour weighted by coverage): the far versions
 * of traffic. dst's px/alpha are new allocations. */
bool pu_image_halve(pu_image_t *dst, const pu_image_t *src, pu_mem_t *mem);

#ifdef __cplusplus
}
#endif

#endif
