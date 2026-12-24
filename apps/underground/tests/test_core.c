/*
 * Pocket Underground - unit tests of the portable core (host build)
 *
 * Run: tests/run_tests.sh (gcc with AddressSanitizer and UBSan, in WSL or
 * Linux). Every test starts from an empty folder standing in for the card.
 */
#include "pu_car.h"
#include "pu_game.h"
#include "pu_hud.h"
#include "pu_race.h"
#include "pu_render.h"
#include "pu_track.h"
#include "pu_host.h"

/* the packed art, as tools/pack_assets.py leaves it (the tests run in tests/) */
#define CARD_ROOT "../card/games/pocket_underground"
#include "pu_input.h"
#include "pu_json.h"
#include "pu_profile.h"
#include "pu_save.h"
#include "pu_util.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks, g_fail;
static const char *g_test;

#define CHECK(c)                                                                   \
    do {                                                                           \
        g_checks++;                                                                \
        if (!(c)) {                                                                \
            g_fail++;                                                              \
            fprintf(stderr, "FAIL %s: %s:%d: %s\n", g_test, __FILE__, __LINE__, #c); \
        }                                                                          \
    } while (0)

#define CARD "out/card"

static float fabs_(float v) { return v < 0 ? -v : v; }

/* ---- util ---------------------------------------------------------------- */

static void test_rng(void)
{
    g_test = "rng";
    pu_rng_t a, b, c;
    pu_rng_seed(&a, 42, 54);
    pu_rng_seed(&b, 42, 54);
    pu_rng_seed(&c, 42, 55);
    int same = 0, diff = 0;
    for (int i = 0; i < 1000; i++) {
        uint32_t x = pu_rng_next(&a), y = pu_rng_next(&b), z = pu_rng_next(&c);
        same += x == y;
        diff += x != z;
    }
    CHECK(same == 1000);
    CHECK(diff > 990);
    /* PCG32's published first output for seed 42, stream 54 */
    pu_rng_seed(&a, 42, 54);
    CHECK(pu_rng_next(&a) == 0xa15c02b7u);
    int hist[6] = { 0 };
    bool in_range = true;
    for (int i = 0; i < 60000; i++) {
        int32_t v = pu_rng_range(&a, -2, 3);
        if (v < -2 || v > 3) in_range = false;
        else hist[v + 2]++;
    }
    CHECK(in_range);
    for (int i = 0; i < 6; i++) CHECK(hist[i] > 9000 && hist[i] < 11000);
    float f = 0;
    bool f_ok = true;
    for (int i = 0; i < 10000; i++) {
        f = pu_rng_float(&a);
        if (f < 0.0f || f >= 1.0f) f_ok = false;
    }
    CHECK(f_ok);
    CHECK(pu_rng_below(&a, 0) == 0 && pu_rng_below(&a, 1) == 0);
    CHECK(pu_hash32(1, 2) != pu_hash32(2, 1));
}

static void test_crc_and_buffers(void)
{
    g_test = "crc+buffers";
    CHECK(pu_crc32(0, "123456789", 9) == 0xCBF43926u);
    CHECK(pu_crc32(pu_crc32(0, "1234", 4), "56789", 5) == 0xCBF43926u);

    uint8_t buf[32];
    pu_wbuf_t w;
    pu_wbuf_init(&w, buf, sizeof buf);
    pu_w_u8(&w, 7);
    pu_w_u16(&w, 0xBEEF);
    pu_w_u32(&w, 0xDEADBEEFu);
    pu_w_i32(&w, -12345);
    pu_w_str(&w, "D88");
    CHECK(!w.overflow && w.len == 1 + 2 + 4 + 4 + 4);
    CHECK(buf[1] == 0xEF && buf[2] == 0xBE);   /* little-endian */
    pu_rbuf_t r;
    pu_rbuf_init(&r, buf, w.len);
    CHECK(pu_r_u8(&r) == 7);
    CHECK(pu_r_u16(&r) == 0xBEEF);
    CHECK(pu_r_u32(&r) == 0xDEADBEEFu);
    CHECK(pu_r_i32(&r) == -12345);
    char s[8];
    pu_r_str(&r, s, sizeof s);
    CHECK(!strcmp(s, "D88"));
    CHECK(!r.underflow && r.pos == r.len);
    (void)pu_r_u8(&r);
    CHECK(r.underflow);

    pu_wbuf_init(&w, buf, 3);
    pu_w_u32(&w, 1);
    CHECK(w.overflow);

    /* a string longer than the destination is cut and skipped cleanly */
    pu_wbuf_init(&w, buf, sizeof buf);
    pu_w_str(&w, "CHRONOS-D88");
    pu_w_u8(&w, 99);
    pu_rbuf_init(&r, buf, w.len);
    char small[4];
    pu_r_str(&r, small, sizeof small);
    CHECK(!strcmp(small, "CHR"));
    CHECK(pu_r_u8(&r) == 99 && !r.underflow);
}

/* ---- JSON ---------------------------------------------------------------- */

static void test_json(void)
{
    g_test = "json";
    pu_json_tok_t tok[64];
    pu_json_t d;
    const char *src =
        "{\n"
        "  \"name\": \"Chronos D88\",\n"
        "  \"price\": 0, \"weight_kg\": 1230.5,\n"
        "  \"tags\": [\"rwd\", \"grandpa\", {\"x\": -2e1}],\n"
        "  \"sellable\": false, \"badge\": null,\n"
        "  \"quote\": \"caf\\u00e9 \\\"88\\\"\\n\",\n"
        "  \"stats\": {\"hp\": 130, \"torque\": 180}\n"
        "}";
    int n = pu_json_parse(&d, src, strlen(src), tok, 64);
    CHECK(n > 0);
    char str[32];
    CHECK(pu_json_get_str(&d, 0, "name", str, sizeof str) && !strcmp(str, "Chronos D88"));
    CHECK(pu_json_get_int(&d, 0, "price", -1) == 0);
    CHECK(fabs_(pu_json_get_num(&d, 0, "weight_kg", 0) - 1230.5f) < 0.01f);
    CHECK(pu_json_get_int(&d, 0, "weight_kg", 0) == 1230);
    CHECK(pu_json_get_bool(&d, 0, "sellable", true) == false);
    CHECK(pu_json_is(&d, pu_json_get(&d, 0, "badge"), PU_JSON_NULL));
    int tags = pu_json_get(&d, 0, "tags");
    CHECK(d.tok[tags].children == 3);
    CHECK(pu_json_streq(&d, pu_json_at(&d, tags, 1), "grandpa"));
    int third = pu_json_at(&d, tags, 2);
    CHECK(fabs_(pu_json_get_num(&d, third, "x", 0) + 20.0f) < 0.001f);
    CHECK(pu_json_at(&d, tags, 3) == -1);
    int stats = pu_json_get(&d, 0, "stats");
    CHECK(pu_json_get_int(&d, stats, "torque", 0) == 180);
    CHECK(pu_json_get(&d, 0, "missing") == -1);
    CHECK(pu_json_get_int(&d, 0, "missing", 77) == 77);
    CHECK(pu_json_get_str(&d, 0, "quote", str, sizeof str) && !strcmp(str, "caf\xc3\xa9 \"88\"\n"));
    CHECK(!pu_json_get_str(&d, 0, "name", str, 5) && !strcmp(str, "Chro"));

    /* errors carry a line */
    const char *bad = "{\n \"a\": 1,\n}";
    CHECK(pu_json_parse(&d, bad, strlen(bad), tok, 64) < 0 && d.err_line == 3);   /* at the "}" */
    const char *bad2 = "[1, 2";
    CHECK(pu_json_parse(&d, bad2, strlen(bad2), tok, 64) < 0);
    const char *bad3 = "{\"a\": 01}";
    CHECK(pu_json_parse(&d, bad3, strlen(bad3), tok, 64) < 0);
    const char *bad4 = "{\"a\": tru}";
    CHECK(pu_json_parse(&d, bad4, strlen(bad4), tok, 64) < 0);
    const char *bad5 = "{} x";
    CHECK(pu_json_parse(&d, bad5, strlen(bad5), tok, 64) < 0);
    /* not enough tokens is an error, not an overflow */
    CHECK(pu_json_parse(&d, src, strlen(src), tok, 4) < 0);
    /* deep nesting is refused */
    char deep[200];
    memset(deep, '[', 100);
    memset(deep + 100, ']', 100);
    CHECK(pu_json_parse(&d, deep, 200, tok, 64) < 0);
    /* a byte order mark is fine */
    const char *bom = "\xEF\xBB\xBF{\"k\": true}";
    CHECK(pu_json_parse(&d, bom, strlen(bom), tok, 64) == 3 && pu_json_get_bool(&d, 0, "k", false));
}

/* ---- touch --------------------------------------------------------------- */

typedef struct {
    int nos, pause, tap, brake_on, brake_off, drag, release;
    int last_tap_x, last_tap_y, drag_sum;
} counts_t;

static void drain(pu_input_t *in, counts_t *c)
{
    pu_event_t e;
    while (pu_input_pop(in, &e)) {
        switch (e.kind) {
        case PU_EV_NOS: c->nos++; break;
        case PU_EV_PAUSE: c->pause++; break;
        case PU_EV_TAP: c->tap++; c->last_tap_x = e.x; c->last_tap_y = e.y; break;
        case PU_EV_BRAKE_ON: c->brake_on++; break;
        case PU_EV_BRAKE_OFF: c->brake_off++; break;
        case PU_EV_DRAG: c->drag++; c->drag_sum += e.dy; break;
        case PU_EV_RELEASE: c->release++; break;
        default: break;
        }
    }
}

/* steps time in 5 ms ticks like a 200 Hz loop would, updating the machine */
static void run(pu_input_t *in, uint32_t *t, uint32_t ms)
{
    for (uint32_t e = 0; e < ms; e += 5) {
        *t += 5;
        pu_input_update(in, *t);
    }
}

static void race_input(pu_input_t *in)
{
    pu_input_init(in, NULL);
    pu_input_set_mode(in, PU_INPUT_RACE);
    pu_input_set_pause_zone(in, 490, 4, 40, 40);
}

static void test_touch_race(void)
{
    g_test = "touch race";
    pu_input_t in;
    counts_t c;
    uint32_t t = 1000;

    /* a hold brakes after the delay and for as long as it lasts */
    race_input(&in);
    memset(&c, 0, sizeof c);
    pu_input_touch(&in, PU_TOUCH_DOWN, 200, 150, t);
    run(&in, &t, 40);
    CHECK(!pu_input_brake(&in));
    run(&in, &t, 30);
    CHECK(pu_input_brake(&in));
    run(&in, &t, 1000);
    CHECK(pu_input_brake(&in));
    pu_input_touch(&in, PU_TOUCH_UP, 200, 150, t);
    CHECK(!pu_input_brake(&in));
    drain(&in, &c);
    CHECK(c.brake_on == 1 && c.brake_off == 1 && c.nos == 0 && c.pause == 0);
    CHECK(in.brake_ms_total >= 1000 && in.brake_ms_total <= 1015);

    /* a double tap fires NOS once, at the second press, and barely brakes */
    race_input(&in);
    memset(&c, 0, sizeof c);
    t += 1000;
    pu_input_touch(&in, PU_TOUCH_DOWN, 250, 120, t);
    run(&in, &t, 90);
    pu_input_touch(&in, PU_TOUCH_UP, 252, 121, t);
    run(&in, &t, 120);
    pu_input_touch(&in, PU_TOUCH_DOWN, 260, 125, t);
    drain(&in, &c);
    CHECK(c.nos == 1);
    run(&in, &t, 90);
    CHECK(!pu_input_brake(&in));
    pu_input_touch(&in, PU_TOUCH_UP, 260, 125, t);
    drain(&in, &c);
    CHECK(c.nos == 1 && c.pause == 0);
    CHECK(in.brake_ms_total <= 90 - 60 + 5);

    /* the second press of a double tap never brakes, even held */
    race_input(&in);
    memset(&c, 0, sizeof c);
    t += 1000;
    pu_input_touch(&in, PU_TOUCH_DOWN, 250, 120, t);
    run(&in, &t, 50);
    pu_input_touch(&in, PU_TOUCH_UP, 250, 120, t);
    run(&in, &t, 100);
    pu_input_touch(&in, PU_TOUCH_DOWN, 250, 120, t);
    run(&in, &t, 1500);
    CHECK(!pu_input_brake(&in));
    pu_input_touch(&in, PU_TOUCH_UP, 250, 120, t);
    drain(&in, &c);
    CHECK(c.nos == 1 && c.brake_on == 0);

    /* two taps too far apart are not NOS */
    race_input(&in);
    memset(&c, 0, sizeof c);
    t += 1000;
    pu_input_touch(&in, PU_TOUCH_DOWN, 250, 120, t);
    run(&in, &t, 60);
    pu_input_touch(&in, PU_TOUCH_UP, 250, 120, t);
    run(&in, &t, 400);
    pu_input_touch(&in, PU_TOUCH_DOWN, 250, 120, t);
    run(&in, &t, 60);
    pu_input_touch(&in, PU_TOUCH_UP, 250, 120, t);
    drain(&in, &c);
    CHECK(c.nos == 0);

    /* a long first touch then a tap is a brake and a tap, not NOS */
    race_input(&in);
    memset(&c, 0, sizeof c);
    t += 1000;
    pu_input_touch(&in, PU_TOUCH_DOWN, 250, 120, t);
    run(&in, &t, 400);
    pu_input_touch(&in, PU_TOUCH_UP, 250, 120, t);
    run(&in, &t, 100);
    pu_input_touch(&in, PU_TOUCH_DOWN, 250, 120, t);
    run(&in, &t, 60);
    pu_input_touch(&in, PU_TOUCH_UP, 250, 120, t);
    drain(&in, &c);
    CHECK(c.nos == 0 && c.brake_on >= 1);

    /* the pause button pauses only: no brake, no NOS */
    race_input(&in);
    memset(&c, 0, sizeof c);
    t += 1000;
    pu_input_touch(&in, PU_TOUCH_DOWN, 500, 20, t);
    run(&in, &t, 400);
    CHECK(!pu_input_brake(&in));
    pu_input_touch(&in, PU_TOUCH_UP, 505, 22, t);
    drain(&in, &c);
    CHECK(c.pause == 1 && c.nos == 0 && c.brake_on == 0);

    /* a tap, then the pause button within the window: pause, not NOS */
    race_input(&in);
    memset(&c, 0, sizeof c);
    t += 1000;
    pu_input_touch(&in, PU_TOUCH_DOWN, 250, 120, t);
    run(&in, &t, 50);
    pu_input_touch(&in, PU_TOUCH_UP, 250, 120, t);
    run(&in, &t, 80);
    pu_input_touch(&in, PU_TOUCH_DOWN, 500, 20, t);
    run(&in, &t, 50);
    pu_input_touch(&in, PU_TOUCH_UP, 500, 20, t);
    drain(&in, &c);
    CHECK(c.pause == 1 && c.nos == 0);

    /* sliding off the pause button cancels it */
    race_input(&in);
    memset(&c, 0, sizeof c);
    t += 1000;
    pu_input_touch(&in, PU_TOUCH_DOWN, 500, 20, t);
    pu_input_touch(&in, PU_TOUCH_MOVE, 300, 120, t + 50);
    pu_input_touch(&in, PU_TOUCH_UP, 300, 120, t + 100);
    t += 100;
    drain(&in, &c);
    CHECK(c.pause == 0 && c.brake_on == 0);

    /* a quick slide is a hold (brakes), never a tap */
    race_input(&in);
    memset(&c, 0, sizeof c);
    t += 1000;
    pu_input_touch(&in, PU_TOUCH_DOWN, 200, 120, t);
    run(&in, &t, 20);
    pu_input_touch(&in, PU_TOUCH_MOVE, 260, 120, t);
    run(&in, &t, 60);
    CHECK(pu_input_brake(&in));
    pu_input_touch(&in, PU_TOUCH_UP, 260, 120, t);
    run(&in, &t, 50);
    pu_input_touch(&in, PU_TOUCH_DOWN, 260, 120, t);
    drain(&in, &c);
    CHECK(c.nos == 0);
    pu_input_touch(&in, PU_TOUCH_UP, 260, 120, t + 10);

    /* the OS taking the touch releases the brake */
    race_input(&in);
    t += 1000;
    pu_input_touch(&in, PU_TOUCH_DOWN, 200, 120, t);
    run(&in, &t, 200);
    CHECK(pu_input_brake(&in));
    pu_input_touch(&in, PU_TOUCH_CANCEL, 0, 0, t);
    CHECK(!pu_input_brake(&in));

    /* switching to the menu mid-hold drops the brake */
    race_input(&in);
    t += 1000;
    pu_input_touch(&in, PU_TOUCH_DOWN, 200, 120, t);
    run(&in, &t, 200);
    pu_input_set_mode(&in, PU_INPUT_MENU);
    CHECK(!pu_input_brake(&in));
}

static void test_touch_menu(void)
{
    g_test = "touch menu";
    pu_input_t in;
    counts_t c;
    uint32_t t = 5000;
    pu_input_init(&in, NULL);
    memset(&c, 0, sizeof c);
    pu_input_touch(&in, PU_TOUCH_DOWN, 100, 80, t);
    pu_input_touch(&in, PU_TOUCH_MOVE, 104, 83, t + 40);
    pu_input_touch(&in, PU_TOUCH_UP, 104, 83, t + 120);
    drain(&in, &c);
    CHECK(c.tap == 1 && c.last_tap_x == 100 && c.last_tap_y == 80);

    memset(&c, 0, sizeof c);
    pu_input_touch(&in, PU_TOUCH_DOWN, 100, 80, t);
    for (int i = 1; i <= 10; i++) pu_input_touch(&in, PU_TOUCH_MOVE, 100, 80 + i * 6, t + (uint32_t)i * 16);
    pu_input_touch(&in, PU_TOUCH_UP, 100, 140, t + 200);
    drain(&in, &c);
    CHECK(c.tap == 0 && c.drag > 0 && c.release == 1);
    CHECK(c.drag_sum == 60 - 0 || c.drag_sum == 60);

    /* a long press is not a tap */
    memset(&c, 0, sizeof c);
    pu_input_touch(&in, PU_TOUCH_DOWN, 100, 80, t);
    pu_input_touch(&in, PU_TOUCH_UP, 100, 80, t + 900);
    drain(&in, &c);
    CHECK(c.tap == 0 && c.release == 1);

    /* the queue drops, it does not overflow */
    for (int i = 0; i < 40; i++) {
        pu_input_touch(&in, PU_TOUCH_DOWN, 10, 10, t + (uint32_t)i * 300);
        pu_input_touch(&in, PU_TOUCH_UP, 10, 10, t + (uint32_t)i * 300 + 50);
    }
    CHECK(in.q_len == PU_INPUT_QUEUE && in.dropped > 0);
}

/* ---- tilt ---------------------------------------------------------------- */

/* gravity for a roll of deg about the screen's depth axis, lateral = y,
 * sign -1 (the default), with the device pitched by pitch_deg */
static void gravity(float roll_deg, float pitch_deg, float *ax, float *ay, float *az)
{
    float r = roll_deg * 0.0174533f, p = pitch_deg * 0.0174533f;
    float lat = sinf(r);
    float rest = cosf(r);
    *ay = -lat;                 /* sign -1: tilting right gives -ay */
    *ax = rest * cosf(p);
    *az = rest * sinf(p);
}

static void test_tilt(void)
{
    g_test = "tilt";
    pu_tilt_t t;
    pu_tilt_cfg_t cfg;
    pu_tilt_cfg_default(&cfg);
    cfg.smoothing = 0.0f;
    pu_tilt_init(&t, &cfg);
    float ax, ay, az;

    gravity(0, 0, &ax, &ay, &az);
    pu_tilt_sample(&t, ax, ay, az, 1.0f / 60);
    CHECK(fabs_(pu_tilt_steer(&t)) < 0.001f);

    gravity(cfg.full_lock_deg + 5, 0, &ax, &ay, &az);
    pu_tilt_sample(&t, ax, ay, az, 1.0f / 60);
    CHECK(fabs_(pu_tilt_steer(&t) - 1.0f) < 0.001f);
    gravity(-(cfg.full_lock_deg + 5), 0, &ax, &ay, &az);
    pu_tilt_sample(&t, ax, ay, az, 1.0f / 60);
    CHECK(fabs_(pu_tilt_steer(&t) + 1.0f) < 0.001f);

    /* within the dead zone: centred */
    gravity(cfg.dead_zone_deg * 0.8f, 0, &ax, &ay, &az);
    pu_tilt_sample(&t, ax, ay, az, 1.0f / 60);
    CHECK(fabs_(pu_tilt_steer(&t)) < 0.001f);

    /* halfway through the usable range: half lock */
    float mid = cfg.dead_zone_deg + (cfg.full_lock_deg - cfg.dead_zone_deg) * 0.5f;
    gravity(mid, 0, &ax, &ay, &az);
    pu_tilt_sample(&t, ax, ay, az, 1.0f / 60);
    CHECK(fabs_(pu_tilt_steer(&t) - 0.5f) < 0.01f);

    /* pitching the device (flat on a table vs upright) does not steer */
    gravity(mid, 70, &ax, &ay, &az);
    pu_tilt_sample(&t, ax, ay, az, 1.0f / 60);
    CHECK(fabs_(pu_tilt_steer(&t) - 0.5f) < 0.01f);

    /* calibration makes the current angle the centre */
    gravity(10, 0, &ax, &ay, &az);
    pu_tilt_sample(&t, ax, ay, az, 1.0f / 60);
    pu_tilt_calibrate(&t);
    pu_tilt_sample(&t, ax, ay, az, 1.0f / 60);
    CHECK(fabs_(pu_tilt_steer(&t)) < 0.001f);
    gravity(10 + mid, 0, &ax, &ay, &az);
    pu_tilt_sample(&t, ax, ay, az, 1.0f / 60);
    CHECK(fabs_(pu_tilt_steer(&t) - 0.5f) < 0.02f);

    /* a shock (5 g) or a zero read keeps the last value */
    float before = pu_tilt_steer(&t);
    pu_tilt_sample(&t, 0, -5.0f, 0, 1.0f / 60);
    pu_tilt_sample(&t, 0, 0, 0, 1.0f / 60);
    CHECK(pu_tilt_steer(&t) == before && t.rejected == 2);

    /* max steer caps, sign inverts */
    cfg.max_steer = 0.6f;
    cfg.lat_sign = 1;
    pu_tilt_init(&t, &cfg);
    gravity(40, 0, &ax, &ay, &az);
    pu_tilt_sample(&t, ax, ay, az, 1.0f / 60);
    CHECK(fabs_(pu_tilt_steer(&t) + 0.6f) < 0.001f);

    /* smoothing is time-normalised: 30 Hz and 120 Hz reach the same value */
    pu_tilt_cfg_default(&cfg);
    pu_tilt_t s30, s120;
    pu_tilt_init(&s30, &cfg);
    pu_tilt_init(&s120, &cfg);
    gravity(0, 0, &ax, &ay, &az);
    pu_tilt_sample(&s30, ax, ay, az, 1.0f / 30);
    pu_tilt_sample(&s120, ax, ay, az, 1.0f / 120);
    gravity(cfg.full_lock_deg + 5, 0, &ax, &ay, &az);
    for (int i = 0; i < 3; i++) pu_tilt_sample(&s30, ax, ay, az, 1.0f / 30);
    for (int i = 0; i < 12; i++) pu_tilt_sample(&s120, ax, ay, az, 1.0f / 120);
    CHECK(fabs_(pu_tilt_steer(&s30) - pu_tilt_steer(&s120)) < 0.01f);
    CHECK(pu_tilt_steer(&s30) > 0.9f);          /* 100 ms: nearly there */

    /* sanitising fixes nonsense */
    cfg.full_lock_deg = NAN;
    cfg.dead_zone_deg = 50;
    cfg.max_steer = 7;
    cfg.smoothing = -1;
    cfg.lat_axis = 9;
    pu_tilt_cfg_sanitize(&cfg);
    CHECK(cfg.full_lock_deg == 8.0f && cfg.dead_zone_deg <= 4.0f && cfg.max_steer == 1.0f &&
          cfg.smoothing == 0.0f && cfg.lat_axis == 1);
}

/* ---- saves --------------------------------------------------------------- */

static void corrupt_byte(const char *rel, long off)
{
    char path[256];
    snprintf(path, sizeof path, "%s/%s", CARD, rel);
    FILE *f = fopen(path, "r+b");
    if (!f) return;
    fseek(f, off, SEEK_SET);
    int c = fgetc(f);
    fseek(f, off, SEEK_SET);
    fputc(c ^ 0x5A, f);
    fclose(f);
}

static void truncate_file(const char *rel, long keep)
{
    char path[256];
    snprintf(path, sizeof path, "%s/%s", CARD, rel);
    FILE *f = fopen(path, "rb");
    if (!f) return;
    char buf[4096];
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    f = fopen(path, "wb");
    fwrite(buf, 1, (size_t)keep < n ? (size_t)keep : n, f);
    fclose(f);
}

static void test_save(void)
{
    g_test = "save";
    pu_host_wipe(CARD);
    pu_host_t h;
    pu_platform_t p;
    pu_host_init(&h, &p, CARD);
    h.quiet = true;
    p.make_dir(p.user, "saves");
    uint8_t work[1024], buf[256];
    pu_save_info_t info;

    CHECK(pu_save_read(&p, "saves/x", 1, buf, sizeof buf, &info) == PU_SAVE_MISSING);

    const char *v1 = "first version", *v2 = "second version!", *v3 = "third";
    CHECK(pu_save_write(&p, "saves/x", 1, 3, 1, v1, (uint32_t)strlen(v1), work, sizeof work) == PU_SAVE_OK);
    CHECK(pu_save_read(&p, "saves/x", 1, buf, sizeof buf, &info) == PU_SAVE_OK);
    CHECK(info.len == strlen(v1) && !memcmp(buf, v1, info.len) && info.schema == 3 && info.seq == 1 &&
          info.source == PU_SAVE_FROM_DAT);

    CHECK(pu_save_write(&p, "saves/x", 1, 3, 2, v2, (uint32_t)strlen(v2), work, sizeof work) == PU_SAVE_OK);
    CHECK(pu_save_read(&p, "saves/x", 1, buf, sizeof buf, &info) == PU_SAVE_OK);
    CHECK(info.seq == 2 && !memcmp(buf, v2, info.len));
    CHECK(p.file_exists(p.user, "saves/x.bak") && !p.file_exists(p.user, "saves/x.tmp"));

    /* the main copy damaged: the backup answers, and says so */
    corrupt_byte("saves/x.dat", 30);
    CHECK(pu_save_read(&p, "saves/x", 1, buf, sizeof buf, &info) == PU_SAVE_OK);
    CHECK(info.seq == 1 && info.source == PU_SAVE_FROM_BAK && !memcmp(buf, v1, info.len) &&
          info.invalid_copies == 1);

    /* a damaged header is as bad */
    CHECK(pu_save_write(&p, "saves/x", 1, 3, 3, v3, (uint32_t)strlen(v3), work, sizeof work) == PU_SAVE_OK);
    corrupt_byte("saves/x.dat", 9);
    CHECK(pu_save_read(&p, "saves/x", 1, buf, sizeof buf, &info) == PU_SAVE_OK && info.source == PU_SAVE_FROM_BAK);

    /* both damaged: corrupt, never garbage */
    corrupt_byte("saves/x.bak", 26);
    CHECK(pu_save_read(&p, "saves/x", 1, buf, sizeof buf, &info) == PU_SAVE_CORRUPT);

    /* power cut in the middle of writing .tmp: the old copies stay valid */
    pu_host_wipe(CARD);
    p.make_dir(p.user, "saves");
    CHECK(pu_save_write(&p, "saves/c", 1, 1, 1, v1, (uint32_t)strlen(v1), work, sizeof work) == PU_SAVE_OK);
    CHECK(pu_save_write(&p, "saves/c", 1, 1, 2, v2, (uint32_t)strlen(v2), work, sizeof work) == PU_SAVE_OK);
    h.write_budget = 26;               /* the header and 2 bytes of the payload */
    CHECK(pu_save_write(&p, "saves/c", 1, 1, 3, v3, (uint32_t)strlen(v3), work, sizeof work) == PU_SAVE_IO);
    h.write_budget = -1;
    CHECK(pu_save_read(&p, "saves/c", 1, buf, sizeof buf, &info) == PU_SAVE_OK);
    CHECK(info.seq == 2 && !memcmp(buf, v2, info.len));

    /* cut after .dat became .bak, before .tmp became .dat: .tmp is the newest */
    h.rename_fail_in = 2;
    CHECK(pu_save_write(&p, "saves/c", 1, 1, 3, v3, (uint32_t)strlen(v3), work, sizeof work) == PU_SAVE_IO);
    CHECK(!p.file_exists(p.user, "saves/c.dat") && p.file_exists(p.user, "saves/c.tmp"));
    CHECK(pu_save_read(&p, "saves/c", 1, buf, sizeof buf, &info) == PU_SAVE_OK);
    CHECK(info.seq == 3 && info.source == PU_SAVE_FROM_TMP && !memcmp(buf, v3, info.len));
    /* and the next write cleans it up */
    CHECK(pu_save_write(&p, "saves/c", 1, 1, 4, v1, (uint32_t)strlen(v1), work, sizeof work) == PU_SAVE_OK);
    CHECK(pu_save_read(&p, "saves/c", 1, buf, sizeof buf, &info) == PU_SAVE_OK && info.seq == 4);

    /* a truncated .tmp left by a cut is ignored */
    pu_host_wipe(CARD);
    p.make_dir(p.user, "saves");
    CHECK(pu_save_write(&p, "saves/t", 1, 1, 5, v2, (uint32_t)strlen(v2), work, sizeof work) == PU_SAVE_OK);
    CHECK(pu_save_write(&p, "saves/t", 1, 1, 6, v3, (uint32_t)strlen(v3), work, sizeof work) == PU_SAVE_OK);
    h.rename_fail_in = 2;
    CHECK(pu_save_write(&p, "saves/t", 1, 1, 7, v1, (uint32_t)strlen(v1), work, sizeof work) == PU_SAVE_IO);
    truncate_file("saves/t.tmp", 20);
    CHECK(pu_save_read(&p, "saves/t", 1, buf, sizeof buf, &info) == PU_SAVE_OK);
    CHECK(info.seq == 6 && info.source == PU_SAVE_FROM_BAK);

    /* extra bytes after the payload make a copy invalid */
    pu_host_wipe(CARD);
    p.make_dir(p.user, "saves");
    CHECK(pu_save_write(&p, "saves/e", 1, 1, 1, v1, (uint32_t)strlen(v1), work, sizeof work) == PU_SAVE_OK);
    {
        FILE *f = fopen(CARD "/saves/e.dat", "ab");
        fputc('!', f);
        fclose(f);
    }
    CHECK(pu_save_read(&p, "saves/e", 1, buf, sizeof buf, &info) == PU_SAVE_CORRUPT);

    /* the wrong kind, a payload too big for the buffer, too small a work area */
    CHECK(pu_save_write(&p, "saves/k", 2, 1, 1, v1, (uint32_t)strlen(v1), work, sizeof work) == PU_SAVE_OK);
    CHECK(pu_save_read(&p, "saves/k", 1, buf, sizeof buf, &info) == PU_SAVE_WRONG_KIND);
    CHECK(pu_save_read(&p, "saves/k", 2, buf, 4, &info) == PU_SAVE_TOO_BIG);
    CHECK(pu_save_write(&p, "saves/k", 2, 1, 2, v1, (uint32_t)strlen(v1), work, 10) == PU_SAVE_TOO_BIG);

    /* erase removes every copy */
    pu_save_erase(&p, "saves/k");
    CHECK(pu_save_read(&p, "saves/k", 2, buf, sizeof buf, &info) == PU_SAVE_MISSING);

    /* no card */
    pu_host_t h2;
    pu_platform_t p2;
    pu_host_init(&h2, &p2, NULL);
    CHECK(pu_save_write(&p2, "saves/k", 1, 1, 1, v1, 3, work, sizeof work) == PU_SAVE_NO_STORAGE);
    CHECK(pu_save_read(&p2, "saves/k", 1, buf, sizeof buf, &info) == PU_SAVE_NO_STORAGE);
}

/* ---- profile ------------------------------------------------------------- */

static void test_profile(void)
{
    g_test = "profile";
    pu_career_t c, d;
    pu_career_new(&c, 1234);
    CHECK(c.cash == 500 && c.rep == 0 && c.n_cars == 1 && c.cars[0].model == PU_CAR_CHRONOS_D88 &&
          c.cars[0].condition == 65 && c.chapter == 0);
    c.cash = 7777;
    c.rep = 251;
    c.n_cars = 2;
    c.cars[1].model = PU_CAR_KAIRO_EKR;
    c.cars[1].condition = 100;
    c.current_car = 1;
    uint8_t buf[256];
    uint32_t n = pu_career_write(&c, buf, sizeof buf);
    CHECK(n > 0);
    CHECK(pu_career_read(&d, PU_CAREER_SCHEMA, buf, n));
    CHECK(d.cash == 7777 && d.rep == 251 && d.n_cars == 2 && d.current_car == 1 &&
          d.cars[1].model == PU_CAR_KAIRO_EKR && d.seed == 1234);
    CHECK(!pu_career_read(&d, 99, buf, n));            /* a newer game's save */
    CHECK(!pu_career_read(&d, PU_CAREER_SCHEMA, buf, n - 1));
    CHECK(pu_career_write(&c, buf, 10) == 0);

    /* a career without Grandpa's car is refused */
    c.n_cars = 1;
    c.cars[0].model = PU_CAR_TORA_GTR;
    c.current_car = 0;
    n = pu_career_write(&c, buf, sizeof buf);
    CHECK(!pu_career_read(&d, PU_CAREER_SCHEMA, buf, n));

    pu_settings_t s, s2;
    pu_settings_default(&s, NULL);
    s.tilt.full_lock_deg = 16;
    s.tilt.lat_sign = 1;
    s.tilt_zero_deg = -7.25f;
    s.tilt_calibrated = true;
    s.dev_overlay = 1;
    n = pu_settings_write(&s, buf, sizeof buf);
    pu_settings_default(&s2, NULL);
    CHECK(pu_settings_read(&s2, PU_SETTINGS_SCHEMA, buf, n));
    CHECK(s2.tilt.full_lock_deg == 16.0f && s2.tilt.lat_sign == 1 && fabs_(s2.tilt_zero_deg + 7.25f) < 0.001f &&
          s2.tilt_calibrated && s2.dev_overlay == 1 && s2.touch.dtap_gap_ms == s.touch.dtap_gap_ms);
}

/* ---- the game ------------------------------------------------------------ */

typedef struct {
    pu_host_t h;
    pu_platform_t p;
    pu_game_t *g;
    uint16_t *px;
    pu_surface_t s;
} rig_t;

static void rig_open(rig_t *r, const char *root, int w, int hgt)
{
    pu_host_init(&r->h, &r->p, root);
    r->h.quiet = true;
    pu_game_cfg_t cfg;
    memset(&cfg, 0, sizeof cfg);
    pu_tilt_cfg_default(&cfg.tilt_default);
    cfg.platform_name = "HOST";
    cfg.storage = root != NULL;
    r->g = pu_game_create(&r->p, &cfg);
    r->px = (uint16_t *)calloc((size_t)w * hgt, 2);
    pu_surface_init(&r->s, r->px, w, hgt, w);
}

static void rig_frames(rig_t *r, int n)
{
    for (int i = 0; i < n; i++) {
        r->h.now_ms += 33;
        pu_game_frame(r->g, &r->s);
    }
}

static void rig_tap(rig_t *r, int x, int y)
{
    pu_game_touch(r->g, PU_TOUCH_DOWN, x, y);
    r->h.now_ms += 80;
    pu_game_touch(r->g, PU_TOUCH_UP, x, y);
    rig_frames(r, 2);
}

static void rig_close(rig_t *r)
{
    pu_game_destroy(r->g);
    free(r->px);
}

/* landscape 536x240, u = 2: the title's menu column starts at x = 276, y = 28;
 * six items 27 px tall with 6 px gaps:
 * CONTINUE, NEW CAREER, TEST DRIVE, INPUT TEST, CONTROLS, EXIT */
#define TITLE_X 380
static int title_y(int i) { return 28 + i * 33 + 13; }
enum { T_CONTINUE = 0, T_NEW, T_TEST_DRIVE, T_INPUT_TEST, T_CONTROLS, T_EXIT };

static void test_game_flow(void)
{
    g_test = "game flow";
    pu_host_wipe(CARD);
    rig_t r;
    rig_open(&r, CARD, 536, 240);
    CHECK(r.g != NULL);
    rig_frames(&r, 3);
    CHECK(pu_game_state(r.g) == PU_ST_TITLE);

    /* CONTINUE is disabled without a career */
    rig_tap(&r, TITLE_X, title_y(0));
    CHECK(pu_game_state(r.g) == PU_ST_TITLE);

    /* NEW CAREER: straight in, and saved */
    rig_tap(&r, TITLE_X, title_y(1));
    CHECK(pu_game_state(r.g) == PU_ST_CAREER);
    CHECK(r.p.file_exists(r.p.user, "saves/career.dat"));
    rig_frames(&r, 60);
    CHECK(pu_game_back(r.g));
    CHECK(pu_game_state(r.g) == PU_ST_TITLE);
    CHECK(!pu_game_back(r.g));              /* back on the title leaves the game */

    /* NEW CAREER again asks first; NO keeps the career */
    rig_tap(&r, TITLE_X, title_y(1));
    CHECK(pu_game_state(r.g) == PU_ST_CONFIRM_NEW);
    pu_game_back(r.g);
    CHECK(pu_game_state(r.g) == PU_ST_TITLE);

    /* EXIT */
    rig_tap(&r, TITLE_X, title_y(T_EXIT));
    CHECK(pu_game_state(r.g) == PU_ST_EXIT);
    CHECK(r.h.exit_requests == 1);
    CHECK(!pu_game_frame(r.g, &r.s));
    rig_close(&r);
    CHECK(r.h.live_bytes == 0 && r.h.allocs == r.h.frees);

    /* a new session finds the career: CONTINUE works */
    rig_open(&r, CARD, 536, 240);
    rig_frames(&r, 2);
    rig_tap(&r, TITLE_X, title_y(0));
    CHECK(pu_game_state(r.g) == PU_ST_CAREER);
    pu_game_suspend(r.g);
    rig_close(&r);
    CHECK(r.h.live_bytes == 0);

    /* the input test: pause button, back resumes, quit */
    rig_open(&r, CARD, 536, 240);
    rig_frames(&r, 2);
    rig_tap(&r, TITLE_X, title_y(T_INPUT_TEST));
    CHECK(pu_game_state(r.g) == PU_ST_INPUT_TEST);
    for (int i = 0; i < 30; i++) {
        r.h.now_ms += 33;
        pu_game_accel(r.g, 0.9f, -0.3f, 0.1f);
        pu_game_frame(r.g, &r.s);
    }
    rig_tap(&r, 536 - 40 - 4 + 20, 4 + 20);  /* the pause button */
    CHECK(pu_game_back(r.g));                /* resumes */
    CHECK(pu_game_back(r.g));                /* pauses */
    rig_close(&r);
    CHECK(r.h.live_bytes == 0);
}

static void test_game_lifecycle(void)
{
    g_test = "game lifecycle";
    pu_host_wipe(CARD);
    /* fifty sessions on and off: nothing leaks, at the platform's count */
    long live_before = 0;
    for (int i = 0; i < 50; i++) {
        rig_t r;
        rig_open(&r, (i & 1) ? CARD : NULL, (i % 3) ? 536 : 240, (i % 3) ? 240 : 536);
        rig_frames(&r, 5);
        pu_game_stats_t st;
        pu_game_stats(r.g, &st);
        CHECK(st.mem_blocks == 2 && st.mem_failures == 0);
        rig_close(&r);
        CHECK(r.h.live_bytes == 0 && r.h.allocs == r.h.frees);
        live_before += (long)r.h.live_bytes;
    }
    CHECK(live_before == 0);

    /* odd surface sizes draw without touching memory outside them (ASan) */
    int sizes[][2] = { { 536, 240 }, { 240, 536 }, { 160, 128 }, { 1280, 720 }, { 64, 48 } };
    for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        rig_t r;
        rig_open(&r, NULL, sizes[i][0], sizes[i][1]);
        for (int st = PU_ST_TITLE; st <= PU_ST_RACE; st++) {
            pu_game_debug_goto(r.g, (pu_state_t)st);
            rig_frames(&r, 2);
        }
        rig_close(&r);
    }

    /* the fixed step: 60 steps a second at any frame rate, catch-up capped */
    rig_t r;
    rig_open(&r, NULL, 536, 240);
    rig_frames(&r, 1);
    pu_game_stats_t a, b;
    pu_game_stats(r.g, &a);
    for (int i = 0; i < 100; i++) {
        r.h.now_ms += 20;
        pu_game_frame(r.g, &r.s);
    }
    pu_game_stats(r.g, &b);
    CHECK(b.sim_steps - a.sim_steps >= 119 && b.sim_steps - a.sim_steps <= 121);
    r.h.now_ms += 5000;                      /* a five-second stall */
    pu_game_frame(r.g, &r.s);
    pu_game_stats(r.g, &a);
    CHECK(a.sim_steps - b.sim_steps == 5 && a.dropped_steps > 280);
    CHECK(a.fps > 0);
    rig_close(&r);
}

