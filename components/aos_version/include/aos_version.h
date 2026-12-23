/*
 * PocketOS - which build this is (docs/VERSIONING.md).
 *
 * Two different things:
 *
 *  - the VERSION, "1.0.0-beta.1.1": the one source is version.txt at the
 *    repository's root. ESP-IDF puts it in the app descriptor, and
 *    aos_hal_firmware_version() reads it from there. It is the
 *    machine-readable form; people are shown its display name, "Beta 1.1",
 *    which is derived from it here and never stored anywhere else.
 *  - the BUILD, "f20c5760" or "f20c5760-dirty": the git commit the image
 *    was built from, worked out at every build (build_id.cmake), so two
 *    development builds of the same version can be told apart.
 *
 * Neither is part of the module compatibility identifier.
 *
 * Firmware-internal: this component is not in tools/gen_symbols.py's library
 * list, so modules see none of it.
 */
#pragma once

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The display name of a version string (docs/VERSIONING.md):
 *
 *   "1.0.0-beta.1.1" -> "Beta 1.1"      "1.0.0-beta.3" -> "Beta 3"
 *   "1.0.0-rc.2"     -> "1.0.0 RC 2"    "1.2.0"        -> "1.2.0"
 *
 * Anything else (a commit id from before version.txt, a malformed string) is
 * shown as it is. Pure, so the firmware and the simulator share it. */
static inline void aos_version_display_from(const char *version, char *out, size_t len)
{
    if (!out || !len) {
        return;
    }
    if (!version) {
        version = "";
    }
    const char *dash = strchr(version, '-');
    if (dash && strncmp(dash + 1, "beta.", 5) == 0 && dash[6]) {
        snprintf(out, len, "Beta %s", dash + 6);
    } else if (dash && strncmp(dash + 1, "rc.", 3) == 0 && dash[4]) {
        snprintf(out, len, "%.*s RC %s", (int)(dash - version), version, dash + 4);
    } else {
        snprintf(out, len, "%s", version);
    }
}

/* The running firmware's display name, "Beta 1.1". */
const char *aos_version_display(void);

/* The git commit of this build, "-dirty" appended when the tree had
 * uncommitted changes; "unknown" without git. */
const char *aos_version_build(void);

#ifdef __cplusplus
}
#endif
