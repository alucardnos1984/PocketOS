/*
 * Pocket Underground - vehicles (see pu_car.h)
 *
 * Float only: the PocketOS module table has no double arithmetic.
 */
#include "pu_car.h"
#include "pu_util.h"

#include <math.h>
#include <string.h>

#define G       9.81f
#define RHO     1.20f            /* air, kg/m^3 */
#define TWO_PI  6.2831853f
#define RPM_TO_RAD (TWO_PI / 60.0f)

/* ---- the factory cars --------------------------------------------------------
 * Fictional cars. The numbers are chosen to feel like their era and class,
 * not copied from any real model; docs/GAME_DESIGN.md has the intent. */

static const pu_car_spec_t FACTORY[PU_MODEL_COUNT] = {
    /* the spec's inspirations: a rear-engined stainless wedge of the early
     * eighties, a high-revving front-drive hatch, a light roadster, a
     * rear-drive turbo coupe, a twin-turbo grand tourer */
    [PU_MODEL_CHRONOS_D88] = {
        .id = "chronos_d88", .name = "CHRONOS D88",
        .mass_kg = 1230, .weight_front = 0.36f, .cg_height_m = 0.48f, .drive = PU_DRIVE_RWD,
        /* a 2.8 V6 behind the cabin: lazy, torquey low down, ~100 kW */
        .tq_nm = { 115, 158, 186, 198, 194, 178, 156, 126, 92, 56, 28 },
        .idle_rpm = 800, .redline_rpm = 6200,
        .ngears = 5, .gear = { 3.36f, 2.06f, 1.38f, 1.03f, 0.82f }, .final_drive = 3.44f,
        .shift_s = 0.32f, .driveline_eff = 0.85f, .tyre_radius_m = 0.320f,
        .tyre_mu = 0.96f, .tyre_mu_wet = 0.68f, .cda = 0.64f, .crr = 0.014f, .cla = 0.0f,
        .brake_g = 0.90f, .wheelbase_m = 2.41f, .max_steer_rad = 0.52f, .stability = 2.0f,
        .width_m = 1.85f, .length_m = 4.23f,
        .boost_bar = 0, .boost_lag_s = 0.6f, .boost_rpm = 3200,
        .nos_kw = 0, .nos_capacity_s = 0,
        .reliability = 0.70f, .damage_resist = 0.80f, .tuning_potential = 1.00f,
    },
    [PU_MODEL_KAIRO_EKR] = {
        .id = "kairo_ekr", .name = "KAIRO EK-R",
        .mass_kg = 1070, .weight_front = 0.62f, .cg_height_m = 0.52f, .drive = PU_DRIVE_FWD,
        /* a 1.6 with a cam change high up: ~135 kW at 8200 */
        .tq_nm = { 70, 95, 112, 125, 135, 142, 148, 158, 160, 150, 120 },
        .idle_rpm = 950, .redline_rpm = 8900,
        .ngears = 5, .gear = { 3.23f, 2.11f, 1.46f, 1.11f, 0.85f }, .final_drive = 4.40f,
        .shift_s = 0.22f, .driveline_eff = 0.88f, .tyre_radius_m = 0.290f,
        .tyre_mu = 1.04f, .tyre_mu_wet = 0.76f, .cda = 0.68f, .crr = 0.013f, .cla = 0.0f,
        .brake_g = 1.00f, .wheelbase_m = 2.62f, .max_steer_rad = 0.55f, .stability = 2.8f,
        .width_m = 1.70f, .length_m = 4.18f,
        .boost_bar = 0, .boost_lag_s = 0.5f, .boost_rpm = 4000,
        .nos_kw = 0, .nos_capacity_s = 0,
        .reliability = 0.88f, .damage_resist = 0.50f, .tuning_potential = 0.75f,
    },
    [PU_MODEL_MIZUNO_ROADSTER] = {
        .id = "mizuno_roadster", .name = "MIZUNO ROADSTER",
        .mass_kg = 950, .weight_front = 0.51f, .cg_height_m = 0.45f, .drive = PU_DRIVE_RWD,
        /* a 1.6 tuned for response: ~88 kW at 6500; the handling is the point */
        .tq_nm = { 70, 96, 112, 122, 130, 135, 134, 126, 110, 80, 50 },
        .idle_rpm = 850, .redline_rpm = 7200,
        .ngears = 5, .gear = { 3.14f, 1.89f, 1.33f, 1.00f, 0.81f }, .final_drive = 4.30f,
        .shift_s = 0.20f, .driveline_eff = 0.88f, .tyre_radius_m = 0.280f,
        .tyre_mu = 1.10f, .tyre_mu_wet = 0.80f, .cda = 0.68f, .crr = 0.013f, .cla = 0.03f,
        .brake_g = 1.05f, .wheelbase_m = 2.27f, .max_steer_rad = 0.58f, .stability = 2.2f,
        .width_m = 1.68f, .length_m = 3.97f,
        .boost_bar = 0, .boost_lag_s = 0.5f, .boost_rpm = 3500,
        .nos_kw = 0, .nos_capacity_s = 0,
        .reliability = 0.92f, .damage_resist = 0.45f, .tuning_potential = 0.60f,
    },
    [PU_MODEL_SHINOBI_S13] = {
        .id = "shinobi_s13", .name = "SHINOBI S13",
        .mass_kg = 1220, .weight_front = 0.55f, .cg_height_m = 0.50f, .drive = PU_DRIVE_RWD,
        /* a 2.0 turbo: the curve is the engine off boost; 0.55 bar on top
         * makes ~150 kW at 6400 */
        .tq_nm = { 86, 114, 135, 148, 156, 158, 152, 140, 118, 86, 56 },
        .idle_rpm = 850, .redline_rpm = 7200,
        .ngears = 5, .gear = { 3.32f, 1.90f, 1.31f, 1.00f, 0.79f }, .final_drive = 4.08f,
        .shift_s = 0.26f, .driveline_eff = 0.86f, .tyre_radius_m = 0.305f,
        .tyre_mu = 1.06f, .tyre_mu_wet = 0.76f, .cda = 0.66f, .crr = 0.013f, .cla = 0.08f,
        .brake_g = 1.00f, .wheelbase_m = 2.48f, .max_steer_rad = 0.60f, .stability = 2.0f,
        .width_m = 1.69f, .length_m = 4.52f,
        .boost_bar = 0.55f, .boost_lag_s = 0.55f, .boost_rpm = 3300,
        .nos_kw = 0, .nos_capacity_s = 0,
        .reliability = 0.80f, .damage_resist = 0.60f, .tuning_potential = 0.85f,
    },
    [PU_MODEL_TORA_GTR] = {
        .id = "tora_gtr", .name = "TORA GT-R",
        .mass_kg = 1510, .weight_front = 0.53f, .cg_height_m = 0.50f, .drive = PU_DRIVE_RWD,
        /* a 3.0 twin-turbo straight six: 0.60 bar makes ~220 kW and a lot
         * of torque in the middle */
        .tq_nm = { 120, 165, 205, 230, 245, 236, 218, 200, 175, 135, 90 },
        .idle_rpm = 750, .redline_rpm = 6800,
        .ngears = 6, .gear = { 3.83f, 2.36f, 1.69f, 1.31f, 1.00f, 0.79f }, .final_drive = 3.13f,
        .shift_s = 0.26f, .driveline_eff = 0.85f, .tyre_radius_m = 0.330f,
        .tyre_mu = 1.10f, .tyre_mu_wet = 0.80f, .cda = 0.62f, .crr = 0.013f, .cla = 0.15f,
        .brake_g = 1.10f, .wheelbase_m = 2.55f, .max_steer_rad = 0.52f, .stability = 2.4f,
        .width_m = 1.81f, .length_m = 4.52f,
        .boost_bar = 0.60f, .boost_lag_s = 0.70f, .boost_rpm = 3400,
        .nos_kw = 0, .nos_capacity_s = 0,
        .reliability = 0.90f, .damage_resist = 0.70f, .tuning_potential = 0.90f,
    },
};

