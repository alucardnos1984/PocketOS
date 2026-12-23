cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Va ANTES de project(): despues, las flags de los componentes ya estan puestas.
include(${CMAKE_CURRENT_LIST_DIR}/components/aos_fonts/aos_fonts.cmake)

# The ELF goes out with every release (pocketos.elf.xz; amoledos.elf.xz
# before the Phase 4.2b rename), and
# its debug information carried the build machine's paths: the user's home
# and folders, ~10,000 times. They are written relative instead: the project
# as ".", the IDF as "/IDF" (what CONFIG_COMPILER_HIDE_PATHS_MACROS already
# does for __FILE__), and anything else under the home as "~" (the
# toolchain's own headers). gdb and tools/coredump.sh need the symbols, not
# where the sources were. CONFIG_APP_REPRODUCIBLE_BUILD would do it too, and
# would also take the build date out of the firmware's description.
idf_build_set_property(COMPILE_OPTIONS "-fdebug-prefix-map=${CMAKE_CURRENT_LIST_DIR}=." APPEND)
file(TO_CMAKE_PATH "$ENV{IDF_PATH}" _aos_idf_path)
idf_build_set_property(COMPILE_OPTIONS "-fdebug-prefix-map=${_aos_idf_path}=/IDF" APPEND)
# Windows need not define HOME. Never emit an empty prefix mapping.
set(_aos_home "$ENV{HOME}")
if(NOT _aos_home AND WIN32)
    set(_aos_home "$ENV{USERPROFILE}")
endif()
if(_aos_home)
    file(TO_CMAKE_PATH "${_aos_home}" _aos_home)
    idf_build_set_property(COMPILE_OPTIONS "-fdebug-prefix-map=${_aos_home}=~" APPEND)
endif()

# The firmware version is version.txt, next to this file, and nothing else
# (docs/VERSIONING.md). ESP-IDF reads it into the app descriptor and
# reconfigures whenever it changes; aos_hal_firmware_version() reads it back.
# Do not set PROJECT_VER here: it would shadow version.txt.
#
# Which commit a build came from is a separate thing, the build id
# (components/aos_version), worked out at every build rather than at
# configure time, so a later commit is never missed.

project(pocketos)

# Fixes to ESP-IDF that the release this builds with does not have, built
# from a patched copy in the build directory. The ESP-IDF installation is not
# touched; the script refuses any other ESP-IDF version or a modified file
# (tools/idf-patches/idf_patches.cmake, docs/BUILDING.md).
include(${CMAKE_CURRENT_LIST_DIR}/tools/idf-patches/idf_patches.cmake)

# RAM audit: building the IDF components that own IRAM code with -Os was
# measured at -4.5 K of IRAM in all (docs/RAM-AUDIT.md, section 7); not
# worth a bisection of its own, so it is not applied.

# Genera la tabla de simbolos que ven las apps dinamicas y habilita
# 'idf.py so' para compilar los .so de las apps.
include(elf_loader OPTIONAL)
