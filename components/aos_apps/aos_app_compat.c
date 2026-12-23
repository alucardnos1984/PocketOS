/*
 * PocketOS - entry points of the built-in apps that moved to the card, kept
 * (Beta 1.1, decisions D-4 and D-10).
 *
 * Rubber Duck, Pomodoro, World Clock, Level, Converter and PC Remote are
 * modules on the microSD now (apps/<name>/). Their aos_app_*_get()
 * functions are in the table lent to modules (aos_symbols.c) and among the
 * inputs of the compatibility identifier. No module calls them; removing
 * the names would still change the identifier and make every module on
 * every card incompatible. So they stay, with their signatures, and give an
 * empty descriptor, which aos_ui_register_app() refuses (it has no id).
 */
#include "aos_apps.h"

#include <string.h>

static void moved_to_card(aos_app_t *app)
{
    if (app) {
        memset(app, 0, sizeof(*app));
    }
}

void aos_app_pato_get(aos_app_t *app)       { moved_to_card(app); }
void aos_app_pomodoro_get(aos_app_t *app)   { moved_to_card(app); }
void aos_app_worldclock_get(aos_app_t *app) { moved_to_card(app); }
void aos_app_level_get(aos_app_t *app)      { moved_to_card(app); }
void aos_app_convert_get(aos_app_t *app)    { moved_to_card(app); }
void aos_app_pcremote_get(aos_app_t *app)   { moved_to_card(app); }
