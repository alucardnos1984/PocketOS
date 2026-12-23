/*
 * PocketOS - the launcher's categories (Beta 1.1).
 *
 * The home screen is eight categories; each app goes in one. Built-in and
 * loadable apps are sorted by the table below, from the inventory in
 * docs/BETA11-OS-AUDIT.md. An app the table does not know goes in Tools.
 *
 * The card can add or change a category without a firmware build, in
 * pocketos/categories.txt at its root:
 *
 *     # comments and blank lines are ignored
 *     demo.notas = tools
 *     my.app     = games
 *
 * Every line is checked: an app id of letters, digits and ". _ -", at most
 * AOS_SHELL_ID_MAX - 1 characters, and one of the eight category names (or
 * "hidden"). A line that does not pass is skipped, and so is anything past
 * the first CAT_FILE_MAX bytes or CAT_OVERRIDES_MAX lines. Nothing on the
 * card can make the firmware refuse to start: without a card, or with a bad
 * file, the table alone decides.
 *
 * Apps that need a speaker or a microphone are hidden on a board without
 * them (aos_shell_audio_out/in), unless the card's file names a category for
 * them. They are not uninstalled.
 */
#include "aos_shell.h"
#include "aos_hal.h"
#include "aos_i18n.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CAT_FILE_REL        "pocketos/categories.txt"
#define CAT_FILE_MAX        8192    /* bytes read from the file */
#define CAT_LINE_MAX        128
#define CAT_OVERRIDES_MAX   128

/* What an app needs that a board may lack. */
#define NEEDS_NOTHING   0
#define NEEDS_SPEAKER   1
#define NEEDS_MIC       2

typedef struct {
    const char *id;
    int8_t      cat;
    uint8_t     needs;
} cat_entry_t;

/* Sorted by category, then id, for reading; looked up linearly (about a
 * hundred entries, once per launcher build). */