static void test_game_corrupt_save(void)
{
    g_test = "game corrupt save";
    pu_host_wipe(CARD);
    rig_t r;
    rig_open(&r, CARD, 536, 240);
    rig_frames(&r, 2);
    rig_tap(&r, TITLE_X, title_y(1));           /* new career */
    rig_close(&r);
    rig_open(&r, CARD, 536, 240);               /* second save: .bak exists */
    rig_frames(&r, 2);
    rig_tap(&r, TITLE_X, title_y(0));
    rig_frames(&r, 40);
    CHECK(pu_game_back(r.g));
    rig_close(&r);

    corrupt_byte("saves/career.dat", 28);
    rig_open(&r, CARD, 536, 240);
    rig_frames(&r, 2);
    rig_tap(&r, TITLE_X, title_y(0));
    CHECK(pu_game_state(r.g) == PU_ST_CAREER);  /* restored from the backup */
    rig_close(&r);

    corrupt_byte("saves/career.dat", 28);
    corrupt_byte("saves/career.bak", 28);
    rig_open(&r, CARD, 536, 240);
    rig_frames(&r, 2);
    rig_tap(&r, TITLE_X, title_y(0));
    CHECK(pu_game_state(r.g) == PU_ST_TITLE);   /* nothing to continue */
    rig_tap(&r, TITLE_X, title_y(1));
    CHECK(pu_game_state(r.g) == PU_ST_CONFIRM_NEW);  /* a damaged save is not overwritten silently */
    rig_close(&r);
}

