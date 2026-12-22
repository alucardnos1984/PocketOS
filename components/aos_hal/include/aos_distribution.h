/*
 * PocketOS - Where official firmware updates and Store content come from,
 * and whether the watch may fetch them (docs/DISTRIBUTION.md).
 *
 * Both downloads are off by default (Kconfig: CONFIG_POCKETOS_OTA_ENABLE,
 * CONFIG_POCKETOS_STORE_ENABLE) until official PocketOS releases exist. The
 * addresses are PocketOS's own; nothing here points at the upstream
 * AmoledOS releases, and nothing falls back to them.
 *
 * Usable without sdkconfig.h (the simulator, tools/update_harness.c): then
 * both downloads are off unless the build defines the CONFIG_ symbol itself.
 */
#pragma once

#if defined(__has_include)
#if __has_include("sdkconfig.h")
#include "sdkconfig.h"
#endif
#endif

#ifndef CONFIG_POCKETOS_RELEASES_URL
#define CONFIG_POCKETOS_RELEASES_URL "https://github.com/alucardnos1984/PocketOS/releases/"
#endif

#if defined(CONFIG_POCKETOS_OTA_ENABLE) && CONFIG_POCKETOS_OTA_ENABLE
#define AOS_OTA_ENABLED 1
#else
#define AOS_OTA_ENABLED 0
#endif

#if defined(CONFIG_POCKETOS_STORE_ENABLE) && CONFIG_POCKETOS_STORE_ENABLE
#define AOS_STORE_ENABLED 1
#else
#define AOS_STORE_ENABLED 0
#endif

/* "https://github.com/<owner>/<repo>/releases/", with its slash. */
#define AOS_RELEASES_URL            CONFIG_POCKETOS_RELEASES_URL
/* The files a release will carry (tools/gen_update.py, tools/gen_store.py). */
#define AOS_UPDATE_MANIFEST_NAME    "pocketos-update.json"
#define AOS_STORE_CATALOGUE_NAME    "pocketos-store.json"
