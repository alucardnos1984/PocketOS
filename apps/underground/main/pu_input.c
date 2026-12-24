/*
 * Pocket Underground - input (see pu_input.h for the rules)
 */
#include "pu_input.h"
#include "pu_util.h"

#include <math.h>
#include <string.h>

enum {
    ST_IDLE = 0,
    ST_FIRST,      /* race: a touch, not yet a hold or a tap */
    ST_HOLD,       /* race: a hold (braking) */
    ST_WAIT2,      /* race: a tap ended; a second press within the gap is NOS */
    ST_SECOND,     /* race: the second press of a double tap (never brakes) */
    ST_PAUSEP,     /* either: a press that started on the pause button */
    ST_MENU_DOWN,  /* menu: a press */
};

#define MENU_LONG_MS 600u

void pu_touch_cfg_default(pu_touch_cfg_t *c)
{
    c->brake_delay_ms = 60;
    c->tap_max_ms = 180;
    c->dtap_gap_ms = 280;
    c->slop_px = 14;
}

void pu_input_init(pu_input_t *in, const pu_touch_cfg_t *cfg)
{
    memset(in, 0, sizeof *in);
    if (cfg) in->cfg = *cfg;
    else pu_touch_cfg_default(&in->cfg);
    if (in->cfg.tap_max_ms < in->cfg.brake_delay_ms) in->cfg.tap_max_ms = in->cfg.brake_delay_ms;
    in->mode = PU_INPUT_MENU;
}

static void push(pu_input_t *in, pu_event_kind_t kind, int x, int y, int dy, uint32_t t)
{
    if (in->q_len >= PU_INPUT_QUEUE) {
        in->dropped++;
        return;
    }
    pu_event_t *e = &in->q[(in->q_head + in->q_len) % PU_INPUT_QUEUE];
    e->kind = (uint8_t)kind;
    e->x = (int16_t)x;
    e->y = (int16_t)y;
    e->dy = (int16_t)dy;
    e->t_ms = t;
    in->q_len++;
}

static void brake_set(pu_input_t *in, bool on, uint32_t t)
{
    if (on == in->brake) return;
    in->brake = on;
    if (on) {
        in->brake_since = t;
        push(in, PU_EV_BRAKE_ON, in->x, in->y, 0, t);
    } else {
        in->brake_ms_total += t - in->brake_since;
        push(in, PU_EV_BRAKE_OFF, in->x, in->y, 0, t);
    }
}

void pu_input_set_mode(pu_input_t *in, pu_input_mode_t mode)
{
    if (in->mode == mode) return;
    if (in->brake) brake_set(in, false, in->brake_since);
    in->mode = mode;
    in->st = ST_IDLE;
    in->dragging = false;
    in->q_len = 0;
    in->q_head = 0;
    /* a finger still down stays ignored until it lifts */
}

void pu_input_set_pause_zone(pu_input_t *in, int x, int y, int w, int h)
{
    in->pz_x = (int16_t)x;
    in->pz_y = (int16_t)y;
    in->pz_w = (int16_t)w;
    in->pz_h = (int16_t)h;
}

static bool in_pause(const pu_input_t *in, int x, int y)
{
    return in->pz_w > 0 && x >= in->pz_x && x < in->pz_x + in->pz_w &&
           y >= in->pz_y && y < in->pz_y + in->pz_h;
}

static bool moved(const pu_input_t *in)
{
    int dx = in->x - in->x0, dy = in->y - in->y0;
    int s = in->cfg.slop_px;
    return dx > s || dx < -s || dy > s || dy < -s;
}

void pu_input_update(pu_input_t *in, uint32_t t)
{
    switch (in->st) {
    case ST_FIRST:
        if (t - in->t_down >= in->cfg.brake_delay_ms) brake_set(in, true, in->t_down + in->cfg.brake_delay_ms);
        if (t - in->t_down > in->cfg.tap_max_ms) in->st = ST_HOLD;
        break;
    case ST_HOLD:
        /* a slide made it a hold before the delay had passed */
        if (!in->brake && t - in->t_down >= in->cfg.brake_delay_ms) brake_set(in, true, t);
        break;
    case ST_WAIT2:
        if (t - in->t_up > in->cfg.dtap_gap_ms) in->st = ST_IDLE;
        break;
    default:
        break;
    }
}

