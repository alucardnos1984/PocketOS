/*
 * PocketOS - the folder icons' names, kept for the card's modules (Beta 1.1,
 * D-19). The folders and their hexagon icons are gone with menu.txt; these
 * are stubs (aos_launcher_compat.c): an empty glyph catalogue, a font with
 * no glyphs and an empty object for an icon.
 */
#pragma once

#include "lvgl.h"
#include "aos_menu.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *name;           /* MDI's own name, what menu.txt stores */
    uint32_t    codepoint;      /* in aos_folder_font */
} aos_folder_glyph_t;

extern const aos_folder_glyph_t aos_folder_glyphs[];
extern const int                aos_folder_glyph_count;

/* The glyph's code point by name; the catalogue's first ("folder") if the
 * name is not in it. */
uint32_t aos_folder_glyph_codepoint(const char *name);

/* An image of size x size, transparent outside the hexagon. The pixels are
 * freed with the object. NULL only when there is no memory for them. */
lv_obj_t *aos_folder_icon_create(lv_obj_t *parent, const aos_menu_folder_t *folder,
                                 int32_t size);

#ifdef __cplusplus
}
#endif