static void test_controls_json(void)
{
    g_test = "controls.json";
    pu_host_wipe(CARD);
    char path[256];
    snprintf(path, sizeof path, "%s/config", CARD);
    {
        pu_host_t h;
        pu_platform_t p;
        pu_host_init(&h, &p, CARD);
        p.make_dir(p.user, "config");
    }
    snprintf(path, sizeof path, "%s/config/controls.json", CARD);
    FILE *f = fopen(path, "wb");
    fputs("{ \"tilt\": { \"axis\": \"x\", \"sign\": 1, \"full_lock_deg\": 30 },\n"
          "  \"touch\": { \"dtap_gap_ms\": 350 } }\n", f);
    fclose(f);
    rig_t r;
    rig_open(&r, CARD, 536, 240);
    rig_frames(&r, 2);
    /* x axis, sign +1: +x gravity tilts right */
    pu_game_debug_goto(r.g, PU_ST_CONTROLS);
    pu_game_accel(r.g, 0.0f, 0.0f, 1.0f);
    rig_frames(&r, 1);
    rig_close(&r);
    CHECK(r.h.live_bytes == 0);

    /* a broken file is reported and ignored */
    f = fopen(path, "wb");
    fputs("{ \"tilt\": { \"axis\": \"x\", }", f);
    fclose(f);
    rig_open(&r, CARD, 536, 240);
    CHECK(r.g != NULL);
    rig_frames(&r, 2);
    CHECK(pu_game_state(r.g) == PU_ST_TITLE);
    rig_close(&r);
}

