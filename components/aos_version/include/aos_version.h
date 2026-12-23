/*
 * PocketOS - which build this is (docs/VERSIONING.md).
 *
 * Two different things:
 *
 *  - the VERSION, "1.0.0-beta.2": the one source is version.txt at the
 *    repository's root. ESP-IDF puts it in the app descriptor, and
 *    aos_hal_firmware_version() reads it from there. Everything that shows
 *    a version shows that one.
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

#ifdef __cplusplus
extern "C" {
#endif

/* The git commit of this build, "-dirty" appended when the tree had
 * uncommitted changes; "unknown" without git. */
const char *aos_version_build(void);

#ifdef __cplusplus
}
#endif
