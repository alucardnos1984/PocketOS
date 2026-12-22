idf_component_register(
    SRCS "chatarra.c"
         "ch_pixel.c"
         "ch_parts.c"
         "ch_world.c"
         "ch_sound.c"
         "ch_zonas.c"
         "ch_map.c"
         "ch_battle.c"
         "ch_ui.c"
         "ch_link.c"
         "ch_feria.c"
    INCLUDE_DIRS "."
    REQUIRES lvgl
)

# Inherited from AmoledOS, not a migration regression: the TILES[] table in
# ch_world.c gives each tile positionally and leaves the last fields (prio,
# borde) to their zero default on purpose. The module build compiles main
# with -Wextra -Werror, which turns that into an error. The exception is for
# this component only, and for this one warning only.
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
