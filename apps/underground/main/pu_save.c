/*
 * Pocket Underground - the save container (see pu_save.h)
 */
#include "pu_save.h"
#include "pu_util.h"

#include <stdio.h>
#include <string.h>

static bool have_storage(const pu_platform_t *p)
{
    return p && p->file_open && p->file_read && p->file_write && p->file_close &&
           p->file_remove && p->file_rename && p->file_exists;
}

static void path_of(char *out, size_t cap, const char *base, const char *ext)
{
    snprintf(out, cap, "%s.%s", base, ext);
}

static void header_make(uint8_t *h, uint16_t kind, uint16_t schema, uint32_t seq,
                        const void *payload, uint32_t len)
{
    memcpy(h, "PUSV", 4);
    pu_put_u16le(h + 4, schema);
    pu_put_u16le(h + 6, kind);
    pu_put_u32le(h + 8, seq);
    pu_put_u32le(h + 12, len);
    pu_put_u32le(h + 16, pu_crc32(0, payload, len));
    pu_put_u32le(h + 20, pu_crc32(0, h, 20));
}

/* Checks one header; on success fills schema/kind/seq/len. */
static bool header_ok(const uint8_t *h, uint32_t *len, uint32_t *seq, uint16_t *schema, uint16_t *kind)
{
    if (memcmp(h, "PUSV", 4) != 0) return false;
    if (pu_get_u32le(h + 20) != pu_crc32(0, h, 20)) return false;
    *schema = pu_get_u16le(h + 4);
    *kind = pu_get_u16le(h + 6);
    *seq = pu_get_u32le(h + 8);
    *len = pu_get_u32le(h + 12);
    return *len <= PU_SAVE_MAX;
}

/* Reads a whole file into buf: total bytes, or -1. */
static long read_file(const pu_platform_t *p, const char *path, uint8_t *buf, uint32_t cap)
{
    pu_file_t *f = p->file_open(p->user, path, "rb");
    if (!f) return -1;
    size_t n = p->file_read(p->user, f, buf, cap);
    /* one byte more than fits means the file is too long to be ours */
    uint8_t extra;
    size_t more = (n == cap) ? p->file_read(p->user, f, &extra, 1) : 0;
    p->file_close(p->user, f);
    if (more) return -1;
    return (long)n;
}

/* Whether a file is a complete, undamaged record (any kind), read into work.
 * One too large to check in work is given the benefit of the doubt: it is
 * kept as the backup, as it would have been without this check. */
static bool copy_valid(const pu_platform_t *p, const char *path, uint8_t *work, uint32_t cap)
{
    if (cap < PU_SAVE_HDR) return true;
    pu_file_t *f = p->file_open(p->user, path, "rb");
    if (!f) return false;
    uint32_t len = 0, seq;
    uint16_t schema, kind;
    bool ok = p->file_read(p->user, f, work, PU_SAVE_HDR) == PU_SAVE_HDR &&
              header_ok(work, &len, &seq, &schema, &kind);
    p->file_close(p->user, f);
    if (!ok) return false;
    if (PU_SAVE_HDR + len > cap) return true;
    long n = read_file(p, path, work, PU_SAVE_HDR + len);
    return n == (long)(PU_SAVE_HDR + len) && pu_crc32(0, work + PU_SAVE_HDR, len) == pu_get_u32le(work + 16);
}

pu_save_result_t pu_save_write(const pu_platform_t *p, const char *base,
                               uint16_t kind, uint16_t schema, uint32_t seq,
                               const void *payload, uint32_t len,
                               void *work, uint32_t work_cap)
{
    if (!have_storage(p)) return PU_SAVE_NO_STORAGE;
    if (len > PU_SAVE_MAX || work_cap < PU_SAVE_HDR + len) return PU_SAVE_TOO_BIG;

    char tmp[96], dat[96], bak[96];
    path_of(tmp, sizeof tmp, base, "tmp");
    path_of(dat, sizeof dat, base, "dat");
    path_of(bak, sizeof bak, base, "bak");

    uint8_t hdr[PU_SAVE_HDR];
    header_make(hdr, kind, schema, seq, payload, len);

    /* 1. the new copy, beside the old ones */
    pu_file_t *f = p->file_open(p->user, tmp, "wb");
    if (!f) return PU_SAVE_IO;
    bool ok = p->file_write(p->user, f, hdr, PU_SAVE_HDR) == PU_SAVE_HDR &&
              (len == 0 || p->file_write(p->user, f, payload, len) == len);
    if (p->file_close(p->user, f) != 0) ok = false;
    if (!ok) {
        p->file_remove(p->user, tmp);
        return PU_SAVE_IO;
    }

    /* read it back: the card must hold exactly what we meant */
    uint8_t *w = (uint8_t *)work;
    long got = read_file(p, tmp, w, PU_SAVE_HDR + len);
    if (got != (long)(PU_SAVE_HDR + len) || memcmp(w, hdr, PU_SAVE_HDR) != 0 ||
        memcmp(w + PU_SAVE_HDR, payload, len) != 0) {
        p->file_remove(p->user, tmp);
        return PU_SAVE_IO;
    }

    /* 2. the old .dat becomes the backup, if it is a good copy. A damaged
     * .dat is dropped instead, so it never replaces a good backup. */
    if (p->file_exists(p->user, dat)) {
        if (copy_valid(p, dat, w, work_cap)) {
            p->file_remove(p->user, bak);
            if (p->file_rename(p->user, dat, bak) != 0) {
                /* keep going: .tmp is complete and has the highest seq */
            }
        } else {
            p->file_remove(p->user, dat);
        }
    }
    /* 3. */
    if (p->file_rename(p->user, tmp, dat) != 0) {
        /* .tmp stays and is read as the newest valid copy */
        return PU_SAVE_IO;
    }
    return PU_SAVE_OK;
}

