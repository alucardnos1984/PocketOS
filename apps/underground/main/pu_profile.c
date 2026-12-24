/*
 * Pocket Underground - career and settings records (see pu_profile.h)
 */
#include "pu_profile.h"
#include "pu_util.h"

#include <string.h>

const char *pu_car_name(uint16_t model)
{
    switch (model) {
    case PU_CAR_CHRONOS_D88: return "Chronos D88";
    case PU_CAR_KAIRO_EKR: return "Kairo EK-R";
    case PU_CAR_MIZUNO_ROADSTER: return "Mizuno Roadster";
    case PU_CAR_SHINOBI_S13: return "Shinobi S13";
    case PU_CAR_TORA_GTR: return "Tora GT-R";
    default: return "?";
    }
}

void pu_career_new(pu_career_t *c, uint32_t seed)
{
    memset(c, 0, sizeof *c);
    c->seed = seed;
    c->cash = 500;
    c->rep = 0;
    c->n_cars = 1;
    c->current_car = 0;
    c->cars[0].model = PU_CAR_CHRONOS_D88;
    c->cars[0].condition = 65;
    c->cars[0].odometer_m = 0;
}

uint32_t pu_career_write(const pu_career_t *c, void *buf, uint32_t cap)
{
    pu_wbuf_t w;
    pu_wbuf_init(&w, buf, cap);
    pu_w_u32(&w, c->seed);
    pu_w_i32(&w, c->cash);
    pu_w_i32(&w, c->rep);
    pu_w_u32(&w, c->playtime_s);
    pu_w_u8(&w, c->chapter);
    pu_w_u32(&w, c->races);
    pu_w_u32(&w, c->wins);
    pu_w_u8(&w, c->current_car);
    pu_w_u8(&w, c->n_cars);
    for (int i = 0; i < c->n_cars && i < PU_MAX_CARS; i++) {
        pu_w_u16(&w, c->cars[i].model);
        pu_w_u8(&w, c->cars[i].condition);
        pu_w_u32(&w, c->cars[i].odometer_m);
    }
    return w.overflow ? 0 : w.len;
}

bool pu_career_read(pu_career_t *c, uint16_t schema, const void *buf, uint32_t len)
{
    if (schema != 1) return false;            /* newer than this game, or unknown */
    pu_career_t t;
    memset(&t, 0, sizeof t);
    pu_rbuf_t r;
    pu_rbuf_init(&r, buf, len);
    t.seed = pu_r_u32(&r);
    t.cash = pu_r_i32(&r);
    t.rep = pu_r_i32(&r);
    t.playtime_s = pu_r_u32(&r);
    t.chapter = pu_r_u8(&r);
    t.races = pu_r_u32(&r);
    t.wins = pu_r_u32(&r);
    t.current_car = pu_r_u8(&r);
    t.n_cars = pu_r_u8(&r);
    if (t.n_cars < 1 || t.n_cars > PU_MAX_CARS) return false;
    for (int i = 0; i < t.n_cars; i++) {
        t.cars[i].model = pu_r_u16(&r);
        t.cars[i].condition = pu_r_u8(&r);
        t.cars[i].odometer_m = pu_r_u32(&r);
        if (t.cars[i].model >= PU_CAR_MODEL_COUNT || t.cars[i].condition > 100) return false;
    }
    if (r.underflow || r.pos != len) return false;
    if (t.current_car >= t.n_cars) t.current_car = 0;
    /* Grandpa's car can never be lost: a career without it is invalid */
    bool chronos = false;
    for (int i = 0; i < t.n_cars; i++) chronos |= t.cars[i].model == PU_CAR_CHRONOS_D88;
    if (!chronos) return false;
    *c = t;
    return true;
}

/* floats travel as signed thousandths */
static int32_t milli(float v) { return (int32_t)(v * 1000.0f + (v < 0 ? -0.5f : 0.5f)); }
static float unmilli(int32_t v) { return (float)v / 1000.0f; }

void pu_settings_default(pu_settings_t *s, const pu_tilt_cfg_t *tilt_default)
{
    memset(s, 0, sizeof *s);
    if (tilt_default) s->tilt = *tilt_default;
    else pu_tilt_cfg_default(&s->tilt);
    pu_touch_cfg_default(&s->touch);
    s->effects = 1;
}

uint32_t pu_settings_write(const pu_settings_t *s, void *buf, uint32_t cap)
{
    pu_wbuf_t w;
    pu_wbuf_init(&w, buf, cap);
    pu_w_u8(&w, s->tilt.lat_axis);
    pu_w_u8(&w, (uint8_t)s->tilt.lat_sign);
    pu_w_i32(&w, milli(s->tilt.full_lock_deg));
    pu_w_i32(&w, milli(s->tilt.dead_zone_deg));
    pu_w_i32(&w, milli(s->tilt.max_steer));
    pu_w_i32(&w, milli(s->tilt.smoothing));
    pu_w_i32(&w, milli(s->tilt_zero_deg));
    pu_w_u8(&w, s->tilt_calibrated ? 1 : 0);
    pu_w_u16(&w, s->touch.brake_delay_ms);
    pu_w_u16(&w, s->touch.tap_max_ms);
    pu_w_u16(&w, s->touch.dtap_gap_ms);
    pu_w_u16(&w, s->touch.slop_px);
    pu_w_u8(&w, s->units_mph);
    pu_w_u8(&w, s->effects);
    pu_w_u8(&w, s->dev_overlay);
    return w.overflow ? 0 : w.len;
}

bool pu_settings_read(pu_settings_t *s, uint16_t schema, const void *buf, uint32_t len)
{
    if (schema != 1) return false;
    pu_settings_t t;
    memset(&t, 0, sizeof t);
    pu_rbuf_t r;
    pu_rbuf_init(&r, buf, len);
    t.tilt.lat_axis = pu_r_u8(&r);
    t.tilt.lat_sign = (int8_t)pu_r_u8(&r);
    t.tilt.full_lock_deg = unmilli(pu_r_i32(&r));
    t.tilt.dead_zone_deg = unmilli(pu_r_i32(&r));
    t.tilt.max_steer = unmilli(pu_r_i32(&r));
    t.tilt.smoothing = unmilli(pu_r_i32(&r));
    t.tilt_zero_deg = unmilli(pu_r_i32(&r));
    t.tilt_calibrated = pu_r_u8(&r) != 0;
    t.touch.brake_delay_ms = pu_r_u16(&r);
    t.touch.tap_max_ms = pu_r_u16(&r);
    t.touch.dtap_gap_ms = pu_r_u16(&r);
    t.touch.slop_px = pu_r_u16(&r);
    t.units_mph = pu_r_u8(&r);
    t.effects = pu_r_u8(&r);
    t.dev_overlay = pu_r_u8(&r);
    if (r.underflow || r.pos != len) return false;
    pu_tilt_cfg_sanitize(&t.tilt);
    if (t.tilt_zero_deg > 90.0f || t.tilt_zero_deg < -90.0f) {
        t.tilt_zero_deg = 0;
        t.tilt_calibrated = false;
    }
    /* touch timings out of a sane range fall back to the defaults */
    if (t.touch.brake_delay_ms > 250 || t.touch.tap_max_ms < 80 || t.touch.tap_max_ms > 400 ||
        t.touch.dtap_gap_ms < 120 || t.touch.dtap_gap_ms > 600 || t.touch.slop_px > 60)
        pu_touch_cfg_default(&t.touch);
    if (t.effects > 2) t.effects = 1;
    t.seq = s->seq;
    *s = t;
    return true;
}
