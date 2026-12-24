/*
 * Pocket Underground - the desktop test backend
 *
 * A pu_platform_t for the host: storage in a folder through stdio, a clock
 * the test moves by hand, counted allocations, and fault injection for the
 * save tests (a write that stops after N bytes, as a power cut would; a
 * rename that fails). Used by tests/ and by the screenshot tool; not part
 * of any device build.
 */
#ifndef PU_HOST_H
#define PU_HOST_H

#include "pu_platform.h"
#include "pu_gfx.h"

typedef struct {
    char     root[256];        /* "" = no storage */
    uint32_t now_ms;
    long     allocs, frees;
    size_t   live_bytes;
    long     write_budget;     /* bytes left before writes fail; < 0 = unlimited */
    int      rename_fail_in;   /* fail the Nth rename from now (1 = the next); 0 = never */
    int      exit_requests;
    int      seeks;            /* file_seek calls (the asset loader skips with them) */
    int      sfx_count;
    bool     quiet;            /* no log lines on stderr */
} pu_host_t;

void pu_host_init(pu_host_t *h, pu_platform_t *p, const char *root);
/* Removes and recreates the folder (tests start from an empty card). */
void pu_host_wipe(const char *root);

/* Writes a surface as a PNG (stored deflate; no zlib needed). 0 = ok. */
int pu_host_write_png(const char *path, const pu_surface_t *s);

#endif
