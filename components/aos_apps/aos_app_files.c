/*
 * PocketOS - Files, the file manager (Beta 1.1, D-11, docs/FILE-MANAGER.md).
 *
 * What it reaches, and nothing else:
 *   microSD             the card's mount point: browse, new folder, copy,
 *                       move, rename, delete, file info, image preview, open
 *                       with the viewers below, install a module;
 *   Internal storage    the flash file system: browse, info, preview and
 *                       copy to the card. Read only: it holds the installed
 *                       lock screens, the apps' state and the portal's files.
 *   Apps on the card    the modules in <card>/apps: what each brings, and
 *                       removing one (unloaded first, never while open).
 *
 * Safety, in one place (path_*() and protect_reason()):
 *   - every path is a root this file knows plus names it checked: no "." or
 *     "..", no '/', '\\', ':' or control characters, at most 63 bytes, the
 *     whole path at most FM_PATH_MAX. Nothing outside the two roots.
 *   - the card's system folders (apps, faces, lang, data, icons, the files
 *     directly in pocketos/) can be looked at and copied from, never changed
 *     here: modules go through "Apps on the card" and the installer.
 *   - nothing is ever overwritten. A copy writes "<name>.part" and renames
 *     it when complete; a name that is taken gets " (2)", " (3)"...
 *   - destructive steps ask first. Nothing here formats anything.
 *   - a copy reads and writes 8 KB at a time from a timer, so a file of any
 *     size never sits in memory and the screen keeps answering; Cancel stops
 *     it between pieces. A card that goes away fails the step, the job stops
 *     and says so, and the half-written ".part" is removed.
 *   - an image is previewed only within FM_PREVIEW_* limits, decoded once
 *     into a small canvas; a text file shows its first FM_TEXT_MAX bytes.
 *   - the installer checks the module's compatibility identifier before and
 *     after copying it. That says it was built for this firmware, not that
 *     it is safe: the screen says so.
 *
 * Firmware-internal: its getter is aos_shell_files_app_get(), an aos_shell_
 * name, so the table lent to modules and the compatibility identifier do not
 * change.
 */
#include "aos_apps.h"
#include "aos_theme.h"
#include "aos_hal.h"
#include "aos_i18n.h"
#include "aos_ui.h"
#include "aos_shell.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "src/misc/cache/instance/lv_image_cache.h"   /* lv_image_cache_drop() */

#ifndef AOS_SIM
#include "aos_dynapp.h"
#define FM_INTERNAL_ROOT    "/spiffs"
#else
/* The simulator has no loader and no flash file system: a folder stands in
 * for the flash, and the module checks are simulated (sim_* below). */
#define FM_INTERNAL_ROOT    "sim_flash"
#endif

#define FM_PATH_MAX         256
#define FM_NAME_MAX         64          /* with the terminator */
#define FM_LIST_MAX         256         /* entries listed in one folder */
#define FM_DEPTH_MAX        8           /* folders inside folders, for copy/delete */
#define FM_CHUNK            8192
#define FM_TICK_BUDGET_MS   25
#define FM_PREVIEW_FILE_MAX (1024 * 1024)
#define FM_PREVIEW_PIXELS   (640 * 640)
#define FM_PREVIEW_BOX      200
#define FM_TEXT_MAX         8192
#define FM_SPACE_MARGIN     (64 * 1024)
#define FM_PKG_FILES_MAX    16

/* ------------------------------------------------------------------------ */
/* Names and paths                                                           */
/* ------------------------------------------------------------------------ */

typedef enum { ROOT_NONE = 0, ROOT_CARD, ROOT_INTERNAL } root_t;

static const char *card_root(void)
{
    return aos_hal_sd_present() ? aos_hal_path_sd_root() : NULL;
}

/* A single name as this file accepts it for anything it creates or renames:
 * printable, no separators or FAT-reserved characters, not "." or "..", no
 * leading or trailing space, under FM_NAME_MAX bytes. UTF-8 passes. */
static bool name_ok(const char *n)
{
    if (!n || !n[0] || strcmp(n, ".") == 0 || strcmp(n, "..") == 0) {
        return false;
    }
    size_t len = strlen(n);
    if (len >= FM_NAME_MAX || n[0] == ' ' || n[len - 1] == ' ' || n[len - 1] == '.') {
        return false;
    }
    for (const unsigned char *p = (const unsigned char *)n; *p; p++) {
        if (*p < 0x20 || *p == 0x7F || strchr("/\\:*?\"<>|", *p)) {
            return false;
        }
    }
    return true;
}

/* Which root a path is under; *rel gets what follows the root ("" for the
 * root itself). ROOT_NONE for anything else, or any ".." component. */
static root_t path_root(const char *path, const char **rel)
{
    if (!path || strstr(path, "/../") || strstr(path, "/..\0")) {
        return ROOT_NONE;
    }
    size_t plen = strlen(path);
    if (plen >= 3 && strcmp(path + plen - 3, "/..") == 0) {
        return ROOT_NONE;
    }
    const char *roots[2] = { card_root(), FM_INTERNAL_ROOT };
    const root_t kinds[2] = { ROOT_CARD, ROOT_INTERNAL };
    for (int i = 0; i < 2; i++) {
        if (!roots[i]) {
            continue;
        }
        size_t n = strlen(roots[i]);
        if (strncmp(path, roots[i], n) == 0 && (path[n] == '\0' || path[n] == '/')) {
            if (rel) {
                *rel = path[n] ? path + n + 1 : path + n;
            }
            return kinds[i];
        }
    }
    return ROOT_NONE;
}

static bool path_join(char *out, size_t len, const char *dir, const char *name)
{
    int n = snprintf(out, len, "%s/%s", dir, name);
    return n > 0 && (size_t)n < len;
}

static const char *base_name(const char *path)
{
    const char *s = strrchr(path, '/');
    return s ? s + 1 : path;
}

static void parent_of(char *path)
{
    char *s = strrchr(path, '/');
    if (s) {
        *s = '\0';
    }
}

/* Why the entry at 'path' may not be changed here, or NULL when it may. A
 * folder's own reason also covers creating things inside it. */
static const char *protect_reason(const char *path)
{
    const char *rel = NULL;
    root_t r = path_root(path, &rel);
    if (r == ROOT_NONE) {
        return _("Outside the storage Files manages");
    }
    if (r == ROOT_INTERNAL) {
        return _("Internal storage is read only: copy files to the card to change them");
    }
    if (!rel[0]) {
        return NULL;                    /* the card's root: files may go there */
    }
    static const char *const SYSTEM[] = {
        "apps", "faces", "lang", "data", "icons", "System Volume Information",
    };
    size_t first = strcspn(rel, "/");
    for (size_t i = 0; i < sizeof(SYSTEM) / sizeof(SYSTEM[0]); i++) {
        if (strlen(SYSTEM[i]) == first && strncasecmp(rel, SYSTEM[i], first) == 0) {
            return _("A system folder: PocketOS manages it");
        }
    }
    if (first == 8 && strncasecmp(rel, "pocketos", 8) == 0) {
        /* pocketos/ itself and the settings files directly in it are the
         * system's; its subfolders (wallpapers and the other personalization
         * packages) are the owner's. */
        const char *rest = rel + first;
        if (*rest == '\0' || strchr(rest + 1, '/') == NULL) {
            struct stat st;
            if (*rest == '\0' || stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) {
                return _("PocketOS settings on the card: edit them on a computer");
            }
        }
    }
    return NULL;
}

/* "<dir>/<name>", or "<dir>/<stem> (2)<ext>" and up, whichever is free. */
static bool free_name(char *out, size_t len, const char *dir, const char *name)
{
    struct stat st;
    if (!path_join(out, len, dir, name)) {
        return false;
    }
    if (stat(out, &st) != 0) {
        return true;
    }
    const char *dot = strrchr(name, '.');
    size_t stem = (dot && dot != name) ? (size_t)(dot - name) : strlen(name);
    for (int k = 2; k < 100; k++) {
        char cand[FM_NAME_MAX + 8];
        int n = snprintf(cand, sizeof(cand), "%.*s (%d)%s", (int)stem, name, k,
                         (dot && dot != name) ? dot : "");
        if (n <= 0 || n >= FM_NAME_MAX) {
            return false;
        }
        if (!path_join(out, len, dir, cand)) {
            return false;
        }
        if (stat(out, &st) != 0) {
            return true;
        }
    }
    return false;
}

static void human_size(uint64_t b, char *out, size_t len)
{
    if (b < 1024) {
        snprintf(out, len, "%u B", (unsigned)b);
    } else if (b < 1024 * 1024) {
        snprintf(out, len, "%.1f KB", (double)b / 1024.0);
    } else if (b < 1024ULL * 1024 * 1024) {
        snprintf(out, len, "%.1f MB", (double)b / (1024.0 * 1024.0));
    } else {
        snprintf(out, len, "%.1f GB", (double)b / (1024.0 * 1024.0 * 1024.0));
    }
}

/* ------------------------------------------------------------------------ */
/* File types and their viewers                                              */
/* ------------------------------------------------------------------------ */

typedef enum {
    FT_OTHER = 0, FT_IMAGE, FT_TEXT, FT_AUDIO, FT_VIDEO, FT_MODULE, FT_ARCHIVE, FT_FONT,
} ftype_t;

