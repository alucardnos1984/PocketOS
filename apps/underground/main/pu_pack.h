/*
 * Pocket Underground - the packed asset files (.pua)
 *
 * tools/pack_assets.py writes them; this reads them. A pack is opened when
 * a scene loads (a race, the garage), its entries are read into memory and
 * checked, and the file is closed again: nothing is read from the card
 * while a race is running.
 *
 * File layout (little-endian):
 *   header  16 bytes  "PUA1", u16 version, u16 count, u32 data size, u32 CRC of the TOC
 *   TOC     48 bytes per entry: char id[20], u8 format, u8 flags, u16 w, u16 h,
 *                               i16 x, i16 y, u16 extra, u32 offset, u32 size, u32 CRC, 4 spare
 *   data    the entries, each 4-byte aligned, offsets from the start of the data
 *
 * Every entry carries its own CRC-32, checked when it is read; its size must
 * match what its format and dimensions say. A missing or damaged pack (or
 * entry) is reported and the game falls back to its built-in artwork.
 */
#ifndef PU_PACK_H
#define PU_PACK_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#include "pu_platform.h"
#include "pu_util.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PU_PACK_VERSION 1
#define PU_PACK_ID_LEN  20

typedef enum {
    PU_FMT_RGB565 = 1,      /* w*h*2; flag KEY: PU_KEY is transparent */
    PU_FMT_RGB565A8 = 2,    /* w*h*2 colour, then w*h coverage */
    PU_FMT_IDX8 = 3,        /* 256 RGB565 palette, then w*h indices; flag KEY: index 0 is transparent */
    PU_FMT_CAR = 4,         /* w*h*2 colour/sheen, w*h coverage, w*h paint shade; x, y = anchor */
    PU_FMT_CAROV = 5,       /* w*h mask, then as CAR; x, y = offset in the base frame */
    PU_FMT_ADD565 = 6,      /* w*h*2 light to add; x, y = offset */
    PU_FMT_A8 = 7,          /* w*h intensity; x, y = offset */
    PU_FMT_META = 8,        /* u16 n, then n x { char name[8]; i16 x, y } */
    PU_FMT_IDX8MIP = 9,     /* palette, then 'extra' levels, each half the one before */
} pu_fmt_t;

#define PU_PACK_FLAG_KEY 1

typedef struct {
    char     id[PU_PACK_ID_LEN];
    uint8_t  fmt, flags;
    uint16_t w, h;
    int16_t  x, y;
    uint16_t extra;
    uint32_t offset, size, crc;
} pu_pack_entry_t;

typedef enum {
    PU_PACK_OK = 0,
    PU_PACK_NO_STORAGE,     /* the platform has no files (no card) */
    PU_PACK_MISSING,
    PU_PACK_CORRUPT,        /* bad header or table */
    PU_PACK_NO_MEMORY,
} pu_pack_status_t;

typedef struct {
    const pu_platform_t *plat;
    pu_file_t       *f;
    uint32_t         pos;           /* where the file is now */
    uint32_t         data_at;       /* where the entries start */
    uint32_t         data_size;
    uint16_t         count;
    pu_pack_entry_t *toc;
    uint16_t         bad;           /* entries read that failed their check */
    char             path[40];
} pu_pack_t;

pu_pack_status_t pu_pack_open(pu_pack_t *pk, const pu_platform_t *plat, pu_mem_t *mem, const char *rel_path);
void pu_pack_close(pu_pack_t *pk, pu_mem_t *mem);

const pu_pack_entry_t *pu_pack_find(const pu_pack_t *pk, const char *id);

/* The bytes an entry of its format and size must have (0 = malformed). */
size_t pu_pack_entry_bytes(const pu_pack_entry_t *e);

/* Reads an entry into new memory and checks it: NULL if it is missing,
 * truncated, the wrong size or fails its CRC (counted in pk->bad). */
void *pu_pack_read(pu_pack_t *pk, pu_mem_t *mem, const pu_pack_entry_t *e);
void *pu_pack_read_id(pu_pack_t *pk, pu_mem_t *mem, const char *id, const pu_pack_entry_t **out);

/* META entries: the point called name, false if absent. */
bool pu_pack_point(const void *meta, size_t bytes, const char *name, int *x, int *y);

const char *pu_pack_status_name(pu_pack_status_t s);

#ifdef __cplusplus
}
#endif

#endif
