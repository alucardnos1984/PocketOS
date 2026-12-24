# The portable core (pu_*.c but pu_pocketos.c) includes no PocketOS header;
# pu_pocketos.c is the PocketOS backend. See docs/ARCHITECTURE.md.
idf_component_register(
    SRCS "pu_pocketos.c" "pu_game.c" "pu_input.c" "pu_gfx.c" "pu_save.c" "pu_json.c" "pu_profile.c" "pu_util.c"
         "pu_car.c" "pu_track.c" "pu_race.c" "pu_art.c" "pu_render.c" "pu_hud.c"
         "pu_pack.c" "pu_carart.c" "pu_ui.c"
    INCLUDE_DIRS "."
    REQUIRES lvgl
)
