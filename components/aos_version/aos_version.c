/*
 * PocketOS - the build identifier (see aos_version.h).
 */
#include "aos_version.h"
#include "aos_build_id.h"      /* generated at every build by build_id.cmake */

/* Kept whole in the image, marker included: tools/check_flash.py reads the
 * build from it, and warns about a "-dirty" one. */
#define AOS_BUILD_MARKER "PocketOS-build="

__attribute__((used))
static const char s_build[] = AOS_BUILD_MARKER AOS_BUILD_ID;

const char *aos_version_build(void)
{
    return s_build + sizeof(AOS_BUILD_MARKER) - 1;
}
