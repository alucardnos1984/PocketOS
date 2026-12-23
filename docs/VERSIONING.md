# Firmware versioning

How PocketOS firmware versions are numbered, where the number comes from and
where it is shown. Adopted 2026-12-23 by the owner.

## The convention

Versions are `MAJOR.MINOR.PATCH`, with an optional pre-release suffix:

| Stage | Form | When it changes |
| --- | --- | --- |
| Beta | `1.0.0-beta.N` | +1 for **each development firmware update the owner approves** for the board |
| Release candidate | `1.0.0-rc.N` | before the stable release, +1 per candidate |
| Stable | `1.0.0` | the first stable release |
| After 1.0.0 | `1.0.1`, `1.1.0`, `2.0.0` | patch for fixes, minor for compatible additions, major for incompatible changes |

The numbers have no leading zeros, and N starts at 1. `tools/check_flash.py`
warns about a version that does not follow this.

## Versions so far

| Version | Build | State |
| --- | --- | --- |
| `1.0.0-beta.1` | `5a42dde7` | the first full PocketOS firmware, on the board since 2026-12-22 ([PHASE42G-FULL-FIRMWARE-FLASH.md](PHASE42G-FULL-FIRMWARE-FLASH.md)). It predates this scheme, so it **shows `5a42dde7` as its version** everywhere; `1.0.0-beta.1` is its designation. |
| `1.0.0-beta.2` | `088bd634` | the 240 px layout fix, the boot logo ([BOOT-LOGO.md](BOOT-LOGO.md)) and this versioning. **On the board since 2026-12-23** (application slot only; settings kept). The first image to show its version. |
| `1.0.0-beta.3` | `be165bb0` | the boot logo's minimum time of two seconds and no touch while it is up ([BOOT-LOGO.md](BOOT-LOGO.md#timing)). Built and checked offline; **not flashed**. |

No tag has been created and no release published. A tag (for example
`v1.0.0-beta.2`) or a release is made only with the owner's approval, on
the commit whose image was flashed.

## One source: `version.txt`

The version is the single line of `version.txt` at the repository's root.
Nothing else sets it.

- ESP-IDF reads `version.txt` into the app descriptor of every build
  (`PROJECT_VER`), and reconfigures whenever the file changes.
- `aos_hal_firmware_version()` returns the descriptor's version. Every place
  that shows a version calls it.
- `PROJECT_VER` must not be set in CMake, and the version-from-Kconfig option
  must stay off. `tools/tests/test_version.py` checks both, and that the file
  is one line following the convention.

To change the version, edit `version.txt` in the commit that prepares the
approved update, and add the version's section to the changelog.

## The build id

A version names a release, but several development builds can share one.
The **build id** says which commit an image came from: `f20c5760`, or
`f20c5760-dirty` when the tree had uncommitted changes.

- `components/aos_version/build_id.cmake` works it out from git at every
  build, not at configure time, so a new commit is never missed. Tags are
  ignored, so it is always a commit. Without git it is `unknown`.
- It is kept in the image after the marker `PocketOS-build=`, where
  `tools/check_flash.py` reads it.
- An image for the board must come from a committed tree: `check_flash`
  warns about a `-dirty` build.

## Where the version is shown

| Place | Shows |
| --- | --- |
| Settings → About PocketOS (the row) | the version |
| Settings → About PocketOS (the page) | `PocketOS <version>`, then `Build <build id>` |
| Settings → Update | `PocketOS <version>` |
| Startup console | ESP-IDF's `App version: <version>` before `app_main`; then `PocketOS <version> (build <build id>) starting up` |
| Web portal, home page, System | `<version> · build <build id>` |
| Web portal, `/api/status` | `"version"` and `"build"` |
| Image metadata | the app descriptor's version; the build id after its marker; both printed by `tools/check_flash.py` |
| The boot logo | nothing: the logo carries no version |

The settings backup the portal exports, and the `User-Agent` of the
firmware's HTTP requests, also carry the version.

## Independent of the module compatibility identifier

The version and the build id are **not** inputs of the module
compatibility identifier (`PCOMPAT1-…`, [MODULE-ABI.md](MODULE-ABI.md)):

- changing the version does not change the identifier, and does not require
  rebuilding modules;
- a change that does change the identifier (the toolchain, LVGL, the
  exported symbols, the loader or the screen geometry) is decided on its
  own, whatever the version.

`components/aos_version`, like `components/aos_bootlogo`, is not one of the
libraries `tools/gen_symbols.py` exports, so modules see neither.
`tools/tests/test_version.py` checks that `compat_id.py` reads no version
and that neither component is exported.

## Known limitation: updates and pre-releases

The over-the-air comparison (`aos_update_newer()` in
`components/aos_hal/aos_update.c`) compares only `MAJOR.MINOR.PATCH`. It would
treat `1.0.0-beta.2` and `1.0.0-beta.3` as the same version. OTA, the Store
and manual firmware upload are disabled ([DISTRIBUTION.md](DISTRIBUTION.md)),
so nothing uses it today. It must learn to order `-beta.N` and `-rc.N`
before any update channel is turned on.

## On-board checks

| # | Check | Expected | 1.0.0-beta.2 (2026-12-23) |
| --- | --- | --- | --- |
| V1 | Settings: the About row | named "About PocketOS", value `1.0.0-beta.2` | **pass**, reported by the owner (no photo) |
| V2 | Settings → About PocketOS | `PocketOS 1.0.0-beta.2`, then `Build` and the flashed commit, then the board name | **pass** (photo): `PocketOS 1.0.0-beta.2`, `Build 088bd634`, `AMOLED-1.91-M V2`. The page has two layout defects, listed below |
| V3 | The console at boot, if it can be captured | `App version:      1.0.0-beta.2` before `app_main` | **pass**: on the first boot and on all five later starts |
| V4 | The portal, when a network is configured (deferred with F9) | `1.0.0-beta.2 · build <commit>` under System | **not run**: no network configured |

The About PocketOS page's layout defects, seen in the owner's photo and
reproduced in the desktop simulator (open, not fixed):

- the page title "About PocketOS" is too wide for its box, wraps to two
  lines and is clipped by the status bar;
- the label "Watchfaces (internal memory)" runs past the right edge of the
  screen.

For 1.0.0-beta.3 the same checks apply, with `1.0.0-beta.3` and its build.

With the boot-logo checks L1–L5 ([BOOT-LOGO.md](BOOT-LOGO.md)) and the
240 px layout checks, these are the acceptance of 1.0.0-beta.2. The open
1.0.0-beta.1 items stay open
([PHASE42G-FULL-FIRMWARE-FLASH.md](PHASE42G-FULL-FIRMWARE-FLASH.md#11-flash-and-acceptance-so-far-2026-12-22-to-23-paused)).