/* ---- the car ------------------------------------------------------------- */

static pu_figures_t figures_of(int model, float cond, const pu_mods_t *mods)
{
    pu_car_spec_t c;
    pu_car_build(&c, pu_car_factory(model), mods, cond);
    pu_figures_t f;
    pu_car_measure(&c, &f);
    return f;
}

static void test_car(void)
{
    g_test = "car";
    pu_mods_t id;
    pu_mods_identity(&id);

    /* the factory cars land in their classes */
    pu_figures_t f[PU_MODEL_COUNT];
    for (int m = 0; m < PU_MODEL_COUNT; m++) {
        f[m] = figures_of(m, 1.0f, &id);
        CHECK(f[m].t_0_100 > 3.5f && f[m].t_0_100 < 14.0f);
        CHECK(f[m].top_kmh > 160.0f && f[m].top_kmh < 300.0f);
        CHECK(f[m].brake_100_m > 25.0f && f[m].brake_100_m < 60.0f);
        CHECK(f[m].t_quarter > 11.0f && f[m].t_quarter < 19.0f);
        printf("  %-16s %3d kW %3d Nm  0-100 %4.1f s  1/4 %4.1f s  top %3d km/h  100-0 %2d m\n",
               pu_car_factory(m)->name, (int)f[m].peak_kw, (int)f[m].peak_nm, (double)f[m].t_0_100,
               (double)f[m].t_quarter, (int)f[m].top_kmh, (int)f[m].brake_100_m);
    }
    const pu_car_spec_t *chronos = pu_car_factory(PU_MODEL_CHRONOS_D88);
    CHECK(f[0].peak_kw > 80.0f && f[0].peak_kw < 100.0f);
    CHECK(chronos->nos_kw == 0);                                  /* stock: no NOS */
    /* the GT-R is the fastest, the Chronos the slowest to 100 */
    CHECK(f[PU_MODEL_TORA_GTR].t_0_100 < f[PU_MODEL_SHINOBI_S13].t_0_100);
    CHECK(f[PU_MODEL_SHINOBI_S13].t_0_100 < f[PU_MODEL_CHRONOS_D88].t_0_100);
    CHECK(f[PU_MODEL_TORA_GTR].top_kmh > f[PU_MODEL_CHRONOS_D88].top_kmh);

    /* every upgrade is data: each moves the figures the right way */
    pu_figures_t base = f[0];
    pu_mods_t m = id;
    for (int i = 0; i < PU_TQ_POINTS; i++) m.torque_mul[i] = 1.25f;
    pu_figures_t more = figures_of(0, 1.0f, &m);
    CHECK(more.t_0_100 < base.t_0_100 && more.peak_kw > base.peak_kw * 1.2f);
    m = id;
    m.mass_add_kg = 200;
    CHECK(figures_of(0, 1.0f, &m).t_0_100 > base.t_0_100);
    m = id;
    m.cda_add = 0.25f;
    CHECK(figures_of(0, 1.0f, &m).top_kmh < base.top_kmh);
    m = id;
    m.brake_mul = 1.3f;
    m.mu_mul = 1.2f;
    CHECK(figures_of(0, 1.0f, &m).brake_100_m < base.brake_100_m);
    m = id;
    m.boost_bar_add = 0.6f;                                       /* a turbo kit on the Chronos */
    pu_figures_t turbo = figures_of(0, 1.0f, &m);
    CHECK(turbo.peak_kw > base.peak_kw * 1.3f);
    m = id;
    m.shift_mul = 0.5f;
    CHECK(figures_of(0, 1.0f, &m).t_0_100 <= base.t_0_100);
    /* condition: the 65 % starting car is slower */
    CHECK(figures_of(0, 0.65f, &id).t_0_100 > base.t_0_100);
    /* hostile mods are sanitised, never NaN */
    m = id;
    m.mass_add_kg = -1e9f;
    m.final_drive_mul = 0.0f;
    m.gear_spread = NAN;
    m.mu_mul = -3.0f;
    pu_car_spec_t c;
    pu_car_build(&c, chronos, &m, 2.0f);
    CHECK(c.mass_kg >= 500.0f && c.final_drive >= 2.0f && c.tyre_mu >= 0.4f);
    for (int i = 0; i < c.ngears; i++) CHECK(c.gear[i] == c.gear[i] && c.gear[i] > 0.0f);

    /* the gearbox: up through every gear, the limiter never passed */
    pu_car_build(&c, chronos, &id, 1.0f);
    pu_car_state_t st;
    pu_car_reset(&st, &c);
    pu_car_input_t in = { 0, false, true, false };
    int top_gear = 1, downs = 0;
    float max_rpm = 0;
    for (int i = 0; i < 60 * 60; i++) {
        int g0 = st.gear;
        pu_car_step(&st, &c, &in, NULL, 1.0f / 60.0f);
        if (st.gear < g0) downs++;
        if (st.gear > top_gear) top_gear = st.gear;
        if (st.rpm > max_rpm) max_rpm = st.rpm;
    }
    CHECK(top_gear >= c.ngears - 1);                              /* the Chronos tops out in 4th: 5th is an overdrive */
    CHECK(downs == 0);
    CHECK(max_rpm <= c.redline_rpm + 150.0f);
    /* braking from there goes down the box and stops; never backwards */
    in.throttle = false;
    in.brake = true;
    for (int i = 0; i < 60 * 15; i++) pu_car_step(&st, &c, &in, NULL, 1.0f / 60.0f);
    CHECK(st.v == 0.0f && st.gear <= 2);

    /* NOS: never without a kit, a burst with one, then empty */
    pu_car_reset(&st, &c);
    in = (pu_car_input_t){ 0, false, true, true };
    for (int i = 0; i < 120; i++) pu_car_step(&st, &c, &in, NULL, 1.0f / 60.0f);
    CHECK(st.nos_t == 0 && st.nos_left_s == 0);
    m = id;
    m.nos_kw_add = 45;
    m.nos_capacity_add_s = 4;
    pu_car_spec_t cn;
    pu_car_build(&cn, chronos, &m, 1.0f);
    pu_car_state_t sn;
    pu_car_reset(&sn, &cn);
    pu_car_reset(&st, &c);
    in.nos = false;
    for (int i = 0; i < 300; i++) {
        pu_car_step(&st, &c, &in, NULL, 1.0f / 60.0f);
        pu_car_step(&sn, &cn, &in, NULL, 1.0f / 60.0f);
    }
    float v0 = sn.v, vs = st.v;
    in.nos = true;
    pu_car_step(&sn, &cn, &in, NULL, 1.0f / 60.0f);
    CHECK(sn.events & PU_CAR_EV_NOS_START);
    in.nos = false;
    /* over the whole burst (both cars change gear in it) */
    for (int i = 0; i < 149; i++) pu_car_step(&sn, &cn, &in, NULL, 1.0f / 60.0f);
    for (int i = 0; i < 150; i++) pu_car_step(&st, &c, &in, NULL, 1.0f / 60.0f);
    CHECK(sn.v - v0 > (st.v - vs) * 1.15f);                      /* it pulls harder */
    CHECK(fabs_(sn.nos_left_s - (4.0f - PU_NOS_BURST_S)) < 0.05f);      /* one burst burned */
    for (int k = 0; k < 2; k++) {                                 /* the bottle runs dry */
        in.nos = true;
        pu_car_step(&sn, &cn, &in, NULL, 1.0f / 60.0f);
        in.nos = false;
        for (int i = 0; i < 200; i++) pu_car_step(&sn, &cn, &in, NULL, 1.0f / 60.0f);
    }
    CHECK(sn.nos_left_s <= 0.05f);
    in.nos = true;
    sn.events = 0;
    pu_car_step(&sn, &cn, &in, NULL, 1.0f / 60.0f);
    CHECK(!(sn.events & PU_CAR_EV_NOS_START) && sn.nos_t <= 0.0f);

    /* a bend with the wheel straight pushes the car out; steering holds it */
    pu_car_reset(&st, &c);
    st.v = 25;
    st.gear = 3;
    pu_road_t bend = { 1.0f / 150.0f, 0, 1, 1, false };
    in = (pu_car_input_t){ 0, false, true, false };
    for (int i = 0; i < 120; i++) pu_car_step(&st, &c, &in, &bend, 1.0f / 60.0f);
    CHECK(st.x < -2.0f);                                          /* out of a right-hander: to the left */
    pu_car_reset(&st, &c);
    st.v = 25;
    st.gear = 3;
    in.steer = 0.5f;
    for (int i = 0; i < 120; i++) pu_car_step(&st, &c, &in, &bend, 1.0f / 60.0f);
    CHECK(st.x > -2.0f);
}

