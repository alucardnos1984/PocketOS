/*
 * Pocket Underground - the packed asset files (see pu_pack.h)
 */
#include "pu_pack.h"

#include <stdio.h>
#include <string.h>

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

const char *pu_pack_status_name(pu_pack_status_t s)
{
    switch (s) {
    case PU_PACK_OK: return "ok";
    case PU_PACK_NO_STORAGE: return "no storage";
    case PU_PACK_MISSING: return "missing";
    case PU_PACK_CORRUPT: return "damaged";
    case PU_PACK_NO_MEMORY: return "no memory";
    }
    return "?";
}

static size_t read_all(pu_pack_t *pk, void *buf, size_t n)
{
    size_t got = pk->plat->file_read(pk->plat->user, pk->f, buf, n);
    pk->pos += (uint32_t)got;
    return got;
}

/* to an absolute offset: a seek if the platform has one, else skipping forward
 * (or opening the file again to go back) */
static bool go_to(pu_pack_t *pk, uint32_t off)
{
    if (pk->pos == off) return true;
    const pu_platform_t *p = pk->plat;
    if (p->file_seek) {
        if (p->file_seek(p->user, pk->f, off) != 0) return false;
        pk->pos = off;
        return true;
    }
    if (off < pk->pos) {
        p->file_close(p->user, pk->f);
        pk->f = p->file_open(p->user, pk->path, "rb");
        pk->pos = 0;
        if (!pk->f) return false;
    }
    uint8_t junk[64];
    while (pk->pos < off) {
        size_t n = PU_MIN((size_t)(off - pk->pos), sizeof junk);
        if (read_all(pk, junk, n) != n) return false;
    }
    return true;
}

pu_pack_status_t pu_pack_open(pu_pack_t *pk, const pu_platform_t *plat, pu_mem_t *mem, const char *rel)
{
    memset(pk, 0, sizeof *pk);
    pk->plat = plat;
    snprintf(pk->path, sizeof pk->path, "%s", rel);
    if (!plat || !plat->file_open || !plat->file_read || !plat->file_close) return PU_PACK_NO_STORAGE;
    pk->f = plat->file_open(plat->user, rel, "rb");
    if (!pk->f) return PU_PACK_MISSING;
    uint8_t h[16];
    pu_pack_status_t st = PU_PACK_CORRUPT;
    if (read_all(pk, h, sizeof h) != sizeof h || memcmp(h, "PUA1", 4) != 0 || rd16(h + 4) != PU_PACK_VERSION) goto fail;
    pk->count = rd16(h + 6);
    pk->data_size = rd32(h + 8);
    uint32_t toc_crc = rd32(h + 12);
    if (pk->count == 0 || pk->count > 4096) goto fail;
    size_t tb = (size_t)pk->count * 48u;
    uint8_t *raw = (uint8_t *)pu_mem_alloc(mem, tb);
    pk->toc = (pu_pack_entry_t *)pu_mem_alloc(mem, sizeof(pu_pack_entry_t) * pk->count);
    if (!raw || !pk->toc) {
        pu_mem_free(mem, raw);
        st = PU_PACK_NO_MEMORY;
        goto fail;
    }
    bool ok = read_all(pk, raw, tb) == tb && pu_crc32(0, raw, tb) == toc_crc;
    for (uint16_t i = 0; ok && i < pk->count; i++) {
        const uint8_t *e = raw + (size_t)i * 48u;
        pu_pack_entry_t *t = &pk->toc[i];
        memcpy(t->id, e, PU_PACK_ID_LEN);
        t->id[PU_PACK_ID_LEN - 1] = 0;
        t->fmt = e[20];
        t->flags = e[21];
        t->w = rd16(e + 22);
        t->h = rd16(e + 24);
        t->x = (int16_t)rd16(e + 26);
        t->y = (int16_t)rd16(e + 28);
        t->extra = rd16(e + 30);
        t->offset = rd32(e + 32);
        t->size = rd32(e + 36);
        t->crc = rd32(e + 40);
        if ((uint64_t)t->offset + t->size > pk->data_size) ok = false;
    }
    pu_mem_free(mem, raw);
    if (!ok) goto fail;
    pk->data_at = 16u + (uint32_t)tb;
    return PU_PACK_OK;
fail:
    pu_pack_close(pk, mem);
    return st;
}

