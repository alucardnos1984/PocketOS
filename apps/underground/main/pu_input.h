/*
 * Pocket Underground - input: the touch gesture machine and the tilt filter
 *
 * TOUCH. One finger. In a race the screen is a single control surface:
 *
 *   hold          brake, after brake_delay_ms (default 60 ms), for as long
 *                 as the finger stays down;
 *   double tap    NOS: two short touches, the second starting within
 *                 dtap_gap_ms of the first one's release. NOS fires on the
 *                 second touch-down (no wait), and that touch never brakes;
 *   pause zone    a touch that starts on the pause button only ever pauses
 *                 (on release, inside the button), never brakes or fires NOS.
 *
 * So the most braking a double tap can cause is the first touch's length
 * minus brake_delay_ms (under 120 ms with the defaults), and a held brake
 * starts 60 ms after the finger lands. Menus use the same machine in
 * PU_INPUT_MENU mode, which reports taps (with their position, on release)
 * and vertical drags instead.
 *
 * TILT. The roll angle of the device about the axis that points into the
 * screen's depth when held as a steering wheel, from the accelerometer:
 * roll = atan2(lateral, sqrt(other1^2 + other2^2)), which does not change
 * when the device is pitched towards or away from the player. Calibration
 * stores the current roll as the centre. Then the dead zone, the
 * sensitivity (degrees for full lock), the maximum steering and a
 * time-normalised exponential smoothing. Which raw axis is "lateral" and
 * its sign are settings: the board's IMU axes are not yet verified.
 */
#ifndef PU_INPUT_H
#define PU_INPUT_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PU_TOUCH_DOWN = 0,
    PU_TOUCH_MOVE,
    PU_TOUCH_UP,
    PU_TOUCH_CANCEL,      /* the OS took the touch (gesture, screen off) */
} pu_touch_kind_t;

typedef enum {
    PU_EV_NONE = 0,
    PU_EV_TAP,            /* menu mode: a short touch, released near its start */
    PU_EV_DRAG,           /* menu mode: dy since the previous DRAG/DOWN */
    PU_EV_PRESS,          /* menu mode: the finger landed (for highlighting) */
    PU_EV_RELEASE,        /* menu mode: the finger left, after a drag or a long press */
    PU_EV_NOS,            /* race mode: a double tap */
    PU_EV_PAUSE,          /* both modes: the pause button was tapped */
    PU_EV_BRAKE_ON,       /* race mode: informational, the brake engaged */
    PU_EV_BRAKE_OFF,
} pu_event_kind_t;

typedef struct {
    uint8_t  kind;        /* pu_event_kind_t */
    int16_t  x, y;        /* logical pixels */
    int16_t  dy;          /* PU_EV_DRAG */
    uint32_t t_ms;
} pu_event_t;

typedef enum {
    PU_INPUT_MENU = 0,
    PU_INPUT_RACE,
} pu_input_mode_t;

typedef struct {
    uint16_t brake_delay_ms;   /* hold this long before the brake engages */
    uint16_t tap_max_ms;       /* a touch longer than this is not a tap */
    uint16_t dtap_gap_ms;      /* release-to-second-press window for NOS */
    uint16_t slop_px;          /* movement still counted as a tap */
} pu_touch_cfg_t;

void pu_touch_cfg_default(pu_touch_cfg_t *c);

#define PU_INPUT_QUEUE 16

typedef struct {
    pu_touch_cfg_t cfg;
    pu_input_mode_t mode;

    /* the pause button, in logical pixels; w = 0 means none */
    int16_t pz_x, pz_y, pz_w, pz_h;

    uint8_t  st;               /* internal state */
    bool     down;
    int16_t  x0, y0;           /* where the current touch started */
    int16_t  x, y;             /* where it is */
    int16_t  last_drag_y;
    bool     dragging;
    uint32_t t_down;
    uint32_t t_up;             /* the first tap's release, for NOS */
    bool     brake;

    pu_event_t q[PU_INPUT_QUEUE];
    uint8_t  q_head, q_len;
    uint32_t dropped;

    /* counters, for the tests and the developer HUD */
    uint32_t n_nos, n_pause, n_taps;
    uint32_t brake_ms_total;
    uint32_t brake_since;
} pu_input_t;

void pu_input_init(pu_input_t *in, const pu_touch_cfg_t *cfg);
void pu_input_set_mode(pu_input_t *in, pu_input_mode_t mode);   /* drops any touch in progress */
void pu_input_set_pause_zone(pu_input_t *in, int x, int y, int w, int h);

/* A raw touch from the platform, in logical pixels. */
void pu_input_touch(pu_input_t *in, pu_touch_kind_t kind, int x, int y, uint32_t t_ms);

/* Advances the timers (the brake delay, the tap window). Call before reading
 * the brake or popping events, at least once per simulation step. */
void pu_input_update(pu_input_t *in, uint32_t t_ms);

bool pu_input_brake(const pu_input_t *in);
bool pu_input_pop(pu_input_t *in, pu_event_t *out);

/* ---- tilt ---------------------------------------------------------------- */

typedef struct {
    uint8_t lat_axis;       /* 0 = x, 1 = y, 2 = z of the raw accelerometer */
    int8_t  lat_sign;       /* +1 or -1: tilting right must steer right */
    float   full_lock_deg;  /* roll for full steering (sensitivity), 8..45 */
    float   dead_zone_deg;  /* 0..10 */
    float   max_steer;      /* 0.2..1 */
    float   smoothing;      /* 0 = raw .. 0.9 = heavy, per 1/60 s */
} pu_tilt_cfg_t;

void pu_tilt_cfg_default(pu_tilt_cfg_t *c);
void pu_tilt_cfg_sanitize(pu_tilt_cfg_t *c);

typedef struct {
    pu_tilt_cfg_t cfg;
    float zero_deg;         /* the calibrated centre */
    float roll_deg;         /* the last valid raw roll */
    float steer;            /* -1 (left) .. +1 (right), smoothed */
    bool  have_sample;
    uint32_t rejected;      /* samples ignored as shocks */
} pu_tilt_t;

void  pu_tilt_init(pu_tilt_t *t, const pu_tilt_cfg_t *cfg);
/* Raw accelerometer in g, device axes; dt in seconds since the last call. */
void  pu_tilt_sample(pu_tilt_t *t, float ax, float ay, float az, float dt);
void  pu_tilt_calibrate(pu_tilt_t *t);   /* the current roll becomes the centre */
float pu_tilt_steer(const pu_tilt_t *t);

#ifdef __cplusplus
}
#endif

#endif