/* ---- the track ------------------------------------------------------------ */

static void test_track(void)
{
    g_test = "track";
    pu_host_t h;
    pu_platform_t p;
    pu_host_init(&h, &p, NULL);
    h.quiet = true;
    pu_mem_t mem;
    pu_mem_init(&mem, &p);
    pu_track_t t;
    CHECK(pu_track_test(&t, &mem));
    CHECK(t.loop && t.laps == 2 && t.nseg > 700);
    CHECK(fabs_(t.length - (float)t.nseg * PU_SEG_LEN) < 0.01f);
    CHECK(t.nprop > 200 && t.ncheck == 3);
    /* the loop meets itself, and nothing jumps from one segment to the next */
    float max_dy = 0, max_dk = 0;
    for (int i = 0; i < t.nseg; i++) {
        int j = (i + 1) % t.nseg;
        max_dy = fmaxf(max_dy, fabs_(t.seg[j].y - t.seg[i].y));
        max_dk = fmaxf(max_dk, fabs_(t.seg[j].curve - t.seg[i].curve));
        CHECK(t.seg[i].prop0 + t.seg[i].nprop <= t.nprop);
    }
    CHECK(max_dy < 1.0f);
    CHECK(max_dk < 0.004f);
    CHECK(t.seg[0].flags & PU_SEG_START);
    float fr;
    CHECK(pu_track_seg_at(&t, -1.0f, &fr) == t.nseg - 1);
    CHECK(pu_track_seg_at(&t, t.length + 7.5f, &fr) == 1 && fabs_(fr - 0.5f) < 0.01f);
    CHECK(fabs_(pu_track_height(&t, 0.0f) - pu_track_height(&t, t.length)) < 0.01f);
    /* the same description makes the same track */
    pu_track_t t2;
    CHECK(pu_track_test(&t2, &mem));
    CHECK(t2.nprop == t.nprop && !memcmp(t2.prop, t.prop, sizeof(pu_prop_t) * (size_t)t.nprop));
    pu_track_free(&t2, &mem);
    pu_track_free(&t, &mem);
    CHECK(mem.live_blocks == 0);
    /* nonsense is refused */
    pu_section_t bad = { 0, 3, 0, 0, 0, 0, 0 };
    CHECK(!pu_track_build(&t, &mem, "X", &bad, 1, true, 1, 6, 3, 1));
    CHECK(mem.live_blocks == 0);
}

