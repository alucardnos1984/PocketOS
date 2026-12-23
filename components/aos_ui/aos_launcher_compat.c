/*
 * PocketOS - what is left of menu.txt and the folder icons (Beta 1.1, D-19).
 *
 * The launcher inherited from AmoledOS had three styles and took its order
 * and folders from menu.txt. PocketOS's launcher is the category home and
 * its lists (aos_launcher.c); the apps' order is their descriptor's, and
 * the card's pocketos/categories.txt hides or moves them. The code is gone.
 *
 * These names were exported to the card's modules, though, and the modules'
 * compatibility identifier is computed from the exported names: removing
 * them would make every module on every card incompatible for no gain. So
 * they stay, with the same signatures, doing the harmless thing (decision
 * D-23, docs/BETA11-REPORT.md): there is no menu file and no folder, the
 * top level is every app the launcher shows, and a folder icon is an empty
 * object of the size asked for.
 */
#include "aos_menu.h"
#include "aos_folder_icon.h"
#include "aos_ui.h"
#include "aos_shell.h"

#include <stdio.h>

int aos_menu_load(void)
{
    return 0;
}

bool aos_menu_validate(const char *text, size_t len, char *err, size_t err_len)
{
    (void)text;
    (void)len;
    if (err && err_len) {
        snprintf(err, err_len, "menu.txt is no longer used: see docs/LAUNCHER.md");
    }
    return false;
}

int aos_menu_root(aos_menu_item_t *out, int max)
{
    int n = 0;
    int total = aos_ui_app_count();
    for (int i = 0; i < total && out && n < max; i++) {
        const aos_app_t *app = aos_ui_app_at(i);
        if (app && app->desc.id && aos_shell_app_category(app->desc.id) >= 0) {
            out[n].app = app;
            out[n].folder = -1;
            n++;
        }
    }
    return n;
}

int aos_menu_folder_apps(int folder, const aos_app_t **out, int max)
{
    (void)folder;
    (void)out;
    (void)max;
    return 0;
}

int aos_menu_folder_count(void)
{
    return 0;
}

const aos_menu_folder_t *aos_menu_folder(int index)
{
    (void)index;
    return NULL;
}

int aos_menu_folder_find(const char *id)
{
    (void)id;
    return -1;
}

/* The glyph catalogue, empty; and an empty font for anything that drew with
 * it: every glyph is missing, so nothing is drawn. */
const aos_folder_glyph_t aos_folder_glyphs[1] = { { "folder", 0 } };
const int aos_folder_glyph_count = 0;

uint32_t aos_folder_glyph_codepoint(const char *name)
{
    (void)name;
    return 0;
}

static bool no_glyph(const lv_font_t *font, lv_font_glyph_dsc_t *dsc,
                     uint32_t letter, uint32_t next)
{
    (void)font;
    (void)dsc;
    (void)letter;
    (void)next;
    return false;
}

const lv_font_t aos_folder_font = {
    .get_glyph_dsc = no_glyph,
    .line_height = 1,
};

lv_obj_t *aos_folder_icon_create(lv_obj_t *parent, const aos_menu_folder_t *folder,
                                 int32_t size)
{
    (void)folder;
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, size, size);
    return obj;
}