const pu_car_spec_t *pu_car_factory(int model)
{
    if (model < 0 || model >= PU_MODEL_COUNT) model = PU_MODEL_CHRONOS_D88;
    return &FACTORY[model];
}

void pu_mods_identity(pu_mods_t *m)
{
    memset(m, 0, sizeof *m);
    for (int i = 0; i < PU_TQ_POINTS; i++) m->torque_mul[i] = 1.0f;
    m->crr_mul = 1.0f;
    m->mu_mul = 1.0f;
    m->mu_wet_mul = 1.0f;
    m->brake_mul = 1.0f;
    m->shift_mul = 1.0f;
    m->final_drive_mul = 1.0f;
    m->gear_spread = 1.0f;
    m->steer_mul = 1.0f;
    m->boost_lag_mul = 1.0f;
    m->drive_override = -1;
}

static float fin(float v, float lo, float hi, float dflt)
{
    if (!(v == v)) return dflt;          /* NaN */
    return PU_CLAMP(v, lo, hi);
}

void pu_car_build(pu_car_spec_t *o, const pu_car_spec_t *b, const pu_mods_t *m, float condition)
{
    pu_mods_t idm;
    if (!m) {
        pu_mods_identity(&idm);
        m = &idm;
    }
    *o = *b;
    float cond = fin(condition, 0.0f, 1.0f, 1.0f);
    /* a tired car: down to 82 % of its power and 92 % of its grip at 0 % */
    float pwr = 0.82f + 0.18f * cond;
    float grip = 0.92f + 0.08f * cond;
    for (int i = 0; i < PU_TQ_POINTS; i++)
        o->tq_nm[i] = fin(b->tq_nm[i] * fin(m->torque_mul[i], 0.2f, 4.0f, 1.0f) * pwr, 0.0f, 2000.0f, 0.0f);
    o->redline_rpm = fin(b->redline_rpm + m->rpm_add, b->idle_rpm + 2000.0f, 9900.0f, b->redline_rpm);
    o->mass_kg = fin(b->mass_kg + m->mass_add_kg, 500.0f, 3000.0f, b->mass_kg);
    o->weight_front = fin(b->weight_front + m->weight_front_add, 0.35f, 0.70f, b->weight_front);
    o->cda = fin(b->cda + m->cda_add, 0.25f, 1.50f, b->cda);
    o->cla = fin(b->cla + m->cla_add, 0.0f, 2.0f, b->cla);
    o->crr = fin(b->crr * m->crr_mul, 0.005f, 0.05f, b->crr);
    o->tyre_mu = fin(b->tyre_mu * m->mu_mul * grip, 0.4f, 1.8f, b->tyre_mu);
    o->tyre_mu_wet = fin(b->tyre_mu_wet * m->mu_wet_mul * grip, 0.3f, 1.4f, b->tyre_mu_wet);
    o->brake_g = fin(b->brake_g * m->brake_mul, 0.3f, 2.0f, b->brake_g);
    o->shift_s = fin(b->shift_s * m->shift_mul, 0.05f, 1.0f, b->shift_s);
    o->final_drive = fin(b->final_drive * m->final_drive_mul, 2.0f, 7.0f, b->final_drive);
    float spread = fin(m->gear_spread, 0.6f, 1.4f, 1.0f);
    int ng = PU_CLAMP((int)b->ngears, 1, PU_MAX_GEARS);
    o->ngears = (uint8_t)ng;
    float top = b->gear[ng - 1] > 0.3f ? b->gear[ng - 1] : 0.3f;
    for (int i = 0; i < ng; i++) {
        float r = b->gear[i] > 0.3f ? b->gear[i] : 0.3f;
        o->gear[i] = top * powf(r / top, spread);
    }
    for (int i = ng; i < PU_MAX_GEARS; i++) o->gear[i] = 0;
    o->tyre_radius_m = fin(b->tyre_radius_m + m->tyre_radius_add_m, 0.22f, 0.40f, b->tyre_radius_m);
    o->max_steer_rad = fin(b->max_steer_rad * m->steer_mul, 0.2f, 1.0f, b->max_steer_rad);
    o->stability = fin(b->stability + m->stability_add, 0.5f, 6.0f, b->stability);
    o->boost_bar = fin(b->boost_bar + m->boost_bar_add, 0.0f, 2.5f, 0.0f);
    o->boost_lag_s = fin(b->boost_lag_s * m->boost_lag_mul, 0.05f, 3.0f, 0.5f);
    o->boost_rpm = fin(b->boost_rpm + m->boost_rpm_add, 1500.0f, 8000.0f, 3500.0f);
    o->nos_kw = fin(b->nos_kw + m->nos_kw_add, 0.0f, 400.0f, 0.0f);
    o->nos_capacity_s = fin(b->nos_capacity_s + m->nos_capacity_add_s, 0.0f, 60.0f, 0.0f);
    if (o->nos_kw <= 0.0f || o->nos_capacity_s <= 0.0f) {
        o->nos_kw = 0;
        o->nos_capacity_s = 0;
    }
    o->reliability = fin(b->reliability + m->reliability_add, 0.0f, 1.0f, b->reliability);
    if (m->drive_override >= 0 && m->drive_override <= PU_DRIVE_AWD) o->drive = (uint8_t)m->drive_override;
}