/* ---- the race --------------------------------------------------------------- */

/* A driver that keeps to its line and brakes in time for the bends. */
static pu_race_input_t autopilot(const pu_race_t *r, float aim_x)
{
    pu_race_input_t in = { 0, false, false };
    const pu_track_t *t = &r->track;
    float k = pu_track_curve(t, pu_track_wrap(t, r->s + 12.0f));
    in.steer = PU_CLAMP(-(r->car.x - aim_x) * 0.25f - r->car.psi * 3.0f + k * 70.0f, -1.0f, 1.0f);
    float allowed = 1e9f;
    for (float d = 0; d < 160.0f; d += 5.0f) {
        float kd = fabs_(pu_track_curve(t, pu_track_wrap(t, r->s + d)));
        if (kd < 1e-4f) continue;
        float vmax = sqrtf(7.0f / kd);                 /* 7 m/s^2 across, a margin below the tyres */
        float v = sqrtf(vmax * vmax + 2.0f * 7.0f * d);
        if (v < allowed) allowed = v;
    }
    in.brake = r->car.v > allowed;
    return in;
}

static void test_race(void)
{
    g_test = "race";
    pu_host_t h;
    pu_platform_t p;
    pu_host_init(&h, &p, NULL);
    h.quiet = true;
    pu_mem_t mem;
    pu_mem_init(&mem, &p);
    pu_race_cfg_t cfg = { PU_MODEL_CHRONOS_D88, 1.0f, false, false, 1, false };
    pu_race_t *r = (pu_race_t *)calloc(1, sizeof *r);
    CHECK(pu_race_init(r, &mem, &cfg));
    const float dt = 1.0f / 60.0f;

    /* the countdown: three ticks, the car waits, then GO */
    uint32_t ev = 0;
    int ticks = 0;
    pu_race_input_t none = { 0, false, false };
    for (int i = 0; i < 175; i++) {
        pu_race_step(r, &none, dt);
        if (r->events & PU_RACE_EV_COUNT_TICK) ticks++;
        ev |= r->events;
        r->events = 0;
    }
    CHECK(r->phase == PU_RACE_COUNTDOWN && r->car.v == 0.0f && ticks == 2);
    for (int i = 0; i < 10; i++) {
        pu_race_step(r, &none, dt);
        ev |= r->events;
        r->events = 0;
    }
    CHECK(r->phase == PU_RACE_RUNNING && (ev & PU_RACE_EV_GO));

    /* no kit: a double tap is refused and says so */
    pu_race_input_t nos = { 0, false, true };
    pu_race_step(r, &nos, dt);
    CHECK((r->events & PU_RACE_EV_NOS_NO_KIT) && r->car.nos_t == 0);
    r->events = 0;

    /* two laps on the autopilot */
    int laps = 0, checks = 0, crashes = 0;
    bool finished = false;
    for (int i = 0; i < 60 * 600 && !finished; i++) {
        pu_race_input_t in = autopilot(r, 0.0f);
        pu_race_step(r, &in, dt);
        if (r->events & PU_RACE_EV_LAP) laps++;
        if (r->events & PU_RACE_EV_CHECKPOINT) checks++;
        if (r->events & PU_RACE_EV_CRASH) crashes++;
        if (r->events & PU_RACE_EV_FINISH) finished = true;
        r->events = 0;
    }
    printf("  harbor loop, chronos 100%%: %.1f s, best lap %.1f s, top %d km/h, %d crashes\n",
           (double)r->race_t, (double)r->best_lap, (int)r->top_speed, crashes);
    CHECK(finished && laps == 1 && checks == 6);
    CHECK(r->best_lap > 60.0f && r->best_lap < 200.0f);
    CHECK(fabs_(r->race_t - (r->best_lap + r->last_lap)) < 0.1f || r->race_t > r->best_lap);
    CHECK(crashes == 0);
    CHECK(r->top_speed > 120.0f);
    /* after the line the car stops by itself */
    for (int i = 0; i < 60 * 12; i++) pu_race_step(r, &none, dt);
    CHECK(r->phase == PU_RACE_FINISHED && r->car.v < 4.0f);

    /* a lamp post stops the car hard */
    pu_race_restart(r);
    r->phase = PU_RACE_RUNNING;
    r->countdown = 0;
    int lamp = -1;
    for (int i = 10; i < r->track.nseg && lamp < 0; i++) {
        const pu_seg_t *sg = &r->track.seg[i];
        for (int q = 0; q < sg->nprop; q++) {
            if (r->track.prop[sg->prop0 + q].kind == PU_PROP_LAMP && r->track.prop[sg->prop0 + q].solid) {
                lamp = sg->prop0 + q;
                r->s = (float)i * PU_SEG_LEN - 6.0f;
                break;
            }
        }
    }
    CHECK(lamp >= 0);
    r->car.x = r->track.prop[lamp].x;
    r->car.v = 30;
    r->car.gear = 3;
    bool hit = false;
    for (int i = 0; i < 60 && !hit; i++) {
        pu_race_input_t in = { 0, false, false };
        pu_race_step(r, &in, dt);
        hit = (r->events & PU_RACE_EV_CRASH) != 0;
        r->events = 0;
    }
    CHECK(hit && r->car.v < 15.0f && r->collisions == 1);

    /* traffic: run into the back of a slow car and you do not pass through it */
    pu_race_free(r, &mem);
    cfg.traffic = true;
    CHECK(pu_race_init(r, &mem, &cfg));
    r->phase = PU_RACE_RUNNING;
    r->countdown = 0;
    pu_traffic_t *tr = &r->traffic[0];
    tr->s = r->s + 20.0f;
    tr->x = tr->target_x = r->car.x;
    tr->v = 10;
    r->car.v = 30;
    r->car.gear = 3;
    hit = false;
    float rel_min = 1e9f;
    for (int i = 0; i < 120; i++) {
        pu_race_step(r, &none, dt);
        tr->target_x = tr->x;
        float rel = tr->s - r->s;
        if (rel < rel_min) rel_min = rel;
        if (r->events & PU_RACE_EV_CRASH) hit = true;
        r->events = 0;
    }
    CHECK(hit);
    CHECK(rel_min > 0.0f);                                        /* never behind its back bumper */
    CHECK(r->car.v < 20.0f);

    /* the same inputs make the same race */
    pu_race_t *r2 = (pu_race_t *)calloc(1, sizeof *r2);
    pu_race_free(r, &mem);
    CHECK(pu_race_init(r, &mem, &cfg));
    CHECK(pu_race_init(r2, &mem, &cfg));
    for (int i = 0; i < 60 * 40; i++) {
        pu_race_input_t a = autopilot(r, 2.0f), b = autopilot(r2, 2.0f);
        pu_race_step(r, &a, dt);
        pu_race_step(r2, &b, dt);
    }
    CHECK(r->s == r2->s && r->car.x == r2->car.x && r->car.v == r2->car.v);
    CHECK(!memcmp(r->traffic, r2->traffic, sizeof r->traffic));

    /* with a kit, NOS burns and the HUD's figures follow */
    pu_race_free(r, &mem);
    pu_race_free(r2, &mem);
    cfg.nos_kit = true;
    cfg.traffic = false;
    CHECK(pu_race_init(r, &mem, &cfg));
    r->phase = PU_RACE_RUNNING;
    r->countdown = 0;
    pu_race_step(r, &nos, dt);
    CHECK((r->events & PU_RACE_EV_NOS) && r->car.nos_t > 0);
    float left = r->car.nos_left_s;
    for (int i = 0; i < 60; i++) pu_race_step(r, &none, dt);
    CHECK(r->car.nos_left_s < left - 0.9f);
    pu_race_free(r, &mem);
    free(r);
    free(r2);
    CHECK(mem.live_blocks == 0);
}