static const cat_entry_t TABLE[] = {
    /* Games: arcade, puzzle, board games, emulators */
    { "demo.2043",       AOS_SHELL_CAT_GAMES, 0 },
    { "demo.arkanos",    AOS_SHELL_CAT_GAMES, 0 },
    { "demo.asteroides", AOS_SHELL_CAT_GAMES, 0 },
    { "demo.atasco",     AOS_SHELL_CAT_GAMES, 0 },
    { "demo.blackjack",  AOS_SHELL_CAT_GAMES, 0 },
    { "demo.bolos",      AOS_SHELL_CAT_GAMES, 0 },
    { "demo.burbujas",   AOS_SHELL_CAT_GAMES, 0 },
    { "aos.mines",       AOS_SHELL_CAT_GAMES, 0 },
    { "demo.canos",      AOS_SHELL_CAT_GAMES, 0 },
    { "demo.cauce",      AOS_SHELL_CAT_GAMES, 0 },
    { "demo.chatarra",   AOS_SHELL_CAT_GAMES, 0 },
    { "demo.cjump",      AOS_SHELL_CAT_GAMES, 0 },
    { "demo.crucigrama", AOS_SHELL_CAT_GAMES, 0 },
    { "aos.dice",        AOS_SHELL_CAT_GAMES, 0 },
    { "demo.doom",       AOS_SHELL_CAT_GAMES, 0 },
    { "demo.espectros",  AOS_SHELL_CAT_GAMES, 0 },
    { "demo.flappy",     AOS_SHELL_CAT_GAMES, 0 },
    { "demo.flipper",    AOS_SHELL_CAT_GAMES, 0 },
    { "demo.fusion",     AOS_SHELL_CAT_GAMES, 0 },
    { "demo.gameboy",    AOS_SHELL_CAT_GAMES, 0 },
    { "demo.gecko",      AOS_SHELL_CAT_GAMES, 0 },
    { "demo.gemas",      AOS_SHELL_CAT_GAMES, 0 },
    { "demo.generala",   AOS_SHELL_CAT_GAMES, 0 },
    { "demo.golf",       AOS_SHELL_CAT_GAMES, 0 },
    { "demo.hockey",     AOS_SHELL_CAT_GAMES, 0 },
    { "aos.maze",        AOS_SHELL_CAT_GAMES, 0 },
    { "demo.lumbre",     AOS_SHELL_CAT_GAMES, 0 },
    { "demo.mate",       AOS_SHELL_CAT_GAMES, 0 },
    { "demo.mila",       AOS_SHELL_CAT_GAMES, 0 },
    { "demo.monsterhop", AOS_SHELL_CAT_GAMES, 0 },
    { "demo.neon",       AOS_SHELL_CAT_GAMES, 0 },
    { "demo.nes",        AOS_SHELL_CAT_GAMES, 0 },
    { "demo.palabra",    AOS_SHELL_CAT_GAMES, 0 },
    { "demo.parejas",    AOS_SHELL_CAT_GAMES, 0 },
    { "aos.pong",        AOS_SHELL_CAT_GAMES, 0 },
    { "demo.ruedas",     AOS_SHELL_CAT_GAMES, 0 },
    { "aos.simon",       AOS_SHELL_CAT_GAMES, 0 },
    { "demo.solitario",  AOS_SHELL_CAT_GAMES, 0 },
    { "demo.sudoku",     AOS_SHELL_CAT_GAMES, 0 },
    { "demo.tablero",    AOS_SHELL_CAT_GAMES, 0 },
    { "demo.topos",      AOS_SHELL_CAT_GAMES, 0 },
    { "aos.truco",       AOS_SHELL_CAT_GAMES, 0 },
    { "demo.turbo",      AOS_SHELL_CAT_GAMES, 0 },
    { "demo.vitral",     AOS_SHELL_CAT_GAMES, 0 },

    /* Tools: calculator, converter, notes, checklists, QR, level, utilities */
    { "aos.activity",    AOS_SHELL_CAT_TOOLS, 0 },  /* steps: a fitness tool */
    { "aos.calc",        AOS_SHELL_CAT_TOOLS, 0 },
    { "aos.convert",     AOS_SHELL_CAT_TOOLS, 0 },
    { "aos.flashlight",  AOS_SHELL_CAT_TOOLS, 0 },
    { "aos.level",       AOS_SHELL_CAT_TOOLS, 0 },
    { "aos.pcremote",    AOS_SHELL_CAT_TOOLS, 0 },
    { "aos.chessclock",  AOS_SHELL_CAT_TOOLS, 0 },
    { "aos.clima",       AOS_SHELL_CAT_TOOLS, 0 },
    { "aos.cotiz",       AOS_SHELL_CAT_TOOLS, 0 },
    { "aos.lua",         AOS_SHELL_CAT_TOOLS, 0 },
    { "aos.marcador",    AOS_SHELL_CAT_TOOLS, 0 },
    { "aos.python",      AOS_SHELL_CAT_TOOLS, 0 },
    { "aos.qr",          AOS_SHELL_CAT_TOOLS, 0 },
    { "aos.remoto",      AOS_SHELL_CAT_TOOLS, 0 },  /* Home Assistant */
    { "aos.sensores",    AOS_SHELL_CAT_TOOLS, 0 },
    { "demo.habitos",    AOS_SHELL_CAT_TOOLS, 0 },
    { "demo.notas",      AOS_SHELL_CAT_TOOLS, 0 },
    { "demo.sorteos",    AOS_SHELL_CAT_TOOLS, 0 },
    { "aos.tuner",       AOS_SHELL_CAT_TOOLS, NEEDS_MIC },
    { "aos.metronome",   AOS_SHELL_CAT_TOOLS, NEEDS_SPEAKER },
    { "app.recorder",    AOS_SHELL_CAT_TOOLS, NEEDS_MIC },

    /* Wireless: Wi-Fi and BLE scanning, network diagnostics, signals */
    { "aos.link",        AOS_SHELL_CAT_WIRELESS, 0 },
    { "aos.ble",         AOS_SHELL_CAT_WIRELESS, 0 },
    { "aos.netscan",     AOS_SHELL_CAT_WIRELESS, 0 },
    { "aos.radar",       AOS_SHELL_CAT_WIRELESS, 0 },
    { "aos.vuelos",      AOS_SHELL_CAT_WIRELESS, 0 },
    { "aos.walkie",      AOS_SHELL_CAT_WIRELESS, NEEDS_MIC | NEEDS_SPEAKER },

    /* Media: photos, video, GIFs, drawing */
    { "aos.music",       AOS_SHELL_CAT_MEDIA, NEEDS_SPEAKER },   /* D-9: plays nothing without one */
    { "aos.photos",      AOS_SHELL_CAT_MEDIA, 0 },
    { "aos.camaras",     AOS_SHELL_CAT_MEDIA, 0 },
    { "aos.pixel",       AOS_SHELL_CAT_MEDIA, 0 },
    { "aos.video",       AOS_SHELL_CAT_MEDIA, 0 },
    { "demo.mapas",      AOS_SHELL_CAT_MEDIA, 0 },
    { "demo.visor3d",    AOS_SHELL_CAT_MEDIA, 0 },
    { "aos.radio",       AOS_SHELL_CAT_MEDIA, NEEDS_SPEAKER },

    /* Clock: clock, calendar, alarms, timer, stopwatch, world clock */
    { "aos.alarm",       AOS_SHELL_CAT_CLOCK, 0 },
    { "aos.calendar",    AOS_SHELL_CAT_CLOCK, 0 },
    { "aos.pomodoro",    AOS_SHELL_CAT_CLOCK, 0 },
    { "aos.stopwatch",   AOS_SHELL_CAT_CLOCK, 0 },
    { "aos.timer",       AOS_SHELL_CAT_CLOCK, 0 },
    { "aos.worldclock",  AOS_SHELL_CAT_CLOCK, 0 },

    /* Files: the file manager (D-11) */
    { "aos.files",       AOS_SHELL_CAT_FILES, 0 },

    /* Live: pets, animations */
    { "aos.life",        AOS_SHELL_CAT_LIVE, 0 },
    { "demo.claudito",   AOS_SHELL_CAT_LIVE, 0 },
    { "demo.criaturas",  AOS_SHELL_CAT_LIVE, 0 },
    { "demo.respirar",   AOS_SHELL_CAT_LIVE, 0 },
    { "aos.pato",        AOS_SHELL_CAT_LIVE, 0 },   /* Rubber Duck (D-4) */

    /* Settings */
    { "aos.settings",    AOS_SHELL_CAT_SETTINGS, 0 },

    /* The SDK sample is not shown */
    { "demo.hello",      AOS_SHELL_CAT_HIDDEN, 0 },
};