/* ---- the engine ------------------------------------------------------------- */

float pu_car_torque_at(const pu_car_spec_t *c, float rpm)
{
    if (rpm < 0) rpm = 0;
    float f = rpm / 1000.0f;
    int i = (int)f;
    if (i >= PU_TQ_POINTS - 1) return c->tq_nm[PU_TQ_POINTS - 1];
    float t = f - (float)i;
    return c->tq_nm[i] + (c->tq_nm[i + 1] - c->tq_nm[i]) * t;
}

/* Boost multiplies the atmospheric torque by the absolute pressure ratio,
 * at a little under 1:1 (intercooling and back pressure). */
static float boost_mul(float bar)
{
    return 1.0f + bar * 0.92f;
}

static float full_boost_at(const pu_car_spec_t *c, float rpm)
{
    if (c->boost_bar <= 0.0f) return 0;
    float t = (rpm - (c->boost_rpm - 1200.0f)) / 1800.0f;
    t = PU_CLAMP(t, 0.0f, 1.0f);
    return c->boost_bar * t * t * (3.0f - 2.0f * t);
}

static void peak(const pu_car_spec_t *c, float *kw, float *kw_rpm, float *nm, float *nm_rpm)
{
    float bk = 0, bkr = 0, bn = 0, bnr = 0;
    for (float rpm = 1000.0f; rpm <= c->redline_rpm + 1.0f; rpm += 50.0f) {
        float tq = pu_car_torque_at(c, rpm) * boost_mul(full_boost_at(c, rpm));
        float p = tq * rpm * RPM_TO_RAD / 1000.0f;
        if (p > bk) {
            bk = p;
            bkr = rpm;
        }
        if (tq > bn) {
            bn = tq;
            bnr = rpm;
        }
    }
    if (kw) *kw = bk;
    if (kw_rpm) *kw_rpm = bkr;
    if (nm) *nm = bn;
    if (nm_rpm) *nm_rpm = bnr;
}

