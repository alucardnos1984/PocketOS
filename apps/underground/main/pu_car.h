/*
 * Pocket Underground - vehicles: specifications, modifiers and the physics
 *
 * Three layers, so that every later upgrade is data and none needs new
 * physics:
 *
 *   pu_car_spec_t   a car as it leaves the factory (one table entry per
 *                   model, later a JSON file in data/vehicles/);
 *   pu_mods_t       the sum of everything installed: each part of Phase 6
 *                   contributes multipliers and additions to named
 *                   quantities (torque per rpm band, mass, drag, downforce,
 *                   grip, brakes, gearing, boost, NOS...). Parts never touch
 *                   the physics; they only fill this struct;
 *   pu_car_build()  spec + mods + condition -> an effective pu_car_spec_t,
 *                   the only thing the physics reads.
 *
 * The same pu_car_step() drives the race, the garage's performance figures
 * (pu_car_measure: 0-100, 0-200, quarter mile, top speed, 100-0) and the
 * part previews, so a preview cannot disagree with the road.
 *
 * Units: SI (m, s, kg, N, rad) inside; km/h and hp only for display.
 * Longitudinal: engine torque through the gearbox and final drive, limited
 * by the driven wheels' traction (wheelspin), against drag, rolling
 * resistance, the slope and the brakes; automatic gearbox with a shift
 * time. Lateral: a road-relative heading; steering asks for a yaw rate,
 * the tyres (and downforce) cap the lateral acceleration (understeer past
 * the limit), power on a rear-drive car past the limit adds yaw (oversteer,
 * the start of a drift); the road's curvature turns under the car.
 */
#ifndef PU_CAR_H
#define PU_CAR_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PU_TQ_POINTS 11          /* torque at 0, 1000, ... 10000 rpm */
#define PU_MAX_GEARS 7
#define PU_CAR_VIS   1.35f       /* cars are drawn this much larger than life (arcade readability) */

typedef enum { PU_DRIVE_FWD = 0, PU_DRIVE_RWD, PU_DRIVE_AWD } pu_drive_t;

typedef struct {
    const char *id;
    const char *name;
    float   mass_kg;
    float   weight_front;            /* static share on the front axle, 0..1 */
    float   cg_height_m;             /* for load transfer */
    uint8_t drive;                   /* pu_drive_t */
    float   tq_nm[PU_TQ_POINTS];     /* full-throttle torque at k * 1000 rpm */
    float   idle_rpm, redline_rpm;   /* redline = the limiter */
    uint8_t ngears;
    float   gear[PU_MAX_GEARS];
    float   final_drive;
    float   shift_s;                 /* time without drive at each change */
    float   driveline_eff;
    float   tyre_radius_m;
    float   tyre_mu;                 /* peak friction, dry asphalt */
    float   tyre_mu_wet;
    float   cda;                     /* drag coefficient x frontal area, m^2 */
    float   crr;                     /* rolling resistance */
    float   cla;                     /* downforce coefficient x area, m^2 */
    float   brake_g;                 /* what the brakes alone can do, in g */
    float   wheelbase_m;
    float   max_steer_rad;
    float   stability;               /* heading damping when the steering is centred, 1/s */
    float   width_m, length_m;
    float   boost_bar;               /* forced induction at full boost; 0 = atmospheric */
    float   boost_lag_s;             /* time constant of the spool */
    float   boost_rpm;               /* boost builds from about this rpm */
    float   nos_kw;                  /* extra power while NOS burns; 0 = not installed */
    float   nos_capacity_s;          /* seconds of NOS in a full bottle */
    float   reliability;             /* 0..1, Phase 8 */
    float   damage_resist;           /* 0..1, Phase 8 */
    float   tuning_potential;        /* 0..1: how far the parts of Phase 6 can take it */
} pu_car_spec_t;

/* What the installed parts add up to. pu_mods_identity() is "stock". */
typedef struct {
    float torque_mul[PU_TQ_POINTS];  /* per rpm point, multiplied together */
    float rpm_add;                   /* redline */
    float mass_add_kg;
    float weight_front_add;
    float cda_add, cla_add, crr_mul;
    float mu_mul, mu_wet_mul;
    float brake_mul;
    float shift_mul;
    float final_drive_mul;
    float gear_spread;               /* 1 = stock ratios; >1 wider, <1 closer */
    float tyre_radius_add_m;
    float steer_mul, stability_add;
    float boost_bar_add, boost_lag_mul, boost_rpm_add;
    float nos_kw_add, nos_capacity_add_s;
    float reliability_add;
    int8_t drive_override;           /* -1 = keep the car's */
} pu_mods_t;

