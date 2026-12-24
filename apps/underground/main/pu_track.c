/*
 * Pocket Underground - tracks (see pu_track.h)
 */
#include "pu_track.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI_F 3.14159265f

static float smooth01(float t)
{
    t = PU_CLAMP(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/* ---- props: each zone's rules ----------------------------------------------- */

typedef struct {
    pu_prop_t *out;
    int        n, cap;
} sink_t;

static void put(sink_t *k, uint8_t kind, float x, uint8_t variant, bool solid)
{
    if (k->out && k->n < k->cap) {
        pu_prop_t *p = &k->out[k->n];
        p->kind = kind;
        p->x = x;
        p->variant = variant;
        p->solid = solid;
        p->pad = 0;
    }
    k->n++;
}

/* The props of segment i. The rng advances the same way whether or not
 * anything is stored, so counting and filling agree. */
static void place(const pu_track_t *t, int i, pu_rng_t *r, sink_t *k)
{
    const pu_seg_t *s = &t->seg[i];
    float w = s->half_w;
    uint8_t v = (uint8_t)pu_rng_below(r, 256);
    float jitter = pu_rng_float(r);
    bool bend = fabsf(s->curve) > 1.0f / 220.0f;

    if (s->flags & PU_SEG_START) {
        put(k, PU_PROP_GANTRY, 0.0f, 0, false);
        return;
    }
    if (s->flags & PU_SEG_BRIDGE) return;

    /* bend warnings on the outside, every other segment */
    if (bend && (i & 1) == 0) put(k, PU_PROP_CHEVRON, s->curve > 0 ? -(w + 1.6f) : (w + 1.6f), 0, true);

    switch (s->zone) {
    case PU_ZONE_DOWNTOWN:
        if (i % 6 == 0) {
            put(k, PU_PROP_LAMP, -(w + 1.2f), 0, true);
            put(k, PU_PROP_LAMP, w + 1.2f, 1, true);
        }
        if (i % 4 == 1) put(k, PU_PROP_TOWER, -(w + 10.0f + jitter * 6.0f), v, false);
        if (i % 4 == 3) put(k, PU_PROP_TOWER, w + 10.0f + jitter * 6.0f, (uint8_t)(v ^ 0x5A), false);
        if (i % 18 == 9) put(k, PU_PROP_NEON, (v & 1) ? -(w + 4.0f) : (w + 4.0f), v, true);
        if (i % 50 == 25) put(k, PU_PROP_BILLBOARD, (v & 2) ? -(w + 7.0f) : (w + 7.0f), v, false);
        break;
    case PU_ZONE_HARBOR:
        /* first: the sheds stand behind whatever else this segment puts beside the road */
        if (i % 12 == 8) put(k, PU_PROP_WAREHOUSE, (v & 4) ? -(w + 17.0f + jitter * 4.0f) : (w + 17.0f + jitter * 4.0f), v, false);
        if (i % 4 == 0) put(k, PU_PROP_PALM, (i & 4) ? -(w + 2.6f) : (w + 2.6f), v, true);
        if (i % 5 == 2) put(k, PU_PROP_CONTAINER, -(w + 6.0f + jitter * 5.0f), v, false);
        if (i % 5 == 4) put(k, PU_PROP_CONTAINER, w + 6.0f + jitter * 5.0f, (uint8_t)(v ^ 0x33), false);
        if (i % 40 == 20) put(k, PU_PROP_CRANE, (v & 1) ? -(w + 24.0f) : (w + 24.0f), v, false);
        if (i % 8 == 6) put(k, PU_PROP_LAMP, (i & 8) ? -(w + 1.2f) : (w + 1.2f), 2, true);
        break;
    case PU_ZONE_HIGHWAY:
    default:
        put(k, PU_PROP_BARRIER, -(w + 0.7f), 0, true);
        put(k, PU_PROP_BARRIER, w + 0.7f, 0, true);
        if (i % 8 == 0) put(k, PU_PROP_LAMP, -(w + 1.0f), 3, false);   /* behind the barrier */
        if (i % 8 == 4) put(k, PU_PROP_LAMP, w + 1.0f, 3, false);
        if (i % 36 == 18) put(k, PU_PROP_BILLBOARD, (v & 1) ? -(w + 8.0f) : (w + 8.0f), v, false);
        break;
    }
}

/* ---- building ------------------------------------------------------------------ */

bool pu_track_build(pu_track_t *t, pu_mem_t *mem, const char *name, const pu_section_t *sec, int nsec,
                    bool loop, int laps, float half_w, int lanes, uint32_t seed)
{
    memset(t, 0, sizeof *t);
    if (!sec || nsec <= 0) return false;
    long total = 0;
    for (int i = 0; i < nsec; i++) total += (long)sec[i].enter + sec[i].hold + sec[i].leave;
    if (total < 20 || total > PU_TRACK_MAX_SEGS) return false;
    t->seg = (pu_seg_t *)pu_mem_alloc(mem, sizeof(pu_seg_t) * (size_t)total);
    if (!t->seg) return false;
    t->nseg = (int)total;
    snprintf(t->name, sizeof t->name, "%s", name ? name : "TRACK");
    t->loop = loop;
    t->laps = (uint8_t)PU_CLAMP(laps, 1, 9);
    t->half_w = PU_CLAMP(half_w, 3.0f, 12.0f);
    t->lanes = (uint8_t)PU_CLAMP(lanes, 1, 4);
    t->length = (float)total * PU_SEG_LEN;

    int n = 0;
    float y = 0;
    for (int si = 0; si < nsec; si++) {
        const pu_section_t *c = &sec[si];
        int len = c->enter + c->hold + c->leave;
        float y0 = y;
        for (int j = 0; j < len; j++) {
            pu_seg_t *s = &t->seg[n];
            float k;
            if (j < c->enter) k = smooth01((float)(j + 1) / (float)(c->enter + 1));
            else if (j < c->enter + c->hold) k = 1.0f;
            else k = 1.0f - smooth01((float)(j - c->enter - c->hold + 1) / (float)(c->leave + 1));
            s->curve = c->curve * k;
            float tt = (float)j / (float)len;
            s->y = y0 + c->rise * (1.0f - cosf(PI_F * tt)) * 0.5f;
            s->half_w = t->half_w;
            s->lanes = t->lanes;
            s->zone = (uint8_t)PU_MIN(c->zone, PU_ZONE_COUNT - 1);
            s->flags = j == 0 ? c->flags : 0;
            if ((s->flags & PU_SEG_CHECKPOINT) && t->ncheck < (int)PU_COUNTOF(t->checkpoints))
                t->checkpoints[t->ncheck++] = n;
            n++;
        }
        y = y0 + c->rise;
    }
    /* a loop must meet itself: spread any height left over along the lap */
    if (loop && fabsf(y) > 0.001f) {
        for (int i = 0; i < n; i++) t->seg[i].y -= y * (float)i / (float)n;
    }
    t->seg[0].flags |= PU_SEG_START;

    /* props: count, then fill with the same sequence */
    pu_rng_t r;
    sink_t k = { NULL, 0, 0 };
    pu_rng_seed(&r, seed, 7);
    for (int i = 0; i < n; i++) place(t, i, &r, &k);
    int total_props = k.n;
    if (total_props > 0xFFFF) total_props = 0xFFFF;
    t->prop = (pu_prop_t *)pu_mem_alloc(mem, sizeof(pu_prop_t) * (size_t)(total_props > 0 ? total_props : 1));
    if (!t->prop) {
        pu_track_free(t, mem);
        return false;
    }
    pu_rng_seed(&r, seed, 7);
    sink_t f = { t->prop, 0, total_props };
    for (int i = 0; i < n; i++) {
        int before = f.n;
        place(t, i, &r, &f);
        int got = PU_MIN(f.n, total_props) - PU_MIN(before, total_props);
        t->seg[i].prop0 = (uint16_t)PU_MIN(before, total_props);
        t->seg[i].nprop = (uint8_t)PU_CLAMP(got, 0, 255);
    }
    t->nprop = total_props;
    return true;
}

void pu_track_free(pu_track_t *t, pu_mem_t *mem)
{
    pu_mem_free(mem, t->seg);
    pu_mem_free(mem, t->prop);
    t->seg = NULL;
    t->prop = NULL;
    t->nseg = t->nprop = 0;
}

/* ---- the test track -------------------------------------------------------------- */

#define R(radius) (1.0f / (radius))

static const pu_section_t HARBOR_LOOP[] = {
    /* enter hold leave  curve      rise   zone               flags */
    {  0, 60,  0,  0,          0,    PU_ZONE_DOWNTOWN, PU_SEG_START },
    { 15, 30, 15,  R(250),     0,    PU_ZONE_DOWNTOWN, 0 },
    {  0, 20,  0,  0,          8,    PU_ZONE_DOWNTOWN, 0 },
    { 12, 24, 12, -R(120),    -8,    PU_ZONE_DOWNTOWN, 0 },
    {  0, 30,  0,  0,          6,    PU_ZONE_HARBOR,   PU_SEG_CHECKPOINT },
    {  0, 25,  0,  0,         -6,    PU_ZONE_HARBOR,   0 },
    { 10, 20, 10,  R(60),      0,    PU_ZONE_HARBOR,   0 },
    {  0, 40,  0,  0,          0,    PU_ZONE_HARBOR,   0 },
    { 10, 14, 10, -R(150),     0,    PU_ZONE_HARBOR,   0 },
    { 10, 14, 10,  R(150),     0,    PU_ZONE_HARBOR,   0 },
    {  0, 80,  0,  0,         12,    PU_ZONE_HIGHWAY,  PU_SEG_CHECKPOINT },
    { 20, 60, 20, -R(400),   -12,    PU_ZONE_HIGHWAY,  0 },
    {  0, 40,  0,  0,          0,    PU_ZONE_HIGHWAY,  0 },
    { 15, 25, 15,  R(180),     0,    PU_ZONE_DOWNTOWN, PU_SEG_CHECKPOINT },
    {  0, 30,  0,  0,         -5,    PU_ZONE_DOWNTOWN, 0 },
    {  0, 30,  0,  0,          5,    PU_ZONE_DOWNTOWN, 0 },
    { 12, 18, 12, -R(90),      0,    PU_ZONE_DOWNTOWN, 0 },
    {  0, 50,  0,  0,          0,    PU_ZONE_DOWNTOWN, 0 },
};

bool pu_track_test(pu_track_t *t, pu_mem_t *mem)
{
    return pu_track_build(t, mem, "HARBOR LOOP", HARBOR_LOOP, (int)PU_COUNTOF(HARBOR_LOOP), true, 2, 6.0f, 3,
                          0x88D88u);
}

/* ---- queries ------------------------------------------------------------------- */

float pu_track_wrap(const pu_track_t *t, float s)
{
    if (!t->loop) return PU_CLAMP(s, 0.0f, t->length - 0.001f);
    float L = t->length;
    s = fmodf(s, L);
    if (s < 0) s += L;
    if (s >= L) s = 0;
    return s;
}

int pu_track_seg_at(const pu_track_t *t, float s, float *frac)
{
    s = pu_track_wrap(t, s);
    float f = s / PU_SEG_LEN;
    int i = (int)f;
    if (i >= t->nseg) i = t->nseg - 1;
    if (i < 0) i = 0;
    if (frac) *frac = PU_CLAMP(f - (float)i, 0.0f, 1.0f);
    return i;
}

static int next_seg(const pu_track_t *t, int i)
{
    i++;
    if (i >= t->nseg) i = t->loop ? 0 : t->nseg - 1;
    return i;
}

float pu_track_height(const pu_track_t *t, float s)
{
    float f;
    int i = pu_track_seg_at(t, s, &f);
    int j = next_seg(t, i);
    return t->seg[i].y + (t->seg[j].y - t->seg[i].y) * f;
}

float pu_track_curve(const pu_track_t *t, float s)
{
    float f;
    int i = pu_track_seg_at(t, s, &f);
    int j = next_seg(t, i);
    return t->seg[i].curve + (t->seg[j].curve - t->seg[i].curve) * f;
}

float pu_track_slope(const pu_track_t *t, float s)
{
    float f;
    int i = pu_track_seg_at(t, s, &f);
    int j = next_seg(t, i);
    return (t->seg[j].y - t->seg[i].y) / PU_SEG_LEN;
}