#define TABLE_LEN ((int)(sizeof(TABLE) / sizeof(TABLE[0])))

/* The card's names, in the file's language: English, lower case. */
static const char *const KEYWORD[AOS_SHELL_CAT_COUNT] = {
    "games", "tools", "wireless", "media", "clock", "files", "live", "settings",
};

typedef struct {
    char id[AOS_SHELL_ID_MAX];
    int8_t cat;
} override_t;

static override_t *s_over;          /* from the card; NULL without one */
static int         s_over_count;

/* -------------------------------------------------------------------------- */

static bool id_char_ok(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
}

static const char *skip_space(const char *p)
{
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    return p;
}

bool aos_shell_category_parse_line(const char *line, char *id, size_t id_len,
                                   int *cat)
{
    if (!line || !id || id_len < 2 || !cat) {
        return false;
    }
    const char *p = skip_space(line);
    size_t n = 0;
    while (id_char_ok(p[n])) {
        n++;
    }
    if (n == 0 || n >= id_len || n >= AOS_SHELL_ID_MAX) {
        return false;
    }
    const char *q = skip_space(p + n);
    if (*q != '=') {
        return false;
    }
    q = skip_space(q + 1);
    char word[16];
    size_t w = 0;
    while (q[w] >= 'a' && q[w] <= 'z') {
        if (w + 1 >= sizeof(word)) {
            return false;
        }
        word[w] = q[w];
        w++;
    }
    word[w] = '\0';
    const char *rest = skip_space(q + w);
    if (*rest != '\0' && *rest != '#' && *rest != '\r' && *rest != '\n') {
        return false;                       /* trailing words: not ours */
    }
    int found = -2;
    if (strcmp(word, "hidden") == 0) {
        found = AOS_SHELL_CAT_HIDDEN;
    }
    for (int i = 0; i < AOS_SHELL_CAT_COUNT && found == -2; i++) {
        if (strcmp(word, KEYWORD[i]) == 0) {
            found = i;
        }
    }
    if (found == -2) {
        return false;
    }
    memcpy(id, p, n);
    id[n] = '\0';
    *cat = found;
    return true;
}

