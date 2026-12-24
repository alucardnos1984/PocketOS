/*
 * Pocket Underground - the desktop test backend (see pu_host.h)
 */
#define _POSIX_C_SOURCE 200809L
#include "pu_host.h"
#include "pu_util.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

struct pu_file {
    FILE *fp;
};

static void join(const pu_host_t *h, const char *rel, char *out, size_t cap)
{
    snprintf(out, cap, "%s/%s", h->root, rel);
}

static uint32_t h_time(void *u) { return ((pu_host_t *)u)->now_ms; }

static void *h_alloc(void *u, size_t n)
{
    pu_host_t *h = (pu_host_t *)u;
    size_t *p = (size_t *)calloc(1, n + sizeof(size_t) * 2);
    if (!p) return NULL;
    p[0] = n;
    h->allocs++;
    h->live_bytes += n;
    return p + 2;
}

static void h_release(void *u, void *ptr)
{
    if (!ptr) return;
    pu_host_t *h = (pu_host_t *)u;
    size_t *p = (size_t *)ptr - 2;
    h->frees++;
    h->live_bytes -= p[0];
    free(p);
}

static void h_log(void *u, const char *line)
{
    if (!((pu_host_t *)u)->quiet) fprintf(stderr, "[pu] %s\n", line);
}

static pu_file_t *h_open(void *u, const char *rel, const char *mode)
{
    pu_host_t *h = (pu_host_t *)u;
    if (!h->root[0]) return NULL;
    char path[512];
    join(h, rel, path, sizeof path);
    FILE *fp = fopen(path, mode);
    if (!fp) return NULL;
    pu_file_t *f = (pu_file_t *)malloc(sizeof *f);
    if (!f) {
        fclose(fp);
        return NULL;
    }
    f->fp = fp;
    return f;
}

static size_t h_read(void *u, pu_file_t *f, void *buf, size_t n)
{
    (void)u;
    return fread(buf, 1, n, f->fp);
}

static int h_seek(void *u, pu_file_t *f, uint32_t off)
{
    pu_host_t *h = (pu_host_t *)u;
    h->seeks++;
    return fseek(f->fp, (long)off, SEEK_SET) == 0 ? 0 : -1;
}

static size_t h_write(void *u, pu_file_t *f, const void *buf, size_t n)
{
    pu_host_t *h = (pu_host_t *)u;
    if (h->write_budget >= 0) {
        if ((long)n > h->write_budget) {
            size_t part = (size_t)h->write_budget;
            size_t w = fwrite(buf, 1, part, f->fp);
            h->write_budget = 0;
            return w;              /* short: the power went */
        }
        h->write_budget -= (long)n;
    }
    return fwrite(buf, 1, n, f->fp);
}

static int h_close(void *u, pu_file_t *f)
{
    (void)u;
    int r = fclose(f->fp);
    free(f);
    return r == 0 ? 0 : -1;
}

static int h_remove(void *u, const char *rel)
{
    pu_host_t *h = (pu_host_t *)u;
    char path[512];
    join(h, rel, path, sizeof path);
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    return remove(path) == 0 ? 0 : -1;
}

static int h_rename(void *u, const char *from, const char *to)
{
    pu_host_t *h = (pu_host_t *)u;
    if (h->rename_fail_in > 0 && --h->rename_fail_in == 0) return -1;
    char a[512], b[512];
    join(h, from, a, sizeof a);
    join(h, to, b, sizeof b);
    struct stat st;
    if (stat(b, &st) == 0) return -1;      /* as FAT: no rename over a file */
    return rename(a, b) == 0 ? 0 : -1;
}

static bool h_exists(void *u, const char *rel)
{
    pu_host_t *h = (pu_host_t *)u;
    char path[512];
    join(h, rel, path, sizeof path);
    struct stat st;
    return stat(path, &st) == 0;
}

static int h_mkdir(void *u, const char *rel)
{
    pu_host_t *h = (pu_host_t *)u;
    char path[512];
    join(h, rel, path, sizeof path);
    struct stat st;
    if (stat(path, &st) == 0) return 0;
    return mkdir(path, 0777) == 0 ? 0 : -1;
}

static uint32_t h_entropy(void *u)
{
    return 0xC0FFEE00u ^ ((pu_host_t *)u)->now_ms;
}

static void h_sfx(void *u, pu_sfx_t s)
{
    (void)s;
    ((pu_host_t *)u)->sfx_count++;
}

