/*
 * PocketOS - favourites and recently used apps (Beta 1.1, docs/LAUNCHER.md).
 *
 * Two short lists of app ids, kept in two preferences:
 *   "fav"     the apps pinned with a long press, in the order they were
 *             pinned, up to AOS_SHELL_FAV_MAX;
 *   "recent"  the last AOS_SHELL_RECENT_MAX apps opened, newest first.
 * Each is one comma-separated string. Nothing runs in the background: the
 * recent list changes only when aos_ui_open() opens an app, and is written
 * only when its order really changes (opening the app already at the front
 * writes nothing).
 *
 * An id that names no installed app (a module taken off the card, a card
 * left out) stays in the list and is simply not shown; it shows again when
 * the app is back. Only ids that could be app ids are kept: printable,
 * no commas, shorter than AOS_SHELL_ID_MAX bytes.
 */
#include "aos_shell.h"
#include "aos_hal.h"

#include <stdio.h>
#include <string.h>

typedef char app_id_t[AOS_SHELL_ID_MAX];

static app_id_t s_fav[AOS_SHELL_FAV_MAX];
static int      s_fav_n;
static app_id_t s_recent[AOS_SHELL_RECENT_MAX];
static int      s_recent_n;
static bool     s_loaded;
static int      s_recent_on = -1;           /* -1: not read yet */
static uint32_t s_generation = 1;          /* bumped on every change */

static bool id_ok(const char *id)
{
    if (!id || !id[0]) {
        return false;
    }
    size_t n = strlen(id);
    if (n >= AOS_SHELL_ID_MAX) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)id[i];
        if (c <= ' ' || c == ',' || c >= 0x7F) {
            return false;
        }
    }
    return true;
}

static int parse(const char *text, app_id_t *out, int max)
{
    int n = 0;
    const char *p = text;
    while (p && *p && n < max) {
        const char *comma = strchr(p, ',');
        size_t len = comma ? (size_t)(comma - p) : strlen(p);
        if (len > 0 && len < AOS_SHELL_ID_MAX) {
            char id[AOS_SHELL_ID_MAX];
            memcpy(id, p, len);
            id[len] = '\0';
            if (id_ok(id)) {
                memcpy(out[n++], id, len + 1);
            }
        }
        p = comma ? comma + 1 : NULL;
    }
    return n;
}

static void save(const char *key, app_id_t *list, int n)
{
    char text[AOS_SHELL_FAV_MAX * AOS_SHELL_ID_MAX];
    size_t at = 0;
    text[0] = '\0';
    for (int i = 0; i < n; i++) {
        int w = snprintf(text + at, sizeof(text) - at, "%s%s", i ? "," : "", list[i]);
        if (w < 0 || (size_t)w >= sizeof(text) - at) {
            break;
        }
        at += (size_t)w;
    }
    aos_hal_pref_set_str(key, text);
    s_generation++;
}

static void load(void)
{
    if (s_loaded) {
        return;
    }
    s_loaded = true;
    char text[AOS_SHELL_FAV_MAX * AOS_SHELL_ID_MAX];
    if (aos_hal_pref_get_str("fav", text, sizeof(text))) {
        s_fav_n = parse(text, s_fav, AOS_SHELL_FAV_MAX);
    }
    if (aos_hal_pref_get_str("recent", text, sizeof(text))) {
        s_recent_n = parse(text, s_recent, AOS_SHELL_RECENT_MAX);
    }
}

static int find(app_id_t *list, int n, const char *id)
{
    for (int i = 0; i < n; i++) {
        if (strcmp(list[i], id) == 0) {
            return i;
        }
    }
    return -1;
}

uint32_t aos_shell_lists_generation(void)
{
    return s_generation;
}

int aos_shell_favorites(const char **out, int max)
{
    load();
    int n = s_fav_n < max ? s_fav_n : max;
    for (int i = 0; i < n; i++) {
        out[i] = s_fav[i];
    }
    return n;
}

bool aos_shell_favorite_is(const char *id)
{
    load();
    return id && find(s_fav, s_fav_n, id) >= 0;
}

aos_shell_fav_result_t aos_shell_favorite_toggle(const char *id)
{
    load();
    if (!id_ok(id)) {
        return AOS_SHELL_FAV_INVALID;
    }
    int at = find(s_fav, s_fav_n, id);
    if (at >= 0) {
        memmove(&s_fav[at], &s_fav[at + 1], sizeof(app_id_t) * (size_t)(s_fav_n - at - 1));
        s_fav_n--;
        save("fav", s_fav, s_fav_n);
        return AOS_SHELL_FAV_REMOVED;
    }
    if (s_fav_n >= AOS_SHELL_FAV_MAX) {
        return AOS_SHELL_FAV_FULL;
    }
    snprintf(s_fav[s_fav_n++], AOS_SHELL_ID_MAX, "%s", id);
    save("fav", s_fav, s_fav_n);
    return AOS_SHELL_FAV_ADDED;
}

void aos_shell_favorites_clear(void)
{
    load();
    s_fav_n = 0;
    aos_hal_pref_set_str("fav", "");
    s_generation++;
}

bool aos_shell_recent_enabled(void)
{
    if (s_recent_on < 0) {
        int32_t v = 1;
        s_recent_on = aos_hal_pref_get_i32("recent_on", &v) ? (v != 0) : 1;
    }
    return s_recent_on != 0;
}

void aos_shell_recent_set_enabled(bool on)
{
    s_recent_on = on ? 1 : 0;
    aos_hal_pref_set_i32("recent_on", on ? 1 : 0);
    if (!on) {
        aos_shell_recent_clear();       /* off means nothing is remembered */
    }
}

int aos_shell_recent(const char **out, int max)
{
    load();
    if (!aos_shell_recent_enabled()) {
        return 0;
    }
    int n = s_recent_n < max ? s_recent_n : max;
    for (int i = 0; i < n; i++) {
        out[i] = s_recent[i];
    }
    return n;
}

void aos_shell_recent_note(const char *id)
{
    if (!id_ok(id) || !aos_shell_recent_enabled()) {
        return;
    }
    load();
    int at = find(s_recent, s_recent_n, id);
    if (at == 0) {
        return;                         /* already the newest: nothing to write */
    }
    if (at < 0) {
        at = s_recent_n < AOS_SHELL_RECENT_MAX ? s_recent_n++ : AOS_SHELL_RECENT_MAX - 1;
    }
    memmove(&s_recent[1], &s_recent[0], sizeof(app_id_t) * (size_t)at);
    snprintf(s_recent[0], AOS_SHELL_ID_MAX, "%s", id);
    save("recent", s_recent, s_recent_n);
}

void aos_shell_recent_clear(void)
{
    load();
    s_recent_n = 0;
    aos_hal_pref_set_str("recent", "");
    s_generation++;
}
