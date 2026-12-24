/*
 * Pocket Underground - the race's artwork, as the renderer sees it
 *
 * Every sprite is an image plus its size in the world (metres) and the
 * point of it that stands on the ground, so the renderer never needs to
 * know where a picture came from.
 *
 * Phase 2 (now): pu_art_load() paints TEMPORARY development artwork into
 * these images with code, at load time. Phase 3 replaces the painting with
 * the packed pixel art of assets/ (docs/ASSET_PIPELINE.md); the structure
 * and the renderer stay as they are.
 */
#ifndef PU_ART_H
#define PU_ART_H

#include "pu_gfx.h"
#include "pu_track.h"
#include "pu_car.h"
#include "pu_util.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PU_ART_VARIANTS 4
#define PU_CAR_FRAMES   3        /* turning left, straight, turning right */
#define PU_TRAFFIC_KINDS 3
#define PU_TRAFFIC_COLORS 4

typedef struct {
    pu_image_t im;
    float w_m, h_m;              /* size in the world */
    float anchor_x;              /* 0..1 across the image: the point at the prop's x */
    bool  sided;                 /* mirrored on the right of the road */
} pu_sprite_t;

typedef struct {
    pu_sprite_t prop[PU_PROP_COUNT][PU_ART_VARIANTS];
    uint8_t     nvar[PU_PROP_COUNT];
    pu_sprite_t car[PU_CAR_FRAMES];                 /* the player's model */
    pu_sprite_t traffic[PU_TRAFFIC_KINDS][PU_TRAFFIC_COLORS];
    pu_image_t  sky;                                /* far layer: opaque, wraps across */
    pu_image_t  skyline;                            /* near layer: keyed, wraps across */
    uint16_t    wall[2];                            /* barrier faces, light and dark */
    size_t      bytes;
} pu_art_t;

bool pu_art_load(pu_art_t *a, pu_mem_t *mem, int model);
void pu_art_free(pu_art_t *a, pu_mem_t *mem);

/* The rear view of a car, for the garage too. */
bool pu_art_paint_car(pu_sprite_t *out, pu_mem_t *mem, int model, int frame);

#ifdef __cplusplus
}
#endif

#endif
