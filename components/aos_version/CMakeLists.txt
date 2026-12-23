# The build identifier (aos_version.h). The VERSION itself is version.txt at
# the repository's root, which ESP-IDF reads into the app descriptor.
# Firmware-internal: this library is not in tools/gen_symbols.py's
# DEFAULT_LIBS, so modules see none of it.
idf_component_register(
    SRCS "aos_version.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_app_format
)

idf_build_get_property(_aos_repo PROJECT_DIR)
set(_aos_build_id "${CMAKE_CURRENT_BINARY_DIR}/aos_build_id.h")
add_custom_target(aos_build_id
    COMMAND ${CMAKE_COMMAND} -DREPO=${_aos_repo} -DOUT=${_aos_build_id}
            -P ${CMAKE_CURRENT_LIST_DIR}/build_id.cmake
    BYPRODUCTS ${_aos_build_id}
    COMMENT "PocketOS build id"
    VERBATIM)
add_dependencies(${COMPONENT_LIB} aos_build_id)
target_include_directories(${COMPONENT_LIB} PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
