# PocketOS bring-up image for the Waveshare ESP32-S3-Touch-AMOLED-1.91-M V2
# (docs/PHASE42-BOARD-SUPPORT-PLAN.md, section 7; docs/PHASE42C-FIRST-FLASH.md).
#
# A separate, minimal ESP-IDF project: the board layer of the firmware
# (components/aos_board) and one test program. No Wi-Fi, no Bluetooth, no
# TinyUSB, no audio, no module loader, no apps. It never formats the card.
cmake_minimum_required(VERSION 3.16)

set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../components/aos_board")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# The same debug-path hygiene as the firmware: no build-machine paths in the ELF.
idf_build_set_property(COMPILE_OPTIONS "-fdebug-prefix-map=${CMAKE_CURRENT_LIST_DIR}=." APPEND)
file(TO_CMAKE_PATH "$ENV{IDF_PATH}" _bu_idf_path)
idf_build_set_property(COMPILE_OPTIONS "-fdebug-prefix-map=${_bu_idf_path}=/IDF" APPEND)

project(pocketos_bringup)

# The firmware's ESP-IDF fix for the SPI bus lock race, for parity.
include(${CMAKE_CURRENT_LIST_DIR}/../idf-patches/idf_patches.cmake)
