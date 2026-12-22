/*
 * aos_dynapp_compat.c - the build compatibility identifier, firmware side.
 *
 * Every module built by project_so() carries, in a section the loader does
 * not map (.pocketos.compat), the identifier its build computed from the
 * toolchain, the C library and LVGL configuration, the exported symbol
 * table, the loader and the code generation flags (tools/compat_id.py). The
 * firmware was built with its own (AOS_COMPAT_ID, generated into
 * aos_compat_id.h). A module is loaded or installed only when the two are
 * equal: docs/MODULE-ABI.md has the policy.
 *
 * A module without the section is a legacy build: it is reported as
 * unverified and refused, never let through on the grounds that its symbols
 * happen to resolve.
 *
 * The reader trusts nothing in the file. It reads the ELF header and then
 * one section header at a time, checks every offset against the file's
 * size, and compares names without ever copying an unbounded string, so a
 * truncated or hostile file is MALFORMED and not a crash.
 */
#include "aos_dynapp.h"
#include "aos_compat_id.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "sdkconfig.h"

static const char *TAG = "aos_compat";

#define SECTION_NAME    ".pocketos.compat"
#define MAX_SECTIONS    256         /* the modules have about twenty */
#define MAX_ID_LEN      64          /* with its NUL: tools/compat_id.py MAX_LEN */

#if CONFIG_IDF_TARGET_ARCH_XTENSA
#define EXPECTED_MACHINE 94         /* EM_XTENSA */
#elif CONFIG_IDF_TARGET_ARCH_RISCV
#define EXPECTED_MACHINE 243        /* EM_RISCV */
#endif

_Static_assert(sizeof(AOS_COMPAT_ID) <= MAX_ID_LEN, "the identifier outgrew the reader");

const char *aos_dynapp_compat_id(void)
{
    return AOS_COMPAT_ID;
}

const char *aos_dynapp_compat_reason(aos_compat_t result)
{
    switch (result) {
    case AOS_COMPAT_OK:         return "built for this firmware";
    case AOS_COMPAT_MISSING:    return "unverified: built without a compatibility identifier (a legacy build)";
    case AOS_COMPAT_MALFORMED:  return "not a valid module: its compatibility identifier cannot be read";
    case AOS_COMPAT_MISMATCH:   return "built for another firmware: its compatibility identifier is not this one's";
    case AOS_COMPAT_UNREADABLE: return "the file cannot be read";
    }
    return "?";
}

static uint16_t u16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool read_at(FILE *f, uint32_t offset, void *buf, size_t len)
{
    return fseek(f, (long)offset, SEEK_SET) == 0 && fread(buf, 1, len, f) == len;
}

/* Fits [off, off + len) inside a file of `size` bytes, without overflow. */
static bool inside(uint32_t off, uint32_t len, uint32_t size)
{
    return off <= size && len <= size - off;
}

