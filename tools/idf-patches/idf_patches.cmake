# PocketOS: fixes to ESP-IDF this firmware needs and the release it builds
# with does not have, applied to a copy in the build directory. The ESP-IDF
# installation is never modified. Included by the top-level CMakeLists.txt
# after project(), when every component's library target exists.
#
# 0001 spi_bus_lock.c (esp_hw_support): upstream commit a16c0037, the
#      acquiring_dev race in bg_exit_core() (espressif/esp-idf#18527).
#      tools/idf-patches/spi_bus_lock.py checks the ESP-IDF version and the
#      pristine file's SHA-256, applies the hunks, checks the result's SHA-256
#      and writes the copy only when it changes. Any failure stops the
#      configure step with the reason.

idf_build_get_property(_aos_python PYTHON)
idf_build_get_property(_aos_idf_path IDF_PATH)
set(_aos_idf_version "${IDF_VERSION_MAJOR}.${IDF_VERSION_MINOR}.${IDF_VERSION_PATCH}")
set(_aos_patch_dir "${CMAKE_BINARY_DIR}/idf_patches")
set(_aos_spi_script "${CMAKE_CURRENT_LIST_DIR}/spi_bus_lock.py")
set(_aos_spi_original "${_aos_idf_path}/components/esp_hw_support/spi_bus_lock.c")
set(_aos_spi_patched "${_aos_patch_dir}/spi_bus_lock.c")

execute_process(COMMAND "${_aos_python}" "${_aos_spi_script}"
                        --idf-path "${_aos_idf_path}"
                        --idf-version "${_aos_idf_version}"
                        --output "${_aos_spi_patched}"
                RESULT_VARIABLE _aos_rc
                OUTPUT_VARIABLE _aos_out
                ERROR_VARIABLE _aos_err
                OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT _aos_rc EQUAL 0)
    message(FATAL_ERROR "ESP-IDF patch 0001 (spi_bus_lock.c) failed: ${_aos_err}")
endif()
message(STATUS "ESP-IDF patch 0001: ${_aos_out}")
set_property(DIRECTORY "${CMAKE_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${_aos_spi_script}" "${_aos_spi_original}" "${CMAKE_CURRENT_LIST_FILE}")

# Swap the source in esp_hw_support's library. The copy keeps the name
# spi_bus_lock.c, so the archive member and any linker fragment that names
# the object still match it; the target's include directories are the ones
# the original was compiled with.
idf_component_get_property(_aos_hw_lib esp_hw_support COMPONENT_LIB)
get_target_property(_aos_sources ${_aos_hw_lib} SOURCES)
set(_aos_found 0)
set(_aos_new_sources "")
foreach(_src IN LISTS _aos_sources)
    get_filename_component(_abs "${_src}" ABSOLUTE BASE_DIR "${_aos_idf_path}/components/esp_hw_support")
    file(TO_CMAKE_PATH "${_abs}" _abs)
    file(TO_CMAKE_PATH "${_aos_spi_original}" _orig)
    if(_abs STREQUAL _orig)
        list(APPEND _aos_new_sources "${_aos_spi_patched}")
        math(EXPR _aos_found "${_aos_found} + 1")
    else()
        list(APPEND _aos_new_sources "${_src}")
    endif()
endforeach()
if(NOT _aos_found EQUAL 1)
    message(FATAL_ERROR "ESP-IDF patch 0001: spi_bus_lock.c is in ${_aos_hw_lib}'s sources "
                        "${_aos_found} times instead of once; the patch cannot be applied")
endif()
set_property(TARGET ${_aos_hw_lib} PROPERTY SOURCES "${_aos_new_sources}")
message(STATUS "ESP-IDF patch 0001: ${_aos_hw_lib} builds ${_aos_spi_patched}")
