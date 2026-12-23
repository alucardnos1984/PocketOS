/* aos_shell_packages.c - PocketOS personalization packages on the microSD
 * (Beta 1.1, docs/PACKAGES.md).
 *
 * A package is a folder <card>/pocketos/packages/<id>/ holding package.txt,
 * its declarative description, and the files it names. Nothing in it is
 * code: a package can only point at pictures and fonts that the firmware's
 * own decoders read, under the limits below. Four types:
 *
 *   wallpaper   one picture, for the lock or the home screen;
 *   theme       a set of choices applied together: the clock's colour, the
 *               12/24-hour clock, the two wallpapers, a font package, an
 *               animation package and a lock screen design;
 *   font        an LVGL binary font (.bin or .fnt) for Minimal's clock;
 *   animation   2 to 12 pictures shown in turn behind Minimal's clock, only
 *               while the screen is lit: never dimmed (always on).
 *
 * Every package is checked before it is offered and again when it is used:
 * package.txt itself (size, lines, keys, format version), the names it
 * gives (no paths: a file name cannot leave the package's folder), the
 * files' sizes, and at use the decoded pictures' dimensions and memory.
 * A package that fails is listed with the reason and cannot be applied. A
 * choice that fails later (no card, a damaged file) falls back to Minimal's
 * own font, no animation and a black wallpaper, and stays saved, so it
 * comes back with the card. Nothing on the card is needed to start, and
 * nothing here writes to the card.
 *
 * Firmware-internal: every name is aos_shell_ or static, so the table lent
 * to modules and the compatibility identifier do not change. */

#include "aos_shell.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "aos_hal.h"
#include "aos_i18n.h"
#include "aos_theme.h"
#include "aos_watchface.h"
#include "lvgl.h"
#include "src/misc/cache/instance/lv_image_cache.h"   /* lv_image_cache_drop() */

#define PKG_DIR_REL         "pocketos/packages"
#define PKG_TXT_MAX         4096        /* package.txt, bytes */
#define PKG_LINE_MAX        160
#define PKG_KEYS_MAX        32
#define PKG_FORMAT          1           /* the newest this firmware reads */
#define PKG_PICTURE_MAX     (1024 * 1024)
#define PKG_FONT_MAX        (192 * 1024)
#define PKG_FONT_LINE_MIN   16
#define PKG_FONT_LINE_MAX   200
#define PKG_FRAME_FILE_MAX  (256 * 1024)
#define PKG_FRAME_W_MAX     240
#define PKG_FRAME_H_MAX     240
#define PKG_ANIM_BYTES_MAX  (512 * 1024)
#define PKG_FPS_MAX         12
#define PKG_FPS_DEFAULT     6
#define SENTINEL            0xF81Fu     /* RGB565 magenta: "nothing drawn here" */

#define PREF_FONT   "pkg_font"
#define PREF_ANIM   "pkg_anim"
#define PREF_THEME  "pkg_theme"

static uint32_t s_generation = 1;

/* --------------------------------------------------------------------------
 * Names
 * -------------------------------------------------------------------------- */

bool aos_shell_pkg_id_ok(const char *id)
{
    if (!id || !id[0] || id[0] == '-' || id[0] == '_') {
        return false;
    }
    size_t n = strnlen(id, AOS_SHELL_PKG_ID);
    if (n >= AOS_SHELL_PKG_ID) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        char c = id[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) {
            return false;
        }
    }
    return true;
}

/* A file inside the package: a name only, no folder, a known extension. */
static bool file_name_ok(const char *name, const char *const *ext)
{
    if (!name || !name[0] || name[0] == '.') {
        return false;
    }
    size_t n = strnlen(name, AOS_SHELL_WP_NAME);
    if (n >= AOS_SHELL_WP_NAME) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)name[i];
        if (!(isalnum(c) || c == ' ' || c == '.' || c == '_' || c == '-')) {
            return false;
        }
    }
    const char *dot = strrchr(name, '.');
    for (int i = 0; dot && ext[i]; i++) {
        if (strcasecmp(dot, ext[i]) == 0) {
            return true;
        }
    }
    return false;
}

static const char *const PICTURE_EXT[] = { ".png", ".jpg", ".jpeg", ".bmp", NULL };
static const char *const FONT_EXT[] = { ".bin", ".fnt", NULL };

/* Text a person reads: no control characters, under max bytes. */
static bool text_ok(const char *s, size_t max)
{
    size_t n = strnlen(s, max);
    if (n == 0 || n >= max) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20 || c == 0x7F) {
            return false;
        }
    }
    return true;
}

static bool version_ok(const char *s)
{
    size_t n = strnlen(s, sizeof(((aos_shell_pkg_t *)0)->version));
    if (n == 0 || n >= sizeof(((aos_shell_pkg_t *)0)->version)) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (!(isalnum(c) || c == '.' || c == '-' || c == '+')) {
            return false;
        }
    }
    return true;
}

static bool design_ok(const char *s)
{
    size_t n = strnlen(s, 24);
    if (n == 0 || n >= 24) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (!(isalnum(c) || c == '.' || c == '_' || c == '-')) {
            return false;
        }
    }
    return true;
}

/* --------------------------------------------------------------------------
 * Where things are
 * -------------------------------------------------------------------------- */

static bool pkg_root(char *out, size_t len)
{
    const char *root = aos_hal_path_sd_root();
    if (!root) {
        return false;
    }
    return snprintf(out, len, "%s/" PKG_DIR_REL, root) < (int)len;
}

