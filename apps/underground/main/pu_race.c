/*
 * Pocket Underground - one race (see pu_race.h)
 */
#include "pu_race.h"

#include <math.h>
#include <string.h>

#define COUNTDOWN_S   3.0f
#define START_S       1.0f       /* the car starts just past the line, under the gantry */
#define TRAFFIC_N     10
#define RESPAWN_BEHIND 80.0f

static float wrap_rel(const pu_race_t *r, float d)
{
    /* the shortest signed distance on a loop */
    float L = r->track.length;
    if (!r->track.loop) return d;
    d = fmodf(d, L);
    if (d > L * 0.5f) d -= L;
    if (d < -L * 0.5f) d += L;
    return d;
}

static float lane_x(const pu_race_t *r, int lane)
{
    int n = r->track.lanes;
    float lw = 2.0f * r->track.half_w / (float)n;
    return -r->track.half_w + lw * ((float)lane + 0.5f);
}

static void traffic_spawn(pu_race_t *r, pu_traffic_t *t, float s)
{
    t->s = s;
    int lane = (int)pu_rng_below(&r->rng, r->track.lanes);
    t->x = t->target_x = lane_x(r, lane);
    t->v = 12.5f + pu_rng_float(&r->rng) * 7.0f;
    t->kind = (uint8_t)pu_rng_below(&r->rng, 3);
    t->color = (uint8_t)pu_rng_below(&r->rng, 6);
    t->w = t->kind == 1 ? 1.85f : 1.70f;
    t->len = t->kind == 1 ? 4.8f : 4.2f;
    t->bump_t = 0;
}

void pu_race_restart(pu_race_t *r)
{
    pu_car_reset(&r->car, &r->spec);
    r->phase = PU_RACE_COUNTDOWN;
    r->countdown = COUNTDOWN_S;
    r->s = START_S;
    r->car.x = lane_x(r, r->track.lanes / 2);
    r->lap = 1;
    r->race_t = r->lap_t = r->last_lap = r->best_lap = 0;
    r->next_check = 0;
    r->finish_t = 0;
    r->cam_x = r->car.x;
    r->cam_h = pu_track_height(&r->track, r->s);
    r->bg_x = 0;
    r->shake = 0;
    r->steer_vis = 0;
    r->brake_vis = false;
    r->offroad = false;
    r->crash_cool = 0;
    r->collisions = 0;
    r->impact_sum = 0;
    r->top_speed = 0;
    r->nos_used_s = 0;
    r->events = 0;
    pu_rng_seed(&r->rng, r->cfg.seed, 3);
    r->ntraffic = r->cfg.traffic ? TRAFFIC_N : 0;
    float span = r->track.length - 260.0f;
    for (int i = 0; i < r->ntraffic; i++) {
        float s = START_S + 140.0f + span * (float)i / (float)r->ntraffic + pu_rng_float(&r->rng) * 40.0f;
        traffic_spawn(r, &r->traffic[i], s);
    }
}

void pu_race_spec(const pu_race_cfg_t *cfg, pu_car_spec_t *out)
{
    pu_mods_t mods;
    pu_mods_identity(&mods);
    if (cfg->nos_kit) {
        /* the development kit: what a stage-1 NOS part will add in Phase 6 */
        mods.nos_kw_add = 45.0f;
        mods.nos_capacity_add_s = 10.0f;
    }
    pu_car_build(out, pu_car_factory(cfg->model), &mods, cfg->condition);
}

bool pu_race_init(pu_race_t *r, pu_mem_t *mem, const pu_race_cfg_t *cfg)
{
    memset(r, 0, sizeof *r);
    r->cfg = *cfg;
    if (!pu_track_test(&r->track, mem)) return false;
    pu_race_spec(cfg, &r->spec);
    pu_car_measure(&r->spec, &r->figures);
    pu_race_restart(r);
    return true;
}

void pu_race_free(pu_race_t *r, pu_mem_t *mem)
{
    pu_track_free(&r->track, mem);
}

float pu_race_lap_progress(const pu_race_t *r)
{
    float L = r->track.length;
    float into = r->s - START_S - (float)(r->lap - 1) * L;
    return PU_CLAMP(into / L, 0.0f, 1.0f);
}

