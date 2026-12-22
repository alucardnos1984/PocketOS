/*
 * PocketOS - Where official firmware updates and Store content come from,
 * and whether the watch may fetch them (docs/DISTRIBUTION.md).
 *
 * Both downloads are off by default (Kconfig: CONFIG_POCKETOS_OTA_ENABLE,
 * CONFIG_POCKETOS_STORE_ENABLE) until official PocketOS releases exist. The
 * addresses are PocketOS's own; nothing here points at the upstream
 * AmoledOS releases, and nothing falls back to them.
 *
 * Installing a firmware image by hand through the portal is off by default as
 * well (CONFIG_POCKETOS_WEB_FW_UPLOAD_ENABLE): an image there is checked for
 * integrity, not for authenticity. With it and the OTA download both off, no
 * firmware path writes an application image (AOS_FW_INSTALL_ENABLED 0).
 *
 * Usable without sdkconfig.h (the simulator, tools/update_harness.c): then
 * everything is off unless the build defines the CONFIG_ symbol itself.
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

#if defined(CONFIG_POCKETOS_WEB_FW_UPLOAD_ENABLE) && CONFIG_POCKETOS_WEB_FW_UPLOAD_ENABLE
#define AOS_WEB_FW_UPLOAD_ENABLED 1
#else
#define AOS_WEB_FW_UPLOAD_ENABLED 0
#endif

/* Whether anything may write an application image into the idle OTA slot, or
 * point the bootloader at that slot: the gate in aos_hal_ota_begin() and
 * aos_update_rollback(). */
#define AOS_FW_INSTALL_ENABLED (AOS_OTA_ENABLED || AOS_WEB_FW_UPLOAD_ENABLED)
#define AOS_FW_INSTALL_OFF_REASON \
    "firmware installation is disabled in this PocketOS build (docs/DISTRIBUTION.md)"

/* "https://github.com/<owner>/<repo>/releases/", with its slash. */
#define AOS_RELEASES_URL            CONFIG_POCKETOS_RELEASES_URL
/* The files a release will carry (tools/gen_update.py, tools/gen_store.py). */
#define AOS_UPDATE_MANIFEST_NAME    "pocketos-update.json"
#define AOS_STORE_CATALOGUE_NAME    "pocketos-store.json"
