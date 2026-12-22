get_filename_component(aos_root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
if(NOT DEFINED AOS_FIRMWARE_BUILD)
    set(AOS_FIRMWARE_BUILD "${aos_root}/build")
endif()
# blobs.c is written by make_blobs.py (run.ps1) before the build.
idf_component_register(
    SRCS "compat_test_main.c"
         "${aos_root}/components/aos_dynapp/aos_dynapp_compat.c"
         "${CMAKE_BINARY_DIR}/blobs/blobs.c"
    INCLUDE_DIRS "." "${aos_root}/components/aos_dynapp/include" "${AOS_FIRMWARE_BUILD}/aos_compat"
)