/* ---- the renderer ------------------------------------------------------------ */

static void test_render(void)
{
    g_test = "render";
    pu_host_t h;
    pu_platform_t p;
    pu_host_init(&h, &p, CARD_ROOT);
    h.quiet = true;
    pu_mem_t mem;
    pu_mem_init(&mem, &p);
    pu_race_cfg_t cfg = { PU_MODEL_SHINOBI_S13, 0.65f, true, true, 1, false };
    pu_race_t *r = (pu_race_t *)calloc(1, sizeof *r);
    CHECK(pu_race_init(r, &mem, &cfg));
    pu_render_cfg_t rc;
    memset(&rc, 0, sizeof rc);
    rc.model = cfg.model;
    rc.quality = PU_GFX_HIGH;
    rc.rain = true;
    rc.look.neon = 0x30E0FF;
    pu_render_t *ren = pu_render_create(&mem, &p, 536, 536, &rc);
    CHECK(ren != NULL);
    {
        const pu_art_t *art = pu_render_art(ren);
        printf("  art: car %s, traffic %s, env %s, fx %s, %u bad entries\n", pu_pack_status_name(art->status.car),
               pu_pack_status_name(art->status.traffic), pu_pack_status_name(art->status.env),
               pu_pack_status_name(art->status.fx), (unsigned)art->status.bad_entries);
        CHECK(art->car_packed && art->zones_packed && art->ntcol[0] == 4);
        CHECK(art->status.bad_entries == 0);
    }
    const int W = 536, H = 240;
    uint16_t *full = (uint16_t *)calloc((size_t)W * H, 2);
    uint16_t *band = (uint16_t *)calloc((size_t)W * H, 2);
    uint16_t *rows = (uint16_t *)malloc((size_t)W * 24 * 2);
    pu_surface_t fs;
    pu_surface_init(&fs, full, W, H, W);
    bool same = true;
    uint32_t max_draws = 0, dropped = 0;
    for (int i = 0; i < 60 * 70; i++) {
        pu_race_input_t in = autopilot(r, (float)((i / 600) % 3 - 1) * 3.5f);
        pu_race_step(r, &in, 1.0f / 60.0f);
        if (i % 97) continue;
        pu_render_prepare(ren, r, W, H);
        pu_render_band(ren, &fs, r);
        /* the same frame in bands of 24 rows, each band in its own buffer */
        for (int y0 = 0; y0 < H; y0 += 24) {
            int y1 = PU_MIN(y0 + 24, H);
            memset(rows, 0xA5, (size_t)W * 24 * 2);
            pu_surface_t bs;
            pu_surface_band(&bs, rows, W, H, y0, y1);
            pu_render_band(ren, &bs, r);
            memcpy(band + (size_t)y0 * W, rows, (size_t)(y1 - y0) * W * 2);
        }
        if (memcmp(full, band, (size_t)W * H * 2)) {
            if (same) {
                for (int q = 0; q < W * H; q++) {
                    if (full[q] != band[q]) {
                        printf("  band mismatch at frame %d: x %d y %d: %04x vs %04x\n", i, q % W, q / W, full[q], band[q]);
                        break;
                    }
                }
            }
            same = false;
        }
        pu_render_stats_t st;
        pu_render_stats(ren, &st);
        if (st.draws > max_draws) max_draws = st.draws;
        dropped += st.dropped;
    }
    CHECK(same);                                       /* bands draw exactly the whole frame */
    CHECK(max_draws > 20 && dropped == 0);
    printf("  render: up to %u draws a frame, %lu KB of race memory\n", (unsigned)max_draws,
           (unsigned long)(pu_render_bytes(ren) / 1024));
    CHECK(pu_render_bytes(ren) < 3072u * 1024u);           /* the race's share of the 4 MB PSRAM budget */

    /* the frame has a road and a sky: the bottom centre is not the sky's colour */
    pu_render_prepare(ren, r, W, H);
    pu_render_band(ren, &fs, r);
    CHECK(full[(size_t)(H - 40) * W + 20] != full[5 * W + 20]);

    /* other sizes, other aspect ratios: nothing outside the surface (ASan) */
    int sizes[][2] = { { 240, 536 }, { 160, 128 }, { 64, 48 }, { 536, 300 } };
    for (unsigned k = 0; k < sizeof sizes / sizeof sizes[0]; k++) {
        int w = sizes[k][0], hh = sizes[k][1];
        uint16_t *px = (uint16_t *)calloc((size_t)w * hh, 2);
        pu_surface_t s;
        pu_surface_init(&s, px, w, hh, w);
        pu_render_prepare(ren, r, w, hh);
        pu_render_band(ren, &s, r);
        free(px);
    }
    pu_render_destroy(ren, &mem);
    pu_race_free(r, &mem);
    free(r);
    free(full);
    free(band);
    free(rows);
    CHECK(mem.live_blocks == 0);
}

