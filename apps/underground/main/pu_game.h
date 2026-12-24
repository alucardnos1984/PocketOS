/*
 * Pocket Underground - the game, as the backend sees it
 *
 * The backend creates one game, feeds it input as it arrives, asks it for a
 * frame whenever it can show one, and destroys it on exit. That is the
 * whole contract; see docs/ARCHITECTURE.md for the threading rules (all of
 * these calls from one thread at a time).
 *
 *     g = pu_game_create(&plat, &cfg);
 *     loop:
 *         pu_game_touch(g, ...);  pu_game_accel(g, ...);   as they come
 *         if (!pu_game_frame(g, &surface)) leave;            draws one frame
 *         present(surface)
 *     on hide:  pu_game_suspend(g)      (pauses a race, saves)
 *     on back:  if (!pu_game_back(g)) leave;
 *     pu_game_destroy(g);
 */
#ifndef PU_GAME_H
#define PU_GAME_H

#include "pu_platform.h"
#include "pu_gfx.h"
#include "pu_input.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct pu_game pu_game_t;

typedef struct {
    pu_tilt_cfg_t tilt_default;   /* the platform's axis mapping and defaults */
    const char   *platform_name;  /* shown in the developer overlay */
    bool          storage;        /* the game folder exists and is writable */
} pu_game_cfg_t;

typedef struct {
    uint32_t frames;
    uint32_t sim_steps;
    uint32_t dropped_steps;       /* steps skipped because a frame came too late */
    float    fps;                 /* over the last second */
    uint32_t frame_ms_avg;        /* time between frames, last second */
    uint32_t frame_ms_max;
    uint32_t work_ms_avg;         /* time from pu_game_begin to pu_game_end */
    uint32_t race_bytes;          /* track, art and tables while a race is loaded */
    size_t   mem_live;
    size_t   mem_peak;
    uint32_t mem_blocks;
    uint32_t mem_failures;
    int      state;
} pu_game_stats_t;

pu_game_t *pu_game_create(const pu_platform_t *plat, const pu_game_cfg_t *cfg);
void       pu_game_destroy(pu_game_t *g);

/* One frame in one call: steps the simulation to the platform clock and
 * draws all of dst. Returns false once the player chose to leave (the
 * frame is still drawn). */
bool pu_game_frame(pu_game_t *g, pu_surface_t *dst);

/* The same frame in parts, for a backend that draws in bands:
 *     if (!pu_game_begin(g, w, h)) leave;      steps, prepares the view
 *     for each band: pu_game_draw(g, &band);   any number, any order
 *     pu_game_end(g);                          statistics
 * pu_game_draw changes nothing in the game. */
bool pu_game_begin(pu_game_t *g, int w, int h);
void pu_game_draw(pu_game_t *g, pu_surface_t *band);
void pu_game_end(pu_game_t *g);

/* Input, in the logical coordinates of the last surface drawn. */
void pu_game_touch(pu_game_t *g, pu_touch_kind_t kind, int x, int y);
/* The same with the time the touch happened (platform clock), for a
 * backend that hands touches over from another thread. */
void pu_game_touch_at(pu_game_t *g, pu_touch_kind_t kind, int x, int y, uint32_t t_ms);
void pu_game_accel(pu_game_t *g, float ax, float ay, float az);

/* The OS's back gesture or button: true if the game used it. */
bool pu_game_back(pu_game_t *g);
/* The app is leaving the screen: pause, save what is unsaved. */
void pu_game_suspend(pu_game_t *g);

/* For the developer overlay: how long the backend's present took. */
void pu_game_note_present_ms(pu_game_t *g, uint32_t ms);

void pu_game_stats(const pu_game_t *g, pu_game_stats_t *out);

/* States, exposed for tests and the simulator's screenshot hooks. */
typedef enum {
    PU_ST_BOOT = 0,
    PU_ST_TITLE,
    PU_ST_CONFIRM_NEW,
    PU_ST_CAREER,
    PU_ST_CONTROLS,
    PU_ST_INPUT_TEST,
    PU_ST_TEST_SETUP,             /* the test drive's choices */
    PU_ST_RACE,
    PU_ST_EXIT,
} pu_state_t;

pu_state_t pu_game_state(const pu_game_t *g);
/* Tests and screenshot hooks only: jump to a state as if chosen from the menu. */
void pu_game_debug_goto(pu_game_t *g, pu_state_t st);

#ifdef __cplusplus
}
#endif

#endif