bool aos_shell_pkg_file_path(const char *id, const char *file, char *out, size_t len)
{
    char dir[200];
    if (!aos_shell_pkg_id_ok(id) || !file || !file[0] || strchr(file, '/') ||
        strchr(file, '\\') || !pkg_root(dir, sizeof(dir))) {
        return false;
    }
    return snprintf(out, len, "%s/%s/%s", dir, id, file) < (int)len;
}

/* The file exists, is a regular file, and its size is within 1..max. */
static bool file_size_ok(const char *id, const char *file, long max,
                         char *why, size_t why_len)
{
    char path[288];
    struct stat st;
    if (!aos_shell_pkg_file_path(id, file, path, sizeof(path)) ||
        stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
        snprintf(why, why_len, _("%s is missing"), file);
        return false;
    }
    if (st.st_size <= 0 || st.st_size > max) {
        snprintf(why, why_len, _("%s is over %ld KB"), file, max / 1024);
        return false;
    }
    return true;
}

/* A picture's header only (no decode): its size within max_w x max_h. */
static bool picture_ok(const char *id, const char *file, int32_t max_w, int32_t max_h,
                       uint32_t *w, uint32_t *h, char *why, size_t why_len)
{
    char path[288], lv_path[300];
    if (!aos_shell_pkg_file_path(id, file, path, sizeof(path)) ||
        snprintf(lv_path, sizeof(lv_path), "A:%s", path) >= (int)sizeof(lv_path)) {
        snprintf(why, why_len, _("%s is missing"), file);
        return false;
    }
    lv_image_header_t hd = { 0 };
    if (lv_image_decoder_get_info(lv_path, &hd) != LV_RESULT_OK || !hd.w || !hd.h) {
        snprintf(why, why_len, _("%s is not a valid picture"), file);
        return false;
    }
    if ((int32_t)hd.w > max_w || (int32_t)hd.h > max_h) {
        snprintf(why, why_len, _("%s is larger than %dx%d"), file, (int)max_w, (int)max_h);
        return false;
    }
    if (w) *w = hd.w;
    if (h) *h = hd.h;
    return true;
}

/* LVGL's binary font starts with its "head" section. */
static bool font_header_ok(const char *id, const char *file)
{
    char path[288];
    unsigned char hdr[8] = { 0 };
    if (!aos_shell_pkg_file_path(id, file, path, sizeof(path))) {
        return false;
    }
    FILE *f = fopen(path, "rb");
    size_t got = f ? fread(hdr, 1, sizeof(hdr), f) : 0;
    if (f) {
        fclose(f);
    }
    return got == sizeof(hdr) && memcmp(hdr + 4, "head", 4) == 0;
}

/* --------------------------------------------------------------------------
 * package.txt
 * -------------------------------------------------------------------------- */

const char *aos_shell_pkg_type_name(aos_shell_pkg_type_t t)
{
    switch (t) {
    case AOS_SHELL_PKG_WALLPAPER: return _("Wallpaper");
    case AOS_SHELL_PKG_THEME:     return _("Theme");
    case AOS_SHELL_PKG_FONT:      return _("Clock font");
    case AOS_SHELL_PKG_ANIMATION: return _("Animated background");
    default:                      return _("Unknown type");
    }
}

static aos_shell_pkg_type_t type_of(const char *s)
{
    if (strcmp(s, "wallpaper") == 0) return AOS_SHELL_PKG_WALLPAPER;
    if (strcmp(s, "theme") == 0)     return AOS_SHELL_PKG_THEME;
    if (strcmp(s, "font") == 0)      return AOS_SHELL_PKG_FONT;
    if (strcmp(s, "animation") == 0) return AOS_SHELL_PKG_ANIMATION;
    return AOS_SHELL_PKG_OTHER;
}

static bool parse_color(const char *s, uint32_t *rgb)
{
    if (*s == '#') {
        s++;
    }
    if (strlen(s) != 6) {
        return false;
    }
    uint32_t v = 0;
    for (int i = 0; i < 6; i++) {
        char c = s[i];
        int d = (c >= '0' && c <= '9') ? c - '0'
              : (c >= 'a' && c <= 'f') ? c - 'a' + 10
              : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
        if (d < 0) {
            return false;
        }
        v = (v << 4) | (uint32_t)d;
    }
    *rgb = v;
    return true;
}

static int parse_bool(const char *s)
{
    if (!strcasecmp(s, "yes") || !strcasecmp(s, "on") || !strcmp(s, "1") ||
        !strcasecmp(s, "true")) {
        return 1;
    }
    if (!strcasecmp(s, "no") || !strcasecmp(s, "off") || !strcmp(s, "0") ||
        !strcasecmp(s, "false")) {
        return 0;
    }
    return -1;
}

static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r')) {
        s[--n] = '\0';
    }
    return s;
}

/* Copies value into dst (size dst_len); false when it does not fit. */
static bool take(char *dst, size_t dst_len, const char *value)
{
    return snprintf(dst, dst_len, "%s", value) < (int)dst_len;
}

#define FAIL(...) do { snprintf(p->why, sizeof(p->why), __VA_ARGS__); return false; } while (0)

