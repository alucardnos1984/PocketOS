/*
 * Pocket Underground - the race on screen
 *
 * Two passes, as Turbo does it:
 *
 *   pu_render_prepare()  once a frame: projects the segments ahead of the
 *                        camera (curves by accumulated offsets, hills by
 *                        clipping against the highest row drawn so far),
 *                        fills a table with one entry per screen row (which
 *                        segment, where the road is, how much fog, where
 *                        in the road's texture) and a draw list of sprites,
 *                        walls and lights, far to near, each with the row a
 *                        nearer hill hides it below. It also moves the
 *                        effects (smoke, sparks): the only pass that changes
 *                        anything;
 *   pu_render_band()     as often as the backend likes: draws the rows of
 *                        the surface's band (sky, road, sprites, the
 *                        player's car, effects). It reads the tables and
 *                        changes nothing, so a frame can be drawn band by
 *                        band into a small buffer in fast memory.
 *
 * Graphics quality (settings.effects) scales the expensive parts:
 *
 *   LOW     flat road and ground, no lights, few particles
 *   MEDIUM  textured road and ground, lamp and sign glows, light pools
 *   HIGH    also the wet road's reflections, more particles, speed lines
 *
 * The HUD is not here (pu_hud.c), so the race view can be reused for
 * replays and the garage's dyno later.
 */
#ifndef PU_RENDER_H
#define PU_RENDER_H

#include "pu_art.h"
#include "pu_gfx.h"
#include "pu_platform.h"
#include "pu_race.h"
#include "pu_util.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct pu_render pu_render_t;

typedef enum {
    PU_GFX_LOW = 0,
    PU_GFX_MEDIUM,
    PU_GFX_HIGH,
    PU_GFX_COUNT
} pu_gfx_quality_t;

typedef struct {
    int       model;
    pu_look_t look;        /* the player's parts and paint; zero = stock */
    uint8_t   quality;     /* pu_gfx_quality_t */
    bool      rain;
} pu_render_cfg_t;

typedef struct {
    uint32_t segs;        /* segments projected */
    uint32_t rows;        /* road rows */
    uint32_t draws;       /* sprites, walls and lights in the list */
    uint32_t dropped;     /* draws that did not fit */
    uint32_t particles;   /* alive */
} pu_render_stats_t;

/* plat: where the packed art is read from (NULL: painted art only). */
pu_render_t *pu_render_create(pu_mem_t *mem, const pu_platform_t *plat, int max_w, int max_h,
                              const pu_render_cfg_t *cfg);
void         pu_render_destroy(pu_render_t *r, pu_mem_t *mem);

void pu_render_prepare(pu_render_t *r, const pu_race_t *race, int w, int h);
void pu_render_band(const pu_render_t *r, pu_surface_t *s, const pu_race_t *race);

void   pu_render_stats(const pu_render_t *r, pu_render_stats_t *out);
size_t pu_render_bytes(const pu_render_t *r);
const pu_art_t *pu_render_art(const pu_render_t *r);

const char *pu_gfx_quality_name(int q);

#ifdef __cplusplus
}
#endif

#endif
