# Runs the firmware's module compatibility reader (components/aos_dynapp/
# aos_dynapp_compat.c, the real file) on known-good and known-bad modules,
# in QEMU. See README.md; tools/compat_test/run.ps1 does all of it.
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(compat_test)
