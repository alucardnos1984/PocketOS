/*
 * Pocket Underground - composing a car's sprite (see pu_carart.h)
 *
 * The ramp mirrors tools/art/carlib.py ramp() and pixelize.byte_to_s(): a
 * shade byte picks one of 16 steps between 0 and 2; below 1 the colour runs
 * from a violet-leaning dark up to the paint, above 1 towards white.
 */
#include "pu_carart.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define SHADE_LEVELS 16

static int to8(float v)
{
    int i = (int)(v * 255.0f + 0.5f);
    return i < 0 ? 0 : i > 255 ? 255 : i;
}

static uint16_t rgb565f(float r, float g, float b)
{
    return PU_RGB(to8(r), to8(g), to8(b));
}

void pu_paint_ramp(uint16_t lut[256], uint32_t rgb)
{
    float br = (float)((rgb >> 16) & 255) / 255.0f;
    float bg = (float)((rgb >> 8) & 255) / 255.0f;
    float bb = (float)(rgb & 255) / 255.0f;
    lut[0] = 0;
    for (int b = 1; b < 256; b++) {
        int lvl = ((b - 1) * SHADE_LEVELS) / 255;
        float s = ((float)lvl + 0.5f) / (float)SHADE_LEVELS * 2.0f;
        float r, g, bl;
        if (s <= 1.0f) {
            float t = s > 0.0f ? powf(s, 0.85f) : 0.0f;
            float dr = br * 0.10f + 0.020f, dg = bg * 0.10f + 0.012f, db = bb * 0.12f + 0.045f;
            r = dr + (br - dr) * t;
            g = dg + (bg - dg) * t;
            bl = db + (bb - db) * t;
        } else {
            float t = PU_MIN(1.0f, s - 1.0f);
            float lr = br + (1.0f - br) * 0.62f, lg = bg + (1.0f - bg) * 0.60f, lb = bb + (1.0f - bb) * 0.55f;
            r = br + (lr - br) * t;
            g = bg + (lg - bg) * t;
            bl = bb + (lb - bb) * t;
        }
        lut[b] = rgb565f(r, g, bl);
    }
}

uint32_t pu_carart_paint(pu_pack_t *pk, pu_mem_t *mem, const char *prefix)
{
    char id[PU_PACK_ID_LEN];
    snprintf(id, sizeof id, "%s%sinfo", prefix ? prefix : "", prefix && prefix[0] ? "/" : "");
    const pu_pack_entry_t *e;
    void *m = pu_pack_read_id(pk, mem, id, &e);
    if (!m) return 0;
    int r = 0, g = 0, b = 0, f = 0;
    uint32_t out = 0;
    if (pu_pack_point(m, e->size, "rg", &r, &g) && pu_pack_point(m, e->size, "bf", &b, &f))
        out = ((uint32_t)(r & 255) << 16) | ((uint32_t)(g & 255) << 8) | (uint32_t)(b & 255);
    pu_mem_free(mem, m);
    return out;
}

static void apply_overlay(pu_pack_t *pk, pu_mem_t *mem, const char *fid, const char *layer, uint16_t *rgb,
                          uint8_t *a, uint8_t *p, int w, int h)
{
    char id[PU_PACK_ID_LEN];
    if (snprintf(id, sizeof id, "%s/%s", fid, layer) >= (int)sizeof id) return;
    const pu_pack_entry_t *e;
    uint8_t *ov = (uint8_t *)pu_pack_read_id(pk, mem, id, &e);
    if (!ov) return;
    if (e->fmt == PU_FMT_CAROV) {
        int ow = e->w, oh = e->h;
        size_t on = (size_t)ow * (size_t)oh;
        const uint8_t *m = ov;
        /* the colour follows a w*h mask, so it may sit at an odd address: read it bytewise
         * (the ESP32-S3 faults on a misaligned 16-bit load) */
        const uint8_t *orgb = ov + on;
        const uint8_t *oa = ov + on * 3, *op = ov + on * 4;
        for (int y = 0; y < oh; y++) {
            int ty = y + e->y;
            if (ty < 0 || ty >= h) continue;
            for (int x = 0; x < ow; x++) {
                int tx = x + e->x;
                size_t j = (size_t)y * (size_t)ow + (size_t)x;
                if (tx < 0 || tx >= w || !m[j]) continue;
                size_t i = (size_t)ty * (size_t)w + (size_t)tx;
                rgb[i] = (uint16_t)(orgb[j * 2] | (orgb[j * 2 + 1] << 8));
                a[i] = oa[j];
                p[i] = op[j];
            }
        }
    }
    pu_mem_free(mem, ov);
}