void pu_mods_identity(pu_mods_t *m);

/* The factory cars. */
typedef enum {
    PU_MODEL_CHRONOS_D88 = 0,
    PU_MODEL_KAIRO_EKR,
    PU_MODEL_MIZUNO_ROADSTER,
    PU_MODEL_SHINOBI_S13,
    PU_MODEL_TORA_GTR,
    PU_MODEL_COUNT
} pu_model_t;

const pu_car_spec_t *pu_car_factory(int model);

/* Effective spec = factory + mods, with condition 0..1 (1 = perfect)
 * taking power and grip down a little. Values are sanitised: no negative
 * mass, no zero ratios, grip and power within physical bounds. */
void pu_car_build(pu_car_spec_t *out, const pu_car_spec_t *base, const pu_mods_t *mods, float condition);

/* Peak power and the rpm it comes at, from the effective torque curve. */
float pu_car_torque_at(const pu_car_spec_t *c, float rpm);
float pu_car_peak_kw(const pu_car_spec_t *c, float *at_rpm);
float pu_car_peak_nm(const pu_car_spec_t *c, float *at_rpm);

/* ---- the moving car -------------------------------------------------------- */

typedef struct {
    float steer;       /* -1 left .. +1 right */
    bool  brake;
    bool  throttle;    /* automatic acceleration: true unless the race says otherwise */
    bool  nos;         /* a request: starts a burst if there is NOS left */
} pu_car_input_t;

/* What the road under the car is like this step. */
typedef struct {
    float kappa;       /* curvature, 1/m, positive = bends right */
    float slope;       /* rise per metre */
    float grip;        /* surface: 1 dry asphalt, ~0.75 wet, ~0.55 grass */
    float roll;        /* rolling resistance multiplier: 1 asphalt, ~4 grass */
    bool  wet;
} pu_road_t;

enum {
    PU_CAR_EV_SHIFT_UP   = 1u << 0,
    PU_CAR_EV_SHIFT_DOWN = 1u << 1,
    PU_CAR_EV_NOS_START  = 1u << 2,
    PU_CAR_EV_NOS_END    = 1u << 3,
    PU_CAR_EV_LIMITER    = 1u << 4,
};

typedef struct {
    float v;           /* speed along the heading, m/s */
    float x;           /* lateral position from the road's centre, m, + = right */
    float psi;         /* heading relative to the road, rad */
    float yaw_rate;
    float a_long;      /* last longitudinal acceleration, m/s^2 */
    float a_lat;
    float rpm;
    int   gear;        /* 1-based; 0 = neutral at a standstill */
    float shift_t;     /* > 0 while a change is in progress */
    float boost;       /* current boost, bar */
    float nos_left_s;
    float nos_t;       /* > 0 while a burst burns */
    float wheelspin;   /* 0.. how far past traction the drive is */
    float slip;        /* 0.. how far past grip the steering asks (understeer / drift) */
    float drift;       /* 0..1 oversteer state, for smoke and drift scoring */
    float odometer_m;
    uint32_t events;   /* PU_CAR_EV_*, cleared by the caller */
} pu_car_state_t;

#define PU_NOS_BURST_S 2.5f       /* one double tap burns this long, at most */

void pu_car_reset(pu_car_state_t *s, const pu_car_spec_t *c);
void pu_car_step(pu_car_state_t *s, const pu_car_spec_t *c, const pu_car_input_t *in,
                 const pu_road_t *road, float dt);

static inline float pu_kmh(float ms) { return ms * 3.6f; }

/* ---- figures (the garage, previews, tests) ---------------------------------- */

typedef struct {
    float peak_kw, peak_kw_rpm, peak_nm, peak_nm_rpm;
    float kg_per_kw;
    float t_0_100, t_0_200;      /* s; 0 = not reached within the test */
    float t_quarter, v_quarter;  /* 402 m */
    float top_kmh;
    float brake_100_m;           /* 100-0 km/h distance */
    float lat_g;                 /* steady cornering at 100 km/h */
} pu_figures_t;

void pu_car_measure(const pu_car_spec_t *c, pu_figures_t *out);

#ifdef __cplusplus
}
#endif

#endif