/* ---- collisions ----------------------------------------------------------------- */

static float prop_half_w(int kind)
{
    switch (kind) {
    case PU_PROP_LAMP: return 0.25f;
    case PU_PROP_NEON: return 0.30f;
    case PU_PROP_PALM: return 0.40f;
    case PU_PROP_CHEVRON: return 0.45f;
    default: return 0.5f;
    }
}

static void crash(pu_race_t *r, float keep, float push_dir)
{
    float v0 = r->car.v;
    r->car.v *= keep;
    r->car.psi = 0.25f * push_dir;
    r->car.yaw_rate = 0;
    r->car.nos_t = 0;
    r->impact_sum += v0 - r->car.v;
    r->collisions++;
    r->crash_cool = 0.6f;
    r->shake = PU_MIN(1.0f, 0.25f + v0 / 40.0f);
    r->events |= PU_RACE_EV_CRASH;
}

static void collide_props(pu_race_t *r, float dt)
{
    const pu_track_t *t = &r->track;
    pu_car_state_t *c = &r->car;
    float hw = r->spec.width_m * 0.5f;
    float half_len = r->spec.length_m * 0.5f;
    float sw = pu_track_wrap(t, r->s);
    int i0 = pu_track_seg_at(t, sw, NULL);
    for (int k = -1; k <= 1; k++) {
        int i = i0 + k;
        if (t->loop) i = (i + t->nseg) % t->nseg;
        else if (i < 0 || i >= t->nseg) continue;
        const pu_seg_t *sg = &t->seg[i];
        float ds = wrap_rel(r, (float)i * PU_SEG_LEN - sw);
        for (int p = 0; p < sg->nprop; p++) {
            const pu_prop_t *pr = &t->prop[sg->prop0 + p];
            if (!pr->solid) continue;
            if (pr->kind == PU_PROP_BARRIER) {
                /* a wall along the segment: keep the car inside it */
                if (k != 0) continue;
                float inner = pr->x > 0 ? pr->x - 0.3f : pr->x + 0.3f;
                bool right = pr->x > 0;
                if ((right && c->x + hw > inner) || (!right && c->x - hw < inner)) {
                    c->x = right ? inner - hw : inner + hw;
                    float into = right ? c->psi : -c->psi;
                    if (into > 0.08f && r->crash_cool <= 0) {
                        crash(r, 0.75f, right ? -1.0f : 1.0f);
                    } else {
                        c->psi = right ? PU_MIN(c->psi, 0.0f) * 0.5f : PU_MAX(c->psi, 0.0f) * 0.5f;
                        c->v *= 1.0f - 0.6f * dt;
                        r->events |= PU_RACE_EV_SCRAPE;
                    }
                }
                continue;
            }
            if (fabsf(ds) > half_len + 0.3f) continue;
            float reach = hw + prop_half_w(pr->kind);
            float dx = c->x - pr->x;
            if (fabsf(dx) >= reach) continue;
            if (r->crash_cool > 0) {
                c->x = pr->x + (dx >= 0 ? reach : -reach);
                continue;
            }
            float dir = dx >= 0 ? 1.0f : -1.0f;
            crash(r, 0.30f, dir);
            c->x = pr->x + dir * reach;
        }
    }
    /* beyond the scenery: the edge of the world */
    float edge = t->half_w + 9.0f;
    if (fabsf(c->x) > edge) {
        float dir = c->x > 0 ? -1.0f : 1.0f;
        c->x = -dir * edge;
        if (r->crash_cool <= 0) crash(r, 0.5f, dir);
    }
}