int aos_shell_categories_load(void)
{
    free(s_over);
    s_over = NULL;
    s_over_count = 0;

    const char *root = aos_hal_path_sd_root();
    if (!root) {
        return 0;                           /* no card: the table alone */
    }
    char path[160];
    snprintf(path, sizeof(path), "%s/" CAT_FILE_REL, root);
    FILE *f = fopen(path, "r");
    if (!f) {
        return 0;
    }
    s_over = calloc(CAT_OVERRIDES_MAX, sizeof(override_t));
    if (!s_over) {
        fclose(f);
        return 0;
    }
    char line[CAT_LINE_MAX];
    size_t read_total = 0;
    int skipped = 0;
    while (s_over_count < CAT_OVERRIDES_MAX && fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        read_total += len;
        if (read_total > CAT_FILE_MAX) {
            break;
        }
        /* a line longer than the buffer: drop it and the rest of it */
        if (len == sizeof(line) - 1 && line[len - 1] != '\n') {
            int c;
            while ((c = fgetc(f)) != EOF && c != '\n') {
                read_total++;
            }
            skipped++;
            continue;
        }
        const char *p = skip_space(line);
        if (*p == '#' || *p == '\r' || *p == '\n' || *p == '\0') {
            continue;
        }
        override_t *o = &s_over[s_over_count];
        int cat;
        if (aos_shell_category_parse_line(line, o->id, sizeof(o->id), &cat)) {
            o->cat = (int8_t)cat;
            s_over_count++;
        } else {
            skipped++;
        }
    }
    fclose(f);
    aos_hal_log("shell", "categories: %d from the card, %d lines skipped",
                s_over_count, skipped);
    return s_over_count;
}

int aos_shell_app_category(const char *app_id)
{
    if (!app_id) {
        return AOS_SHELL_CAT_TOOLS;
    }
    for (int i = 0; i < s_over_count; i++) {
        if (strcmp(s_over[i].id, app_id) == 0) {
            return s_over[i].cat;           /* the owner's choice wins */
        }
    }
    for (int i = 0; i < TABLE_LEN; i++) {
        if (strcmp(TABLE[i].id, app_id) == 0) {
            if (((TABLE[i].needs & NEEDS_SPEAKER) && !aos_shell_audio_out()) ||
                ((TABLE[i].needs & NEEDS_MIC) && !aos_shell_audio_in())) {
                return AOS_SHELL_CAT_HIDDEN;
            }
            return TABLE[i].cat;
        }
    }
    return AOS_SHELL_CAT_TOOLS;
}

const char *aos_shell_category_name(int cat)
{
    switch (cat) {
    case AOS_SHELL_CAT_GAMES:    return _("Juegos");
    case AOS_SHELL_CAT_TOOLS:    return _("Herramientas");
    case AOS_SHELL_CAT_WIRELESS: return _("Inalámbrico");
    case AOS_SHELL_CAT_MEDIA:    return _("Multimedia");
    case AOS_SHELL_CAT_CLOCK:    return _("Reloj");
    case AOS_SHELL_CAT_FILES:    return _("Archivos");
    case AOS_SHELL_CAT_LIVE:     return _("En vivo");
    case AOS_SHELL_CAT_SETTINGS: return _("Ajustes");
    default:                     return "";
    }
}

/* Top and bottom of each tile's gradient. */
static const uint32_t COLOR_A[AOS_SHELL_CAT_COUNT] = {
    0xFF453A, 0xFF9F0A, 0x0A84FF, 0xBF5AF2, 0xFFD60A, 0x64D2FF, 0x30D158, 0x8E8E93,
};
static const uint32_t COLOR_B[AOS_SHELL_CAT_COUNT] = {
    0xB3261E, 0xC26A00, 0x0050B3, 0x7D2DB0, 0xC9A200, 0x1A8FC2, 0x1E8E3E, 0x48484A,
};

uint32_t aos_shell_category_color(int cat)
{
    return (cat >= 0 && cat < AOS_SHELL_CAT_COUNT) ? COLOR_A[cat] : 0x8E8E93;
}

uint32_t aos_shell_category_color2(int cat)
{
    return (cat >= 0 && cat < AOS_SHELL_CAT_COUNT) ? COLOR_B[cat] : 0x48484A;
}