bool pu_carart_frame(pu_car_frame_t *out, pu_pack_t *pk, pu_mem_t *mem, const char *fid, const pu_look_t *look,
                     uint32_t default_paint)
{
    memset(out, 0, sizeof *out);
    const pu_pack_entry_t *e;
    uint8_t *buf = (uint8_t *)pu_pack_read_id(pk, mem, fid, &e);
    if (!buf) return false;
    if (e->fmt != PU_FMT_CAR) {
        pu_mem_free(mem, buf);
        return false;
    }
    const int w = e->w, h = e->h;
    const size_t n = (size_t)w * (size_t)h;
    uint16_t *rgb = (uint16_t *)(void *)buf;
    uint8_t *a = buf + n * 2, *p = buf + n * 3;
    pu_look_t stock;
    memset(&stock, 0, sizeof stock);
    if (!look) look = &stock;
    /* the parts, in the order they sit on the body */
    char layer[8];
    if (look->kit) {
        snprintf(layer, sizeof layer, "kit%u", (unsigned)PU_MIN(look->kit, 2));
        apply_overlay(pk, mem, fid, layer, rgb, a, p, w, h);
    }
    if (look->spoiler) {
        snprintf(layer, sizeof layer, "sp%u", (unsigned)PU_MIN(look->spoiler, 3));
        apply_overlay(pk, mem, fid, layer, rgb, a, p, w, h);
    }
    if (look->rims) {
        snprintf(layer, sizeof layer, "rim%u", (unsigned)PU_MIN(look->rims, 3));
        apply_overlay(pk, mem, fid, layer, rgb, a, p, w, h);
    }
    if (look->damage) {
        snprintf(layer, sizeof layer, "dmg%u", (unsigned)PU_MIN(look->damage, 2));
        apply_overlay(pk, mem, fid, layer, rgb, a, p, w, h);
    }
    /* the paint */
    uint16_t lut[256];
    pu_paint_ramp(lut, look->paint ? look->paint : default_paint ? default_paint : 0x9A9EA8u);
    for (size_t i = 0; i < n; i++) {
        if (p[i]) rgb[i] = pu_add565(lut[p[i]], rgb[i]);
    }
    out->im.px = rgb;
    out->im.alpha = a;
    out->im.w = w;
    out->im.h = h;
    out->ax = e->x;
    out->ay = e->y;
    out->blk[0] = buf;
    out->bytes = n * 4;
    /* the lamps (cracked ones when the damage has its own) */
    char id[PU_PACK_ID_LEN];
    uint16_t *lit = NULL;
    if (look->damage) {
        snprintf(id, sizeof id, "%s/dmg%ul", fid, (unsigned)PU_MIN(look->damage, 2));
        lit = (uint16_t *)pu_pack_read_id(pk, mem, id, &e);
    }
    if (!lit) {
        snprintf(id, sizeof id, "%s/lit", fid);
        lit = (uint16_t *)pu_pack_read_id(pk, mem, id, &e);
    }
    if (lit && e->fmt == PU_FMT_ADD565) {
        out->lit.px = lit;
        out->lit.w = e->w;
        out->lit.h = e->h;
        out->lit_x = e->x;
        out->lit_y = e->y;
        out->blk[1] = lit;
        out->bytes += (size_t)e->w * e->h * 2u;
    } else {
        pu_mem_free(mem, lit);
    }
    snprintf(id, sizeof id, "%s/ug", fid);
    uint8_t *ug = (uint8_t *)pu_pack_read_id(pk, mem, id, &e);
    if (ug && e->fmt == PU_FMT_A8) {
        out->ug.a = ug;
        out->ug.w = e->w;
        out->ug.h = e->h;
        out->ug_x = e->x;
        out->ug_y = e->y;
        out->blk[2] = ug;
        out->bytes += (size_t)e->w * e->h;
    } else {
        pu_mem_free(mem, ug);
    }
    snprintf(id, sizeof id, "%s/pt", fid);
    uint8_t *pt = (uint8_t *)pu_pack_read_id(pk, mem, id, &e);
    if (pt) {
        int cnt = pt[0] | (pt[1] << 8);
        for (int i = 0; i < cnt && out->npt < PU_CAR_POINTS; i++) {
            const uint8_t *q = pt + 2 + i * 12;
            pu_car_point_t *o = &out->pt[out->npt++];
            memcpy(o->name, q, 8);
            o->x = (int16_t)(q[8] | (q[9] << 8));
            o->y = (int16_t)(q[10] | (q[11] << 8));
        }
        pu_mem_free(mem, pt);
    }
    return true;
}

void pu_carart_free(pu_car_frame_t *f, pu_mem_t *mem)
{
    for (int i = 0; i < 3; i++) pu_mem_free(mem, f->blk[i]);
    memset(f, 0, sizeof *f);
}

bool pu_carart_point(const pu_car_frame_t *f, const char *name, int *x, int *y)
{
    for (int i = 0; i < f->npt; i++) {
        if (strncmp(f->pt[i].name, name, 8) == 0) {
            *x = f->pt[i].x;
            *y = f->pt[i].y;
            return true;
        }
    }
    return false;
}

bool pu_image_halve(pu_image_t *dst, const pu_image_t *src, pu_mem_t *mem)
{
    memset(dst, 0, sizeof *dst);
    int w = src->w / 2, h = src->h / 2;
    if (w < 1 || h < 1 || !src->px) return false;
    uint8_t *blk = (uint8_t *)pu_mem_alloc(mem, (size_t)w * (size_t)h * 3u);
    if (!blk) return false;
    uint16_t *px = (uint16_t *)(void *)blk;
    uint8_t *al = blk + (size_t)w * (size_t)h * 2u;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int sr = 0, sg = 0, sb = 0, sa = 0;
            for (int k = 0; k < 4; k++) {
                size_t i = (size_t)(y * 2 + (k >> 1)) * (size_t)src->w + (size_t)(x * 2 + (k & 1));
                int a = src->alpha ? src->alpha[i] : 255;
                uint16_t c = src->px[i];
                if (!src->alpha && src->has_key && c == src->key) a = 0;
                sr += (c >> 11) * a;
                sg += ((c >> 5) & 63) * a;
                sb += (c & 31) * a;
                sa += a;
            }
            size_t j = (size_t)y * (size_t)w + (size_t)x;
            al[j] = (uint8_t)(sa / 4);
            px[j] = sa ? (uint16_t)(((sr / sa) << 11) | ((sg / sa) << 5) | (sb / sa)) : 0;
        }
    }
    dst->px = px;
    dst->alpha = al;
    dst->w = w;
    dst->h = h;
    return true;
}