static ftype_t file_type(const char *name)
{
    const char *dot = strrchr(name, '.');
    if (!dot || dot == name) {
        return FT_OTHER;
    }
    dot++;
    static const struct { const char *ext; ftype_t t; } MAP[] = {
        { "jpg", FT_IMAGE }, { "jpeg", FT_IMAGE }, { "png", FT_IMAGE }, { "bmp", FT_IMAGE },
        { "txt", FT_TEXT }, { "md", FT_TEXT }, { "csv", FT_TEXT }, { "json", FT_TEXT },
        { "log", FT_TEXT }, { "lang", FT_TEXT }, { "ini", FT_TEXT }, { "cfg", FT_TEXT },
        { "conf", FT_TEXT }, { "pato", FT_TEXT }, { "lua", FT_TEXT }, { "py", FT_TEXT },
        { "html", FT_TEXT }, { "htm", FT_TEXT }, { "js", FT_TEXT }, { "css", FT_TEXT },
        { "xml", FT_TEXT }, { "yaml", FT_TEXT }, { "yml", FT_TEXT },
        { "mp3", FT_AUDIO }, { "wav", FT_AUDIO }, { "ogg", FT_AUDIO }, { "flac", FT_AUDIO },
        { "aac", FT_AUDIO }, { "m4a", FT_AUDIO },
        { "mp4", FT_VIDEO }, { "avi", FT_VIDEO }, { "mjpeg", FT_VIDEO }, { "h264", FT_VIDEO },
        { "so", FT_MODULE },
        { "zip", FT_ARCHIVE }, { "gz", FT_ARCHIVE }, { "tar", FT_ARCHIVE },
        { "ttf", FT_FONT }, { "otf", FT_FONT },
    };
    for (size_t i = 0; i < sizeof(MAP) / sizeof(MAP[0]); i++) {
        if (strcasecmp(dot, MAP[i].ext) == 0) {
            return MAP[i].t;
        }
    }
    return FT_OTHER;
}

static const char *type_name(ftype_t t)
{
    switch (t) {
    case FT_IMAGE:   return _("Picture");
    case FT_TEXT:    return _("Text");
    case FT_AUDIO:   return _("Audio");
    case FT_VIDEO:   return _("Video");
    case FT_MODULE:  return _("PocketOS module");
    case FT_ARCHIVE: return _("Archive");
    case FT_FONT:    return _("Font");
    default:         return _("File");
    }
}

static const char *type_glyph(ftype_t t, bool dir)
{
    if (dir) {
        return LV_SYMBOL_DIRECTORY;
    }
    switch (t) {
    case FT_IMAGE:   return LV_SYMBOL_IMAGE;
    case FT_TEXT:    return LV_SYMBOL_FILE;
    case FT_AUDIO:   return LV_SYMBOL_AUDIO;
    case FT_VIDEO:   return LV_SYMBOL_VIDEO;
    case FT_MODULE:  return LV_SYMBOL_DOWNLOAD;
    default:         return LV_SYMBOL_FILE;
    }
}

/* ------------------------------------------------------------------------ */
/* Modules: the loader on the board, a stand-in in the simulator             */
/* ------------------------------------------------------------------------ */

typedef enum { MOD_OK = 0, MOD_MISSING, MOD_MALFORMED, MOD_MISMATCH, MOD_UNREADABLE } mod_check_t;

static mod_check_t module_check(const char *path)
{
#ifndef AOS_SIM
    switch (aos_dynapp_compat_check_file(path, NULL, 0)) {
    case AOS_COMPAT_OK:       return MOD_OK;
    case AOS_COMPAT_MISSING:  return MOD_MISSING;
    case AOS_COMPAT_MISMATCH: return MOD_MISMATCH;
    case AOS_COMPAT_MALFORMED: return MOD_MALFORMED;
    default:                  return MOD_UNREADABLE;
    }
#else
    /* Simulated: an ELF header passes. The real check is the board's. */
    FILE *f = fopen(path, "rb");
    if (!f) {
        return MOD_UNREADABLE;
    }
    unsigned char m[4] = { 0 };
    size_t n = fread(m, 1, 4, f);
    fclose(f);
    return (n == 4 && m[0] == 0x7F && m[1] == 'E' && m[2] == 'L' && m[3] == 'F') ? MOD_OK
                                                                              : MOD_MALFORMED;
#endif
}

static const char *module_check_text(mod_check_t r)
{
    switch (r) {
    case MOD_OK:        return _("Built for this firmware");
    case MOD_MISSING:   return _("An old module with no compatibility identifier: not loaded");
    case MOD_MISMATCH:  return _("Built for another firmware: rebuild it for this one");
    case MOD_MALFORMED: return _("Not a module for this device");
    default:            return _("The file could not be read");
    }
}

static bool module_load(const char *file)
{
#ifndef AOS_SIM
    return aos_dynapp_load(file);
#else
    printf("[files] (sim) would load %s\n", file);
    return true;
#endif
}

/* The ids of the apps the loaded module 'file' brought; how many. */
static int module_apps(const char *file, char ids[][40], int max)
{
#ifndef AOS_SIM
    return aos_dynapp_module_apps(file, ids, max);
#else
    (void)file; (void)ids; (void)max;
    return 0;
#endif
}

static bool module_unload(const char *file)
{
#ifndef AOS_SIM
    return aos_dynapp_unload_module(file);
#else
    printf("[files] (sim) would unload %s\n", file);
    return true;
#endif
}

/* ------------------------------------------------------------------------ */
/* State                                                                     */
/* ------------------------------------------------------------------------ */

typedef enum {
    V_HOME, V_DIR, V_FILE, V_IMAGE, V_TEXT, V_INPUT, V_CONFIRM, V_JOB, V_PKGS, V_PKG,
} view_t;

typedef struct {
    char     name[FM_NAME_MAX];
    bool     dir;
} entry_t;

typedef enum { JOB_NONE, JOB_COPY, JOB_DELETE, JOB_INSTALL } job_kind_t;

typedef struct {
    DIR  *d;
    char  src[FM_PATH_MAX];
    char  dst[FM_PATH_MAX];
} frame_t;

typedef struct {
    job_kind_t kind;
    bool       cancel;
    bool       failed;
    char       why[120];
    frame_t    stack[FM_DEPTH_MAX];
    int        depth;
    FILE      *in, *out;
    char       part[FM_PATH_MAX];
    char       final[FM_PATH_MAX];
    uint8_t   *buf;
    uint64_t   bytes;
    uint64_t   room;            /* free space left on the card, as counted */
    int        files;
    int        skipped;
    /* the installer's list of (source, destination) pairs */
    char     (*pairs)[2][FM_PATH_MAX];
    int        npairs, next_pair;
    char       module[FM_NAME_MAX];
    bool       face;
    lv_timer_t *timer;
    lv_obj_t  *label;
} job_t;

typedef enum { CONFIRM_DELETE, CONFIRM_REMOVE_PKG, CONFIRM_INSTALL } confirm_t;
typedef enum { INPUT_NEW_FOLDER, INPUT_RENAME } input_t;

static struct {
    lv_obj_t *root;
    view_t    view;
    char      dir[FM_PATH_MAX];         /* the folder shown in V_DIR */
    char      sel[FM_PATH_MAX];         /* the file or folder acted on */
    bool      sel_dir;
    /* the clipboard: Copy or Move, then Paste in another folder */
    char      clip[FM_PATH_MAX];
    bool      clip_cut, clip_dir;
    entry_t  *entries;
    int       count, built, hidden;
    lv_obj_t *list;
    lv_timer_t *list_timer;
    lv_obj_t *ta;                       /* the name being typed */
    input_t   input;
    confirm_t confirm;
    uint8_t  *canvas_buf;
    job_t     job;
    bool      was_card;                 /* the card was there when last looked */
    view_t    next;                     /* the view show() asked for */
    bool      show_pending;
} s_fm;

static void show(view_t v);
static void show_now(view_t v);
static void open_dir(const char *path);
static void open_entry(const char *path, bool dir);

/* ------------------------------------------------------------------------ */
/* Little UI pieces                                                          */
/* ------------------------------------------------------------------------ */

