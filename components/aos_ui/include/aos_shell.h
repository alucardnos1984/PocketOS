/*
 * PocketOS - the shell's firmware-internal interface (Beta 1.1).
 *
 * The launcher's categories, the power line, the Minimal lock screen,
 * Personalization and the System Monitor. Everything here is named
 * aos_shell_*, which tools/gen_symbols.py keeps out of the table lent to
 * loadable modules: a module cannot call it, and adding to it does not change
 * the compatibility identifier. See docs/BETA11-OS-AUDIT.md.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if __has_include("sdkconfig.h")
#include "sdkconfig.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* --------------------------------------------------------------------------
 * The board's audio
 *
 * The Waveshare 1.91-M has no speaker, no headphone output and no
 * microphone (docs/HARDWARE.md): CONFIG_AOS_BOARD_HAS_AUDIO_OUT is off. The
 * simulator stands in for that board, so it answers the same. Static inline
 * on purpose: no symbol at all.
 * -------------------------------------------------------------------------- */
static inline bool aos_shell_audio_out(void)
{
#if defined(CONFIG_AOS_BOARD_HAS_AUDIO_OUT) && defined(ESP_PLATFORM)
    return true;                    /* components/aos_board/Kconfig */
#else
    return false;
#endif
}

static inline bool aos_shell_audio_in(void)
{
    return aos_shell_audio_out();
}

/* --------------------------------------------------------------------------
 * Launcher categories (aos_shell_categories.c)
 * -------------------------------------------------------------------------- */
typedef enum {
    AOS_SHELL_CAT_GAMES = 0,
    AOS_SHELL_CAT_TOOLS,
    AOS_SHELL_CAT_WIRELESS,
    AOS_SHELL_CAT_MEDIA,
    AOS_SHELL_CAT_CLOCK,
    AOS_SHELL_CAT_FILES,
    AOS_SHELL_CAT_LIVE,
    AOS_SHELL_CAT_SETTINGS,
    AOS_SHELL_CAT_COUNT,
    AOS_SHELL_CAT_HIDDEN = -1,      /* not shown: needs hardware the board lacks */
} aos_shell_cat_t;

/* The category an app goes in: the card's pocketos/categories.txt first
 * (validated), then the firmware's table, then Tools for an unknown app.
 * AOS_SHELL_CAT_HIDDEN for an app that needs a speaker or a microphone on a
 * board without one. */
int aos_shell_app_category(const char *app_id);

/* Longest app id a card override can name, with its terminator. */
#define AOS_SHELL_ID_MAX 48

/* The category's name, translated, and the two colours of its tile's
 * gradient (top, bottom). */
const char *aos_shell_category_name(int cat);
uint32_t    aos_shell_category_color(int cat);
uint32_t    aos_shell_category_color2(int cat);

/* Reads the card's category overrides again (at start-up and after the card
 * changes). Missing or invalid lines are ignored; never fails. Returns the
 * number of overrides accepted. */
int aos_shell_categories_load(void);

/* Parses one override line, "<app id> = <category>", into its parts. Exposed
 * for the host tests; false for anything malformed. */
bool aos_shell_category_parse_line(const char *line, char *id, size_t id_len,
                                   int *cat);

/* Home: closes the app in front, if any, and shows the category home with
 * no category open (aos_ui.c). Not the lock screen: aos_ui_home() still
 * goes to the clock, which is what dimming and the portal's "home" want. */
void aos_shell_go_home(void);

/* --------------------------------------------------------------------------
 * The power line (aos_shell_power.c)
 *
 * What the status bar and the lock screen show about power. With no battery
 * configured the board can only be running from USB: "USB Powered", never a
 * percentage. With a battery configured: the percentage, and charging only
 * when the hardware can confirm it, which the 1.91-M cannot (no charge
 * status signal), so it never claims it there.
 * -------------------------------------------------------------------------- */
typedef enum {
    AOS_SHELL_POWER_UNKNOWN = 0,    /* nothing measured yet */
    AOS_SHELL_POWER_USB,            /* no battery configured: running from USB */
    AOS_SHELL_POWER_BATTERY,        /* a battery is configured: percent is valid */
} aos_shell_power_kind_t;

typedef struct {
    aos_shell_power_kind_t kind;
    int  percent;                   /* 0..100 with BATTERY, else -1 */
    bool charging_known;            /* the hardware confirms the charge state */
    bool charging;                  /* only meaningful with charging_known */
    bool low;                       /* at or below the warning level */
} aos_shell_power_t;

void aos_shell_power_get(aos_shell_power_t *out);

/* The text for it: "USB Powered", "73%", "73% charging" (translated). */
void aos_shell_power_text(const aos_shell_power_t *p, char *out, size_t len);

/* --------------------------------------------------------------------------
 * Personalization (aos_shell_personal.c, docs/PERSONALIZATION.md)
 *
 * The clock colour and the 12/24-hour clock of the lock screen, and the
 * wallpapers of the lock screen and the home screen. Every change bumps a
 * generation counter, so a screen can notice it on its next refresh.
 * -------------------------------------------------------------------------- */
