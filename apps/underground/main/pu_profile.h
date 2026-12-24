/*
 * Pocket Underground - what is saved: the career and the settings
 *
 * In memory these are plain structs; on the card they are serialised field
 * by field (pu_util.h), inside the save container (pu_save.h), each with a
 * schema number. A newer game reads every older schema (the migrations are
 * the deserialisers' switch); an older game refuses a newer one instead of
 * misreading it.
 *
 * Phase 1 holds the starting career only. Phase 5 adds the economy, Phase 6
 * the installed and owned parts per car; each bumps the schema.
 */
#ifndef PU_PROFILE_H
#define PU_PROFILE_H

#include "pu_input.h"

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PU_SAVE_KIND_CAREER   1
#define PU_SAVE_KIND_SETTINGS 2

#define PU_CAREER_SCHEMA   1
#define PU_SETTINGS_SCHEMA 1

#define PU_CAREER_PATH   "saves/career"
#define PU_SETTINGS_PATH "saves/settings"

#define PU_MAX_CARS 8

typedef enum {
    PU_CAR_CHRONOS_D88 = 0,   /* Grandpa's: cannot be sold */
    PU_CAR_KAIRO_EKR,
    PU_CAR_MIZUNO_ROADSTER,
    PU_CAR_SHINOBI_S13,
    PU_CAR_TORA_GTR,
    PU_CAR_MODEL_COUNT
} pu_car_model_t;

typedef struct {
    uint16_t model;           /* pu_car_model_t */
    uint8_t  condition;       /* 0..100 % */
    uint32_t odometer_m;
} pu_owned_car_t;

typedef struct {
    uint32_t seq;             /* the save's write counter */
    uint32_t seed;            /* the career's own seed: event board, rivals */
    int32_t  cash;
    int32_t  rep;
    uint32_t playtime_s;
    uint8_t  chapter;         /* Grandpa's legacy campaign, 0 = not started */
    uint8_t  n_cars;
    uint8_t  current_car;
    pu_owned_car_t cars[PU_MAX_CARS];
    uint32_t races, wins;
} pu_career_t;

void     pu_career_new(pu_career_t *c, uint32_t seed);
uint32_t pu_career_write(const pu_career_t *c, void *buf, uint32_t cap);      /* bytes, 0 = no room */
bool     pu_career_read(pu_career_t *c, uint16_t schema, const void *buf, uint32_t len);
const char *pu_car_name(uint16_t model);

typedef struct {
    uint32_t       seq;
    pu_tilt_cfg_t  tilt;
    float          tilt_zero_deg;
    bool           tilt_calibrated;
    pu_touch_cfg_t touch;
    uint8_t        units_mph;     /* 0 = km/h */
    uint8_t        effects;       /* graphics: 0 = low, 1 = medium, 2 = high (pu_gfx_quality_t) */
    uint8_t        dev_overlay;   /* frame time and input state on screen */
} pu_settings_t;

void     pu_settings_default(pu_settings_t *s, const pu_tilt_cfg_t *tilt_default);
uint32_t pu_settings_write(const pu_settings_t *s, void *buf, uint32_t cap);
bool     pu_settings_read(pu_settings_t *s, uint16_t schema, const void *buf, uint32_t len);

#ifdef __cplusplus
}
#endif

#endif