static void collide_traffic(pu_race_t *r)
{
    pu_car_state_t *c = &r->car;
    for (int i = 0; i < r->ntraffic; i++) {
        pu_traffic_t *t = &r->traffic[i];
        float rel = wrap_rel(r, t->s - r->s);
        float reach_s = (r->spec.length_m + t->len) * 0.5f;
        float reach_x = (r->spec.width_m + t->w) * 0.5f * 0.92f;
        float dx = c->x - t->x;
        if (fabsf(rel) >= reach_s || fabsf(dx) >= reach_x) continue;
        float over_s = reach_s - fabsf(rel);
        float over_x = reach_x - fabsf(dx);
        if (over_x < over_s * 0.5f) {
            /* side by side: a swipe pushes the cars apart */
            float dir = dx >= 0 ? 1.0f : -1.0f;
            c->x += dir * over_x;
            t->x -= dir * over_x * 0.5f;
            t->target_x = t->x;
            c->v *= 0.94f;
            c->psi = 0.12f * dir;
            if (r->crash_cool <= 0) {
                r->events |= PU_RACE_EV_SCRAPE;
                r->impact_sum += 1.0f;
            }
            continue;
        }
        float closing = rel > 0 ? c->v - t->v : t->v - c->v;
        if (rel > 0) {
            /* into its back */
            r->s = t->s - reach_s - 0.05f;
            if (closing > 0) {
                t->v += closing * 0.35f;
                c->v = PU_MAX(0.0f, t->v - closing * 0.25f);
            }
        } else {
            /* it ran into us (we braked in front of it) */
            t->s = r->s - reach_s - 0.05f;
            if (closing > 0) {
                c->v += closing * 0.3f;
                t->v = PU_MAX(2.0f, t->v - closing * 0.6f);
            }
        }
        t->bump_t = 1.0f;
        if (r->crash_cool <= 0 && closing > 2.5f) {
            float v0 = c->v;
            crash(r, 1.0f, dx >= 0 ? 1.0f : -1.0f);
            r->impact_sum += closing - (v0 - c->v);
        }
    }
}

/* ---- traffic -------------------------------------------------------------------- */

static void traffic_step(pu_race_t *r, float dt)
{
    for (int i = 0; i < r->ntraffic; i++) {
        pu_traffic_t *t = &r->traffic[i];
        /* keep a distance from the car ahead in the lane */
        float want_v = 12.5f + (float)(t->color % 4) * 2.0f + (float)t->kind;
        for (int j = 0; j < r->ntraffic; j++) {
            if (j == i) continue;
            const pu_traffic_t *o = &r->traffic[j];
            float d = wrap_rel(r, o->s - t->s);
            if (d > 0 && d < 14.0f && fabsf(o->x - t->x) < 2.0f && o->v < want_v) want_v = o->v;
        }
        t->v += PU_CLAMP(want_v - t->v, -4.0f * dt, 2.0f * dt);
        t->s += t->v * dt;
        float dx = t->target_x - t->x;
        float step = 1.4f * dt;
        t->x += PU_CLAMP(dx, -step, step);
        if (t->bump_t > 0) t->bump_t -= dt;
        /* now and then a lane change */
        if (pu_rng_below(&r->rng, 1000) < 2) {
            int lane = (int)pu_rng_below(&r->rng, r->track.lanes);
            t->target_x = lane_x(r, lane);
        }
        /* left behind: it comes back far ahead, out of sight in the haze */
        float rel = wrap_rel(r, t->s - r->s);
        if (rel < -RESPAWN_BEHIND) traffic_spawn(r, t, r->s + 650.0f + pu_rng_float(&r->rng) * 350.0f);
    }
}

/* ---- the step ------------------------------------------------------------------- */