int         aos_shell_clock_color_count(void);
int         aos_shell_clock_color_index(void);
uint32_t    aos_shell_clock_color_at(int index);
const char *aos_shell_clock_color_name(int index);     /* translated */
void        aos_shell_clock_color_set(int index);
bool        aos_shell_clock_24h(void);
void        aos_shell_clock_24h_set(bool on);
uint32_t    aos_shell_personal_generation(void);

#define AOS_SHELL_WP_NAME 48

typedef enum {
    AOS_SHELL_WP_LOCK = 0,
    AOS_SHELL_WP_HOME,
    AOS_SHELL_WP_COUNT
} aos_shell_wp_t;

/* A name a wallpaper may have (no path, a picture's extension). */
bool aos_shell_wallpaper_name_ok(const char *name);

/* The valid names in pocketos/wallpapers/ on the card, sorted; 0 without a
 * card or the folder. */
int aos_shell_wallpaper_list(char (*names)[AOS_SHELL_WP_NAME], int max);

/* The saved choice, "" for none. It is kept when the file cannot be shown. */
const char *aos_shell_wallpaper_get(aos_shell_wp_t which);

/* Checks, decodes and saves it; "" or NULL means none. false, with nothing
 * changed, when it cannot be shown; why (may be NULL) then says why. */
bool aos_shell_wallpaper_set(aos_shell_wp_t which, const char *name,
                             char *why, size_t why_len);

/* The decoded picture (an lv_image_dsc_t) for that screen, decoding it on
 * first use; NULL without one or when it cannot be shown. LVGL context. */
const void *aos_shell_wallpaper_image(aos_shell_wp_t which);

/* Why the saved wallpaper is not shown (no card, a bad file), "" when it is. */
const char *aos_shell_wallpaper_problem(aos_shell_wp_t which);

/* Adds the wallpaper as the bottom layer of parent, darkened for legible
 * text, and returns it. It is hidden while there is none, and follows later
 * changes by itself. LVGL context only. */
struct _lv_obj_t;
struct _lv_obj_t *aos_shell_wallpaper_add(struct _lv_obj_t *parent, aos_shell_wp_t which);

/* The clock's colour as 0xRRGGBB: one of the six, or a theme's own colour.
 * A custom colour is saved as lockcol = -1 with lockrgb; then
 * aos_shell_clock_color_index() is -1 and no swatch is selected. */
uint32_t    aos_shell_clock_rgb(void);
void        aos_shell_clock_rgb_set(uint32_t rgb);

/* ---- Personalization packages (aos_shell_packages.c, docs/PACKAGES.md) ---
 * Folders <card>/pocketos/packages/<id>/ with a declarative package.txt:
 * wallpapers, themes, clock fonts and animated backgrounds. Every package
 * is checked before it is listed and again when used; one that fails is
 * listed with the reason and cannot be applied. Nothing here writes to the
 * card, and nothing on it is needed to start: a missing package falls back
 * to Minimal's own font, no animation and a black wallpaper. */
#define AOS_SHELL_PKG_ID         32
#define AOS_SHELL_PKG_FRAMES_MAX 12

typedef enum {
    AOS_SHELL_PKG_WALLPAPER = 0,
    AOS_SHELL_PKG_THEME,
    AOS_SHELL_PKG_FONT,
    AOS_SHELL_PKG_ANIMATION,
    AOS_SHELL_PKG_OTHER,        /* a type this firmware does not know */
} aos_shell_pkg_type_t;

typedef struct {
    char     id[AOS_SHELL_PKG_ID];
    char     name[48];
    char     version[20];
    char     author[48];
    char     description[128];
    aos_shell_pkg_type_t type;
    int      format;
    bool     ok;                /* valid: it can be applied */
    char     why[80];           /* why not, when !ok (translated) */
    char     file[AOS_SHELL_WP_NAME];                   /* wallpaper, font */
    char     wp_lock[AOS_SHELL_WP_NAME];                /* theme */
    char     wp_home[AOS_SHELL_WP_NAME];
    bool     has_color;
    uint32_t color;
    int      clock24;           /* -1 unset, 0, 1 */
    char     font[AOS_SHELL_PKG_ID];                    /* theme: packages */
    char     animation[AOS_SHELL_PKG_ID];
    char     design[24];        /* theme: a lock screen design's id */
    int      frames;            /* animation */
    char     frame[AOS_SHELL_PKG_FRAMES_MAX][AOS_SHELL_WP_NAME];
    int      fps;
} aos_shell_pkg_t;

bool        aos_shell_pkg_id_ok(const char *id);
const char *aos_shell_pkg_type_name(aos_shell_pkg_type_t t);   /* translated */

/* Reads and checks one package; false with p->why set when it is not valid
 * (p->id is still filled in, for the list). */
bool aos_shell_pkg_read(const char *id, aos_shell_pkg_t *p);