/* One line, already trimmed: key=value. */
static bool parse_line(aos_shell_pkg_t *p, char *line, char seen[][24], int *nseen,
                       char *type_s, size_t type_len, char *format_s, size_t format_len)
{
    char *eq = strchr(line, '=');
    if (!eq) {
        FAIL(_("a line has no '=': %.24s"), line);
    }
    *eq = '\0';
    char *key = trim(line);
    char *val = trim(eq + 1);
    size_t kl = strlen(key);
    if (kl == 0 || kl >= 24) {
        FAIL("%s", _("a key is empty or too long"));
    }
    for (size_t i = 0; i < kl; i++) {
        if (!((key[i] >= 'a' && key[i] <= 'z') || (key[i] >= '0' && key[i] <= '9') ||
              key[i] == '_')) {
            FAIL(_("not a key: %.24s"), key);
        }
    }
    for (int i = 0; i < *nseen; i++) {
        if (strcmp(seen[i], key) == 0) {
            FAIL(_("%s= appears twice"), key);
        }
    }
    if (*nseen >= PKG_KEYS_MAX) {
        FAIL("%s", _("too many keys"));
    }
    snprintf(seen[(*nseen)++], 24, "%s", key);

    bool fits = true;
    if (!strcmp(key, "format"))              fits = take(format_s, format_len, val);
    else if (!strcmp(key, "type"))           fits = take(type_s, type_len, val);
    else if (!strcmp(key, "id"))             fits = take(p->id, sizeof(p->id), val);
    else if (!strcmp(key, "name"))           fits = take(p->name, sizeof(p->name), val);
    else if (!strcmp(key, "version"))        fits = take(p->version, sizeof(p->version), val);
    else if (!strcmp(key, "author"))         fits = take(p->author, sizeof(p->author), val);
    else if (!strcmp(key, "description"))    fits = take(p->description, sizeof(p->description), val);
    else if (!strcmp(key, "file"))           fits = take(p->file, sizeof(p->file), val);
    else if (!strcmp(key, "wallpaper_lock")) fits = take(p->wp_lock, sizeof(p->wp_lock), val);
    else if (!strcmp(key, "wallpaper_home")) fits = take(p->wp_home, sizeof(p->wp_home), val);
    else if (!strcmp(key, "font"))           fits = take(p->font, sizeof(p->font), val);
    else if (!strcmp(key, "animation"))      fits = take(p->animation, sizeof(p->animation), val);
    else if (!strcmp(key, "design"))         fits = take(p->design, sizeof(p->design), val);
    else if (!strcmp(key, "clock_color")) {
        if (!parse_color(val, &p->color)) {
            FAIL("%s", _("clock_color= is not a colour like #FF9F0A"));
        }
        p->has_color = true;
    } else if (!strcmp(key, "clock24")) {
        p->clock24 = parse_bool(val);
        if (p->clock24 < 0) {
            FAIL("%s", _("clock24= is not yes or no"));
        }
    } else if (!strcmp(key, "fps")) {
        char *end = NULL;
        long v = strtol(val, &end, 10);
        if (!end || *end || v < 1 || v > PKG_FPS_MAX) {
            FAIL(_("fps= must be 1 to %d"), PKG_FPS_MAX);
        }
        p->fps = (int)v;
    } else if (!strcmp(key, "frames")) {
        /* a comma-separated list of pictures, shown in that order */
        char *save = NULL;
        for (char *tok = strtok_r(val, ",", &save); tok; tok = strtok_r(NULL, ",", &save)) {
            tok = trim(tok);
            if (p->frames >= AOS_SHELL_PKG_FRAMES_MAX) {
                FAIL(_("more than %d frames"), AOS_SHELL_PKG_FRAMES_MAX);
            }
            if (!take(p->frame[p->frames], sizeof(p->frame[0]), tok)) {
                FAIL("%s", _("a frame's name is too long"));
            }
            p->frames++;
        }
    }
    /* any other key is for a later format: ignored, so packages can grow */
    if (!fits) {
        FAIL(_("%s= is too long"), key);
    }
    return true;
}

