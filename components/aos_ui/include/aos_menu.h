/*
 * PocketOS - menu.txt's names, kept for the card's modules (Beta 1.1, D-19).
 *
 * Inherited from AmoledOS, where menu.txt (written by the portal's /menu
 * page) ordered the launcher and grouped apps into folders. PocketOS's
 * launcher is the category home (docs/LAUNCHER.md) and these are stubs
 * (aos_launcher_compat.c): there is no menu file and no folder, and
 * aos_menu_root() lists every app the launcher shows. New code should not
 * use them.
 */
#pragma once

#include "aos_app.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AOS_MENU_FOLDERS_MAX    32
#define AOS_MENU_FOLDER_ID_MAX  16
#define AOS_MENU_NAME_MAX       40      /* bytes, UTF-8, terminator included */
#define AOS_MENU_GLYPH_MAX      32
#define AOS_MENU_FILE_MAX       (24 * 1024)

typedef enum {
    AOS_MENU_FILL_SOLID = 0,
    AOS_MENU_FILL_VER,
    AOS_MENU_FILL_DIAG,
    AOS_MENU_FILL_RADIAL,
} aos_menu_fill_t;

typedef struct {
    char     id[AOS_MENU_FOLDER_ID_MAX];
    char     name[AOS_MENU_NAME_MAX];
    char     glyph[AOS_MENU_GLYPH_MAX];
    uint32_t color_a;
    uint32_t color_b;
    uint8_t  fill;                      /* aos_menu_fill_t */
    bool     glyph_dark;
} aos_menu_folder_t;

/* One slot of a resolved level: an app, or a folder (app NULL). */
typedef struct {
    const aos_app_t *app;
    int              folder;            /* index for aos_menu_folder(), -1 for an app */
} aos_menu_item_t;

/* Reads menu.txt again. No file is not an error: every app shows in its
 * usual order. Call from the UI task, with the LVGL lock. Returns the number
 * of folders. */
int aos_menu_load(void);

/* The top level, as the launcher shows it: the file's order with the apps
 * that are installed, then every installed app the file does not place. */
int aos_menu_root(aos_menu_item_t *out, int max);

/* A folder's installed apps, in its order. With out NULL, only counts them. */
int aos_menu_folder_apps(int folder, const aos_app_t **out, int max);

int                      aos_menu_folder_count(void);
const aos_menu_folder_t *aos_menu_folder(int index);
int                      aos_menu_folder_find(const char *id);   /* -1 if none */

/* Checks a menu.txt before it is written, for the portal. Touches no state,
 * so any task may call it. On failure 'err' says which line and why. */
bool aos_menu_validate(const char *text, size_t len, char *err, size_t err_len);

#ifdef __cplusplus
}
#endif
