/*
 * Pocket Underground - the race's artwork, as the renderer sees it
 *
 * Every sprite is an image (and its halvings, for the far distance) plus
 * its size in the world (metres) and the point of it that stands on the
 * ground, so the renderer never needs to know where a picture came from.
 *
 * pu_art_load() reads the packed pixel art from the card
 * (docs/ASSET_PIPELINE.md):
 *
 *   car_<model>.pua   the player's car: five rear views, composed once from
 *                     its layers (parts, paint, damage) by pu_carart.c
 *   traffic.pua       the traffic, painted in a few colours
 *   env.pua           the props, the zones' backgrounds and textures
 *   fx.pua            flames, smoke, glows
 *
 * Each pack is read when the race loads and closed again: nothing is read
 * from the card while the race runs. A pack that is missing or damaged is
 * reported (pu_art_t.status) and that part is painted by code instead (the
 * plain development artwork of Phase 2), so the game always runs.
 */
#ifndef PU_ART_H
#define PU_ART_H

#include "pu_carart.h"
#include "pu_gfx.h"
#include "pu_pack.h"
#include "pu_platform.h"
#include "pu_track.h"
#include "pu_car.h"
#include "pu_util.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PU_ART_VARIANTS   5
#define PU_SPRITE_MIPS    4      /* level 0 and up to three halvings */
#define PU_CAR_FRAMES     5      /* hard left, left, straight, right, hard right */
#define PU_TRAFFIC_KINDS  3      /* sedan, van, taxi */
#define PU_TRAFFIC_COLORS 4
#define PU_FLAME_FRAMES   4
#define PU_FOG_STEPS      8
#define PU_ZONE_TEX_MIPS  3

/* The race views of the cars are drawn for this width: there the player's
 * car is blitted 1:1, every pixel where the artist put it. */
#define PU_ART_REF_W      536

typedef struct {
    pu_image_t im;                       /* level 0 */
    pu_image_t mip[PU_SPRITE_MIPS - 1];  /* halvings; w == 0 past nmip */
    uint8_t    nmip;                     /* levels in all, 1.. */
    float      w_m, h_m;                 /* size in the world */
    float      anchor_x, anchor_y;       /* 0..1 of the image: the point on the ground */
    bool       sided;                    /* mirrored on the right of the road */
    /* a light on the sprite (a lamp's head, a sign): glows and reflects */
    bool       glow;
    float      glow_x, glow_y;           /* 0..1 of the image */
    uint16_t   glow_col;
    uint8_t    glow_k;                   /* strength, 0..255 */
    /* additive light drawn over it (the traffic's lamps), or px NULL */
    pu_image_t lit;
    float      lit_x, lit_y;             /* its top-left, 0..1 of the image */
} pu_sprite_t;

/* A zone's background and ground. */
typedef struct {
    uint16_t   sky[4];                   /* zenith, middle, horizon glow, haze */
    pu_image_t far, mid;                 /* wrap across; keyed */
    pu_image_t road[PU_ZONE_TEX_MIPS], ground[PU_ZONE_TEX_MIPS];
    uint8_t    nroad, nground;           /* levels; 0 = untextured */
    uint16_t  *road_pal, *ground_pal;    /* (PU_FOG_STEPS + 1) x 256, fogged */
    uint16_t   road_avg, ground_avg;     /* the textures' average, for the far rows */
} pu_zone_art_t;

typedef struct {
    pu_pack_status_t car, traffic, env, fx;
    uint16_t bad_entries;                /* entries that failed their check */
} pu_art_status_t;

#define PU_ART_BLOCKS 200

typedef struct {
    pu_sprite_t prop[PU_PROP_COUNT][PU_ART_VARIANTS];
    uint8_t     nvar[PU_PROP_COUNT];
    /* the player's car: packed (car_packed, PU_CAR_FRAMES views) or painted (3) */
    pu_sprite_t    car[PU_CAR_FRAMES];
    pu_car_frame_t carf[PU_CAR_FRAMES];
    bool           car_packed;
    /* the traffic */
    pu_sprite_t    traffic[PU_TRAFFIC_KINDS][PU_TRAFFIC_COLORS];
    uint8_t        ntcol[PU_TRAFFIC_KINDS];
    pu_car_frame_t trf[PU_TRAFFIC_KINDS][PU_TRAFFIC_COLORS];
    /* the background */
    pu_zone_art_t zone[PU_ZONE_COUNT];
    bool        zones_packed;
    pu_image_t  sky;                     /* painted fallback: far layer, opaque */
    pu_image_t  skyline;                 /* painted fallback: near layer, keyed */
    uint16_t    wall[2];                 /* barrier faces, light and dark */
    pu_image_t  wall_tex;                /* tiled along the wall, or none */
    uint16_t    fog_color;
    /* effects */
    pu_image_t  flame_nos[PU_FLAME_FRAMES], flame_turbo[PU_FLAME_FRAMES];   /* ADD565, or px NULL */
    pu_mask_t   glow, puff, streak;      /* A8: radial glow, smoke puff, road reflection */
    /* bookkeeping */
    void       *blk[PU_ART_BLOCKS];
    int         nblk;
    pu_art_status_t status;
    size_t      bytes;
} pu_art_t;

typedef struct {
    int       model;
    pu_look_t look;                      /* parts and paint; zero = stock */
    bool      textures;                  /* road and ground textures (graphics MEDIUM and up) */
    uint16_t  fog_color;
    const uint16_t *fog_mix;             /* PU_FOG_STEPS + 1 mix factors (256ths) */
} pu_art_cfg_t;

/* plat may be NULL or without files: then everything is painted by code. */
bool pu_art_load(pu_art_t *a, pu_mem_t *mem, const pu_platform_t *plat, const pu_art_cfg_t *cfg);
void pu_art_free(pu_art_t *a, pu_mem_t *mem);

/* The level of sp to draw dw pixels wide: the smallest at least as wide
 * (nearest-neighbour shrinking by more than two shimmers). */
const pu_image_t *pu_sprite_level(const pu_sprite_t *sp, int dw);

/* The painted rear view of a car (the fallback): frame 0 left, 1 straight, 2 right. */
bool pu_art_paint_car(pu_sprite_t *out, pu_mem_t *mem, int model, int frame);

/* Model names, as the packs are named: "chronos", ... */
const char *pu_art_model_name(int model);

#ifdef __cplusplus
}
#endif

#endif