static bool validate(aos_shell_pkg_t *p, const char *dir_id)
{
    if (strcmp(p->id, dir_id) != 0) {
        FAIL("%s", _("id= is not the folder's name"));
    }
    if (!text_ok(p->name, sizeof(p->name))) {
        FAIL("%s", _("name= is missing"));
    }
    if (!version_ok(p->version)) {
        FAIL("%s", _("version= is missing or not like 1.0.0"));
    }
    if (p->author[0] && !text_ok(p->author, sizeof(p->author))) {
        FAIL("%s", _("author= is not valid"));
    }
    if (p->description[0] && !text_ok(p->description, sizeof(p->description))) {
        FAIL("%s", _("description= is not valid"));
    }
    switch (p->type) {
    case AOS_SHELL_PKG_WALLPAPER:
        if (!file_name_ok(p->file, PICTURE_EXT)) {
            FAIL("%s", _("file= must name a PNG, JPG or BMP in the package"));
        }
        return file_size_ok(p->id, p->file, PKG_PICTURE_MAX, p->why, sizeof(p->why)) &&
               picture_ok(p->id, p->file, AOS_SCREEN_W, AOS_SCREEN_H, NULL, NULL,
                          p->why, sizeof(p->why));
    case AOS_SHELL_PKG_FONT:
        if (!file_name_ok(p->file, FONT_EXT)) {
            FAIL("%s", _("file= must name an LVGL binary font (.bin or .fnt) in the package"));
        }
        if (!file_size_ok(p->id, p->file, PKG_FONT_MAX, p->why, sizeof(p->why))) {
            return false;
        }
        if (!font_header_ok(p->id, p->file)) {
            FAIL(_("%s is not an LVGL binary font"), p->file);
        }
        return true;
    case AOS_SHELL_PKG_ANIMATION:
        if (p->frames < 2) {
            FAIL("%s", _("frames= needs at least 2 pictures"));
        }
        uint32_t w0 = 0, h0 = 0;
        for (int i = 0; i < p->frames; i++) {
            uint32_t w = 0, h = 0;
            if (!file_name_ok(p->frame[i], PICTURE_EXT)) {
                FAIL(_("frame %d is not a PNG, JPG or BMP name"), i + 1);
            }
            if (!file_size_ok(p->id, p->frame[i], PKG_FRAME_FILE_MAX, p->why, sizeof(p->why)) ||
                !picture_ok(p->id, p->frame[i], PKG_FRAME_W_MAX, PKG_FRAME_H_MAX, &w, &h,
                            p->why, sizeof(p->why))) {
                return false;
            }
            if (i == 0) {
                w0 = w;
                h0 = h;
            } else if (w != w0 || h != h0) {
                FAIL(_("frame %d is not the size of the first"), i + 1);
            }
        }
        if ((size_t)w0 * h0 * 2u * (size_t)p->frames > PKG_ANIM_BYTES_MAX) {
            FAIL(_("over %d KB decoded"), PKG_ANIM_BYTES_MAX / 1024);
        }
        if (p->fps == 0) {
            p->fps = PKG_FPS_DEFAULT;
        }
        return true;
    case AOS_SHELL_PKG_THEME: {
        bool any = p->has_color || p->clock24 >= 0;
        const char *wp[2] = { p->wp_lock, p->wp_home };
        for (int i = 0; i < 2; i++) {
            if (!wp[i][0]) {
                continue;
            }
            any = true;
            if (!file_name_ok(wp[i], PICTURE_EXT)) {
                FAIL("%s", _("a theme's wallpaper must be a PNG, JPG or BMP in the package"));
            }
            if (!file_size_ok(p->id, wp[i], PKG_PICTURE_MAX, p->why, sizeof(p->why)) ||
                !picture_ok(p->id, wp[i], AOS_SCREEN_W, AOS_SCREEN_H, NULL, NULL,
                            p->why, sizeof(p->why))) {
                return false;
            }
        }
        if (p->font[0]) {
            any = true;
            if (!aos_shell_pkg_id_ok(p->font)) {
                FAIL("%s", _("font= must be a font package's id"));
            }
        }
        if (p->animation[0]) {
            any = true;
            if (!aos_shell_pkg_id_ok(p->animation)) {
                FAIL("%s", _("animation= must be an animation package's id"));
            }
        }
        if (p->design[0]) {
            any = true;
            if (!design_ok(p->design)) {
                FAIL("%s", _("design= is not a lock screen design's id"));
            }
        }
        if (!any) {
            FAIL("%s", _("the theme sets nothing"));
        }
        return true;
    }
    default:
        FAIL("%s", _("a type this version of PocketOS does not know"));
    }
}

bool aos_shell_pkg_read(const char *id, aos_shell_pkg_t *p)
{
    memset(p, 0, sizeof(*p));
    p->clock24 = -1;
    p->type = AOS_SHELL_PKG_OTHER;
    snprintf(p->id, sizeof(p->id), "%s", id ? id : "");
    if (!aos_shell_pkg_id_ok(id)) {
        FAIL("%s", _("the folder's name is not a package id"));
    }
    char path[288];
    if (!aos_shell_pkg_file_path(id, "package.txt", path, sizeof(path))) {
        FAIL("%s", _("no card"));
    }
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
        FAIL("%s", _("package.txt is missing"));
    }
    if (st.st_size <= 0 || st.st_size > PKG_TXT_MAX) {
        FAIL(_("package.txt is over %d bytes"), PKG_TXT_MAX);
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        FAIL("%s", _("package.txt cannot be read"));
    }
    char *buf = malloc(PKG_TXT_MAX + 1);
    if (!buf) {
        fclose(f);
        FAIL("%s", _("not enough memory"));
    }
    size_t n = fread(buf, 1, PKG_TXT_MAX, f);
    fclose(f);
    buf[n] = '\0';
    if (memchr(buf, '\0', n)) {
        free(buf);
        FAIL("%s", _("package.txt is not text"));
    }

    char seen[PKG_KEYS_MAX][24];
    int nseen = 0;
    char type_s[16] = "", format_s[8] = "";
    p->id[0] = '\0';                    /* id= must say it */
    bool ok = true;
    char *save = NULL;
    for (char *line = strtok_r(buf, "\n", &save); line && ok; line = strtok_r(NULL, "\n", &save)) {
        if (strlen(line) > PKG_LINE_MAX) {
            snprintf(p->why, sizeof(p->why), _("a line is over %d characters"), PKG_LINE_MAX);
            ok = false;
            break;
        }
        char *t = trim(line);
        if (!t[0] || t[0] == '#') {
            continue;
        }
        ok = parse_line(p, t, seen, &nseen, type_s, sizeof(type_s), format_s, sizeof(format_s));
    }
    free(buf);
    if (!ok) {
        snprintf(p->id, sizeof(p->id), "%s", id);
        return false;
    }

    if (!format_s[0]) {
        snprintf(p->id, sizeof(p->id), "%s", id);
        FAIL("%s", _("format= is missing"));
    }
    char *end = NULL;
    long fmt = strtol(format_s, &end, 10);
    if (!end || *end || fmt < 1) {
        snprintf(p->id, sizeof(p->id), "%s", id);
        FAIL("%s", _("format= is not a number"));
    }
    p->format = (int)fmt;
    if (fmt > PKG_FORMAT) {
        snprintf(p->id, sizeof(p->id), "%s", id);
        FAIL(_("needs a newer PocketOS (format %ld)"), fmt);
    }
    p->type = type_of(type_s);
    if (!validate(p, id)) {
        snprintf(p->id, sizeof(p->id), "%s", id);
        return false;
    }
    p->ok = true;
    return true;
}