float pu_car_peak_kw(const pu_car_spec_t *c, float *at_rpm)
{
    float kw;
    peak(c, &kw, at_rpm, NULL, NULL);
    return kw;
}

float pu_car_peak_nm(const pu_car_spec_t *c, float *at_rpm)
{
    float nm;
    peak(c, NULL, NULL, &nm, at_rpm);
    return nm;
}

/* ---- the moving car ------------------------------------------------------------ */

void pu_car_reset(pu_car_state_t *s, const pu_car_spec_t *c)
{
    memset(s, 0, sizeof *s);
    s->rpm = c->idle_rpm;
    s->gear = 1;
    s->nos_left_s = c->nos_capacity_s;
}

static float ratio(const pu_car_spec_t *c, int gear)
{
    if (gear < 1) gear = 1;
    if (gear > c->ngears) gear = c->ngears;
    return c->gear[gear - 1] * c->final_drive;
}

static float wheel_rpm_to_engine(const pu_car_spec_t *c, float v, int gear)
{
    return v / c->tyre_radius_m * ratio(c, gear) / RPM_TO_RAD;
}

/* The gearbox: up a little before the limiter, down when the lower gear
 * would sit comfortably below it. */
static void auto_shift(pu_car_state_t *s, const pu_car_spec_t *c, bool braking)
{
    if (s->shift_t > 0) return;
    float up_at = c->redline_rpm - 250.0f;
    if (s->gear < c->ngears && s->rpm >= up_at && !braking) {
        s->gear++;
        s->shift_t = c->shift_s;
        s->events |= PU_CAR_EV_SHIFT_UP;
        return;
    }
    if (s->gear > 1) {
        float lower = wheel_rpm_to_engine(c, s->v, s->gear - 1);
        float down_at = braking ? c->redline_rpm * 0.78f : c->redline_rpm * 0.62f;
        if (lower < down_at) {
            s->gear--;
            s->shift_t = c->shift_s * 0.6f;
            s->events |= PU_CAR_EV_SHIFT_DOWN;
        }
    }
}

