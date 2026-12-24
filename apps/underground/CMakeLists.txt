cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(underground)

include(${CMAKE_CURRENT_LIST_DIR}/../common.cmake)

# Builds underground.so (a card module) instead of a firmware image.
include(elf_loader)
project_so(underground)