static int pkg_cmp(const void *a, const void *b)
{
    const aos_shell_pkg_t *x = a, *y = b;
    if (x->ok != y->ok) {
        return x->ok ? -1 : 1;          /* the usable ones first */
    }
    if (x->type != y->type) {
        return (int)x->type - (int)y->type;
    }
    const char *nx = x->name[0] ? x->name : x->id;
    const char *ny = y->name[0] ? y->name : y->id;
    return strcasecmp(nx, ny);
}

int aos_shell_pkg_list(aos_shell_pkg_t *out, int max, int *skipped)
{
    if (skipped) {
        *skipped = 0;
    }
    char dir[200];
    if (!out || max <= 0 || !pkg_root(dir, sizeof(dir))) {
        return 0;
    }
    DIR *d = opendir(dir);
    if (!d) {
        return 0;
    }
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.') {
            continue;
        }
        if (n >= max) {
            if (skipped) {
                (*skipped)++;
            }
            continue;
        }
        char full[288];
        struct stat st;
        if (snprintf(full, sizeof(full), "%s/%s", dir, e->d_name) >= (int)sizeof(full) ||
            stat(full, &st) != 0 || !S_ISDIR(st.st_mode)) {
            continue;                   /* only folders are packages */
        }
        aos_shell_pkg_read(e->d_name, &out[n]);
        if (!out[n].id[0]) {
            snprintf(out[n].id, sizeof(out[n].id), "%.*s",
                     (int)sizeof(out[n].id) - 1, e->d_name);
        }
        n++;
    }
    closedir(d);
    qsort(out, (size_t)n, sizeof(out[0]), pkg_cmp);
    return n;
}

/* --------------------------------------------------------------------------
 * Wallpaper references: "pkg:<id>" (a wallpaper package) and "pkg:<id>#lock"
 * or "#home" (a theme's). They are what wp_lock and wp_home hold.
 * -------------------------------------------------------------------------- */

bool aos_shell_pkg_is_ref(const char *name)
{
    return name && strncmp(name, "pkg:", 4) == 0;
}

static bool ref_split(const char *ref, char *id, size_t id_len, char *part, size_t part_len)
{
    if (!aos_shell_pkg_is_ref(ref)) {
        return false;
    }
    const char *s = ref + 4;
    const char *hash = strchr(s, '#');
    size_t n = hash ? (size_t)(hash - s) : strlen(s);
    if (n == 0 || n >= id_len) {
        return false;
    }
    memcpy(id, s, n);
    id[n] = '\0';
    snprintf(part, part_len, "%s", hash ? hash + 1 : "");
    return aos_shell_pkg_id_ok(id);
}

bool aos_shell_pkg_picture_path(const char *ref, char *path, size_t len,
                                char *why, size_t why_len)
{
    char id[AOS_SHELL_PKG_ID], part[8];
    if (!ref_split(ref, id, sizeof(id), part, sizeof(part))) {
        snprintf(why, why_len, "%s", _("not a package"));
        return false;
    }
    aos_shell_pkg_t *p = malloc(sizeof(*p));
    if (!p) {
        snprintf(why, why_len, "%s", _("not enough memory"));
        return false;
    }
    bool ok = false;
    if (!aos_hal_path_sd_root()) {
        snprintf(why, why_len, "%s", _("no card"));
    } else if (!aos_shell_pkg_read(id, p)) {
        snprintf(why, why_len, "%s", p->why);
    } else {
        const char *file = NULL;
        if (p->type == AOS_SHELL_PKG_WALLPAPER && !part[0]) {
            file = p->file;
        } else if (p->type == AOS_SHELL_PKG_THEME && !strcmp(part, "lock")) {
            file = p->wp_lock;
        } else if (p->type == AOS_SHELL_PKG_THEME && !strcmp(part, "home")) {
            file = p->wp_home;
        }
        if (!file || !file[0]) {
            snprintf(why, why_len, "%s", _("the package has no such picture"));
        } else if (!aos_shell_pkg_file_path(id, file, path, len)) {
            snprintf(why, why_len, "%s", _("no card"));
        } else {
            ok = true;
        }
    }
    free(p);
    return ok;
}

bool aos_shell_pkg_ref_label(const char *ref, char *out, size_t len)
{
    char id[AOS_SHELL_PKG_ID], part[8];
    if (!ref_split(ref, id, sizeof(id), part, sizeof(part))) {
        return false;
    }
    aos_shell_pkg_t *p = malloc(sizeof(*p));
    if (p && aos_shell_pkg_read(id, p)) {
        snprintf(out, len, "%s", p->name);
    } else {
        snprintf(out, len, "%s", id);
    }
    free(p);
    return true;
}

/* --------------------------------------------------------------------------
 * Pictures: decoded once, at their own size, into RGB565
 * -------------------------------------------------------------------------- */

