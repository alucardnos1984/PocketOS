/*
 * Pocket Underground - the save container
 *
 * One record = a 24-byte header + a payload:
 *
 *   0  "PUSV"            magic
 *   4  u16 schema        the payload's format version (migrations key on it)
 *   6  u16 kind          which record (career, settings, highscores)
 *   8  u32 seq           write counter: the newest valid copy wins
 *  12  u32 payload_len
 *  16  u32 payload_crc   CRC-32 of the payload
 *  20  u32 header_crc    CRC-32 of bytes 0..19
 *
 * all little-endian. Writing "saves/career" goes:
 *
 *   1. write saves/career.tmp, close it, read it back and check both CRCs;
 *   2. remove saves/career.bak; rename saves/career.dat -> .bak;
 *   3. rename .tmp -> .dat.
 *
 * FAT cannot rename over an existing file, hence step 2. A power cut at any
 * point leaves at least one complete, valid copy among .dat, .tmp and .bak,
 * and reading takes the valid one with the highest seq. A corrupt or
 * truncated file is simply not valid; the reader reports where the data came
 * from so the game can tell the player that a backup was used.
 */
#ifndef PU_SAVE_H
#define PU_SAVE_H

#include "pu_platform.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PU_SAVE_HDR   24u
#define PU_SAVE_MAX   (64u * 1024u)      /* largest payload accepted */

typedef enum {
    PU_SAVE_OK = 0,
    PU_SAVE_MISSING,      /* no copy at all: a new player */
    PU_SAVE_CORRUPT,      /* copies exist, none is valid */
    PU_SAVE_IO,           /* the storage refused (no card, card full, read-only) */
    PU_SAVE_TOO_BIG,
    PU_SAVE_WRONG_KIND,
    PU_SAVE_NO_STORAGE,
} pu_save_result_t;

typedef enum {
    PU_SAVE_FROM_DAT = 0,
    PU_SAVE_FROM_TMP,     /* the last write was cut short after its check */
    PU_SAVE_FROM_BAK,     /* .dat was missing or damaged */
} pu_save_source_t;

typedef struct {
    uint16_t schema;
    uint16_t kind;
    uint32_t seq;
    uint32_t len;
    pu_save_source_t source;
    uint8_t  invalid_copies;   /* how many files existed but failed the checks */
} pu_save_info_t;

/* base is "saves/career" (no extension). work is scratch of at least
 * PU_SAVE_HDR + len bytes for the read-back check. */
pu_save_result_t pu_save_write(const pu_platform_t *p, const char *base,
                               uint16_t kind, uint16_t schema, uint32_t seq,
                               const void *payload, uint32_t len,
                               void *work, uint32_t work_cap);

/* Reads the newest valid copy into buf (cap bytes). */
pu_save_result_t pu_save_read(const pu_platform_t *p, const char *base, uint16_t kind,
                              void *buf, uint32_t cap, pu_save_info_t *info);

/* Removes every copy (New Career after confirmation). */
void pu_save_erase(const pu_platform_t *p, const char *base);

const char *pu_save_result_name(pu_save_result_t r);

#ifdef __cplusplus
}
#endif

#endif
