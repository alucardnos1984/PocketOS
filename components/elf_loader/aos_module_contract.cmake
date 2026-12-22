# PocketOS: the build contract between the firmware and its dynamic modules.
#
# Included by components/aos_dynapp (the firmware side) and by project_so() in
# elf_loader.cmake (the module side), so that both compute the build
# compatibility identifier from one definition. docs/MODULE-ABI.md explains
# the scheme; tools/compat_id.py lists exactly what goes into it.

# Code generation flags every module object is compiled with. They are part of
# the identifier, so changing them makes the firmware refuse every module
# built before the change.
#
#   -fPIC                        the loader relocates .so files, it does not
#                                link them
#   -Os -ffunction-sections
#   -fdata-sections              size, and --gc-sections (elf_loader.cmake)
#   -mdisable-hardware-atomics   module data lives in PSRAM, where the S3's
#                                S32C1I instruction is unsafe; atomics become
#                                calls into the firmware's esp_libc, as they
#                                are for the firmware itself
#                                (CONFIG_STDATOMIC_S32C1I_SPIRAM_WORKAROUND)
set(AOS_MODULE_CODEGEN_FLAGS
    -fPIC
    -Os
    -ffunction-sections
    -fdata-sections
    -mdisable-hardware-atomics)

# Bump when the loader's behaviour changes in a way the version and relocation
# set do not show (a fix to how a section is mapped, for instance). It makes
# every module built before the change unverified for the new firmware.
set(AOS_LOADER_CONTRACT_REVISION 1)

set(AOS_MODULE_CONTRACT_DIR "${CMAKE_CURRENT_LIST_DIR}")
get_filename_component(AOS_MODULE_CONTRACT_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(AOS_COMPAT_TOOL "${AOS_MODULE_CONTRACT_ROOT}/tools/compat_id.py")

# aos_compat_generate(<out_json> [HEADER <file>] [NOTE <file>] [RESULT <var>])
#
# Runs tools/compat_id.py at configure time. Everything it reads is also a
# CMAKE_CONFIGURE_DEPENDS, so a regenerated symbol table, a new sdkconfig or a
# change of this file reconfigures and recomputes the identifier.
function(aos_compat_generate out_json)
    cmake_parse_arguments(ARG "" "HEADER;NOTE;RESULT" "" ${ARGN})

    idf_build_get_property(python PYTHON)
    idf_build_get_property(target IDF_TARGET)
    idf_build_get_property(sdkconfig SDKCONFIG)
    if(CONFIG_IDF_TARGET_ARCH_XTENSA)
        set(arch xtensa)
    elseif(CONFIG_IDF_TARGET_ARCH_RISCV)
        set(arch riscv)
    else()
        message(FATAL_ERROR "aos_compat_generate: unknown target architecture")
    endif()

    # LVGL comes from the component manager, as lvgl__lvgl.
    idf_component_get_property(lvgl_dir lvgl__lvgl COMPONENT_DIR)
    if(NOT lvgl_dir)
        message(FATAL_ERROR "aos_compat_generate: the lvgl__lvgl component is not in this build")
    endif()

    string(REPLACE ";" " " flags "${AOS_MODULE_CODEGEN_FLAGS}")
    set(cmd "${python}" "${AOS_COMPAT_TOOL}" generate
            --cc "${CMAKE_C_COMPILER}"
            --idf-version "${IDF_VERSION_MAJOR}.${IDF_VERSION_MINOR}.${IDF_VERSION_PATCH}"
            --target "${target}"
            --arch "${arch}"
            --sdkconfig "${sdkconfig}"
            --lvgl-dir "${lvgl_dir}"
            --codegen-flags "${flags}"
            --loader-revision "${AOS_LOADER_CONTRACT_REVISION}"
            --out-json "${out_json}")
    if(ARG_HEADER)
        list(APPEND cmd --out-header "${ARG_HEADER}")
    endif()
    if(ARG_NOTE)
        list(APPEND cmd --out-note "${ARG_NOTE}")
    endif()

    execute_process(COMMAND ${cmd}
                    RESULT_VARIABLE rc
                    OUTPUT_VARIABLE id
                    ERROR_VARIABLE err
                    OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "tools/compat_id.py failed (${rc}): ${err}")
    endif()

    set_property(DIRECTORY "${CMAKE_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                 "${AOS_COMPAT_TOOL}"
                 "${AOS_MODULE_CONTRACT_ROOT}/tools/module_sync.py"
                 "${AOS_MODULE_CONTRACT_DIR}/aos_module_contract.cmake"
                 "${AOS_MODULE_CONTRACT_DIR}/idf_component.yml"
                 "${AOS_MODULE_CONTRACT_DIR}/src/arch/esp_elf_xtensa.c"
                 "${AOS_MODULE_CONTRACT_ROOT}/components/aos_dynapp/aos_symbols.c"
                 "${AOS_MODULE_CONTRACT_ROOT}/components/aos_ui/include/aos_app.h"
                 "${AOS_MODULE_CONTRACT_ROOT}/components/aos_ui/include/aos_watchface.h"
                 "${AOS_MODULE_CONTRACT_ROOT}/components/aos_hal/include/aos_hal.h"
                 "${lvgl_dir}/lv_version.h"
                 "${sdkconfig}")
    message(STATUS "PocketOS build compatibility identifier: ${id}")
    if(ARG_RESULT)
        set(${ARG_RESULT} "${id}" PARENT_SCOPE)
    endif()
endfunction()