pu_save_result_t pu_save_read(const pu_platform_t *p, const char *base, uint16_t kind,
                              void *buf, uint32_t cap, pu_save_info_t *info)
{
    pu_save_info_t local;
    if (!info) info = &local;
    memset(info, 0, sizeof *info);
    if (!have_storage(p)) return PU_SAVE_NO_STORAGE;

    static const char *const ext[3] = { "dat", "tmp", "bak" };
    static const pu_save_source_t src[3] = { PU_SAVE_FROM_DAT, PU_SAVE_FROM_TMP, PU_SAVE_FROM_BAK };

    int best = -1;
    uint32_t best_seq = 0;
    bool any = false, wrong_kind = false, too_big = false;

    /* Pass 1: find the newest valid copy by its header and payload CRC.
     * The payload is read into buf, so a copy larger than cap is skipped. */
    for (int i = 0; i < 3; i++) {
        char path[96];
        path_of(path, sizeof path, base, ext[i]);
        if (!p->file_exists(p->user, path)) continue;
        any = true;
        pu_file_t *f = p->file_open(p->user, path, "rb");
        if (!f) {
            info->invalid_copies++;
            continue;
        }
        uint8_t h[PU_SAVE_HDR];
        uint32_t len = 0, seq = 0;
        uint16_t schema = 0, k = 0;
        bool valid = p->file_read(p->user, f, h, PU_SAVE_HDR) == PU_SAVE_HDR &&
                     header_ok(h, &len, &seq, &schema, &k);
        if (valid && k != kind) {
            valid = false;
            wrong_kind = true;
        }
        if (valid && len > cap) {
            valid = false;
            too_big = true;
        }
        if (valid) {
            uint8_t extra;
            valid = (len == 0 || p->file_read(p->user, f, buf, len) == len) &&
                    p->file_read(p->user, f, &extra, 1) == 0 &&
                    pu_crc32(0, buf, len) == pu_get_u32le(h + 16);
        }
        p->file_close(p->user, f);
        if (!valid) {
            info->invalid_copies++;
            continue;
        }
        if (best < 0 || seq > best_seq) {
            best = i;
            best_seq = seq;
        }
    }

    if (best < 0) {
        if (!any) return PU_SAVE_MISSING;
        if (too_big) return PU_SAVE_TOO_BIG;
        if (wrong_kind) return PU_SAVE_WRONG_KIND;
        return PU_SAVE_CORRUPT;
    }

    /* Pass 2: buf holds the last valid copy read, which may not be the best;
     * read the best one again (a few KB, only when a game starts). */
    char path[96];
    path_of(path, sizeof path, base, ext[best]);
    pu_file_t *f = p->file_open(p->user, path, "rb");
    if (!f) return PU_SAVE_IO;
    uint8_t h[PU_SAVE_HDR];
    uint32_t len = 0, seq = 0;
    uint16_t schema = 0, k = 0;
    bool ok = p->file_read(p->user, f, h, PU_SAVE_HDR) == PU_SAVE_HDR &&
              header_ok(h, &len, &seq, &schema, &k) && len <= cap &&
              (len == 0 || p->file_read(p->user, f, buf, len) == len) &&
              pu_crc32(0, buf, len) == pu_get_u32le(h + 16);
    p->file_close(p->user, f);
    if (!ok) return PU_SAVE_CORRUPT;

    info->schema = schema;
    info->kind = k;
    info->seq = seq;
    info->len = len;
    info->source = src[best];
    return PU_SAVE_OK;
}

void pu_save_erase(const pu_platform_t *p, const char *base)
{
    if (!have_storage(p)) return;
    static const char *const ext[3] = { "dat", "tmp", "bak" };
    for (int i = 0; i < 3; i++) {
        char path[96];
        path_of(path, sizeof path, base, ext[i]);
        p->file_remove(p->user, path);
    }
}

const char *pu_save_result_name(pu_save_result_t r)
{
    switch (r) {
    case PU_SAVE_OK: return "ok";
    case PU_SAVE_MISSING: return "missing";
    case PU_SAVE_CORRUPT: return "corrupt";
    case PU_SAVE_IO: return "io";
    case PU_SAVE_TOO_BIG: return "too big";
    case PU_SAVE_WRONG_KIND: return "wrong kind";
    case PU_SAVE_NO_STORAGE: return "no storage";
    default: return "?";
    }
}
