/*
 * Pocket Underground - the interface's look, shared by the HUD and every screen
 *
 * One palette and a few shapes so the title, the garage, the dealership,
 * the HUD and the results read as one game: dark glass panels with cut
 * corners and a neon edge, segmented meters, rank badges. Everything is
 * sized from the layout unit u, never from fixed pixels.
 */
#ifndef PU_UI_LOOK_H
#define PU_UI_LOOK_H

#include "pu_gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PU_UI_C_TEXT   PU_HEX(0xF2ECFF)
#define PU_UI_C_DIM    PU_HEX(0x9A90B8)
#define PU_UI_C_SHADOW PU_HEX(0x05030A)
#define PU_UI_C_PANEL  PU_HEX(0x120A22)
#define PU_UI_C_PINK   PU_HEX(0xFF3C9A)
#define PU_UI_C_CYAN   PU_HEX(0x36E2FF)
#define PU_UI_C_AMBER  PU_HEX(0xFFB43C)
#define PU_UI_C_RED    PU_HEX(0xFF3838)
#define PU_UI_C_GREEN  PU_HEX(0x4CFF7A)
#define PU_UI_C_VIOLET PU_HEX(0x8A5CFF)

/* Dark glass, the top-left and bottom-right corners cut, a neon line along
 * the top and a tick on the cut. accent 0: no edge. */
void pu_ui_panel(pu_surface_t *s, int x, int y, int w, int h, int u, uint16_t accent);

/* A meter of segs blocks, frac (0..1) of them lit; a block past warn (0..1)
 * lights in warn_c. */
void pu_ui_meter(pu_surface_t *s, int x, int y, int w, int h, float frac, int segs, uint16_t on, float warn,
                 uint16_t warn_c);

/* A reputation badge: a shield of the tier's colour with its roman numeral
 * (tier 0..4: street, local, known, feared, legend). */
void pu_ui_badge(pu_surface_t *s, int cx, int cy, int size, int tier);
const char *pu_ui_tier_name(int tier);

/* A selectable row: label left, value right; pressed rows light up. */
void pu_ui_row(pu_surface_t *s, int x, int y, int w, int h, int u, const char *label, const char *value,
               bool enabled, bool pressed);

#ifdef __cplusplus
}
#endif

#endif
