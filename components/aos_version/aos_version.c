/*
 * PocketOS - the build identifier (see aos_version.h).
 */
#include "aos_version.h"
#include "aos_build_id.h"      /* generated at every build by build_id.cmake */
#include "esp_app_desc.h"

/* Kept whole in the image, marker included: tools/check_flash.py reads the
 * build from it, and warns about a "-dirty" one. */
#define AOS_BUILD_MARKER "PocketOS-build="

__attribute__((used))
static const char s_build[] = AOS_BUILD_MARKER AOS_BUILD_ID;

const char *aos_version_build(void)
{
    return s_build + sizeof(AOS_BUILD_MARKER) - 1;
}

const char *aos_version_display(void)
{
    static char s_display[40];
    if (!s_display[0]) {
        aos_version_display_from(esp_app_get_description()->version,
                                 s_display, sizeof(s_display));
    }
    return s_display;
}
