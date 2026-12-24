/*
 * Pocket Underground - the race on screen
 *
 * Two passes, as Turbo does it:
 *
 *   pu_render_prepare()  once a frame: projects the segments ahead of the
 *                        camera (curves by accumulated offsets, hills by
 *                        clipping against the highest row drawn so far),
 *                        fills a table with one entry per screen row (which
 *                        segment, where the road is, how much fog) and a
 *                        draw list of sprites and walls, far to near, each
 *                        with the row a nearer hill hides it below;
 *   pu_render_band()     as often as the backend likes: draws the rows of
 *                        the surface's band (sky, road, sprites, the
 *                        player's car). It reads the tables and changes
 *                        nothing, so a frame can be drawn band by band
 *                        into a small buffer in fast memory.
 *
 * The HUD is not here (pu_hud.c), so the race view can be reused for
 * replays and the garage's dyno later.
 */
#ifndef PU_RENDER_H
#define PU_RENDER_H

#include "pu_art.h"
#include "pu_gfx.h"
#include "pu_race.h"
#include "pu_util.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct pu_render pu_render_t;

typedef struct {
    uint32_t segs;        /* segments projected */
    uint32_t rows;        /* road rows */
    uint32_t draws;       /* sprites and walls in the list */
    uint32_t dropped;     /* draws that did not fit */
} pu_render_stats_t;

pu_render_t *pu_render_create(pu_mem_t *mem, int max_w, int max_h, int model);
void         pu_render_destroy(pu_render_t *r, pu_mem_t *mem);

void pu_render_prepare(pu_render_t *r, const pu_race_t *race, int w, int h);
void pu_render_band(const pu_render_t *r, pu_surface_t *s, const pu_race_t *race);

void   pu_render_stats(const pu_render_t *r, pu_render_stats_t *out);
size_t pu_render_bytes(const pu_render_t *r);

#ifdef __cplusplus
}
#endif

#endif