void pu_race_step(pu_race_t *r, const pu_race_input_t *in, float dt)
{
    pu_track_t *t = &r->track;
    pu_car_state_t *c = &r->car;
    pu_car_input_t ci = { 0, false, false, false };

    if (r->phase == PU_RACE_COUNTDOWN) {
        float before = r->countdown;
        r->countdown -= dt;
        if ((int)ceilf(before) != (int)ceilf(r->countdown) && r->countdown > 0) r->events |= PU_RACE_EV_COUNT_TICK;
        /* revving on the line */
        c->rpm = r->spec.idle_rpm + (r->spec.redline_rpm * 0.45f - r->spec.idle_rpm) *
                                    (0.5f + 0.5f * sinf(r->countdown * 9.0f));
        if (r->countdown <= 0) {
            r->countdown = 0;
            r->phase = PU_RACE_RUNNING;
            r->events |= PU_RACE_EV_GO;
        }
        traffic_step(r, dt);
        r->steer_vis += (in->steer - r->steer_vis) * PU_MIN(1.0f, dt * 8.0f);
        return;
    }

    if (r->phase == PU_RACE_RUNNING) {
        ci.steer = in->steer;
        ci.brake = in->brake;
        ci.throttle = true;             /* automatic acceleration */
        if (in->nos) {
            if (r->spec.nos_kw <= 0.0f) r->events |= PU_RACE_EV_NOS_NO_KIT;
            else if (c->nos_left_s <= 0.05f) r->events |= PU_RACE_EV_NOS_EMPTY;
            else if (c->nos_t <= 0.0f) ci.nos = true;
        }
        r->race_t += dt;
        r->lap_t += dt;
    } else {
        /* after the line: coast, then stop, wheel straight */
        r->finish_t += dt;
        ci.steer = PU_CLAMP(-c->x * 0.15f - c->psi * 2.0f, -0.5f, 0.5f);
        ci.brake = r->finish_t > 1.2f && c->v > 3.0f;
    }

    pu_road_t road;
    float sw = pu_track_wrap(t, r->s);
    road.kappa = pu_track_curve(t, sw);
    road.slope = pu_track_slope(t, sw);
    road.wet = r->cfg.wet;
    float hw = r->spec.width_m * 0.5f;
    r->offroad = fabsf(c->x) > t->half_w + hw * 0.4f;
    road.grip = r->offroad ? 0.62f : 1.0f;
    road.roll = r->offroad ? 5.0f : 1.0f;

    float odo0 = c->odometer_m;
    float nos0 = c->nos_left_s;
    c->events = 0;
    pu_car_step(c, &r->spec, &ci, &road, dt);
    if (c->events & PU_CAR_EV_NOS_START) r->events |= PU_RACE_EV_NOS;
    if (c->events & (PU_CAR_EV_SHIFT_UP | PU_CAR_EV_SHIFT_DOWN)) r->events |= PU_RACE_EV_SHIFT;
    r->nos_used_s += nos0 - c->nos_left_s;
    r->s += c->odometer_m - odo0;
    if (r->crash_cool > 0) r->crash_cool -= dt;

    traffic_step(r, dt);
    collide_props(r, dt);
    collide_traffic(r);
    if (pu_kmh(c->v) > r->top_speed) r->top_speed = pu_kmh(c->v);

    /* laps and checkpoints */
    if (r->phase == PU_RACE_RUNNING) {
        float L = t->length;
        int done = (int)floorf((r->s - START_S) / L);
        if (done >= r->lap) {
            r->last_lap = r->lap_t;
            if (r->best_lap <= 0 || r->lap_t < r->best_lap) {
                if (r->best_lap > 0) r->events |= PU_RACE_EV_BEST_LAP;
                r->best_lap = r->lap_t;
            }
            r->lap_t = 0;
            r->next_check = 0;
            if (done >= t->laps) {
                r->phase = PU_RACE_FINISHED;
                c->nos_t = 0;
                r->events |= PU_RACE_EV_FINISH;
            } else {
                r->lap = done + 1;
                r->events |= PU_RACE_EV_LAP;
            }
        }
        if (r->phase == PU_RACE_RUNNING && r->next_check < t->ncheck) {
            float into = r->s - START_S - (float)(r->lap - 1) * L;
            if (into >= (float)t->checkpoints[r->next_check] * PU_SEG_LEN) {
                r->next_check++;
                r->events |= PU_RACE_EV_CHECKPOINT;
            }
        }
    }

    /* the view */
    float k = PU_MIN(1.0f, dt * 5.0f);
    r->cam_x += (c->x * 0.82f - r->cam_x) * k;
    r->cam_h += (pu_track_height(t, pu_track_wrap(t, r->s)) - r->cam_h) * PU_MIN(1.0f, dt * 8.0f);
    r->bg_x += road.kappa * (c->odometer_m - odo0);
    r->steer_vis += (ci.steer - r->steer_vis) * PU_MIN(1.0f, dt * 8.0f);
    r->brake_vis = ci.brake;
    if (r->shake > 0) r->shake = PU_MAX(0.0f, r->shake - dt * 2.0f);
}
