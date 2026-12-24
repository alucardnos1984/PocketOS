/*
 * Pocket Underground - unit tests of the portable core (host build)
 *
 * Run: tests/run_tests.sh (gcc with AddressSanitizer and UBSan, in WSL or
 * Linux). Every test starts from an empty folder standing in for the card.
 */
#include "pu_game.h"
#include "pu_host.h"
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
 * five items 32 px tall with 6 px gaps */
#define TITLE_X 380
static int title_y(int i) { return 28 + i * 38 + 16; }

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
    rig_tap(&r, TITLE_X, title_y(4));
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
    rig_tap(&r, TITLE_X, title_y(2));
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
        for (int st = PU_ST_TITLE; st <= PU_ST_INPUT_TEST; st++) {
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

/* ---- screenshots, for looking at the layouts ------------------------------ */

static void shots(void)
{
    static const struct { int w, h; const char *tag; } sz[] = { { 536, 240, "land" }, { 240, 536, "port" } };
    static const struct { pu_state_t st; const char *name; } sc[] = {
        { PU_ST_TITLE, "title" }, { PU_ST_CAREER, "career" }, { PU_ST_CONTROLS, "controls" },
        { PU_ST_INPUT_TEST, "input" }, { PU_ST_CONFIRM_NEW, "confirm" },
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
    if (argc > 1 && !strcmp(argv[1], "--shots")) shots();
    printf("%d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