static bool decode_picture(const char *path, int32_t max_w, int32_t max_h,
                           uint8_t **pixels, lv_image_dsc_t *dsc,
                           char *why, size_t why_len)
{
    char lv_path[300];
    if (snprintf(lv_path, sizeof(lv_path), "A:%s", path) >= (int)sizeof(lv_path)) {
        snprintf(why, why_len, "%s", _("the path is too long"));
        return false;
    }
    lv_image_header_t h = { 0 };
    if (lv_image_decoder_get_info(lv_path, &h) != LV_RESULT_OK || !h.w || !h.h) {
        snprintf(why, why_len, "%s", _("not a valid picture"));
        return false;
    }
    if ((int32_t)h.w > max_w || (int32_t)h.h > max_h) {
        snprintf(why, why_len, _("larger than %dx%d"), (int)max_w, (int)max_h);
        return false;
    }
    size_t bytes = (size_t)h.w * h.h * 2u;
    uint8_t *px = malloc(bytes);
    if (!px) {
        snprintf(why, why_len, "%s", _("not enough memory"));
        return false;
    }
    uint16_t *px16 = (uint16_t *)px;
    for (size_t i = 0; i < (size_t)h.w * h.h; i++) {
        px16[i] = SENTINEL;
    }
    lv_obj_t *canvas = lv_canvas_create(lv_layer_sys());
    lv_obj_add_flag(canvas, LV_OBJ_FLAG_HIDDEN);
    lv_canvas_set_buffer(canvas, px, (int32_t)h.w, (int32_t)h.h, LV_COLOR_FORMAT_RGB565);
    lv_layer_t layer;
    lv_canvas_init_layer(canvas, &layer);
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = lv_path;
    lv_area_t a = { 0, 0, (int32_t)h.w - 1, (int32_t)h.h - 1 };
    lv_draw_image(&layer, &d, &a);
    lv_canvas_finish_layer(canvas, &layer);
    lv_obj_delete(canvas);
    lv_image_cache_drop(lv_path);
    bool drawn = false;
    for (size_t i = 0; i < (size_t)h.w * h.h; i++) {
        if (px16[i] == SENTINEL) {
            px16[i] = 0;                /* a transparent part: black */
        } else {
            drawn = true;
        }
    }
    if (!drawn) {
        free(px);
        snprintf(why, why_len, "%s", _("could not be decoded"));
        return false;
    }
    memset(dsc, 0, sizeof(*dsc));
    dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc->header.cf = LV_COLOR_FORMAT_RGB565;
    dsc->header.w = h.w;
    dsc->header.h = h.h;
    dsc->header.stride = h.w * 2;
    dsc->data_size = (uint32_t)bytes;
    dsc->data = px;
    *pixels = px;
    return true;
}

/* A picture for a preview: decoded at its own size (at most the screen's),
 * freed by _close. The pointer is the lv_image_dsc_t. */
typedef struct {
    lv_image_dsc_t dsc;                 /* first: the handle is the dsc */
    uint8_t       *px;
} pkg_pic_t;

const void *aos_shell_pkg_pic_open(const char *path, char *why, size_t why_len)
{
    pkg_pic_t *pic = calloc(1, sizeof(*pic));
    if (!pic) {
        snprintf(why, why_len, "%s", _("not enough memory"));
        return NULL;
    }
    struct stat st;
    if (stat(path, &st) != 0 || st.st_size <= 0 || st.st_size > PKG_PICTURE_MAX) {
        snprintf(why, why_len, "%s", _("missing or over 1 MB"));
        free(pic);
        return NULL;
    }
    if (!decode_picture(path, AOS_SCREEN_W, AOS_SCREEN_H, &pic->px, &pic->dsc, why, why_len)) {
        free(pic);
        return NULL;
    }
    return &pic->dsc;
}

void aos_shell_pkg_pic_close(const void *handle)
{
    pkg_pic_t *pic = (pkg_pic_t *)handle;
    if (pic) {
        lv_image_cache_drop(&pic->dsc);
        free(pic->px);
        free(pic);
    }
}

/* --------------------------------------------------------------------------
 * Fonts
 * -------------------------------------------------------------------------- */

const char *aos_shell_pkg_font_get(void)
{
    static char id[AOS_SHELL_PKG_ID];
    if (!aos_hal_pref_get_str(PREF_FONT, id, sizeof(id))) {
        id[0] = '\0';
    }
    return id;
}

