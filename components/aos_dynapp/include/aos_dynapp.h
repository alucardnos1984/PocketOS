/*
 * AmoledOS - Dynamic loading of applications.
 *
 * An external app is a shared object (.so) compiled separately with ESP-IDF
 * and copied to /sdcard/apps. At startup the firmware opens them with
 * dlopen(), looks for the "aos_app_entry" symbol and registers the app in the
 * menu.
 *
 * The symbols the app leaves unresolved (LVGL, libc, ESP-IDF and AmoledOS's
 * API) are filled in by the firmware at load time.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Folder where the .so files live. It has to sit below
 * CONFIG_ELF_FILE_SYSTEM_BASE_PATH. */
#define AOS_DYNAPP_DIR          "/sdcard/apps"
#define AOS_DYNAPP_RELATIVE     "apps"

/* Walks the folder, loads each .so and registers the apps. Returns how many it
 * loaded successfully. */
int aos_dynapp_scan(void);

/* Loads one specific .so (file name, without a path). */
bool aos_dynapp_load(const char *filename);

/* Closes the modules of apps that have just been closed. Called from the main
 * loop: the dlclose cannot be done in destroy(), because the runtime deletes
 * the LVGL objects afterwards and those objects may have callbacks living
 * inside the .so. */
void aos_dynapp_tick(void);

/* Unloads an already registered dynamic app and takes it off the menu. */
bool aos_dynapp_unload(const char *app_id);

/* Whether the app with this id came from a .so on the card. The id does not
 * say it: twelve of the card's apps are "aos.something", like the built-in
 * ones, so only the table of loaded stubs knows. */
bool aos_dynapp_is_dynamic(const char *app_id);

/* The app a module brings first (its index 0), by the module's file name
 * ("radio.so"): what the portal names an app's page after. Copies its id and
 * its name (untranslated); false if no such .so is registered. */
bool aos_dynapp_module_app(const char *file, char *id, size_t id_len,
                           char *name, size_t name_len);

/* PocketOS (Files, D-11): the ids of every app the module 'file' (a .so
 * name, no path) brought, up to max; how many. */
int aos_dynapp_module_apps(const char *file, char (*ids)[40], int max);

/* PocketOS (Files, D-11): unregisters every app the module 'file' brought
 * and closes it, so its file can be deleted. Refuses, changing nothing, if
 * one of them is running (open or in the background). */
bool aos_dynapp_unload_module(const char *file);


/* --------------------------------------------------------------------------
 * Watchfaces from modules (v0.15.0, docs/FACES.md)
 *
 * A face module is a .so named face_<something>.so that exports
 * aos_face_abi/aos_face_init (aos_watchface.h). They are delivered on the card,
 * in /faces, and INSTALLED into the internal flash, AOS_FACES_DIR, which is
 * where they run from: the chosen face must be there at boot whether or not
 * there is a card, or a working one.
 * -------------------------------------------------------------------------- */

#define AOS_FACES_DIR           "/spiffs/faces"
#define AOS_FACES_CARD_SUBDIR   "faces"

/* At boot, before the UI: copies into the flash every face of the card that
 * is not there yet or is newer there (its page, face_x.html, with it), then
 * registers every installed face with the watchface host and lends it the
 * loader. Returns how many it registered. */
int aos_dynapp_faces_init(void);

/* The portal wrote or deleted 'file' in AOS_FACES_DIR: if it is a face or a
 * face's page, the boot's index is dropped and the next boot walks the flash
 * once to write it again. A face's settings file does not count. */
void aos_dynapp_faces_changed(const char *file);

/* .so modules loaded right now. Returns how many; 'out' receives the names
 * separated by spaces. Those remaining are the background ones. */
int aos_dynapp_loaded_list(char *out, size_t len);


/* State of the contiguous code reservation: free bytes, largest hole and how
 * many modules occupy it (-1 if it could not be reserved, or if there is none
 * because the code runs from PSRAM). */
void aos_dynapp_pool_info(uint32_t *libre, uint32_t *mayor, int *usados);

/* True when the apps' .text lives in PSRAM and runs through the MMU
 * (CONFIG_ELF_LOADER_TEXT_PSRAM_MMU): there is no internal reservation, and
 * what the settings screen can report is who is loaded, not how much room is
 * left. Kept here so that aos_apps does not read the firmware's Kconfig. */
bool aos_dynapp_code_in_psram(void);

/* The build compatibility identifier (docs/MODULE-ABI.md). The firmware is
 * built with one; every module carries the one its build computed, in a
 * .pocketos.compat section. A module is loaded or installed only when they
 * are equal. A module without one is a legacy build: unverified, refused. */
typedef enum {
    AOS_COMPAT_OK = 0,      /* built for this firmware */
    AOS_COMPAT_MISSING,     /* no identifier: an unverified legacy build */
    AOS_COMPAT_MALFORMED,   /* not an ELF of this target, or a bad identifier */
    AOS_COMPAT_MISMATCH,    /* built for another firmware */
    AOS_COMPAT_UNREADABLE,  /* the file could not be opened or read */
} aos_compat_t;

/* This firmware's identifier, "PCOMPAT1-" and 32 hex digits. */
const char *aos_dynapp_compat_id(void);

/* Checks the module at `path` (a full VFS path). The identifier it carries,
 * when there is a readable one, goes to `found` (may be NULL). */
aos_compat_t aos_dynapp_compat_check_file(const char *path, char *found, size_t found_len);

/* The same, on a file already open for reading (or an fmemopen() buffer:
 * tools/compat_test runs the reader on known-good and known-bad modules). */
aos_compat_t aos_dynapp_compat_check_stream(FILE *f, char *found, size_t found_len);

/* One line for the log or the user. */
const char *aos_dynapp_compat_reason(aos_compat_t result);

/* aos_dynapp_compat_check_file(), logging why when the answer is no. `what`
 * names the caller's step ("app", "face", "store install"). */
bool aos_dynapp_compat_allow(const char *path, const char *what);

#ifdef __cplusplus
}
#endif