static void touch_race(pu_input_t *in, pu_touch_kind_t kind, int x, int y, uint32_t t)
{
    switch (kind) {
    case PU_TOUCH_DOWN:
        in->down = true;
        in->x0 = in->x = (int16_t)x;
        in->y0 = in->y = (int16_t)y;
        in->t_down = t;
        if (in_pause(in, x, y)) {
            in->st = ST_PAUSEP;        /* also cancels a pending first tap */
        } else if (in->st == ST_WAIT2 && t - in->t_up <= in->cfg.dtap_gap_ms) {
            in->st = ST_SECOND;
            in->n_nos++;
            push(in, PU_EV_NOS, x, y, 0, t);
        } else {
            in->st = ST_FIRST;
        }
        break;
    case PU_TOUCH_MOVE:
        if (!in->down) break;
        in->x = (int16_t)x;
        in->y = (int16_t)y;
        if (in->st == ST_FIRST && moved(in)) {
            /* a sliding finger is a hold: brake now if the delay has passed */
            in->st = ST_HOLD;
            if (t - in->t_down >= in->cfg.brake_delay_ms) brake_set(in, true, t);
        } else if (in->st == ST_HOLD && !in->brake && t - in->t_down >= in->cfg.brake_delay_ms) {
            brake_set(in, true, t);
        }
        break;
    case PU_TOUCH_UP:
        if (!in->down) break;
        in->down = false;
        in->x = (int16_t)x;
        in->y = (int16_t)y;
        if (in->st == ST_PAUSEP) {
            if (in_pause(in, x, y)) {
                in->n_pause++;
                push(in, PU_EV_PAUSE, x, y, 0, t);
            }
            in->st = ST_IDLE;
        } else if (in->st == ST_FIRST) {
            brake_set(in, false, t);
            if (!moved(in) && t - in->t_down <= in->cfg.tap_max_ms) {
                in->st = ST_WAIT2;
                in->t_up = t;
                in->n_taps++;
            } else {
                in->st = ST_IDLE;
            }
        } else {
            brake_set(in, false, t);
            in->st = ST_IDLE;
        }
        break;
    case PU_TOUCH_CANCEL:
    default:
        in->down = false;
        brake_set(in, false, t);
        in->st = ST_IDLE;
        break;
    }
}

static void touch_menu(pu_input_t *in, pu_touch_kind_t kind, int x, int y, uint32_t t)
{
    switch (kind) {
    case PU_TOUCH_DOWN:
        in->down = true;
        in->x0 = in->x = (int16_t)x;
        in->y0 = in->y = (int16_t)y;
        in->t_down = t;
        in->dragging = false;
        in->last_drag_y = (int16_t)y;
        if (in_pause(in, x, y)) {
            in->st = ST_PAUSEP;
        } else {
            in->st = ST_MENU_DOWN;
            push(in, PU_EV_PRESS, x, y, 0, t);
        }
        break;
    case PU_TOUCH_MOVE:
        if (!in->down) break;
        in->x = (int16_t)x;
        in->y = (int16_t)y;
        if (in->st != ST_MENU_DOWN) break;
        if (!in->dragging && moved(in)) in->dragging = true;
        if (in->dragging && y != in->last_drag_y) {
            push(in, PU_EV_DRAG, x, y, y - in->last_drag_y, t);
            in->last_drag_y = (int16_t)y;
        }
        break;
    case PU_TOUCH_UP:
        if (!in->down) break;
        in->down = false;
        in->x = (int16_t)x;
        in->y = (int16_t)y;
        if (in->st == ST_PAUSEP) {
            if (in_pause(in, x, y)) {
                in->n_pause++;
                push(in, PU_EV_PAUSE, x, y, 0, t);
            }
        } else if (in->st == ST_MENU_DOWN) {
            if (!in->dragging && !moved(in) && t - in->t_down <= MENU_LONG_MS) {
                in->n_taps++;
                push(in, PU_EV_TAP, in->x0, in->y0, 0, t);
            } else {
                push(in, PU_EV_RELEASE, x, y, 0, t);
            }
        }
        in->st = ST_IDLE;
        in->dragging = false;
        break;
    case PU_TOUCH_CANCEL:
    default:
        if (in->st == ST_MENU_DOWN) push(in, PU_EV_RELEASE, in->x, in->y, 0, t);
        in->down = false;
        in->dragging = false;
        in->st = ST_IDLE;
        break;
    }
}