void pu_car_step(pu_car_state_t *s, const pu_car_spec_t *c, const pu_car_input_t *in,
                 const pu_road_t *road, float dt)
{
    if (dt <= 0.0f) return;
    if (dt > 0.05f) dt = 0.05f;
    pu_road_t flat = { 0, 0, 1, 1, false };
    if (!road) road = &flat;

    const float m = c->mass_kg;
    const float v = s->v;
    const float grip_mu = (road->wet ? c->tyre_mu_wet : c->tyre_mu) * PU_CLAMP(road->grip, 0.1f, 1.5f);
    const float down = 0.5f * RHO * c->cla * v * v;
    const bool  braking = in->brake;
    const bool  throttle = in->throttle && !braking;

    /* NOS: a request starts one burst if the bottle has some left and the
     * car has a kit. Nothing else can start it. */
    if (in->nos && s->nos_t <= 0.0f && c->nos_kw > 0.0f && s->nos_left_s > 0.05f) {
        s->nos_t = PU_NOS_BURST_S;
        s->events |= PU_CAR_EV_NOS_START;
    }
    bool nos_on = s->nos_t > 0.0f;
    if (nos_on) {
        float burn = dt;
        if (burn > s->nos_left_s) burn = s->nos_left_s;
        s->nos_left_s -= burn;
        s->nos_t -= dt;
        if (s->nos_t <= 0.0f || s->nos_left_s <= 0.0f || braking) {
            s->nos_t = 0;
            s->events |= PU_CAR_EV_NOS_END;
        }
    }

    /* ---- engine and gearbox ---- */
    auto_shift(s, c, braking);
    bool shifting = s->shift_t > 0.0f;
    if (shifting) s->shift_t -= dt;

    float wheel_rpm = wheel_rpm_to_engine(c, v, s->gear);
    float rpm = wheel_rpm;
    /* first gear from rest: the clutch slips, holding the engine up */
    float launch = c->idle_rpm + (throttle ? 2600.0f : 0.0f);
    if (s->gear == 1 && rpm < launch) rpm = launch;
    if (rpm < c->idle_rpm) rpm = c->idle_rpm;
    if (shifting && throttle) rpm = s->rpm + (rpm - s->rpm) * PU_MIN(1.0f, dt * 12.0f);   /* rev-match blip */
    bool limiter = rpm >= c->redline_rpm;
    if (rpm > c->redline_rpm + 150.0f) rpm = c->redline_rpm + 150.0f;
    s->rpm = rpm;
    if (limiter) s->events |= PU_CAR_EV_LIMITER;

    /* boost follows its target with the turbo's lag */
    float boost_target = throttle ? full_boost_at(c, rpm) : 0.0f;
    float k = dt / (c->boost_lag_s + dt);
    s->boost += (boost_target - s->boost) * (boost_target > s->boost ? k : k * 2.5f);
    if (s->boost < 0) s->boost = 0;

    float f_drive = 0;
    if (throttle && !shifting && !limiter) {
        float tq = pu_car_torque_at(c, rpm) * boost_mul(s->boost);
        if (nos_on) {
            float w = PU_MAX(rpm, 2500.0f) * RPM_TO_RAD;
            tq += c->nos_kw * 1000.0f / w;
        }
        f_drive = tq * ratio(c, s->gear) * c->driveline_eff / c->tyre_radius_m;
    }

    /* ---- traction: the driven axle's load, with transfer under acceleration ---- */
    float L = c->wheelbase_m;
    float transfer = m * s->a_long * c->cg_height_m / L;
    float fz_front = m * G * c->weight_front - transfer + down * c->weight_front;
    float fz_rear = m * G * (1.0f - c->weight_front) + transfer + down * (1.0f - c->weight_front);
    if (fz_front < 0.1f * m * G) fz_front = 0.1f * m * G;
    if (fz_rear < 0.1f * m * G) fz_rear = 0.1f * m * G;
    float fz_drive = c->drive == PU_DRIVE_FWD ? fz_front : c->drive == PU_DRIVE_RWD ? fz_rear : fz_front + fz_rear;
    float fz_all = fz_front + fz_rear;

    /* the friction circle: what cornering already uses is not there for drive */
    float lat_cap = grip_mu * fz_all / m;                          /* m/s^2 */
    float lat_use = lat_cap > 0.1f ? PU_CLAMP(fabsf(s->a_lat) / lat_cap, 0.0f, 0.98f) : 0.0f;
    float long_share = sqrtf(1.0f - lat_use * lat_use);
    float f_trac = grip_mu * fz_drive * long_share;
    s->wheelspin = 0;
    if (f_drive > f_trac) {
        s->wheelspin = (f_drive - f_trac) / (f_trac + 1.0f);
        f_drive = f_trac * (1.0f - 0.08f * PU_MIN(1.0f, s->wheelspin));      /* sliding grip is a bit lower */
    }

    /* ---- resistances ---- */
    float f_drag = 0.5f * RHO * c->cda * v * v;
    float f_roll = v > 0.05f ? c->crr * PU_CLAMP(road->roll, 0.5f, 12.0f) * (m * G + down) : 0.0f;
    float f_slope = m * G * PU_CLAMP(road->slope, -0.3f, 0.3f);
    float f_brake = 0;
    if (braking) {
        float cap = grip_mu * fz_all * long_share;
        f_brake = PU_MIN(c->brake_g * m * G, cap);
    }
    /* engine braking off the throttle */
    float f_engine = (!throttle && !shifting) ? 0.06f * m * G * PU_CLAMP(rpm / c->redline_rpm, 0.0f, 1.0f) : 0.0f;

    float f_resist = f_drag + f_roll + f_slope + f_brake + f_engine;
    float a = (f_drive - f_resist) / m;
    float nv = v + a * dt;
    if (nv < 0.0f) {
        /* resistances stop the car; they never push it backwards (on a
         * slope the brakes and the clutch hold it) */
        nv = 0.0f;
        a = -v / dt;
    }
    s->a_long = a;
    s->v = nv;

    /* ---- lateral, relative to the road ----
     * The steering asks for a lateral acceleration (arcade: the tilt is a
     * request for "this much turn", the same at any speed), capped by the
     * steering geometry at low speed and by the tyres above it. */
    float steer = PU_CLAMP(in->steer, -1.0f, 1.0f);
    float vv = PU_MAX(nv, 0.5f);
    float geo = vv * vv * tanf(c->max_steer_rad) / L;            /* what the wheels can turn */
    float want = steer * PU_MIN(geo, lat_cap * 1.15f);
    float got = PU_CLAMP(want, -lat_cap, lat_cap);
    s->slip = lat_cap > 0.1f ? PU_MAX(0.0f, (fabsf(want) - lat_cap) / lat_cap) : 0.0f;
    float yaw = got / vv;
    /* power oversteer: a rear-driven car spinning its wheels in a turn */
    float over = 0;
    if (c->drive == PU_DRIVE_RWD && s->wheelspin > 0.05f && fabsf(steer) > 0.25f)
        over = PU_MIN(1.0f, s->wheelspin) * 0.35f * (steer > 0 ? 1.0f : -1.0f);
    yaw += over;
    float drift_target = PU_MIN(1.0f, fabsf(over) * 3.0f + s->slip * 0.5f);
    s->drift += (drift_target - s->drift) * PU_MIN(1.0f, dt * 4.0f);
    if (nv < 0.3f) yaw = 0;
    s->yaw_rate = yaw;
    /* the road turns under the car; the driver's hands straighten the car
     * when the steering is centred */
    float straighten = c->stability * (1.0f - fabsf(steer));
    s->psi += (yaw - road->kappa * nv - straighten * s->psi) * dt;
    s->psi = PU_CLAMP(s->psi, -0.7f, 0.7f);
    s->x += nv * sinf(s->psi) * dt;
    s->a_lat = nv * yaw;
    s->odometer_m += nv * cosf(s->psi) * dt;
}