static void h_exit(void *u)
{
    ((pu_host_t *)u)->exit_requests++;
}

void pu_host_init(pu_host_t *h, pu_platform_t *p, const char *root)
{
    memset(h, 0, sizeof *h);
    memset(p, 0, sizeof *p);
    if (root) snprintf(h->root, sizeof h->root, "%s", root);
    h->write_budget = -1;
    h->now_ms = 1000;
    p->user = h;
    p->time_ms = h_time;
    p->alloc = h_alloc;
    p->release = h_release;
    p->log = h_log;
    if (h->root[0]) {
        p->file_open = h_open;
        p->file_read = h_read;
        p->file_write = h_write;
        p->file_close = h_close;
        p->file_seek = h_seek;
        p->file_remove = h_remove;
        p->file_rename = h_rename;
        p->file_exists = h_exists;
        p->make_dir = h_mkdir;
    }
    p->entropy = h_entropy;
    p->sfx = h_sfx;
    p->request_exit = h_exit;
}

static void rm_tree(const char *path)
{
    DIR *d = opendir(path);
    if (!d) {
        remove(path);
        return;
    }
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char sub[768];
        snprintf(sub, sizeof sub, "%s/%s", path, e->d_name);
        struct stat st;
        if (stat(sub, &st) == 0 && S_ISDIR(st.st_mode)) rm_tree(sub);
        else remove(sub);
    }
    closedir(d);
    rmdir(path);
}

void pu_host_wipe(const char *root)
{
    rm_tree(root);
    mkdir(root, 0777);
}

/* ---- PNG, stored deflate ------------------------------------------------- */

static void be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static void chunk(FILE *f, const char *type, const uint8_t *data, uint32_t len)
{
    uint8_t b[8];
    be32(b, len);
    memcpy(b + 4, type, 4);
    fwrite(b, 1, 8, f);
    if (len) fwrite(data, 1, len, f);
    uint32_t crc = pu_crc32(0, type, 4);
    crc = pu_crc32(crc, data, len);
    be32(b, crc);
    fwrite(b, 1, 4, f);
}

int pu_host_write_png(const char *path, const pu_surface_t *s)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    fwrite(sig, 1, 8, f);
    uint8_t ihdr[13];
    be32(ihdr, (uint32_t)s->w);
    be32(ihdr + 4, (uint32_t)s->h);
    ihdr[8] = 8;   /* depth */
    ihdr[9] = 2;   /* RGB */
    ihdr[10] = ihdr[11] = ihdr[12] = 0;
    chunk(f, "IHDR", ihdr, 13);

    size_t row = (size_t)s->w * 3 + 1;
    size_t raw_len = row * (size_t)s->h;
    uint8_t *raw = (uint8_t *)malloc(raw_len);
    for (int y = 0; y < s->h; y++) {
        uint8_t *r = raw + (size_t)y * row;
        r[0] = 0;
        for (int x = 0; x < s->w; x++) {
            uint16_t c = s->px[(size_t)y * s->stride + x];
            uint8_t R = (uint8_t)((c >> 11) << 3), G = (uint8_t)(((c >> 5) & 63) << 2), B = (uint8_t)((c & 31) << 3);
            r[1 + x * 3] = (uint8_t)(R | R >> 5);
            r[2 + x * 3] = (uint8_t)(G | G >> 6);
            r[3 + x * 3] = (uint8_t)(B | B >> 5);
        }
    }
    size_t nblk = (raw_len + 65534) / 65535;
    size_t z_len = 2 + raw_len + nblk * 5 + 4;
    uint8_t *z = (uint8_t *)malloc(z_len);
    size_t o = 0;
    z[o++] = 0x78;
    z[o++] = 0x01;
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw_len; i++) {
        a = (a + raw[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    for (size_t off = 0; off < raw_len; off += 65535) {
        size_t n = raw_len - off < 65535 ? raw_len - off : 65535;
        z[o++] = (uint8_t)(off + n >= raw_len ? 1 : 0);
        z[o++] = (uint8_t)n;
        z[o++] = (uint8_t)(n >> 8);
        z[o++] = (uint8_t)~n;
        z[o++] = (uint8_t)(~n >> 8);
        memcpy(z + o, raw + off, n);
        o += n;
    }
    be32(z + o, (b << 16) | a);
    o += 4;
    chunk(f, "IDAT", z, (uint32_t)o);
    chunk(f, "IEND", NULL, 0);
    free(raw);
    free(z);
    return fclose(f) == 0 ? 0 : -1;
}
