idf_component_register(
    SRCS "aos_dynapp.c" "aos_dynapp_compat.c" "aos_symbols.c"
    INCLUDE_DIRS "include"
    REQUIRES aos_ui aos_hal espressif__elf_loader espressif__esp_new_jpeg
    PRIV_REQUIRES esp_app_format spiffs
)

# Interceptamos esp_elf_malloc() para mandar los datos del cargador a PSRAM y
# dejar la RAM interna ejecutable entera para el .text de las apps.
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_elf_malloc" INTERFACE "-Wl,--wrap=esp_elf_free")

# The build compatibility identifier (docs/MODULE-ABI.md): computed at
# configure time from the same contract project_so() uses for the modules,
# into a header for aos_dynapp_compat.c and build/aos_compat.json, which
# tools/check_module.py compares each module with.
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    include("${CMAKE_CURRENT_LIST_DIR}/../elf_loader/aos_module_contract.cmake")
    aos_compat_generate("${CMAKE_BINARY_DIR}/aos_compat.json"
                        HEADER "${CMAKE_BINARY_DIR}/aos_compat/aos_compat_id.h")
    target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_BINARY_DIR}/aos_compat")
endif()