/* ---- figures ---------------------------------------------------------------------- */

void pu_car_measure(const pu_car_spec_t *c, pu_figures_t *o)
{
    memset(o, 0, sizeof *o);
    peak(c, &o->peak_kw, &o->peak_kw_rpm, &o->peak_nm, &o->peak_nm_rpm);
    o->kg_per_kw = o->peak_kw > 0 ? c->mass_kg / o->peak_kw : 0;

    pu_car_state_t s;
    pu_car_reset(&s, c);
    pu_car_input_t in = { 0, false, true, false };
    const float dt = 1.0f / 120.0f;
    float t = 0, top = 0, last_v = 0;
    float steady = 0;
    while (t < 120.0f) {
        pu_car_step(&s, c, &in, NULL, dt);
        t += dt;
        float kmh = pu_kmh(s.v);
        if (!o->t_0_100 && kmh >= 100.0f) o->t_0_100 = t;
        if (!o->t_0_200 && kmh >= 200.0f) o->t_0_200 = t;
        if (!o->t_quarter && s.odometer_m >= 402.3f) {
            o->t_quarter = t;
            o->v_quarter = kmh;
        }
        if (kmh > top) top = kmh;
        /* top speed: less than 0.05 km/h gained in a second */
        if (s.v - last_v < 0.05f / 3.6f / 120.0f && s.shift_t <= 0 && t > 10.0f) {
            steady += dt;
            if (steady > 1.0f) break;
        } else {
            steady = 0;
        }
        last_v = s.v;
    }
    o->top_kmh = top;

    /* 100-0 */
    pu_car_reset(&s, c);
    s.v = 100.0f / 3.6f;
    s.gear = c->ngears > 2 ? 3 : c->ngears;
    pu_car_input_t br = { 0, true, false, false };
    float d0 = s.odometer_m;
    for (int i = 0; i < 120 * 20 && s.v > 0.0f; i++) pu_car_step(&s, c, &br, NULL, dt);
    o->brake_100_m = s.odometer_m - d0;

    float v100 = 100.0f / 3.6f;
    float down = 0.5f * RHO * c->cla * v100 * v100;
    o->lat_g = c->tyre_mu * (c->mass_kg * G + down) / (c->mass_kg * G);
}
