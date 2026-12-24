/*
 * Pocket Underground - one race
 *
 * Owns the track, the player's car (its effective spec and its state), the
 * traffic, the clock and the rules: countdown, laps, checkpoints, finish,
 * collisions with props, walls and traffic. Knows nothing about drawing or
 * touch: it takes a pu_race_input_t per step and reports pu_race_ev_* bits.
 * Rivals, police and the race types of Phase 4 plug in here.
 */
#ifndef PU_RACE_H
#define PU_RACE_H

#include "pu_car.h"
#include "pu_track.h"
#include "pu_util.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PU_MAX_TRAFFIC 12

typedef enum {
    PU_RACE_COUNTDOWN = 0,
    PU_RACE_RUNNING,
    PU_RACE_FINISHED,
} pu_race_phase_t;

enum {
    PU_RACE_EV_GO          = 1u << 0,
    PU_RACE_EV_LAP         = 1u << 1,
    PU_RACE_EV_BEST_LAP    = 1u << 2,
    PU_RACE_EV_CHECKPOINT  = 1u << 3,
    PU_RACE_EV_CRASH       = 1u << 4,   /* a hard hit: prop, wall, traffic */
    PU_RACE_EV_SCRAPE      = 1u << 5,   /* along a barrier */
    PU_RACE_EV_FINISH      = 1u << 6,
    PU_RACE_EV_NOS         = 1u << 7,
    PU_RACE_EV_NOS_NO_KIT  = 1u << 8,   /* double tap without a NOS kit */
    PU_RACE_EV_NOS_EMPTY   = 1u << 9,
    PU_RACE_EV_SHIFT       = 1u << 10,
    PU_RACE_EV_COUNT_TICK  = 1u << 11,  /* 3, 2, 1 */
};

typedef struct {
    float s;               /* along the track, m (unwrapped: grows lap after lap) */
    float x;               /* lateral, m */
    float v;
    float target_x;
    float w, len;          /* m */
    uint8_t kind;          /* art variant */
    uint8_t color;
    float bump_t;          /* > 0 just after being hit */
} pu_traffic_t;

typedef struct {
    float steer;           /* -1 .. 1 */
    bool  brake;
    bool  nos;             /* the double tap, this step only */
} pu_race_input_t;

typedef struct {
    int      model;
    float    condition;    /* 0..1 */
    bool     nos_kit;      /* development: fit a NOS kit to a stock car */
    bool     traffic;
    uint32_t seed;
    bool     wet;          /* rain: the tyres' wet grip */
} pu_race_cfg_t;

typedef struct {
    pu_race_cfg_t  cfg;
    pu_track_t     track;
    pu_car_spec_t  spec;           /* effective: factory + parts + condition */
    pu_car_state_t car;
    pu_figures_t   figures;

    pu_race_phase_t phase;
    float    countdown;            /* seconds left before GO */
    float    s;                    /* the player's distance, m, unwrapped */
    int      lap;                  /* 1-based; laps done = lap - 1 */
    float    race_t, lap_t, last_lap, best_lap;
    int      next_check;
    float    finish_t;             /* time since the finish */

    pu_traffic_t traffic[PU_MAX_TRAFFIC];
    int      ntraffic;

    /* the view's state lives here so the renderer stays stateless */
    float    cam_x, cam_h, bg_x, shake;
    float    steer_vis;            /* smoothed steering, for the car's frame */
    bool     brake_vis;

    bool     offroad;
    float    crash_cool;
    uint32_t collisions;
    float    impact_sum;           /* m/s of closing speed, summed: damage, Phase 8 */
    float    top_speed;
    float    nos_used_s;
    uint32_t events;               /* PU_RACE_EV_*, the caller clears them */
    pu_rng_t rng;
} pu_race_t;

/* The car a configuration gives: what the race drives and what the menus
 * preview are the same spec. */
void pu_race_spec(const pu_race_cfg_t *cfg, pu_car_spec_t *out);

bool pu_race_init(pu_race_t *r, pu_mem_t *mem, const pu_race_cfg_t *cfg);
void pu_race_free(pu_race_t *r, pu_mem_t *mem);
void pu_race_restart(pu_race_t *r);
void pu_race_step(pu_race_t *r, const pu_race_input_t *in, float dt);

/* For the HUD: laps done, the total, and how far through the lap (0..1). */
float pu_race_lap_progress(const pu_race_t *r);

#ifdef __cplusplus
}
#endif

#endif
