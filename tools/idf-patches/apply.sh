#!/bin/zsh
#
# Superseded (Phase 3.5). The ESP-IDF fixes this project needs are no longer
# applied to the ESP-IDF installation: the build compiles a patched copy in
# its own build directory (tools/idf-patches/idf_patches.cmake, run by the
# top-level CMakeLists.txt), and refuses an ESP-IDF tree whose files are not
# the pristine release's. See docs/BUILDING.md, "ESP-IDF patches".
#
# What is left here only reports. It never modifies anything:
#
#   ./tools/idf-patches/apply.sh       uses $IDF_PATH or ~/esp/esp-idf
#
# If an earlier version of this script patched your tree, restore the file
# with 'git checkout -- components/esp_hw_support/spi_bus_lock.c' inside the
# ESP-IDF tree; the build then applies the fix to its copy instead.
#
set -e
IDF=${IDF_PATH:-$HOME/esp/esp-idf}
HERE=${0:a:h}
echo "tools/idf-patches/apply.sh no longer patches ESP-IDF; the build does it on a copy."
python3 $HERE/spi_bus_lock.py --idf-path $IDF --idf-version 6.1.1 --output /dev/null --check \
    && echo "  $IDF: spi_bus_lock.c is pristine v6.1.1, the build will patch its copy"
