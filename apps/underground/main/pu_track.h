/*
 * Pocket Underground - tracks
 *
 * A track is a ring (or a strip, for sprints) of 5 m segments, as in every
 * pseudo-3D racer: each carries its curvature, its height, its width, its
 * scenery zone and the props beside it. Tracks are written as sections
 * (straights, bends, hills) with eased entries and exits, and built into
 * segments once when the race loads; nothing in the race allocates.
 *
 * Curvature is physical (1/m, positive bends right): the car's physics and
 * the renderer read the same number, so the road on screen and the push of
 * the bend are one and the same.
 */
#ifndef PU_TRACK_H
#define PU_TRACK_H

#include <stdint.h>
#include <stdbool.h>
#include "pu_util.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PU_SEG_LEN 5.0f
#define PU_TRACK_MAX_SEGS 4096

/* scenery zones: each has its palette, its props and its skyline */
typedef enum {
    PU_ZONE_DOWNTOWN = 0,   /* towers, neon, lamps */
    PU_ZONE_HARBOR,         /* containers, cranes, palms */
    PU_ZONE_HIGHWAY,        /* barriers, gantries, sodium lamps */
    PU_ZONE_COUNT
} pu_zone_t;

typedef enum {
    PU_PROP_NONE = 0,
    PU_PROP_LAMP,           /* street lamp, its arm over the road */
    PU_PROP_TOWER,          /* a building's front, lit windows */
    PU_PROP_NEON,           /* a sign on a pole */
    PU_PROP_PALM,
    PU_PROP_CONTAINER,
    PU_PROP_CRANE,
    PU_PROP_BARRIER,        /* concrete, continuous */
    PU_PROP_CHEVRON,        /* bend warning, on the outside */
    PU_PROP_GANTRY,         /* the start / finish line, spans the road */
    PU_PROP_BILLBOARD,
    PU_PROP_WAREHOUSE,      /* harbor sheds, set back from the road */
    PU_PROP_COUNT
} pu_prop_kind_t;

enum {
    PU_SEG_START      = 1u << 0,   /* the start / finish line */
    PU_SEG_CHECKPOINT = 1u << 1,
    PU_SEG_BRIDGE     = 1u << 2,   /* no props, water below: later art */
};

typedef struct {
    float    curve;        /* curvature, 1/m */
    float    y;            /* road height at the segment's start, m */
    float    half_w;       /* road half width, m */
    uint16_t prop0;        /* the segment's props: prop[prop0 .. prop0 + nprop) */
    uint8_t  nprop;
    uint8_t  flags;
    uint8_t  zone;
    uint8_t  lanes;
} pu_seg_t;

typedef struct {
    float    x;            /* centre, m from the road's centre (+ right) */
    uint8_t  kind;         /* pu_prop_kind_t */
    uint8_t  variant;
    bool     solid;        /* collides */
    uint8_t  pad;
} pu_prop_t;

/* A section of the source description. */
typedef struct {
    uint16_t enter, hold, leave;    /* segments easing in, at full curve, easing out */
    float    curve;                 /* at full: 1/m (radius = 1 / curve) */
    float    rise;                  /* height gained over the whole section, m */
    uint8_t  zone;
    uint8_t  flags;                 /* a PU_SEG_* for the section's first segment */
} pu_section_t;

typedef struct {
    char        name[24];
    pu_seg_t   *seg;
    int         nseg;
    pu_prop_t  *prop;
    int         nprop;
    float       length;             /* m */
    bool        loop;
    uint8_t     laps;
    float       half_w;
    uint8_t     lanes;
    int         checkpoints[8];
    int         ncheck;
} pu_track_t;

/* Builds the track from sections. Props are placed by the zones' rules
 * with the given seed, so the same description always gives the same
 * track. false on no memory or a bad description. */
bool pu_track_build(pu_track_t *t, pu_mem_t *mem, const char *name, const pu_section_t *sec, int nsec,
                    bool loop, int laps, float half_w, int lanes, uint32_t seed);
void pu_track_free(pu_track_t *t, pu_mem_t *mem);

/* The development test track: "Harbor Loop", a 3.6 km circuit through the
 * three zones with every kind of bend and hill. */
bool pu_track_test(pu_track_t *t, pu_mem_t *mem);

/* Where s (m) falls: the segment and how far into it, 0..1. s wraps on a loop. */
int   pu_track_seg_at(const pu_track_t *t, float s, float *frac);
float pu_track_wrap(const pu_track_t *t, float s);
/* Smooth road height and curvature at s. */
float pu_track_height(const pu_track_t *t, float s);
float pu_track_curve(const pu_track_t *t, float s);
float pu_track_slope(const pu_track_t *t, float s);

#ifdef __cplusplus
}
#endif

#endif
