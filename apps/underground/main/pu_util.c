/*
 * Pocket Underground - small portable utilities (see pu_util.h)
 */
#include "pu_util.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* ---- memory ------------------------------------------------------------ */

/* Each block carries its size in front, 16 bytes so the payload keeps the
 * platform's strictest alignment (the ESP32-S3's PSRAM malloc gives 16). */
#define PU_MEM_HDR 16u

void pu_mem_init(pu_mem_t *m, const pu_platform_t *plat)
{
    memset(m, 0, sizeof *m);
    m->plat = plat;
}

void *pu_mem_alloc(pu_mem_t *m, size_t bytes)
{
    if (!m || !m->plat || !m->plat->alloc) return NULL;
    uint8_t *p = (uint8_t *)m->plat->alloc(m->plat->user, bytes + PU_MEM_HDR);
    if (!p) {
        m->failures++;
        return NULL;
    }
    memset(p, 0, bytes + PU_MEM_HDR);
    memcpy(p, &bytes, sizeof bytes);
    m->live_blocks++;
    m->live_bytes += bytes;
    if (m->live_bytes > m->peak_bytes) m->peak_bytes = m->live_bytes;
    return p + PU_MEM_HDR;
}

void pu_mem_free(pu_mem_t *m, void *ptr)
{
    if (!ptr || !m || !m->plat) return;
    uint8_t *p = (uint8_t *)ptr - PU_MEM_HDR;
    size_t bytes;
    memcpy(&bytes, p, sizeof bytes);
    m->live_blocks--;
    m->live_bytes -= bytes;
    m->plat->release(m->plat->user, p);
}

/* ---- random: PCG32 (XSH RR), M. E. O'Neill's construction ---------------- */

void pu_rng_seed(pu_rng_t *r, uint64_t seed, uint64_t stream)
{
    r->state = 0u;
    r->inc = (stream << 1u) | 1u;
    (void)pu_rng_next(r);
    r->state += seed;
    (void)pu_rng_next(r);
}

uint32_t pu_rng_next(pu_rng_t *r)
{
    uint64_t old = r->state;
    r->state = old * 6364136223846793005ULL + r->inc;
    uint32_t xorshifted = (uint32_t)(((old >> 18u) ^ old) >> 27u);
    uint32_t rot = (uint32_t)(old >> 59u);
    return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
}

uint32_t pu_rng_below(pu_rng_t *r, uint32_t bound)
{
    if (bound <= 1u) return 0u;
    uint32_t threshold = (uint32_t)(-bound) % bound;   /* rejects the biased tail */
    for (;;) {
        uint32_t v = pu_rng_next(r);
        if (v >= threshold) return v % bound;
    }
}

int32_t pu_rng_range(pu_rng_t *r, int32_t lo, int32_t hi)
{
    if (hi <= lo) return lo;
    return lo + (int32_t)pu_rng_below(r, (uint32_t)(hi - lo) + 1u);
}

float pu_rng_float(pu_rng_t *r)
{
    return (float)(pu_rng_next(r) >> 8) * (1.0f / 16777216.0f);
}

uint32_t pu_hash32(uint32_t a, uint32_t b)
{
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
    h ^= h >> 16;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    h ^= h >> 16;
    return h;
}

/* ---- CRC-32 -------------------------------------------------------------- */

uint32_t pu_crc32(uint32_t crc, const void *data, size_t len)
{
    /* Bitwise, four bits at a time from a 16-entry table: small, and saves
     * are a few KB written a handful of times per session. */
    static const uint32_t t[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu,
        0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
        0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
        0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu,
    };
    const uint8_t *p = (const uint8_t *)data;
    crc = ~crc;
    for (size_t i = 0; i < len; i++) {
        crc ^= p[i];
        crc = (crc >> 4) ^ t[crc & 15u];
        crc = (crc >> 4) ^ t[crc & 15u];
    }
    return ~crc;
}

/* ---- serialisation ------------------------------------------------------- */

void pu_put_u32le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

uint32_t pu_get_u32le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void pu_put_u16le(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

uint16_t pu_get_u16le(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

void pu_wbuf_init(pu_wbuf_t *w, void *buf, uint32_t cap)
{
    w->buf = (uint8_t *)buf;
    w->cap = cap;
    w->len = 0;
    w->overflow = false;
}

void pu_w_bytes(pu_wbuf_t *w, const void *p, uint32_t n)
{
    if (w->overflow || n > w->cap - w->len) {
        w->overflow = true;
        return;
    }
    memcpy(w->buf + w->len, p, n);
    w->len += n;
}

void pu_w_u8(pu_wbuf_t *w, uint8_t v) { pu_w_bytes(w, &v, 1); }

void pu_w_u16(pu_wbuf_t *w, uint16_t v)
{
    uint8_t b[2];
    pu_put_u16le(b, v);
    pu_w_bytes(w, b, 2);
}

void pu_w_u32(pu_wbuf_t *w, uint32_t v)
{
    uint8_t b[4];
    pu_put_u32le(b, v);
    pu_w_bytes(w, b, 4);
}

void pu_w_i32(pu_wbuf_t *w, int32_t v) { pu_w_u32(w, (uint32_t)v); }

void pu_w_str(pu_wbuf_t *w, const char *s)
{
    size_t n = s ? strlen(s) : 0;
    if (n > 255) n = 255;
    pu_w_u8(w, (uint8_t)n);
    pu_w_bytes(w, s, (uint32_t)n);
}

void pu_rbuf_init(pu_rbuf_t *r, const void *buf, uint32_t len)
{
    r->buf = (const uint8_t *)buf;
    r->len = len;
    r->pos = 0;
    r->underflow = false;
}

void pu_r_bytes(pu_rbuf_t *r, void *p, uint32_t n)
{
    if (r->underflow || n > r->len - r->pos) {
        r->underflow = true;
        memset(p, 0, n);
        return;
    }
    memcpy(p, r->buf + r->pos, n);
    r->pos += n;
}

uint8_t pu_r_u8(pu_rbuf_t *r)
{
    uint8_t v;
    pu_r_bytes(r, &v, 1);
    return v;
}

uint16_t pu_r_u16(pu_rbuf_t *r)
{
    uint8_t b[2];
    pu_r_bytes(r, b, 2);
    return pu_get_u16le(b);
}

uint32_t pu_r_u32(pu_rbuf_t *r)
{
    uint8_t b[4];
    pu_r_bytes(r, b, 4);
    return pu_get_u32le(b);
}

int32_t pu_r_i32(pu_rbuf_t *r) { return (int32_t)pu_r_u32(r); }

void pu_r_str(pu_rbuf_t *r, char *out, uint32_t cap)
{
    uint32_t n = pu_r_u8(r);
    uint32_t keep = (cap > 0 && n >= cap) ? cap - 1 : n;
    if (cap == 0) {
        r->underflow = true;
        return;
    }
    pu_r_bytes(r, out, keep);
    out[r->underflow ? 0 : keep] = '\0';
    /* skip what did not fit */
    if (!r->underflow && n > keep) {
        if (n - keep > r->len - r->pos) r->underflow = true;
        else r->pos += n - keep;
    }
}

/* ---- logging ------------------------------------------------------------- */

void pu_logf(const pu_platform_t *plat, const char *fmt, ...)
{
    if (!plat || !plat->log) return;
    char line[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    plat->log(plat->user, line);
}
