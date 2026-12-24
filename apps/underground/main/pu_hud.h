/*
 * Pocket Underground - the racing HUD
 *
 * Speed, gear, revs, boost, NOS, lap, times, the countdown and the race's
 * messages. Drawn into any surface band like the rest of the frame; reads
 * the race and changes nothing. Laid out from the surface's size and the
 * game's unit (u), never from fixed coordinates.
 */
#ifndef PU_HUD_H
#define PU_HUD_H

#include "pu_gfx.h"
#include "pu_race.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int         u;              /* the layout unit (pixels) */
    bool        mph;
    const char *message;        /* centre of the screen, or NULL */
    uint16_t    message_color;
    int         pause_x, pause_y, pause_w, pause_h;
} pu_hud_cfg_t;

void pu_hud_draw(pu_surface_t *s, const pu_race_t *race, const pu_hud_cfg_t *cfg);

/* "1:02.4"; a negative or zero time gives "-:--.-" */
void pu_hud_time(char *out, int cap, float seconds);

#ifdef __cplusplus
}
#endif

#endif
