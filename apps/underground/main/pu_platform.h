/*
 * Pocket Underground - the platform interface
 *
 * Everything the game core needs from the machine it runs on, and nothing
 * more. The core (every pu_*.c file except the backends) includes no ESP-IDF,
 * PocketOS, LVGL or Android header: it calls these function pointers, and a
 * backend fills them in (pu_pocketos.c for PocketOS, platform/host/pu_host.c
 * for the desktop tests, an Android backend later; see docs/ARCHITECTURE.md).
 *
 * Rules for a backend:
 *   - Every pointer may be NULL except time_ms, alloc and release; the core
 *     treats a NULL file function as "no storage" and a NULL audio function
 *     as silence.
 *   - Paths are relative to the game's root folder and use '/'. The backend
 *     joins them to its root ("<card>/games/pocket_underground" on PocketOS).
 *   - alloc returns zeroed memory or NULL. The core allocates only when a
 *     game, a scene or a race starts, never per frame.
 */
#ifndef PU_PLATFORM_H
#define PU_PLATFORM_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Sound effects the core can ask for. A backend without audio ignores them. */
typedef enum {
    PU_SFX_MENU_MOVE = 0,
    PU_SFX_MENU_OK,
    PU_SFX_MENU_BACK,
    PU_SFX_PURCHASE,
    PU_SFX_COUNTDOWN,
    PU_SFX_GO,
    PU_SFX_NOS,
    PU_SFX_COLLISION,
    PU_SFX_VICTORY,
    PU_SFX_DEFEAT,
    PU_SFX_COUNT
} pu_sfx_t;

typedef struct pu_file pu_file_t;   /* opaque to the core */

typedef struct pu_platform {
    void *user;                     /* handed back to every call */

    /* A monotonic clock in milliseconds. Required. */
    uint32_t (*time_ms)(void *user);

    /* Memory. Required. alloc returns zeroed memory or NULL. */
    void *(*alloc)(void *user, size_t bytes);
    void  (*release)(void *user, void *ptr);

    /* A line for the developer's log; may be NULL. Never called per frame. */
    void (*log)(void *user, const char *line);

    /* Storage, relative to the game's root. NULL = no storage (no card). */
    pu_file_t *(*file_open)(void *user, const char *rel_path, const char *mode);
    size_t     (*file_read)(void *user, pu_file_t *f, void *buf, size_t n);
    size_t     (*file_write)(void *user, pu_file_t *f, const void *buf, size_t n);
    int        (*file_close)(void *user, pu_file_t *f);    /* 0 = flushed and closed */
    /* To an absolute byte offset; 0 = ok. May be NULL: readers then skip forward. */
    int        (*file_seek)(void *user, pu_file_t *f, uint32_t offset);
    int        (*file_remove)(void *user, const char *rel_path);       /* 0 = ok or absent */
    int        (*file_rename)(void *user, const char *from, const char *to); /* 0 = ok */
    bool       (*file_exists)(void *user, const char *rel_path);
    int        (*make_dir)(void *user, const char *rel_path);         /* 0 = ok or exists */

    /* A seed for whatever must differ between sessions (the event board's
     * rotation does not use it: that is seeded from the career). May be NULL. */
    uint32_t (*entropy)(void *user);

    /* Audio. May be NULL: PocketOS's board has no audio hardware. */
    void (*sfx)(void *user, pu_sfx_t sfx);
    void (*engine)(void *user, float rpm01, float load01);   /* once a frame in a race */

    /* The game asks to close; the backend leaves to the OS when it can. */
    void (*request_exit)(void *user);
} pu_platform_t;

#ifdef __cplusplus
}
#endif

#endif