/* Every folder of pocketos/packages, read and checked, the valid ones first;
 * at most max (the rest are counted in *skipped, which may be NULL). */
int  aos_shell_pkg_list(aos_shell_pkg_t *out, int max, int *skipped);

/* <card>/pocketos/packages/<id>/<file>; false without a card or for a bad
 * id or a file name with a folder in it. */
bool aos_shell_pkg_file_path(const char *id, const char *file, char *out, size_t len);

/* Wallpaper references kept in wp_lock and wp_home: "pkg:<id>" for a
 * wallpaper package, "pkg:<id>#lock" or "#home" for a theme's picture. */
bool aos_shell_pkg_is_ref(const char *name);
bool aos_shell_pkg_picture_path(const char *ref, char *path, size_t len,
                                char *why, size_t why_len);
bool aos_shell_pkg_ref_label(const char *ref, char *out, size_t len);  /* its name */

/* Clock fonts: the chosen id ("" none), opening one (checked: an LVGL
 * binary font, digits and ':', 16-200 px high, "00:00" fits the screen)
 * and closing it. A font must not be closed while a label still uses it. */
struct _lv_font_t;
const char        *aos_shell_pkg_font_get(void);
struct _lv_font_t *aos_shell_pkg_font_open(const char *id, char *why, size_t why_len);
void               aos_shell_pkg_font_close(struct _lv_font_t *font);
bool               aos_shell_pkg_font_set(const char *id, char *why, size_t why_len);

/* Animated backgrounds: all frames decoded at open (each at most 240x240,
 * all the same size, at most 512 KB together), freed at close. */
typedef struct aos_shell_pkg_anim aos_shell_pkg_anim_t;
const char           *aos_shell_pkg_anim_get(void);
aos_shell_pkg_anim_t *aos_shell_pkg_anim_open(const char *id, char *why, size_t why_len);
void                  aos_shell_pkg_anim_close(aos_shell_pkg_anim_t *a);
int                   aos_shell_pkg_anim_count(const aos_shell_pkg_anim_t *a);
int                   aos_shell_pkg_anim_fps(const aos_shell_pkg_anim_t *a);
const void           *aos_shell_pkg_anim_frame(const aos_shell_pkg_anim_t *a, int i);
bool                  aos_shell_pkg_anim_set(const char *id, char *why, size_t why_len);

/* A picture for a preview, decoded at its own size (at most the screen's):
 * the handle is an lv_image_dsc_t; free it with _close after the image
 * showing it is gone or pointed elsewhere. */
const void *aos_shell_pkg_pic_open(const char *path, char *why, size_t why_len);
void        aos_shell_pkg_pic_close(const void *handle);

/* Using a package: a wallpaper on 'target', a font, an animation, or a
 * theme's set of choices. false with why when refused. */
const char *aos_shell_pkg_theme_get(void);      /* the theme last applied */
bool        aos_shell_pkg_in_use(const aos_shell_pkg_t *p);
bool        aos_shell_pkg_apply(const aos_shell_pkg_t *p, aos_shell_wp_t target,
                                char *why, size_t why_len);
bool        aos_shell_pkg_stop(const aos_shell_pkg_t *p);
uint32_t    aos_shell_pkg_generation(void);     /* bumped by every change */

/* The Packages page of Settings (aos_shell_packages_ui.c): built into a
 * Settings column; _back() closes a package's page if one is open. */
void aos_shell_packages_page(struct _lv_obj_t *parent);
bool aos_shell_packages_page_back(void);

/* ---- Favourites and recently used apps (aos_shell_favorites.c) ----------- */
/* App ids kept in the preferences "fav" and "recent". An id whose app is not
 * installed stays and is simply not shown. Nothing runs in the background. */

#define AOS_SHELL_FAV_MAX    8
#define AOS_SHELL_RECENT_MAX 4

typedef enum {
    AOS_SHELL_FAV_ADDED = 0,
    AOS_SHELL_FAV_REMOVED,
    AOS_SHELL_FAV_FULL,         /* AOS_SHELL_FAV_MAX already: nothing changed */
    AOS_SHELL_FAV_INVALID,      /* not an app id: nothing changed */
} aos_shell_fav_result_t;

/* Fills out with up to max ids, in the order they were pinned; the count. */
int  aos_shell_favorites(const char **out, int max);
bool aos_shell_favorite_is(const char *id);
aos_shell_fav_result_t aos_shell_favorite_toggle(const char *id);
void aos_shell_favorites_clear(void);

/* Newest first; none while the list is switched off. */
int  aos_shell_recent(const char **out, int max);
/* Called when an app opens. Writes only when the order changes. */
void aos_shell_recent_note(const char *id);
void aos_shell_recent_clear(void);
bool aos_shell_recent_enabled(void);
/* Off also forgets the list. */
void aos_shell_recent_set_enabled(bool on);
/* Changes whenever either list changes: the home rebuilds when it differs. */
uint32_t aos_shell_lists_generation(void);

#ifdef __cplusplus
}
#endif