void pu_input_touch(pu_input_t *in, pu_touch_kind_t kind, int x, int y, uint32_t t)
{
    pu_input_update(in, t);
    if (in->mode == PU_INPUT_RACE) touch_race(in, kind, x, y, t);
    else touch_menu(in, kind, x, y, t);
}

bool pu_input_brake(const pu_input_t *in)
{
    return in->brake;
}

bool pu_input_pop(pu_input_t *in, pu_event_t *out)
{
    if (!in->q_len) return false;
    *out = in->q[in->q_head];
    in->q_head = (uint8_t)((in->q_head + 1) % PU_INPUT_QUEUE);
    in->q_len--;
    return true;
}

/* ---- tilt ---------------------------------------------------------------- */

void pu_tilt_cfg_default(pu_tilt_cfg_t *c)
{
    c->lat_axis = 1;
    c->lat_sign = -1;
    c->full_lock_deg = 24.0f;
    c->dead_zone_deg = 2.0f;
    c->max_steer = 1.0f;
    c->smoothing = 0.45f;
}

void pu_tilt_cfg_sanitize(pu_tilt_cfg_t *c)
{
    if (c->lat_axis > 2) c->lat_axis = 1;
    c->lat_sign = c->lat_sign < 0 ? -1 : 1;
    if (!(c->full_lock_deg >= 8.0f)) c->full_lock_deg = 8.0f;     /* also catches NaN */
    if (c->full_lock_deg > 45.0f) c->full_lock_deg = 45.0f;
    if (!(c->dead_zone_deg >= 0.0f)) c->dead_zone_deg = 0.0f;
    if (c->dead_zone_deg > 10.0f) c->dead_zone_deg = 10.0f;
    if (c->dead_zone_deg > c->full_lock_deg * 0.5f) c->dead_zone_deg = c->full_lock_deg * 0.5f;
    if (!(c->max_steer >= 0.2f)) c->max_steer = 0.2f;
    if (c->max_steer > 1.0f) c->max_steer = 1.0f;
    if (!(c->smoothing >= 0.0f)) c->smoothing = 0.0f;
    if (c->smoothing > 0.9f) c->smoothing = 0.9f;
}

void pu_tilt_init(pu_tilt_t *t, const pu_tilt_cfg_t *cfg)
{
    memset(t, 0, sizeof *t);
    if (cfg) t->cfg = *cfg;
    else pu_tilt_cfg_default(&t->cfg);
    pu_tilt_cfg_sanitize(&t->cfg);
}

void pu_tilt_sample(pu_tilt_t *t, float ax, float ay, float az, float dt)
{
    float a[3] = { ax, ay, az };
    float mag2 = ax * ax + ay * ay + az * az;
    /* a shake, a bump or a broken read: keep the last angle */
    if (!(mag2 > 0.16f && mag2 < 4.0f)) {
        t->rejected++;
        return;
    }
    int l = t->cfg.lat_axis;
    float lat = a[l] * (float)t->cfg.lat_sign;
    float o1 = a[(l + 1) % 3], o2 = a[(l + 2) % 3];
    float roll = atan2f(lat, sqrtf(o1 * o1 + o2 * o2)) * 57.2957795f;
    t->roll_deg = roll;

    float rel = roll - t->zero_deg;
    float mag = fabsf(rel);
    float target;
    if (mag <= t->cfg.dead_zone_deg) {
        target = 0.0f;
    } else {
        float span = t->cfg.full_lock_deg - t->cfg.dead_zone_deg;
        float v = (mag - t->cfg.dead_zone_deg) / span;
        if (v > 1.0f) v = 1.0f;
        target = (rel < 0 ? -v : v) * t->cfg.max_steer;
    }
    if (!t->have_sample) {
        t->steer = target;
        t->have_sample = true;
        return;
    }
    if (!(dt > 0.0f)) dt = 1.0f / 60.0f;
    if (dt > 0.25f) dt = 0.25f;
    float k = 1.0f - powf(t->cfg.smoothing, dt * 60.0f);
    t->steer += (target - t->steer) * k;
}

void pu_tilt_calibrate(pu_tilt_t *t)
{
    t->zero_deg = t->roll_deg;
    t->steer = 0.0f;
}

float pu_tilt_steer(const pu_tilt_t *t)
{
    return t->steer;
}