static void test_game_race(void)
{
    g_test = "game race";
    pu_host_wipe(CARD);
    rig_t r;
    rig_open(&r, NULL, 536, 240);
    rig_frames(&r, 2);
    pu_game_stats_t s0;
    pu_game_stats(r.g, &s0);
    rig_tap(&r, TITLE_X, title_y(T_TEST_DRIVE));
    CHECK(pu_game_state(r.g) == PU_ST_TEST_SETUP);
    /* START is the fifth of six items in the right column below the header */
    int top = 60, h = (240 - 60 - 12 - 5 * 6) / 6;
    rig_tap(&r, 400, top + 4 * (h + 6) + h / 2);
    CHECK(pu_game_state(r.g) == PU_ST_RACE);
    pu_game_stats_t s1;
    pu_game_stats(r.g, &s1);
    CHECK(s1.race_bytes > 100000);
    /* through the countdown and away; a hold brakes */
    rig_frames(&r, 150);
    pu_game_touch(r.g, PU_TOUCH_DOWN, 268, 160);
    rig_frames(&r, 20);
    pu_game_touch(r.g, PU_TOUCH_UP, 268, 160);
    rig_frames(&r, 30);
    /* the pause button pauses; back resumes and pauses */
    rig_tap(&r, 536 - 40 - 4 + 20, 4 + 20);
    CHECK(pu_game_back(r.g));
    CHECK(pu_game_back(r.g));
    rig_frames(&r, 5);
    /* quit to title: the race's memory is all given back */
    pu_game_debug_goto(r.g, PU_ST_TITLE);
    rig_frames(&r, 2);
    pu_game_stats_t s2;
    pu_game_stats(r.g, &s2);
    CHECK(s2.mem_blocks == s0.mem_blocks && s2.mem_live == s0.mem_live);
    CHECK(s2.race_bytes == 0);
    /* twenty races in and out: nothing grows */
    for (int i = 0; i < 20; i++) {
        pu_game_debug_goto(r.g, PU_ST_RACE);
        rig_frames(&r, 3);
        pu_game_debug_goto(r.g, PU_ST_TITLE);
    }
    pu_game_stats(r.g, &s2);
    CHECK(s2.mem_blocks == s0.mem_blocks && s2.mem_failures == 0);
    pu_game_debug_goto(r.g, PU_ST_RACE);
    rig_frames(&r, 3);
    rig_close(&r);                                     /* destroyed in a race */
    CHECK(r.h.live_bytes == 0 && r.h.allocs == r.h.frees);
}

/* ---- screenshots, for looking at the layouts ------------------------------ */

static void shots(void)
{
    static const struct { int w, h; const char *tag; } sz[] = { { 536, 240, "land" }, { 240, 536, "port" } };
    static const struct { pu_state_t st; const char *name; } sc[] = {
        { PU_ST_TITLE, "title" }, { PU_ST_CAREER, "career" }, { PU_ST_CONTROLS, "controls" },
        { PU_ST_INPUT_TEST, "input" }, { PU_ST_CONFIRM_NEW, "confirm" }, { PU_ST_TEST_SETUP, "testdrive" },
        { PU_ST_RACE, "race_start" },
    };
    for (unsigned i = 0; i < 2; i++) {
        for (unsigned k = 0; k < sizeof sc / sizeof sc[0]; k++) {
            rig_t r;
            rig_open(&r, NULL, sz[i].w, sz[i].h);
            pu_game_debug_goto(r.g, sc[k].st);
            if (sc[k].st == PU_ST_INPUT_TEST) {
                pu_game_accel(r.g, 0.95f, -0.25f, 0.0f);
                pu_game_touch(r.g, PU_TOUCH_DOWN, sz[i].w / 2, sz[i].h / 2);
            }
            rig_frames(&r, 20);
            char path[128];
            snprintf(path, sizeof path, "out/shot_%s_%s.png", sz[i].tag, sc[k].name);
            pu_host_write_png(path, &r.s);
            rig_close(&r);
        }
    }
}

/* The race through the renderer and the HUD, at moments along the lap. */
static void race_shots(void)
{
    pu_host_t h;
    pu_platform_t p;
    pu_host_init(&h, &p, CARD_ROOT);
    h.quiet = true;
    pu_mem_t mem;
    pu_mem_init(&mem, &p);
    for (int model = 0; model < PU_MODEL_COUNT; model++) {
        pu_race_cfg_t cfg = { model, 0.65f, true, true, 1, model == 1 };
        pu_race_t *r = (pu_race_t *)calloc(1, sizeof *r);
        pu_race_init(r, &mem, &cfg);
        pu_render_cfg_t rc;
        memset(&rc, 0, sizeof rc);
        rc.model = model;
        rc.quality = model == 3 ? PU_GFX_MEDIUM : PU_GFX_HIGH;
        rc.rain = cfg.wet;
        if (model == 2) {
            rc.look.spoiler = 2, rc.look.kit = 1, rc.look.rims = 2;
            rc.look.paint = 0x1E50D8, rc.look.neon = 0x30E0FF;
        } else if (model == 3) {
            rc.look.spoiler = 3, rc.look.kit = 2, rc.look.rims = 3;
            rc.look.paint = 0xE6E4EA, rc.look.neon = 0xFF2A9A;
        }
        pu_render_t *ren = pu_render_create(&mem, &p, 536, 536, &rc);
        uint16_t *px = (uint16_t *)calloc(536 * 240, 2);
        pu_surface_t s;
        pu_surface_init(&s, px, 536, 240, 536);
        static const int at[] = { 60, 200, 600, 1300, 1890, 1900, 2050, 2600, 3300, 4300, 5200 };
        int k = 0;
        for (int i = 0; i <= 5200 && k < (int)(sizeof at / sizeof at[0]); i++) {
            pu_race_input_t in = autopilot(r, (i / 400) % 2 ? 3.0f : -2.0f);
            if (i >= 1880 && i < 1900) {
                in.nos = (i == 1880);
                in.brake = false;            /* braking puts the NOS out */
            }
            pu_race_step(r, &in, 1.0f / 60.0f);
            r->events = 0;
            if (i != at[k]) continue;
            k++;
            pu_render_prepare(ren, r, 536, 240);
            pu_render_band(ren, &s, r);
            pu_hud_cfg_t hc;
            memset(&hc, 0, sizeof hc);
            hc.u = 2;
            hc.pause_x = 536 - 44;
            hc.pause_y = 4;
            hc.pause_w = hc.pause_h = 40;
            pu_hud_draw(&s, r, &hc);
            char path[128];
            snprintf(path, sizeof path, "out/race_%d_%04d.png", model, i);
            pu_host_write_png(path, &s);
        }
        pu_render_destroy(ren, &mem);
        pu_race_free(r, &mem);
        free(r);
        free(px);
    }
}

int main(int argc, char **argv)
{
    test_rng();
    test_crc_and_buffers();
    test_json();
    test_touch_race();
    test_touch_menu();
    test_tilt();
    test_save();
    test_profile();
    test_game_flow();
    test_game_lifecycle();
    test_game_corrupt_save();
    test_controls_json();
    test_car();
    test_track();
    test_race();
    test_render();
    test_game_race();
    if (argc > 1 && !strcmp(argv[1], "--shots")) {
        shots();
        race_shots();
    }
    printf("%d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