static aos_compat_t read_identifier(FILE *f, char *found, size_t found_len)
{
    if (fseek(f, 0, SEEK_END) != 0) {
        return AOS_COMPAT_UNREADABLE;
    }
    long end = ftell(f);
    if (end < 52 || end > INT32_MAX) {
        return AOS_COMPAT_MALFORMED;
    }
    uint32_t size = (uint32_t)end;

    uint8_t eh[52];
    if (!read_at(f, 0, eh, sizeof eh)) {
        return AOS_COMPAT_UNREADABLE;
    }
    if (memcmp(eh, "\x7f" "ELF", 4) != 0 || eh[4] != 1 /* 32-bit */ || eh[5] != 1 /* LE */ ||
        u16(eh + 18) != EXPECTED_MACHINE) {
        return AOS_COMPAT_MALFORMED;
    }
    uint32_t shoff = u32(eh + 32);
    uint16_t shentsize = u16(eh + 46);
    uint16_t shnum = u16(eh + 48);
    uint16_t shstrndx = u16(eh + 50);
    if (shentsize != 40 || shnum == 0 || shnum > MAX_SECTIONS || shstrndx >= shnum ||
        !inside(shoff, (uint32_t)shnum * 40u, size)) {
        return AOS_COMPAT_MALFORMED;
    }

    uint8_t sh[40];
    if (!read_at(f, shoff + 40u * shstrndx, sh, sizeof sh)) {
        return AOS_COMPAT_UNREADABLE;
    }
    uint32_t str_off = u32(sh + 16), str_size = u32(sh + 20);
    if (!inside(str_off, str_size, size)) {
        return AOS_COMPAT_MALFORMED;
    }

    static const char want[] = SECTION_NAME;    /* compared with its NUL */
    bool have = false;
    uint32_t id_off = 0, id_size = 0;
    for (uint16_t i = 0; i < shnum; i++) {
        if (!read_at(f, shoff + 40u * i, sh, sizeof sh)) {
            return AOS_COMPAT_UNREADABLE;
        }
        uint32_t name = u32(sh + 0);
        if (name >= str_size || str_size - name < sizeof want) {
            continue;
        }
        char got[sizeof want];
        if (!read_at(f, str_off + name, got, sizeof got)) {
            return AOS_COMPAT_UNREADABLE;
        }
        if (memcmp(got, want, sizeof want) != 0) {
            continue;
        }
        if (have) {
            return AOS_COMPAT_MALFORMED;        /* two of them: which one counts? */
        }
        have = true;
        id_off = u32(sh + 16);
        id_size = u32(sh + 20);
    }
    if (!have) {
        return AOS_COMPAT_MISSING;
    }
    if (id_size < 2 || id_size > MAX_ID_LEN || !inside(id_off, id_size, size)) {
        return AOS_COMPAT_MALFORMED;
    }
    char id[MAX_ID_LEN];
    if (!read_at(f, id_off, id, id_size)) {
        return AOS_COMPAT_UNREADABLE;
    }
    if (id[id_size - 1] != '\0') {
        return AOS_COMPAT_MALFORMED;
    }
    for (uint32_t i = 0; i + 1 < id_size; i++) {
        if (id[i] < 0x21 || id[i] > 0x7e) {
            return AOS_COMPAT_MALFORMED;        /* also an early NUL */
        }
    }
    if (found && found_len) {
        snprintf(found, found_len, "%s", id);
    }
    return strcmp(id, AOS_COMPAT_ID) == 0 ? AOS_COMPAT_OK : AOS_COMPAT_MISMATCH;
}

aos_compat_t aos_dynapp_compat_check_stream(FILE *f, char *found, size_t found_len)
{
    if (found && found_len) {
        found[0] = '\0';
    }
    if (!f) {
        return AOS_COMPAT_UNREADABLE;
    }
    return read_identifier(f, found, found_len);
}

aos_compat_t aos_dynapp_compat_check_file(const char *path, char *found, size_t found_len)
{
    if (found && found_len) {
        found[0] = '\0';
    }
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) {
        return AOS_COMPAT_UNREADABLE;
    }
    aos_compat_t r = aos_dynapp_compat_check_stream(f, found, found_len);
    fclose(f);
    return r;
}

bool aos_dynapp_compat_allow(const char *path, const char *what)
{
    char found[MAX_ID_LEN];
    aos_compat_t r = aos_dynapp_compat_check_file(path, found, sizeof found);
    if (r == AOS_COMPAT_OK) {
        return true;
    }
    if (r == AOS_COMPAT_MISMATCH) {
        ESP_LOGE(TAG, "%s %s refused: %s (module %s, firmware %s). Rebuild it with this tree.",
                 what, path, aos_dynapp_compat_reason(r), found, AOS_COMPAT_ID);
    } else {
        ESP_LOGE(TAG, "%s %s refused: %s. Rebuild it with this tree.",
                 what, path, aos_dynapp_compat_reason(r));
    }
    return false;
}