void pu_pack_close(pu_pack_t *pk, pu_mem_t *mem)
{
    if (pk->f && pk->plat) pk->plat->file_close(pk->plat->user, pk->f);
    pk->f = NULL;
    pu_mem_free(mem, pk->toc);
    pk->toc = NULL;
    pk->count = 0;
}

const pu_pack_entry_t *pu_pack_find(const pu_pack_t *pk, const char *id)
{
    for (uint16_t i = 0; i < pk->count; i++) {
        if (strncmp(pk->toc[i].id, id, PU_PACK_ID_LEN) == 0) return &pk->toc[i];
    }
    return NULL;
}

size_t pu_pack_entry_bytes(const pu_pack_entry_t *e)
{
    size_t n = (size_t)e->w * (size_t)e->h;
    switch (e->fmt) {
    case PU_FMT_RGB565: return n * 2;
    case PU_FMT_RGB565A8: return n * 3;
    case PU_FMT_IDX8: return 512 + n;
    case PU_FMT_CAR: return n * 4;
    case PU_FMT_CAROV: return n * 5;
    case PU_FMT_ADD565: return n * 2;
    case PU_FMT_A8: return n;
    case PU_FMT_META: return e->size >= 2 ? e->size : 0;      /* checked against its count on use */
    case PU_FMT_IDX8MIP: {
        size_t t = 512;
        int w = e->w, h = e->h;
        if (e->extra < 1 || e->extra > 6) return 0;
        for (int l = 0; l < e->extra; l++) {
            t += (size_t)w * (size_t)h;
            w /= 2;
            h /= 2;
        }
        return t;
    }
    default: return 0;
    }
}

void *pu_pack_read(pu_pack_t *pk, pu_mem_t *mem, const pu_pack_entry_t *e)
{
    if (!e || !pk->f) return NULL;
    size_t want = pu_pack_entry_bytes(e);
    if (want == 0 || want != e->size) {
        pk->bad++;
        return NULL;
    }
    uint8_t *buf = (uint8_t *)pu_mem_alloc(mem, e->size);
    if (!buf) return NULL;
    if (!go_to(pk, pk->data_at + e->offset) || read_all(pk, buf, e->size) != e->size || pu_crc32(0, buf, e->size) != e->crc) {
        pu_mem_free(mem, buf);
        pk->bad++;
        return NULL;
    }
    if (e->fmt == PU_FMT_META && (size_t)2 + (size_t)rd16(buf) * 12u != e->size) {
        pu_mem_free(mem, buf);
        pk->bad++;
        return NULL;
    }
    return buf;
}

void *pu_pack_read_id(pu_pack_t *pk, pu_mem_t *mem, const char *id, const pu_pack_entry_t **out)
{
    const pu_pack_entry_t *e = pu_pack_find(pk, id);
    if (out) *out = e;
    return e ? pu_pack_read(pk, mem, e) : NULL;
}

bool pu_pack_point(const void *meta, size_t bytes, const char *name, int *x, int *y)
{
    const uint8_t *b = (const uint8_t *)meta;
    if (!b || bytes < 2) return false;
    uint16_t n = rd16(b);
    if ((size_t)2 + (size_t)n * 12u > bytes) return false;
    for (uint16_t i = 0; i < n; i++) {
        const uint8_t *e = b + 2 + (size_t)i * 12u;
        if (strncmp((const char *)e, name, 8) == 0) {
            *x = (int16_t)rd16(e + 8);
            *y = (int16_t)rd16(e + 10);
            return true;
        }
    }
    return false;
}
