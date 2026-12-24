/*
 * Pocket Underground - small portable utilities
 *
 *   pu_mem_*   counted allocation through the platform, so a test can prove
 *              that a game opened and closed leaves nothing behind;
 *   pu_rng_*   a seeded PCG32: the same seed gives the same events, tracks
 *              and traffic on every platform;
 *   pu_crc32   for the saves;
 *   pu_wbuf / pu_rbuf  little-endian serialisation, field by field, so a save
 *              written on the watch loads on Android (no struct dumps).
 */
#ifndef PU_UTIL_H
#define PU_UTIL_H

#include "pu_platform.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PU_MIN(a, b) ((a) < (b) ? (a) : (b))
#define PU_MAX(a, b) ((a) > (b) ? (a) : (b))
#define PU_CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
#define PU_COUNTOF(a) (sizeof(a) / sizeof((a)[0]))

/* ---- memory ------------------------------------------------------------ */

typedef struct {
    const pu_platform_t *plat;
    uint32_t live_blocks;
    size_t   live_bytes;
    size_t   peak_bytes;
    uint32_t failures;
} pu_mem_t;

void  pu_mem_init(pu_mem_t *m, const pu_platform_t *plat);
void *pu_mem_alloc(pu_mem_t *m, size_t bytes);     /* zeroed, or NULL */
void  pu_mem_free(pu_mem_t *m, void *ptr);         /* NULL is fine */

/* ---- random ------------------------------------------------------------ */

typedef struct {
    uint64_t state;
    uint64_t inc;
} pu_rng_t;

void     pu_rng_seed(pu_rng_t *r, uint64_t seed, uint64_t stream);
uint32_t pu_rng_next(pu_rng_t *r);
uint32_t pu_rng_below(pu_rng_t *r, uint32_t bound);          /* [0, bound), unbiased */
int32_t  pu_rng_range(pu_rng_t *r, int32_t lo, int32_t hi);  /* [lo, hi] */
float    pu_rng_float(pu_rng_t *r);                          /* [0, 1) */

/* A 32-bit mix of several values, for seeds derived from others. */
uint32_t pu_hash32(uint32_t a, uint32_t b);

/* ---- CRC-32 (IEEE 802.3, reflected, as zlib's crc32) -------------------- */

uint32_t pu_crc32(uint32_t crc, const void *data, size_t len);

/* ---- serialisation ----------------------------------------------------- */

typedef struct {
    uint8_t *buf;
    uint32_t cap;
    uint32_t len;
    bool     overflow;
} pu_wbuf_t;

void pu_wbuf_init(pu_wbuf_t *w, void *buf, uint32_t cap);
void pu_w_u8(pu_wbuf_t *w, uint8_t v);
void pu_w_u16(pu_wbuf_t *w, uint16_t v);
void pu_w_u32(pu_wbuf_t *w, uint32_t v);
void pu_w_i32(pu_wbuf_t *w, int32_t v);
void pu_w_bytes(pu_wbuf_t *w, const void *p, uint32_t n);
void pu_w_str(pu_wbuf_t *w, const char *s);     /* u8 length + bytes, at most 255 */

typedef struct {
    const uint8_t *buf;
    uint32_t len;
    uint32_t pos;
    bool     underflow;
} pu_rbuf_t;

void     pu_rbuf_init(pu_rbuf_t *r, const void *buf, uint32_t len);
uint8_t  pu_r_u8(pu_rbuf_t *r);
uint16_t pu_r_u16(pu_rbuf_t *r);
uint32_t pu_r_u32(pu_rbuf_t *r);
int32_t  pu_r_i32(pu_rbuf_t *r);
void     pu_r_bytes(pu_rbuf_t *r, void *p, uint32_t n);
void     pu_r_str(pu_rbuf_t *r, char *out, uint32_t cap);   /* always terminated */

/* Little-endian helpers on raw bytes. */
void     pu_put_u32le(uint8_t *p, uint32_t v);
uint32_t pu_get_u32le(const uint8_t *p);
void     pu_put_u16le(uint8_t *p, uint16_t v);
uint16_t pu_get_u16le(const uint8_t *p);

/* ---- logging ----------------------------------------------------------- */

/* printf-style line to plat->log, if there is one. Not for per-frame use. */
void pu_logf(const pu_platform_t *plat, const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 2, 3)))
#endif
    ;

#ifdef __cplusplus
}
#endif

#endif