lv_font_t *aos_shell_pkg_font_open(const char *id, char *why, size_t why_len)
{
    aos_shell_pkg_t *p = malloc(sizeof(*p));
    if (!p) {
        snprintf(why, why_len, "%s", _("not enough memory"));
        return NULL;
    }
    lv_font_t *font = NULL;
    char path[288];
    if (!aos_hal_path_sd_root()) {
        snprintf(why, why_len, "%s", _("no card"));
    } else if (!aos_shell_pkg_read(id, p)) {
        snprintf(why, why_len, "%s", p->why);
    } else if (p->type != AOS_SHELL_PKG_FONT) {
        snprintf(why, why_len, "%s", _("not a font package"));
    } else if (!aos_shell_pkg_file_path(id, p->file, path, sizeof(path))) {
        snprintf(why, why_len, "%s", _("no card"));
    } else {
        /* a quick look before the loader (aos_shell_pkg_read checked it
         * too, but the file may have changed since) */
        if (!font_header_ok(id, p->file)) {
            snprintf(why, why_len, "%s", _("not an LVGL binary font"));
        } else {
            char lv_path[300];
            snprintf(lv_path, sizeof(lv_path), "A:%s", path);
            font = lv_binfont_create(lv_path);
            if (!font) {
                snprintf(why, why_len, "%s", _("the font could not be loaded"));
            }
        }
    }
    free(p);
    if (!font) {
        return NULL;
    }
    /* it must be able to draw a clock, and the clock must fit the screen */
    int32_t lh = lv_font_get_line_height(font);
    bool glyphs = true;
    const char *need = "0123456789:";
    for (const char *c = need; *c && glyphs; c++) {
        lv_font_glyph_dsc_t g;
        glyphs = lv_font_get_glyph_dsc(font, &g, (uint32_t)(unsigned char)*c, 0) &&
                 g.adv_w > 0;
    }
    lv_point_t sz = { 0, 0 };
    if (glyphs) {
        lv_text_get_size(&sz, "00:00", font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    }
    if (lh < PKG_FONT_LINE_MIN || lh > PKG_FONT_LINE_MAX) {
        snprintf(why, why_len, _("its height (%d px) is not %d to %d px"),
                 (int)lh, PKG_FONT_LINE_MIN, PKG_FONT_LINE_MAX);
    } else if (!glyphs) {
        snprintf(why, why_len, "%s", _("it has no digits or no ':'"));
    } else if (sz.x > AOS_SCREEN_W - 8) {
        snprintf(why, why_len, _("\"00:00\" is %d px wide, over the screen"), (int)sz.x);
    } else {
        return font;
    }
    lv_binfont_destroy(font);
    return NULL;
}

void aos_shell_pkg_font_close(lv_font_t *font)
{
    if (font) {
        lv_binfont_destroy(font);
    }
}

bool aos_shell_pkg_font_set(const char *id, char *why, size_t why_len)
{
    if (!id || !id[0]) {
        aos_hal_pref_erase(PREF_FONT);
        s_generation++;
        return true;
    }
    lv_font_t *trial = aos_shell_pkg_font_open(id, why, why_len);
    if (!trial) {
        return false;
    }
    aos_shell_pkg_font_close(trial);
    aos_hal_pref_set_str(PREF_FONT, id);
    s_generation++;
    return true;
}

/* --------------------------------------------------------------------------
 * Animations
 * -------------------------------------------------------------------------- */

struct aos_shell_pkg_anim {
    int            count;
    int            fps;
    uint8_t       *px[AOS_SHELL_PKG_FRAMES_MAX];
    lv_image_dsc_t dsc[AOS_SHELL_PKG_FRAMES_MAX];
};

const char *aos_shell_pkg_anim_get(void)
{
    static char id[AOS_SHELL_PKG_ID];
    if (!aos_hal_pref_get_str(PREF_ANIM, id, sizeof(id))) {
        id[0] = '\0';
    }
    return id;
}

void aos_shell_pkg_anim_close(aos_shell_pkg_anim_t *a)
{
    if (!a) {
        return;
    }
    for (int i = 0; i < AOS_SHELL_PKG_FRAMES_MAX; i++) {
        if (a->px[i]) {
            lv_image_cache_drop(&a->dsc[i]);
            free(a->px[i]);
        }
    }
    free(a);
}

aos_shell_pkg_anim_t *aos_shell_pkg_anim_open(const char *id, char *why, size_t why_len)
{
    aos_shell_pkg_t *p = malloc(sizeof(*p));
    aos_shell_pkg_anim_t *a = calloc(1, sizeof(*a));
    if (!p || !a) {
        free(p);
        free(a);
        snprintf(why, why_len, "%s", _("not enough memory"));
        return NULL;
    }
    bool ok = false;
    if (!aos_hal_path_sd_root()) {
        snprintf(why, why_len, "%s", _("no card"));
    } else if (!aos_shell_pkg_read(id, p)) {
        snprintf(why, why_len, "%s", p->why);
    } else if (p->type != AOS_SHELL_PKG_ANIMATION) {
        snprintf(why, why_len, "%s", _("not an animation package"));
    } else {
        ok = true;
        a->fps = p->fps;
        size_t total = 0;
        for (int i = 0; i < p->frames && ok; i++) {
            char path[288], fwhy[64];
            if (!aos_shell_pkg_file_path(id, p->frame[i], path, sizeof(path))) {
                snprintf(why, why_len, "%s", _("no card"));
                ok = false;
            } else if (!decode_picture(path, PKG_FRAME_W_MAX, PKG_FRAME_H_MAX,
                                       &a->px[i], &a->dsc[i], fwhy, sizeof(fwhy))) {
                snprintf(why, why_len, _("frame %d: %s"), i + 1, fwhy);
                ok = false;
            } else if (i > 0 && (a->dsc[i].header.w != a->dsc[0].header.w ||
                                 a->dsc[i].header.h != a->dsc[0].header.h)) {
                snprintf(why, why_len, _("frame %d is not the size of the first"), i + 1);
                ok = false;
                a->count = i + 1;       /* so that close frees it */
            } else {
                a->count = i + 1;
                total += a->dsc[i].data_size;
                if (total > PKG_ANIM_BYTES_MAX) {
                    snprintf(why, why_len, _("over %d KB decoded"), PKG_ANIM_BYTES_MAX / 1024);
                    ok = false;
                }
            }
        }
    }
    free(p);
    if (!ok) {
        aos_shell_pkg_anim_close(a);
        return NULL;
    }
    return a;
}

int aos_shell_pkg_anim_count(const aos_shell_pkg_anim_t *a)
{
    return a ? a->count : 0;
}

int aos_shell_pkg_anim_fps(const aos_shell_pkg_anim_t *a)
{
    return a && a->fps > 0 ? a->fps : PKG_FPS_DEFAULT;
}

const void *aos_shell_pkg_anim_frame(const aos_shell_pkg_anim_t *a, int i)
{
    return (a && i >= 0 && i < a->count) ? &a->dsc[i] : NULL;
}

bool aos_shell_pkg_anim_set(const char *id, char *why, size_t why_len)
{
    if (!id || !id[0]) {
        aos_hal_pref_erase(PREF_ANIM);
        s_generation++;
        return true;
    }
    aos_shell_pkg_anim_t *trial = aos_shell_pkg_anim_open(id, why, why_len);
    if (!trial) {
        return false;
    }
    aos_shell_pkg_anim_close(trial);
    aos_hal_pref_set_str(PREF_ANIM, id);
    s_generation++;
    return true;
}

/* --------------------------------------------------------------------------
 * Applying
 * -------------------------------------------------------------------------- */

uint32_t aos_shell_pkg_generation(void)
{
    return s_generation;
}

const char *aos_shell_pkg_theme_get(void)
{
    static char id[AOS_SHELL_PKG_ID];
    if (!aos_hal_pref_get_str(PREF_THEME, id, sizeof(id))) {
        id[0] = '\0';
    }
    return id;
}

bool aos_shell_pkg_in_use(const aos_shell_pkg_t *p)
{
    char ref[AOS_SHELL_WP_NAME];
    switch (p->type) {
    case AOS_SHELL_PKG_WALLPAPER:
        snprintf(ref, sizeof(ref), "pkg:%s", p->id);
        return !strcmp(aos_shell_wallpaper_get(AOS_SHELL_WP_LOCK), ref) ||
               !strcmp(aos_shell_wallpaper_get(AOS_SHELL_WP_HOME), ref);
    case AOS_SHELL_PKG_FONT:      return !strcmp(aos_shell_pkg_font_get(), p->id);
    case AOS_SHELL_PKG_ANIMATION: return !strcmp(aos_shell_pkg_anim_get(), p->id);
    case AOS_SHELL_PKG_THEME:     return !strcmp(aos_shell_pkg_theme_get(), p->id);
    default:                      return false;
    }
}

bool aos_shell_pkg_apply(const aos_shell_pkg_t *p, aos_shell_wp_t target,
                         char *why, size_t why_len)
{
    why[0] = '\0';
    if (!p || !p->ok) {
        snprintf(why, why_len, "%s", p ? p->why : "");
        return false;
    }
    char ref[AOS_SHELL_WP_NAME];
    switch (p->type) {
    case AOS_SHELL_PKG_WALLPAPER:
        snprintf(ref, sizeof(ref), "pkg:%s", p->id);
        return aos_shell_wallpaper_set(target, ref, why, why_len);
    case AOS_SHELL_PKG_FONT:
        return aos_shell_pkg_font_set(p->id, why, why_len);
    case AOS_SHELL_PKG_ANIMATION:
        return aos_shell_pkg_anim_set(p->id, why, why_len);
    case AOS_SHELL_PKG_THEME:
        break;
    default:
        snprintf(why, why_len, "%s", p->why);
        return false;
    }

    /* A theme: what can be refused (pictures, a font, an animation) is tried
     * first, each refusing without changing anything; the rest cannot fail.
     * If a later step is refused, the earlier ones stay and the message says
     * which part did not apply. */
    char part[64];
    if (p->wp_lock[0]) {
        snprintf(ref, sizeof(ref), "pkg:%s#lock", p->id);
        if (!aos_shell_wallpaper_set(AOS_SHELL_WP_LOCK, ref, part, sizeof(part))) {
            snprintf(why, why_len, _("lock wallpaper: %s"), part);
            return false;
        }
    }
    if (p->wp_home[0]) {
        snprintf(ref, sizeof(ref), "pkg:%s#home", p->id);
        if (!aos_shell_wallpaper_set(AOS_SHELL_WP_HOME, ref, part, sizeof(part))) {
            snprintf(why, why_len, _("home wallpaper: %s"), part);
            return false;
        }
    }
    if (p->font[0] && !aos_shell_pkg_font_set(p->font, part, sizeof(part))) {
        snprintf(why, why_len, _("font %s: %s"), p->font, part);
        return false;
    }
    if (p->animation[0] && !aos_shell_pkg_anim_set(p->animation, part, sizeof(part))) {
        snprintf(why, why_len, _("animation %s: %s"), p->animation, part);
        return false;
    }
    if (p->has_color) {
        aos_shell_clock_rgb_set(p->color);
    }
    if (p->clock24 >= 0) {
        aos_shell_clock_24h_set(p->clock24 == 1);
    }
    if (p->design[0] && !aos_watchface_select(p->design)) {
        snprintf(why, why_len, _("design %s is not installed: Minimal stays"), p->design);
        /* not a failure of the rest: noted, and the theme is applied */
    }
    aos_hal_pref_set_str(PREF_THEME, p->id);
    s_generation++;
    return true;
}

bool aos_shell_pkg_stop(const aos_shell_pkg_t *p)
{
    char ref[AOS_SHELL_WP_NAME];
    switch (p->type) {
    case AOS_SHELL_PKG_WALLPAPER:
        snprintf(ref, sizeof(ref), "pkg:%s", p->id);
        for (int w = 0; w < AOS_SHELL_WP_COUNT; w++) {
            if (!strcmp(aos_shell_wallpaper_get((aos_shell_wp_t)w), ref)) {
                aos_shell_wallpaper_set((aos_shell_wp_t)w, "", NULL, 0);
            }
        }
        return true;
    case AOS_SHELL_PKG_FONT:
        return aos_shell_pkg_font_set("", NULL, 0);
    case AOS_SHELL_PKG_ANIMATION:
        return aos_shell_pkg_anim_set("", NULL, 0);
    case AOS_SHELL_PKG_THEME:
        /* a theme is a set of choices already made: forgetting which one it
         * was is all there is to undo; each choice stays until changed */
        aos_hal_pref_erase(PREF_THEME);
        s_generation++;
        return true;
    default:
        return false;
    }
}