static lv_obj_t *column(lv_obj_t *parent)
{
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, lv_pct(100), lv_pct(100));
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(c, 10, 0);
    lv_obj_set_style_pad_row(c, 8, 0);
    lv_obj_set_scroll_dir(c, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(c, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_flag(c, LV_OBJ_FLAG_SCROLL_MOMENTUM);
    return c;
}

static lv_obj_t *wrap_label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                            lv_color_t color)
{
    lv_obj_t *l = aos_label(parent, text, font, color);
    lv_obj_set_width(l, lv_pct(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    return l;
}

static void back_cb(lv_event_t *e)
{
    (void)e;
    aos_hal_activity();
    lv_obj_send_event(s_fm.root, LV_EVENT_CANCEL, NULL);    /* handled in back() */
}

/* The title row: "<  title", which also goes back. */
static void header(lv_obj_t *parent, const char *title, bool can_back)
{
    char text[FM_NAME_MAX + 8];
    snprintf(text, sizeof(text), "%s%s", can_back ? LV_SYMBOL_LEFT "  " : "", title);
    lv_obj_t *h = aos_label(parent, text, aos_font_title, AOS_C_TEXT);
    lv_obj_set_size(h, lv_pct(100), lv_font_get_line_height(aos_font_title));
    lv_label_set_long_mode(h, LV_LABEL_LONG_DOT);     /* one line, "..." */
    if (can_back) {
        lv_obj_add_flag(h, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(h, 10);
        lv_obj_add_event_cb(h, back_cb, LV_EVENT_CLICKED, NULL);
    }
}

static lv_obj_t *card_box(lv_obj_t *parent)
{
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(c, AOS_C_CARD, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(c, 16, 0);
    lv_obj_set_style_pad_all(c, 12, 0);
    lv_obj_set_style_pad_row(c, 4, 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    return c;
}

/* A full-width action button; disabled with its reason under it. */
static lv_obj_t *action(lv_obj_t *parent, const char *text, lv_color_t color,
                        lv_event_cb_t cb, void *ud, const char *blocked)
{
    lv_obj_t *b = aos_button(parent, text, blocked ? AOS_C_CARD2 : color, cb, ud);
    lv_obj_set_width(b, lv_pct(100));
    if (blocked) {
        lv_obj_add_state(b, LV_STATE_DISABLED);
        lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);
    }
    return b;
}

static void usage_bar(lv_obj_t *parent, uint64_t total, uint64_t used)
{
    lv_obj_t *bar = lv_bar_create(parent);
    lv_obj_set_size(bar, lv_pct(100), 8);
    lv_bar_set_range(bar, 0, 1000);
    lv_bar_set_value(bar, total ? (int32_t)(used * 1000 / total) : 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bar, AOS_C_CARD2, 0);
    lv_obj_set_style_bg_color(bar, used * 10 > total * 9 ? AOS_C_ORANGE : AOS_C_TEAL,
                              LV_PART_INDICATOR);
    char a[24], b[24], line[96];
    human_size(total - used, a, sizeof(a));
    human_size(total, b, sizeof(b));
    snprintf(line, sizeof(line), _("%s free of %s"), a, b);
    aos_label(parent, line, aos_font_small, AOS_C_DIM);
}

/* ------------------------------------------------------------------------ */
/* Home: the two storages and the card's apps                                */
/* ------------------------------------------------------------------------ */

static void home_card_cb(lv_event_t *e)
{
    (void)e;
    aos_hal_activity();
    const char *r = card_root();
    if (!r) {
        aos_ui_toast(_("No card in the device"), 1600);
        return;
    }
    open_dir(r);
}

static void home_internal_cb(lv_event_t *e)
{
    (void)e;
    aos_hal_activity();
    open_dir(FM_INTERNAL_ROOT);
}

static void home_pkgs_cb(lv_event_t *e)
{
    (void)e;
    aos_hal_activity();
    if (!card_root()) {
        aos_ui_toast(_("No card in the device"), 1600);
        return;
    }
    show(V_PKGS);
}

static lv_obj_t *tap_box(lv_obj_t *parent, lv_event_cb_t cb, void *ud)
{
    lv_obj_t *c = card_box(parent);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(c, AOS_C_CARD2, LV_STATE_PRESSED);
    lv_obj_add_event_cb(c, cb, LV_EVENT_CLICKED, ud);
    return c;
}

static void build_home(lv_obj_t *col)
{
    header(col, _("Files"), false);

    lv_obj_t *c = tap_box(col, home_card_cb, NULL);
    aos_label(c, LV_SYMBOL_SD_CARD "  microSD", aos_font_body, AOS_C_TEXT);
    uint64_t total = 0, free_b = 0;
    if (!card_root()) {
        wrap_label(c, _("No card. Insert one to see its files; PocketOS never formats a card."),
                   aos_font_small, AOS_C_DIM);
    } else if (aos_hal_sd_usage(&total, &free_b) && total) {
        usage_bar(c, total, total - free_b);
    } else {
        aos_label(c, _("Size unknown"), aos_font_small, AOS_C_DIM);
    }
    aos_make_decorative(c);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);

    c = tap_box(col, home_internal_cb, NULL);
    aos_label(c, LV_SYMBOL_DRIVE "  Internal storage", aos_font_body, AOS_C_TEXT);
    uint32_t t32 = 0, u32 = 0;
    if (aos_hal_flash_fs_usage(&t32, &u32) && t32) {
        usage_bar(c, t32, u32);
    }
    aos_label(c, _("Read only"), aos_font_small, AOS_C_DIM);
    aos_make_decorative(c);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);

    c = tap_box(col, home_pkgs_cb, NULL);
    aos_label(c, LV_SYMBOL_LIST "  Apps on the card", aos_font_body, AOS_C_TEXT);
    wrap_label(c, _("See or remove installed modules"), aos_font_small, AOS_C_DIM);
    aos_make_decorative(c);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);

    if (s_fm.clip[0]) {
        char line[FM_PATH_MAX + 32];
        snprintf(line, sizeof(line), "%s %s", s_fm.clip_cut ? _("To move:") : _("To copy:"),
                 base_name(s_fm.clip));
        wrap_label(col, line, aos_font_small, AOS_C_DIM);
    }
}

/* ------------------------------------------------------------------------ */
/* A folder                                                                  */
/* ------------------------------------------------------------------------ */

static int entry_cmp(const void *a, const void *b)
{
    const entry_t *x = a, *y = b;
    if (x->dir != y->dir) {
        return x->dir ? -1 : 1;
    }
    return strcasecmp(x->name, y->name);
}

static void free_list(void)
{
    if (s_fm.list_timer) {
        lv_timer_delete(s_fm.list_timer);
        s_fm.list_timer = NULL;
    }
    free(s_fm.entries);
    s_fm.entries = NULL;
    s_fm.count = s_fm.built = s_fm.hidden = 0;
    s_fm.list = NULL;
}

/* Reads the folder's names (not their sizes: those come with each row). A
 * name this file could not act on safely, a hidden one, or past
 * FM_LIST_MAX, is counted as hidden. On the flash the "folders" are part of
 * the names, so there names may hold '/'. */
static bool read_dir(const char *path)
{
    free_list();
    DIR *d = opendir(path);
    if (!d) {
        return false;
    }
    s_fm.entries = malloc(sizeof(entry_t) * FM_LIST_MAX);
    if (!s_fm.entries) {
        closedir(d);
        return false;
    }
    const char *rel = NULL;
    bool flat = path_root(path, &rel) == ROOT_INTERNAL;
    struct dirent *e;
    while ((e = readdir(d))) {
        const char *n = e->d_name;
        if (strcmp(n, ".") == 0 || strcmp(n, "..") == 0) {
            continue;
        }
        if (n[0] == '.' || strcasecmp(n, "System Volume Information") == 0) {
            s_fm.hidden++;
            continue;
        }
        bool ok = flat ? (strlen(n) < FM_NAME_MAX && strstr(n, "..") == NULL) : name_ok(n);
        if (!ok || s_fm.count >= FM_LIST_MAX) {
            s_fm.hidden++;
            continue;
        }
        entry_t *en = &s_fm.entries[s_fm.count];
        if (snprintf(en->name, sizeof(en->name), "%s", n) >= (int)sizeof(en->name)) {
            s_fm.hidden++;              /* cannot happen: ok checked the length */
            continue;
        }
        s_fm.count++;
#ifdef DT_DIR
        if (e->d_type == DT_DIR) {
            en->dir = true;
        } else if (e->d_type == DT_UNKNOWN) {
#else
        {
#endif
            char full[FM_PATH_MAX];
            struct stat st;
            en->dir = path_join(full, sizeof(full), path, n) && stat(full, &st) == 0 &&
                      S_ISDIR(st.st_mode);
        }
#ifdef DT_DIR
        else {
            en->dir = false;
        }
#endif
    }
    closedir(d);
    qsort(s_fm.entries, (size_t)s_fm.count, sizeof(entry_t), entry_cmp);
    return true;
}

static void row_long_cb(lv_event_t *e);

static void row_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    aos_hal_activity();
    if (!s_fm.entries || i < 0 || i >= s_fm.count) {
        return;
    }
    char full[FM_PATH_MAX];
    if (!path_join(full, sizeof(full), s_fm.dir, s_fm.entries[i].name)) {
        aos_ui_toast(_("That path is too long"), 1600);
        return;
    }
    open_entry(full, s_fm.entries[i].dir);
}

static void add_row(int i)
{
    const entry_t *en = &s_fm.entries[i];
    lv_obj_t *row = lv_obj_create(s_fm.list);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, lv_pct(100), 52);
    lv_obj_set_style_radius(row, 12, 0);
    lv_obj_set_style_bg_color(row, AOS_C_CARD2, LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 10, 0);
    lv_obj_set_style_pad_hor(row, 6, 0);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(row, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(row, row_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
    lv_obj_add_event_cb(row, row_long_cb, LV_EVENT_LONG_PRESSED, (void *)(intptr_t)i);

    ftype_t t = file_type(en->name);
    lv_obj_t *g = aos_label(row, type_glyph(t, en->dir), aos_font_body,
                            en->dir ? AOS_C_YELLOW : AOS_C_TEAL);
    lv_obj_set_width(g, 24);

    lv_obj_t *col = lv_obj_create(row);
    lv_obj_remove_style_all(col);
    lv_obj_set_height(col, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(col, 1);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_t *n = aos_label(col, en->name, aos_font_body, AOS_C_TEXT);
    lv_obj_set_width(n, lv_pct(100));
    lv_label_set_long_mode(n, LV_LABEL_LONG_DOT);
    lv_obj_set_height(n, lv_font_get_line_height(aos_font_body));
    char full[FM_PATH_MAX], sz[24];
    struct stat st;
    if (!path_join(full, sizeof(full), s_fm.dir, en->name)) {
        full[0] = '\0';
    }
    if (!en->dir) {
        if (full[0] && stat(full, &st) == 0) {
            human_size((uint64_t)st.st_size, sz, sizeof(sz));
            aos_label(col, sz, aos_font_small, AOS_C_DIM);
        }
    } else if (full[0] && path_root(full, NULL) == ROOT_CARD && protect_reason(full)) {
        aos_label(col, _("System, read only"), aos_font_small, AOS_C_DIM);
    }
    aos_make_decorative(row);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
}

static void list_timer_cb(lv_timer_t *t)
{
    (void)t;
    for (int k = 0; k < 6 && s_fm.built < s_fm.count && s_fm.list; k++) {
        add_row(s_fm.built++);
    }
    if (!s_fm.list || s_fm.built >= s_fm.count) {
        if (s_fm.list && s_fm.hidden) {
            char line[64];
            snprintf(line, sizeof(line), _("%d items not shown"), s_fm.hidden);
            aos_label(s_fm.list, line, aos_font_small, AOS_C_DIM);
        }
        lv_timer_delete(s_fm.list_timer);
        s_fm.list_timer = NULL;
    }
}

static void new_folder_cb(lv_event_t *e)
{
    (void)e;
    aos_hal_activity();
    s_fm.input = INPUT_NEW_FOLDER;
    show(V_INPUT);
}

static void paste_cb(lv_event_t *e);

static void build_dir(lv_obj_t *col)
{
    const char *rel = NULL;
    root_t r = path_root(s_fm.dir, &rel);
    const char *title = rel && rel[0] ? base_name(s_fm.dir)
                        : (r == ROOT_CARD ? "microSD" : _("Internal storage"));
    header(col, title, true);

    const char *why = protect_reason(s_fm.dir);
    if (!why) {
        lv_obj_t *bar = lv_obj_create(col);
        lv_obj_remove_style_all(bar);
        lv_obj_set_size(bar, lv_pct(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(bar, 8, 0);
        lv_obj_t *b = aos_button(bar, LV_SYMBOL_PLUS " " "Folder", AOS_C_CARD2, new_folder_cb, NULL);
        lv_obj_set_flex_grow(b, 1);
        if (s_fm.clip[0]) {
            b = aos_button(bar, LV_SYMBOL_PASTE " " "Paste", AOS_C_ACCENT, paste_cb, NULL);
            lv_obj_set_flex_grow(b, 1);
        }
    } else if (rel && rel[0]) {
        wrap_label(col, why, aos_font_small, AOS_C_DIM);
    }

    if (!read_dir(s_fm.dir)) {
        wrap_label(col, _("This folder cannot be read. The card may have been removed."),
                   aos_font_body, AOS_C_ORANGE);
        return;
    }
    s_fm.list = col;
    if (s_fm.count == 0) {
        aos_label(col, _("Empty"), aos_font_body, AOS_C_DIM);
    }
    /* the first screenful now, the rest a few rows per tick */
    for (int k = 0; k < 10 && s_fm.built < s_fm.count; k++) {
        add_row(s_fm.built++);
    }
    s_fm.list_timer = lv_timer_create(list_timer_cb, 10, NULL);
}

static void open_dir(const char *path)
{
    if (path_root(path, NULL) == ROOT_NONE) {
        aos_ui_toast(_("Outside the storage Files manages"), 1600);
        return;
    }
    snprintf(s_fm.dir, sizeof(s_fm.dir), "%s", path);
    show(V_DIR);
}

/* ------------------------------------------------------------------------ */
/* A file or folder: info and actions                                        */
/* ------------------------------------------------------------------------ */

/* The picture at 'path', decoded once into a canvas no larger than bw x bh;
 * NULL, with why set, when it cannot or should not be. */
static lv_obj_t *picture(lv_obj_t *parent, const char *path, int32_t bw, int32_t bh,
                         const char **why)
{
    struct stat st;
    if (stat(path, &st) != 0 || st.st_size <= 0) {
        *why = _("The file could not be read");
        return NULL;
    }
    if (st.st_size > FM_PREVIEW_FILE_MAX) {
        *why = _("Too large to preview (over 1 MB)");
        return NULL;
    }
    char lv_path[FM_PATH_MAX + 4];
    snprintf(lv_path, sizeof(lv_path), "A:%s", path);
    lv_image_header_t h = { 0 };
    if (lv_image_decoder_get_info(lv_path, &h) != LV_RESULT_OK || !h.w || !h.h) {
        *why = _("Not a picture this device can show");
        return NULL;
    }
    if ((uint32_t)h.w * h.h > FM_PREVIEW_PIXELS) {
        *why = _("Too many pixels to preview (over 640 x 640)");
        return NULL;
    }
    /* fit, keeping the proportions; never more than 4x up */
    int32_t sx = bw * 256 / (int32_t)h.w, sy = bh * 256 / (int32_t)h.h;
    int32_t s = sx < sy ? sx : sy;
    if (s > 1024) {
        s = 1024;
    }
    int32_t w = (int32_t)h.w * s / 256, hh = (int32_t)h.h * s / 256;
    if (w < 1 || hh < 1) {
        *why = _("Not a picture this device can show");
        return NULL;
    }
    free(s_fm.canvas_buf);
    s_fm.canvas_buf = malloc((size_t)w * hh * 2);
    if (!s_fm.canvas_buf) {
        *why = _("Not enough memory to preview it");
        return NULL;
    }
    /* a full-width box, so the picture sits centred in the column */
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, lv_pct(100), hh);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *cv = lv_canvas_create(box);
    lv_obj_align(cv, LV_ALIGN_TOP_MID, 0, 0);
    lv_canvas_set_buffer(cv, s_fm.canvas_buf, w, hh, LV_COLOR_FORMAT_RGB565);
    lv_canvas_fill_bg(cv, lv_color_hex(0xF81F), LV_OPA_COVER);
    lv_layer_t layer;
    lv_canvas_init_layer(cv, &layer);
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = lv_path;
    d.scale_x = s;
    d.scale_y = s;
    d.pivot.x = 0;
    d.pivot.y = 0;
    lv_area_t a = { 0, 0, (int32_t)h.w - 1, (int32_t)h.h - 1 };
    lv_draw_image(&layer, &d, &a);
    lv_canvas_finish_layer(cv, &layer);
    lv_image_cache_drop(lv_path);
    /* It must really have drawn: a picture that does not decode draws
     * nothing and says nothing. Magenta left everywhere means it failed. */
    const uint16_t *px = (const uint16_t *)s_fm.canvas_buf;
    bool drawn = false;
    for (int32_t k = 0; k < w * hh && !drawn; k += 7) {
        drawn = px[k] != 0xF81F;
    }
    if (!drawn) {
        lv_obj_delete(box);
        free(s_fm.canvas_buf);
        s_fm.canvas_buf = NULL;
        *why = _("This picture could not be decoded");
        return NULL;
    }
    return box;
}

static void act_open_cb(lv_event_t *e);
static void act_copy_cb(lv_event_t *e);
static void act_move_cb(lv_event_t *e);
static void act_rename_cb(lv_event_t *e);
static void act_delete_cb(lv_event_t *e);
static void act_install_cb(lv_event_t *e);

static void build_file(lv_obj_t *col)
{
    header(col, base_name(s_fm.sel), true);
    struct stat st;
    bool there = stat(s_fm.sel, &st) == 0;
    ftype_t t = s_fm.sel_dir ? FT_OTHER : file_type(s_fm.sel);

    lv_obj_t *c = card_box(col);
    char line[FM_PATH_MAX + 32], sz[24];
    snprintf(line, sizeof(line), "%s", s_fm.sel_dir ? _("Folder") : type_name(t));
    aos_label(c, line, aos_font_body, AOS_C_TEXT);
    if (there && !s_fm.sel_dir) {
        human_size((uint64_t)st.st_size, sz, sizeof(sz));
        aos_label(c, sz, aos_font_small, AOS_C_DIM);
    }
    if (there && st.st_mtime > 946684800) {         /* after 2000: a real date */
        struct tm tm;
        time_t mt = st.st_mtime;
        localtime_r(&mt, &tm);
        strftime(line, sizeof(line), "%Y-%m-%d %H:%M", &tm);
        aos_label(c, line, aos_font_small, AOS_C_DIM);
    }
    const char *rel = NULL;
    path_root(s_fm.sel, &rel);
    snprintf(line, sizeof(line), "%s/%s",
             path_root(s_fm.sel, NULL) == ROOT_CARD ? "microSD" : _("Internal"), rel);
    wrap_label(c, line, aos_font_small, AOS_C_DIM);

    bool shows = t == FT_TEXT;
    if (t == FT_IMAGE && there) {
        const char *why = NULL;
        lv_obj_t *pic = picture(col, s_fm.sel, FM_PREVIEW_BOX, FM_PREVIEW_BOX, &why);
        if (!pic) {
            wrap_label(col, why, aos_font_small, AOS_C_DIM);
        }
        shows = pic != NULL;            /* the viewer would fail the same way */
    }

    const char *blocked = protect_reason(s_fm.sel);
    if (shows) {
        action(col, _("Open"), AOS_C_ACCENT, act_open_cb, NULL, NULL);
    } else if (t == FT_MODULE) {
        const char *in_apps = NULL;
        path_root(s_fm.sel, &in_apps);
        bool installed = in_apps && strncasecmp(in_apps, "apps/", 5) == 0;
        if (installed) {
            action(col, _("Manage in Apps on the card"), AOS_C_ACCENT, home_pkgs_cb, NULL, NULL);
        } else {
            action(col, _("Install"), AOS_C_GREEN, act_install_cb, NULL,
                   card_root() ? NULL : _("No card in the device"));
        }
    } else if (!s_fm.sel_dir && t != FT_IMAGE) {   /* a picture said why above */
        wrap_label(col, t == FT_AUDIO ? _("No app on this device plays audio: it has no speaker.")
                                      : _("No app on this device opens this kind of file."),
                   aos_font_small, AOS_C_DIM);
    }
    action(col, _("Copy"), AOS_C_CARD2, act_copy_cb, NULL, NULL);
    action(col, _("Move"), AOS_C_CARD2, act_move_cb, NULL, blocked);
    action(col, _("Rename"), AOS_C_CARD2, act_rename_cb, NULL, blocked);
    action(col, _("Delete"), AOS_C_RED, act_delete_cb, NULL, blocked);
    if (blocked) {
        wrap_label(col, blocked, aos_font_small, AOS_C_DIM);
    }
}

static void open_entry(const char *path, bool dir)
{
    if (dir) {
        open_dir(path);
        return;
    }
    snprintf(s_fm.sel, sizeof(s_fm.sel), "%s", path);
    s_fm.sel_dir = false;
    show(V_FILE);
}

/* ------------------------------------------------------------------------ */
/* Viewers                                                                   */
/* ------------------------------------------------------------------------ */

static void build_image(lv_obj_t *col)
{
    header(col, base_name(s_fm.sel), true);
    const char *why = NULL;
    lv_coord_t h = lv_obj_get_content_height(s_fm.root) - 60;
    lv_obj_t *pic = picture(col, s_fm.sel, AOS_SCREEN_W - 20, h > 100 ? h : 100, &why);
    if (!pic) {
        wrap_label(col, why, aos_font_body, AOS_C_DIM);
    }
}

static void build_text(lv_obj_t *col)
{
    header(col, base_name(s_fm.sel), true);
    FILE *f = fopen(s_fm.sel, "rb");
    if (!f) {
        wrap_label(col, _("The file could not be read"), aos_font_body, AOS_C_ORANGE);
        return;
    }
    char *buf = malloc(FM_TEXT_MAX + 1);
    if (!buf) {
        fclose(f);
        wrap_label(col, _("Not enough memory to show it"), aos_font_body, AOS_C_ORANGE);
        return;
    }
    size_t n = fread(buf, 1, FM_TEXT_MAX, f);
    bool more = fgetc(f) != EOF;
    fclose(f);
    buf[n] = '\0';
    /* what is not text becomes a dot; a cut UTF-8 sequence at the end goes */
    for (size_t i = 0; i < n; i++) {
        unsigned char ch = (unsigned char)buf[i];
        if (ch < 0x20 && ch != '\n' && ch != '\t') {
            buf[i] = '.';
        }
    }
    if (more) {
        /* only a sequence the 8 KB cut can be incomplete: find its lead
         * byte and drop it if its continuation bytes did not all fit */
        size_t lead = n;
        while (lead > 0 && n - lead < 4 && ((unsigned char)buf[lead - 1] & 0xC0) == 0x80) {
            lead--;
        }
        if (lead > 0) {
            unsigned char c0 = (unsigned char)buf[lead - 1];
            size_t need = c0 >= 0xF0 ? 4 : c0 >= 0xE0 ? 3 : c0 >= 0xC0 ? 2 : 1;
            if (need > 1 && n - (lead - 1) < need) {
                n = lead - 1;
                buf[n] = '\0';
            }
        }
    }
    if (more) {
        wrap_label(col, _("The first 8 KB:"), aos_font_small, AOS_C_DIM);
    }
    wrap_label(col, buf, aos_font_small, AOS_C_TEXT);
    free(buf);
}

/* ------------------------------------------------------------------------ */
/* Typing a name                                                             */
/* ------------------------------------------------------------------------ */

static void input_done(void)
{
    const char *name = lv_textarea_get_text(s_fm.ta);
    if (!name_ok(name)) {
        aos_ui_toast(_("Not a valid name: no / \\ : * ? \" < > |, and not too long"), 2200);
        return;
    }
    char target[FM_PATH_MAX];
    struct stat st;
    if (s_fm.input == INPUT_NEW_FOLDER) {
        if (!path_join(target, sizeof(target), s_fm.dir, name)) {
            aos_ui_toast(_("That path is too long"), 1600);
            return;
        }
        if (stat(target, &st) == 0) {
            aos_ui_toast(_("That name is taken"), 1600);
            return;
        }
        if (mkdir(target, 0775) != 0) {
            aos_ui_toast(_("The folder could not be made. Is the card full or removed?"), 2200);
            return;
        }
        aos_ui_toast(_("Folder made"), 1200);
        show(V_DIR);
        return;
    }
    /* rename, in the folder it is listed in */
    if (!path_join(target, sizeof(target), s_fm.dir, name)) {
        aos_ui_toast(_("That path is too long"), 1600);
        return;
    }
    if (strcmp(target, s_fm.sel) == 0) {
        show(V_DIR);
        return;
    }
    /* FAT ignores case: a change of case only is the same entry */
    if (stat(target, &st) == 0 && strcasecmp(target, s_fm.sel) != 0) {
        aos_ui_toast(_("That name is taken"), 1600);
        return;
    }
    if (rename(s_fm.sel, target) != 0) {
        aos_ui_toast(_("It could not be renamed. Is the card removed?"), 2000);
        return;
    }
    if (s_fm.clip[0] && strcmp(s_fm.clip, s_fm.sel) == 0) {
        snprintf(s_fm.clip, sizeof(s_fm.clip), "%s", target);
    }
    aos_ui_toast(_("Renamed"), 1200);
    show(V_DIR);
}

static void kb_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    aos_hal_activity();
    if (code == LV_EVENT_READY) {
        input_done();
    } else if (code == LV_EVENT_CANCEL) {
        show(s_fm.input == INPUT_RENAME ? V_FILE : V_DIR);
    }
}

static void build_input(lv_obj_t *col)
{
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    header(col, s_fm.input == INPUT_NEW_FOLDER ? _("New folder") : _("Rename"), true);
    s_fm.ta = lv_textarea_create(col);
    lv_textarea_set_one_line(s_fm.ta, true);
    lv_textarea_set_max_length(s_fm.ta, FM_NAME_MAX - 1);
    lv_obj_set_width(s_fm.ta, lv_pct(100));
    lv_obj_set_style_text_font(s_fm.ta, aos_font_body, 0);
    lv_textarea_set_text(s_fm.ta, s_fm.input == INPUT_RENAME ? base_name(s_fm.sel)
                                                             : _("New folder"));
    lv_obj_t *kb = lv_keyboard_create(lv_obj_get_parent(col));
    lv_obj_set_size(kb, AOS_SCREEN_W, 210);
    lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_textarea(kb, s_fm.ta);
    lv_obj_add_event_cb(kb, kb_cb, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(kb, kb_cb, LV_EVENT_CANCEL, NULL);
    wrap_label(col, _("Letters, digits, spaces and . _ - ( ). Then the tick key."),
               aos_font_small, AOS_C_DIM);
}

/* ------------------------------------------------------------------------ */
/* Jobs: copy, delete, install, a piece per timer tick                        */
/* ------------------------------------------------------------------------ */

static void job_close_file(bool keep)
{
    job_t *j = &s_fm.job;
    if (j->in) {
        fclose(j->in);
        j->in = NULL;
    }
    if (j->out) {
        bool ok = fclose(j->out) == 0;
        j->out = NULL;
        if (keep && ok) {
            if (rename(j->part, j->final) != 0) {
                remove(j->part);
                j->failed = true;
                snprintf(j->why, sizeof(j->why), "%s", _("A finished file could not be named"));
            }
        } else {
            remove(j->part);
            if (keep && !ok) {
                j->failed = true;
                snprintf(j->why, sizeof(j->why), "%s", _("Writing failed: the card is full or was removed"));
            }
        }
    }
}

static void job_end(void)
{
    job_t *j = &s_fm.job;
    job_close_file(false);
    for (int i = j->depth - 1; i >= 0; i--) {
        if (j->stack[i].d) {
            closedir(j->stack[i].d);
        }
    }
    j->depth = 0;
    if (j->timer) {
        lv_timer_delete(j->timer);
        j->timer = NULL;
    }
    free(j->buf);
    j->buf = NULL;
    free(j->pairs);
    j->pairs = NULL;

    char msg[200];
    if (j->kind == JOB_INSTALL && !j->failed && !j->cancel) {
        if (j->face) {
            snprintf(msg, sizeof(msg), "%s", _("Installed on the card. Restart PocketOS to use it."));
        } else if (module_check(j->stack[0].dst) != MOD_OK) {
            remove(j->stack[0].dst);
            snprintf(msg, sizeof(msg), "%s", _("The copy did not pass the check, and was removed"));
        } else if (!module_load(j->module)) {
            snprintf(msg, sizeof(msg), "%s", _("Installed, but it did not load. See the log."));
        } else {
            aos_ui_request_menu();          /* its categories, a fresh launcher */
            snprintf(msg, sizeof(msg), "%s", _("Installed: it is in its category now"));
        }
    } else if (j->failed) {
        snprintf(msg, sizeof(msg), "%s", j->why);
    } else if (j->cancel) {
        snprintf(msg, sizeof(msg), _("Stopped. %d files done."), j->files);
    } else if (j->kind == JOB_DELETE) {
        snprintf(msg, sizeof(msg), "%s", _("Deleted"));
    } else if (j->skipped) {
        snprintf(msg, sizeof(msg), _("Done. %d items skipped (name or depth)."), j->skipped);
    } else {
        snprintf(msg, sizeof(msg), "%s", _("Done"));
    }
    aos_ui_toast(msg, 2200);
    if (j->kind == JOB_COPY && s_fm.clip_cut) {
        s_fm.clip[0] = '\0';
    }
    j->kind = JOB_NONE;
    show(V_DIR);
}

/* Opens the next file copy: src to dst (via dst.part). */
static bool job_open_copy(const char *src, const char *dst)
{
    job_t *j = &s_fm.job;
    struct stat st;
    if (stat(src, &st) != 0) {
        j->failed = true;
        snprintf(j->why, sizeof(j->why), "%s", _("A file could not be read"));
        return false;
    }
    if ((uint64_t)st.st_size + FM_SPACE_MARGIN > j->room) {
        j->failed = true;
        snprintf(j->why, sizeof(j->why), "%s", _("Not enough space on the card"));
        return false;
    }
    int n = snprintf(j->part, sizeof(j->part), "%s.part", dst);
    if (n <= 0 || (size_t)n >= sizeof(j->part)) {
        j->failed = true;
        snprintf(j->why, sizeof(j->why), "%s", _("That path is too long"));
        return false;
    }
    snprintf(j->final, sizeof(j->final), "%s", dst);
    j->in = fopen(src, "rb");
    j->out = j->in ? fopen(j->part, "wb") : NULL;
    if (!j->in || !j->out) {
        job_close_file(false);
        j->failed = true;
        snprintf(j->why, sizeof(j->why), "%s", _("A file could not be opened: is the card removed?"));
        return false;
    }
    return true;
}

/* One piece of the file in progress; false when it is finished. */
static bool job_copy_piece(void)
{
    job_t *j = &s_fm.job;
    size_t n = fread(j->buf, 1, FM_CHUNK, j->in);
    if (n > 0) {
        if (fwrite(j->buf, 1, n, j->out) != n) {
            job_close_file(false);
            j->failed = true;
            snprintf(j->why, sizeof(j->why), "%s", _("Writing failed: the card is full or was removed"));
            return false;
        }
        j->bytes += n;
        j->room = j->room > n ? j->room - n : 0;
        return true;
    }
    if (ferror(j->in)) {
        job_close_file(false);
        j->failed = true;
        snprintf(j->why, sizeof(j->why), "%s", _("Reading failed: was the card removed?"));
        return false;
    }
    job_close_file(true);
    if (!j->failed) {
        j->files++;
    }
    return false;
}

/* The tree walk shared by copy and delete: one step. */
static void job_walk_step(void)
{
    job_t *j = &s_fm.job;
    frame_t *f = &j->stack[j->depth - 1];
    struct dirent *e = readdir(f->d);
    if (!e) {
        closedir(f->d);
        f->d = NULL;
        if (j->kind == JOB_DELETE && rmdir(f->src) != 0) {
            j->failed = true;
            snprintf(j->why, sizeof(j->why), "%s", _("A folder could not be deleted"));
        }
        j->depth--;
        return;
    }
    if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) {
        return;
    }
    char src[FM_PATH_MAX], dst[FM_PATH_MAX];
    if (!path_join(src, sizeof(src), f->src, e->d_name)) {
        j->skipped++;
        return;
    }
    struct stat st;
    if (stat(src, &st) != 0) {
        j->skipped++;
        return;
    }
    if (j->kind == JOB_DELETE) {
        if (S_ISDIR(st.st_mode)) {
            if (j->depth >= FM_DEPTH_MAX) {
                j->failed = true;
                snprintf(j->why, sizeof(j->why), "%s", _("Folders nested too deep to delete here"));
                return;
            }
            frame_t *n = &j->stack[j->depth];
            n->d = opendir(src);
            if (!n->d) {
                j->failed = true;
                snprintf(j->why, sizeof(j->why), "%s", _("A folder could not be read"));
                return;
            }
            snprintf(n->src, sizeof(n->src), "%s", src);
            j->depth++;
        } else if (remove(src) != 0) {
            j->failed = true;
            snprintf(j->why, sizeof(j->why), "%s", _("A file could not be deleted"));
        } else {
            j->files++;
        }
        return;
    }
    /* copy: a name the card cannot hold, or too deep, is skipped and counted */
    if (!name_ok(e->d_name) || !path_join(dst, sizeof(dst), f->dst, e->d_name)) {
        j->skipped++;
        return;
    }
    if (S_ISDIR(st.st_mode)) {
        if (j->depth >= FM_DEPTH_MAX || mkdir(dst, 0775) != 0) {
            j->skipped++;
            return;
        }
        frame_t *n = &j->stack[j->depth];
        n->d = opendir(src);
        if (!n->d) {
            j->skipped++;
            return;
        }
        snprintf(n->src, sizeof(n->src), "%s", src);
        snprintf(n->dst, sizeof(n->dst), "%s", dst);
        j->depth++;
        return;
    }
    job_open_copy(src, dst);
}

static void job_timer_cb(lv_timer_t *t)
{
    (void)t;
    job_t *j = &s_fm.job;
    uint64_t t0 = aos_hal_uptime_ms();
    while (!j->failed && !j->cancel && aos_hal_uptime_ms() - t0 < FM_TICK_BUDGET_MS) {
        if (j->in) {
            job_copy_piece();
            continue;
        }
        if (j->kind == JOB_INSTALL) {
            if (j->next_pair >= j->npairs) {
                break;
            }
            int k = j->next_pair++;
            job_open_copy(j->pairs[k][0], j->pairs[k][1]);
            continue;
        }
        if (j->depth == 0) {
            break;
        }
        job_walk_step();
    }
    if (j->failed || j->cancel ||
        (!j->in && (j->kind == JOB_INSTALL ? j->next_pair >= j->npairs : j->depth == 0))) {
        job_end();
        return;
    }
    if (j->label) {
        char sz[24], line[64];
        human_size(j->bytes, sz, sizeof(sz));
        snprintf(line, sizeof(line), _("%d files, %s"), j->files, sz);
        lv_label_set_text(j->label, line);
    }
}

static void job_cancel_cb(lv_event_t *e)
{
    (void)e;
    s_fm.job.cancel = true;
}

static void build_job(lv_obj_t *col)
{
    job_t *j = &s_fm.job;
    header(col, j->kind == JOB_DELETE ? _("Deleting") : j->kind == JOB_INSTALL ? _("Installing")
                                                                              : _("Copying"),
           false);
    j->label = aos_label(col, "", aos_font_body, AOS_C_TEXT);
    wrap_label(col, _("Keep the card in until it is done."), aos_font_small, AOS_C_DIM);
    action(col, _("Cancel"), AOS_C_RED, job_cancel_cb, NULL, NULL);
}

static bool job_start(job_kind_t kind)
{
    job_t *j = &s_fm.job;
    memset(j, 0, sizeof(*j));
    j->kind = kind;
    j->buf = malloc(FM_CHUNK);
    if (!j->buf) {
        aos_ui_toast(_("Not enough memory"), 1600);
        j->kind = JOB_NONE;
        return false;
    }
    uint64_t total = 0, free_b = 0;
    j->room = aos_hal_sd_usage(&total, &free_b) ? free_b : 0;
    return true;
}

static void job_run(void)
{
    show(V_JOB);
    s_fm.job.timer = lv_timer_create(job_timer_cb, 10, NULL);
}

/* ------------------------------------------------------------------------ */
/* Actions                                                                   */
/* ------------------------------------------------------------------------ */

static void act_open_cb(lv_event_t *e)
{
    (void)e;
    aos_hal_activity();
    show(file_type(s_fm.sel) == FT_IMAGE ? V_IMAGE : V_TEXT);
}

static void set_clip(bool cut)
{
    snprintf(s_fm.clip, sizeof(s_fm.clip), "%s", s_fm.sel);
    s_fm.clip_cut = cut;
    s_fm.clip_dir = s_fm.sel_dir;
    aos_ui_toast(cut ? _("Now open a folder and tap Paste to move it there")
                     : _("Now open a folder and tap Paste to copy it there"), 2200);
    show(V_DIR);                        /* back to the folder it is in */
}

static void act_copy_cb(lv_event_t *e)
{
    (void)e;
    aos_hal_activity();
    set_clip(false);
}

static void act_move_cb(lv_event_t *e)
{
    (void)e;
    aos_hal_activity();
    set_clip(true);
}

static void act_rename_cb(lv_event_t *e)
{
    (void)e;
    aos_hal_activity();
    s_fm.input = INPUT_RENAME;
    show(V_INPUT);
}

static void act_delete_cb(lv_event_t *e)
{
    (void)e;
    aos_hal_activity();
    s_fm.confirm = CONFIRM_DELETE;
    show(V_CONFIRM);
}

static void paste_cb(lv_event_t *e)
{
    (void)e;
    aos_hal_activity();
    if (!s_fm.clip[0]) {
        return;
    }
    const char *why = protect_reason(s_fm.dir);
    if (why) {
        aos_ui_toast(why, 2000);
        return;
    }
    struct stat st;
    if (stat(s_fm.clip, &st) != 0) {
        aos_ui_toast(_("What was copied is gone"), 1600);
        s_fm.clip[0] = '\0';
        show(V_DIR);
        return;
    }
    /* never into itself */
    size_t cl = strlen(s_fm.clip);
    if (strncmp(s_fm.dir, s_fm.clip, cl) == 0 && (s_fm.dir[cl] == '\0' || s_fm.dir[cl] == '/')) {
        aos_ui_toast(_("A folder cannot go inside itself"), 1800);
        return;
    }
    char dst[FM_PATH_MAX];
    if (!free_name(dst, sizeof(dst), s_fm.dir, base_name(s_fm.clip))) {
        aos_ui_toast(_("No free name for it here"), 1600);
        return;
    }
    if (s_fm.clip_cut) {
        /* a move is on the card, from a folder that may change: a rename */
        if (protect_reason(s_fm.clip)) {
            aos_ui_toast(protect_reason(s_fm.clip), 2000);
            return;
        }
        if (rename(s_fm.clip, dst) != 0) {
            aos_ui_toast(_("It could not be moved. Is the card removed?"), 2000);
            return;
        }
        s_fm.clip[0] = '\0';
        aos_ui_toast(_("Moved"), 1200);
        show(V_DIR);
        return;
    }
    if (!job_start(JOB_COPY)) {
        return;
    }
    job_t *j = &s_fm.job;
    if (S_ISDIR(st.st_mode)) {
        if (mkdir(dst, 0775) != 0) {
            aos_ui_toast(_("The folder could not be made. Is the card full or removed?"), 2200);
            free(j->buf);
            j->buf = NULL;
            j->kind = JOB_NONE;
            return;
        }
        j->stack[0].d = opendir(s_fm.clip);
        snprintf(j->stack[0].src, sizeof(j->stack[0].src), "%s", s_fm.clip);
        snprintf(j->stack[0].dst, sizeof(j->stack[0].dst), "%s", dst);
        j->depth = j->stack[0].d ? 1 : 0;
    } else {
        job_open_copy(s_fm.clip, dst);
    }
    job_run();
}

static void confirm_yes_cb(lv_event_t *e);

static void confirm_no_cb(lv_event_t *e)
{
    (void)e;
    aos_hal_activity();
    show(s_fm.confirm == CONFIRM_REMOVE_PKG ? V_PKG : V_FILE);
}

static void build_confirm(lv_obj_t *col)
{
    char line[FM_NAME_MAX + 160];
    const char *name = base_name(s_fm.sel);
    switch (s_fm.confirm) {
    case CONFIRM_DELETE:
        header(col, _("Delete?"), false);
        snprintf(line, sizeof(line),
                 s_fm.sel_dir ? _("The folder %s and everything in it will be deleted. This cannot be undone.")
                              : _("%s will be deleted. This cannot be undone."), name);
        break;
    case CONFIRM_REMOVE_PKG:
        header(col, _("Remove?"), false);
        snprintf(line, sizeof(line),
                 _("%s will be removed from the card, with its portal page and its English. "
                   "Its saved data stays in data/."), name);
        break;
    default:
        header(col, _("Install?"), false);
        snprintf(line, sizeof(line),
                 _("%s was built for this firmware. That is a compatibility check, not a "
                   "security one: install only modules from people you trust."), name);
        break;
    }
    wrap_label(col, line, aos_font_body, AOS_C_TEXT);
    action(col, s_fm.confirm == CONFIRM_INSTALL ? _("Install")
                : s_fm.confirm == CONFIRM_REMOVE_PKG ? _("Remove") : _("Delete"),
           s_fm.confirm == CONFIRM_INSTALL ? AOS_C_GREEN : AOS_C_RED, confirm_yes_cb, NULL, NULL);
    action(col, _("Cancel"), AOS_C_CARD2, confirm_no_cb, NULL, NULL);
}

/* ---- Installing a module ---- */

static bool module_file_name_ok(const char *n)
{
    size_t len = strlen(n);
    if (len < 4 || len > 31 || strcasecmp(n + len - 3, ".so") != 0) {
        return false;
    }
    for (size_t i = 0; i < len - 3; i++) {
        if (!(islower((unsigned char)n[i]) || isdigit((unsigned char)n[i]) || n[i] == '_')) {
            return false;
        }
    }
    return true;
}

static void act_install_cb(lv_event_t *e)
{
    (void)e;
    aos_hal_activity();
    const char *name = base_name(s_fm.sel);
    if (!module_file_name_ok(name)) {
        aos_ui_toast(_("A module's name is lower-case letters, digits and _, ending .so"), 2400);
        return;
    }
    mod_check_t r = module_check(s_fm.sel);
    if (r != MOD_OK) {
        aos_ui_toast(module_check_text(r), 2600);
        return;
    }
    s_fm.confirm = CONFIRM_INSTALL;
    show(V_CONFIRM);
}

static void add_pair(job_t *j, const char *src, const char *dst)
{
    if (j->npairs < FM_PKG_FILES_MAX) {
        snprintf(j->pairs[j->npairs][0], FM_PATH_MAX, "%s", src);
        snprintf(j->pairs[j->npairs][1], FM_PATH_MAX, "%s", dst);
        j->npairs++;
    }
}

/* The module, its page (<name>.html beside it) and its English
 * (lang/en/<id>.lang beside it): docs/PACKAGES.md. */
static void install_start(void)
{
    const char *root = card_root();
    const char *name = base_name(s_fm.sel);
    if (!root) {
        aos_ui_toast(_("No card in the device"), 1600);
        return;
    }
    bool face = strncmp(name, "face_", 5) == 0;
    char dir[FM_PATH_MAX], dst[FM_PATH_MAX];
    snprintf(dir, sizeof(dir), "%s/%s", root, face ? "faces" : "apps");
    mkdir(dir, 0775);
    if (!path_join(dst, sizeof(dst), dir, name)) {
        aos_ui_toast(_("That path is too long"), 1600);
        return;
    }
    struct stat st;
    if (stat(dst, &st) == 0) {
        aos_ui_toast(_("Already installed. Remove the installed one first."), 2200);
        return;
    }
    if (!job_start(JOB_INSTALL)) {
        return;
    }
    job_t *j = &s_fm.job;
    j->pairs = calloc(FM_PKG_FILES_MAX, sizeof(*j->pairs));
    if (!j->pairs) {
        free(j->buf);
        j->buf = NULL;
        j->kind = JOB_NONE;
        aos_ui_toast(_("Not enough memory"), 1600);
        return;
    }
    j->face = face;
    /* the name was checked (module_file_name_ok): it fits */
    snprintf(j->module, sizeof(j->module), "%.*s", (int)sizeof(j->module) - 1, name);
    snprintf(j->stack[0].dst, sizeof(j->stack[0].dst), "%s", dst);   /* the module's place */
    add_pair(j, s_fm.sel, dst);

    char srcdir[FM_PATH_MAX], src[FM_PATH_MAX], page[FM_NAME_MAX];
    snprintf(srcdir, sizeof(srcdir), "%s", s_fm.sel);
    parent_of(srcdir);
    snprintf(page, sizeof(page), "%.*s.html", (int)(strlen(name) - 3), name);
    if (path_join(src, sizeof(src), srcdir, page) && stat(src, &st) == 0 &&
        path_join(dst, sizeof(dst), dir, page) && stat(dst, &st) != 0) {
        add_pair(j, src, dst);
    }
    char langsrc[FM_PATH_MAX], langdst[FM_PATH_MAX];
    if (path_join(langsrc, sizeof(langsrc), srcdir, "lang/en")) {
        DIR *d = opendir(langsrc);
        if (d) {
            snprintf(langdst, sizeof(langdst), "%s/lang", root);
            mkdir(langdst, 0775);
            snprintf(langdst, sizeof(langdst), "%s/lang/en", root);
            mkdir(langdst, 0775);
            struct dirent *e;
            while ((e = readdir(d))) {
                size_t l = strlen(e->d_name);
                if (l > 5 && strcmp(e->d_name + l - 5, ".lang") == 0 && name_ok(e->d_name) &&
                    path_join(src, sizeof(src), langsrc, e->d_name) &&
                    path_join(dst, sizeof(dst), langdst, e->d_name) && stat(dst, &st) != 0) {
                    add_pair(j, src, dst);
                }
            }
            closedir(d);
        }
    }
    job_run();
}

/* ---- Apps on the card ---- */

static void pkg_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    aos_hal_activity();
    if (!s_fm.entries || i < 0 || i >= s_fm.count) {
        return;
    }
    const char *root = card_root();
    if (!root) {
        return;
    }
    snprintf(s_fm.sel, sizeof(s_fm.sel), "%s/apps/%s", root, s_fm.entries[i].name);
    show(V_PKG);
}

static void build_pkgs(lv_obj_t *col)
{
    header(col, _("Card apps"), true);
    const char *root = card_root();
    char dir[FM_PATH_MAX];
    if (!root) {
        wrap_label(col, _("No card in the device"), aos_font_body, AOS_C_DIM);
        return;
    }
    snprintf(dir, sizeof(dir), "%s/apps", root);
    if (!read_dir(dir)) {
        wrap_label(col, _("There is no apps folder on this card."), aos_font_body, AOS_C_DIM);
        return;
    }
    int shown = 0;
    for (int i = 0; i < s_fm.count; i++) {
        const char *n = s_fm.entries[i].name;
        size_t l = strlen(n);
        if (s_fm.entries[i].dir || l < 4 || strcasecmp(n + l - 3, ".so") != 0) {
            continue;
        }
        char ids[4][40];
        int k = module_apps(n, ids, 4);
        const aos_app_t *a = k > 0 ? aos_ui_app_find(ids[0]) : NULL;
        lv_obj_t *c = tap_box(col, pkg_cb, (void *)(intptr_t)i);
        aos_label(c, a ? _(a->desc.name) : n, aos_font_body, AOS_C_TEXT);
        char line[80];
        if (k > 1) {
            snprintf(line, sizeof(line), _("%s, %d apps"), n, k);
        } else {
            snprintf(line, sizeof(line), "%s%s", n, a ? "" : _(", not loaded"));
        }
        aos_label(c, line, aos_font_small, AOS_C_DIM);
        aos_make_decorative(c);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        shown++;
    }
    if (!shown) {
        wrap_label(col, _("No modules on this card."), aos_font_body, AOS_C_DIM);
    }
}

static void pkg_remove_cb(lv_event_t *e)
{
    (void)e;
    aos_hal_activity();
    s_fm.confirm = CONFIRM_REMOVE_PKG;
    show(V_CONFIRM);
}

static void build_pkg(lv_obj_t *col)
{
    const char *file = base_name(s_fm.sel);
    header(col, file, true);
    lv_obj_t *c = card_box(col);
    struct stat st;
    char sz[24], line[96];
    if (stat(s_fm.sel, &st) == 0) {
        human_size((uint64_t)st.st_size, sz, sizeof(sz));
        aos_label(c, sz, aos_font_small, AOS_C_DIM);
    }
    mod_check_t r = module_check(s_fm.sel);
    wrap_label(c, module_check_text(r), aos_font_small, r == MOD_OK ? AOS_C_GREEN : AOS_C_ORANGE);
    char ids[8][40];
    int k = module_apps(file, ids, 8);
    const char *open = NULL;
    for (int i = 0; i < k; i++) {
        const aos_app_t *a = aos_ui_app_find(ids[i]);
        snprintf(line, sizeof(line), "%.48s  (%.39s)", a ? _(a->desc.name) : ids[i], ids[i]);
        wrap_label(c, line, aos_font_small, AOS_C_TEXT);
        if (a && a->running) {
            open = ids[i];
        }
    }
    action(col, _("Remove"), AOS_C_RED, pkg_remove_cb, NULL,
           open ? _("Open now: close it first, then remove it") : NULL);
}

static void remove_pkg(void)
{
    char file[FM_NAME_MAX];
    if (snprintf(file, sizeof(file), "%s", base_name(s_fm.sel)) >= (int)sizeof(file)) {
        return;                         /* not a name the list shows */
    }
    char ids[8][40];
    int k = module_apps(file, ids, 8);
    for (int i = 0; i < k; i++) {
        const aos_app_t *a = aos_ui_app_find(ids[i]);
        if (a && a->running) {
            aos_ui_toast(_("Open now: close it first, then remove it"), 2000);
            show(V_PKG);
            return;
        }
    }
    if (k > 0 && !module_unload(file)) {
        aos_ui_toast(_("It could not be unloaded; nothing was removed"), 2000);
        show(V_PKG);
        return;
    }
    if (remove(s_fm.sel) != 0) {
        aos_ui_toast(_("The file could not be deleted. Is the card removed?"), 2000);
        show(V_PKGS);
        return;
    }
    char other[FM_PATH_MAX];
    const char *root = card_root();
    snprintf(other, sizeof(other), "%.*s.html", (int)(strlen(s_fm.sel) - 3), s_fm.sel);
    remove(other);
    for (int i = 0; root && i < k; i++) {
        if (snprintf(other, sizeof(other), "%s/lang/en/%s.lang", root, ids[i])
            < (int)sizeof(other)) {
            remove(other);
        }
    }
    aos_ui_request_menu();
    aos_ui_toast(_("Removed"), 1400);
    show(V_PKGS);
}

static void confirm_yes_cb(lv_event_t *e)
{
    (void)e;
    aos_hal_activity();
    switch (s_fm.confirm) {
    case CONFIRM_DELETE: {
        const char *why = protect_reason(s_fm.sel);
        if (why) {
            aos_ui_toast(why, 2000);
            show(V_FILE);
            return;
        }
        if (s_fm.clip[0] && strncmp(s_fm.clip, s_fm.sel, strlen(s_fm.sel)) == 0) {
            s_fm.clip[0] = '\0';
        }
        if (!s_fm.sel_dir) {
            aos_ui_toast(remove(s_fm.sel) == 0 ? _("Deleted")
                                              : _("The file could not be deleted. Is the card removed?"),
                         1600);
            show(V_DIR);
            return;
        }
        if (!job_start(JOB_DELETE)) {
            return;
        }
        job_t *j = &s_fm.job;
        j->stack[0].d = opendir(s_fm.sel);
        snprintf(j->stack[0].src, sizeof(j->stack[0].src), "%s", s_fm.sel);
        j->depth = j->stack[0].d ? 1 : 0;
        if (!j->depth) {
            j->failed = true;
            snprintf(j->why, sizeof(j->why), "%s", _("A folder could not be read"));
        }
        job_run();
        return;
    }
    case CONFIRM_REMOVE_PKG:
        remove_pkg();
        return;
    default:
        install_start();
        return;
    }
}

/* ------------------------------------------------------------------------ */
/* Views                                                                     */
/* ------------------------------------------------------------------------ */

/* Views change after the event that asked for them: most are asked for by a
 * button that the new view deletes. */
static void show_async(void *unused)
{
    (void)unused;
    if (!s_fm.root || !s_fm.show_pending) {
        return;
    }
    s_fm.show_pending = false;
    show_now(s_fm.next);
}

static void show(view_t v)
{
    s_fm.next = v;
    if (!s_fm.show_pending) {
        s_fm.show_pending = true;
        lv_async_call(show_async, NULL);
    }
}

static void show_now(view_t v)
{
    if (s_fm.list_timer) {
        lv_timer_delete(s_fm.list_timer);
        s_fm.list_timer = NULL;
    }
    s_fm.list = NULL;
    s_fm.ta = NULL;
    s_fm.job.label = NULL;
    lv_obj_clean(s_fm.root);
    free(s_fm.canvas_buf);
    s_fm.canvas_buf = NULL;
    s_fm.view = v;
    lv_obj_t *col = column(s_fm.root);
    switch (v) {
    case V_HOME:    build_home(col);    break;
    case V_DIR:     build_dir(col);     break;
    case V_FILE:    build_file(col);    break;
    case V_IMAGE:   build_image(col);   break;
    case V_TEXT:    build_text(col);    break;
    case V_INPUT:   build_input(col);   break;
    case V_CONFIRM: build_confirm(col); break;
    case V_JOB:     build_job(col);     break;
    case V_PKGS:    build_pkgs(col);    break;
    case V_PKG:     build_pkg(col);     break;
    }
}

/* Back: up one level. false on the home, which closes the app. */
static bool go_back(void)
{
    switch (s_fm.view) {
    case V_HOME:
        return false;
    case V_JOB:
        s_fm.job.cancel = true;         /* the timer ends it */
        return true;
    case V_DIR: {
        const char *rel = NULL;
        path_root(s_fm.dir, &rel);
        if (!rel || !rel[0]) {
            show(V_HOME);
        } else {
            parent_of(s_fm.dir);
            show(V_DIR);
        }
        return true;
    }
    case V_FILE:
        show(V_DIR);                    /* the folder it was opened from */
        return true;
    case V_IMAGE:
    case V_TEXT:
        show(V_FILE);
        return true;
    case V_INPUT:
        show(s_fm.input == INPUT_RENAME ? V_FILE : V_DIR);
        return true;
    case V_CONFIRM:
        show(s_fm.confirm == CONFIRM_REMOVE_PKG ? V_PKG : V_FILE);
        return true;
    case V_PKG:
        show(V_PKGS);
        return true;
    case V_PKGS:
        show(V_HOME);
        return true;
    }
    return false;
}

static void close_async(void *unused)
{
    (void)unused;
    aos_ui_back();
}

static void root_cancel_cb(lv_event_t *e)
{
    (void)e;
    if (!go_back()) {
        lv_async_call(close_async, NULL);   /* not from inside the event */
    }
}

/* A long press on a row opens its sheet: for a folder, the way to rename,
 * copy, move or delete it; a plain tap goes into it. */
static void row_long_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    aos_hal_activity();
    if (!s_fm.entries || i < 0 || i >= s_fm.count) {
        return;
    }
    char full[FM_PATH_MAX];
    if (!path_join(full, sizeof(full), s_fm.dir, s_fm.entries[i].name)) {
        return;
    }
    snprintf(s_fm.sel, sizeof(s_fm.sel), "%s", full);
    s_fm.sel_dir = s_fm.entries[i].dir;
    show(V_FILE);
}

static void *create(aos_app_t *self, lv_obj_t *root)
{
    (void)self;
    memset(&s_fm, 0, sizeof(s_fm));
    s_fm.root = aos_page(root);
    lv_obj_add_event_cb(s_fm.root, root_cancel_cb, LV_EVENT_CANCEL, NULL);
    s_fm.was_card = card_root() != NULL;
#ifdef AOS_SIM
    mkdir(FM_INTERNAL_ROOT, 0755);
#endif
    show_now(V_HOME);
    return &s_fm;
}

static void destroy(aos_app_t *self, void *inst)
{
    (void)self;
    (void)inst;
    if (s_fm.job.kind != JOB_NONE) {
        s_fm.job.cancel = true;
        job_close_file(false);
        for (int i = s_fm.job.depth - 1; i >= 0; i--) {
            if (s_fm.job.stack[i].d) {
                closedir(s_fm.job.stack[i].d);
            }
        }
        if (s_fm.job.timer) {
            lv_timer_delete(s_fm.job.timer);
        }
        free(s_fm.job.buf);
        free(s_fm.job.pairs);
    }
    free_list();
    free(s_fm.canvas_buf);
    memset(&s_fm, 0, sizeof(s_fm));
}

static bool back(aos_app_t *self, void *inst)
{
    (void)self;
    (void)inst;
    return go_back();
}

/* The card coming or going while the app is open: back to the home, and a
 * job in progress fails by itself on its next read or write. */
static void tick(aos_app_t *self, void *inst)
{
    (void)self;
    (void)inst;
    bool card = card_root() != NULL;
    if (card == s_fm.was_card) {
        return;
    }
    s_fm.was_card = card;
    if (s_fm.job.kind != JOB_NONE) {
        return;
    }
    if (!card && (s_fm.view == V_HOME || path_root(s_fm.dir, NULL) != ROOT_INTERNAL ||
                  s_fm.view == V_PKGS || s_fm.view == V_PKG)) {
        aos_ui_toast(_("The card was removed"), 1600);
        s_fm.clip[0] = '\0';
        show(V_HOME);
    } else if (s_fm.view == V_HOME) {
        show(V_HOME);
    }
}

void aos_shell_files_app_get(aos_app_t *app)
{
    *app = (aos_app_t){
        .desc = {
            .id       = "aos.files",
            .name     = "Files",
            .icon     = LV_SYMBOL_DIRECTORY,
            .color_a  = 0x40C8E0,
            .color_b  = 0x0A84FF,
            .order    = 10,
        },
        .create  = create,
        .destroy = destroy,
        .back    = back,
        .tick    = tick,
    };
}
