# Firmware versioning

How PocketOS firmware versions are numbered, where the number comes from and
where it is shown. Adopted 2026-12-23 by the owner, and replaced the same
day by the policy below, starting with Beta 1.1.

## The convention (since Beta 1.1)

Each version has a **machine-readable** form, in `version.txt` and the image,
and a **display name** that people see:

| Stage | Machine-readable | Display | When it changes |
| --- | --- | --- | --- |
| Beta | `1.0.0-beta.M.m` | `Beta M.m` | the **major beta number M** for a significant development milestone, the **minor beta number m** for a group of improvements |
| Release candidate | `1.0.0-rc.N` | `1.0.0 RC N` | before the stable release, +1 per candidate |
| Stable | `1.0.0` | `1.0.0` | the first stable release |
| After 1.0.0 | `1.0.1`, `1.1.0`, `2.0.0` | the same | patch for fixes, minor for compatible additions, major for incompatible changes |

- The version does **not** change for every build or every change. Several
  builds share a version; their **build ids** (below) tell them apart.
- The current development version is **Beta 1.1**, `1.0.0-beta.1.1`.
- The display name is derived from the machine-readable form, never stored
  on its own: `aos_version_display_from()` in
  `components/aos_version/include/aos_version.h`.
  `tools/tests/test_version_display.py` checks it with a host C compiler.
- Numbers have no leading zeros. `tools/check_flash.py` warns about a version
  that follows neither this nor the historical form below.

### The previous convention (Beta 1 to Beta 3)

Until Beta 1.1, each approved development update took the next
`1.0.0-beta.N`. Those versions keep their metadata as they are (the table
below), and `check_flash` still accepts the form. Their display names are
`Beta 1`, `Beta 2` and `Beta 3`.

Under semantic versioning's ordering `1.0.0-beta.1.1` sorts **before**
`1.0.0-beta.2` and `1.0.0-beta.3`, although it is the newer development
version. Nothing compares versions today (see the known limitation below).
Any future update channel must account for this before it is enabled.

## Versions so far

| Version | Build | State |
| --- | --- | --- |
| `1.0.0-beta.1` | `5a42dde7` | the first full PocketOS firmware, on the board since 2026-12-22 ([PHASE42G-FULL-FIRMWARE-FLASH.md](PHASE42G-FULL-FIRMWARE-FLASH.md)). It predates this scheme, so it **shows `5a42dde7` as its version** everywhere; `1.0.0-beta.1` is its designation. |
| `1.0.0-beta.2` | `088bd634` | the 240 px layout fix, the boot logo ([BOOT-LOGO.md](BOOT-LOGO.md)) and this versioning. **On the board since 2026-12-23** (application slot only; settings kept). The first image to show its version. |
| `1.0.0-beta.3` | `be165bb0` | the boot logo's minimum time of two seconds and no touch while it is up ([BOOT-LOGO.md](BOOT-LOGO.md#timing)). Built and checked offline; **not flashed**. |
| `1.0.0-beta.1.1` (Beta 1.1) | each commit | in development: the PocketOS interface, the reliability corrections and the cleanup of inherited features. Not flashed. |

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
| Settings → About PocketOS (the row) | the display name, `Beta 1.1` |
| Settings → About PocketOS (the page) | `PocketOS Beta 1.1`, then the version `1.0.0-beta.1.1`, then `Build <build id>` |
| Settings → Update | `PocketOS Beta 1.1` |
| Startup console | ESP-IDF's `App version: <version>` before `app_main`; then `PocketOS Beta 1.1 (<version>, build <build id>) starting up` |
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
treat `1.0.0-beta.2`, `1.0.0-beta.3` and `1.0.0-beta.1.1` as the same
version. OTA, the Store
and manual firmware upload are disabled ([DISTRIBUTION.md](DISTRIBUTION.md)),
so nothing uses it today. It must learn to order the pre-releases, including
the change of convention at Beta 1.1, before any update channel is turned on.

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
