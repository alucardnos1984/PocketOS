# Project status

PocketOS is a fork of AmoledOS (charliejgallo/ESP32S3_AmoledOS) being moved to
ESP-IDF 6.1.1 and, after that, ported to the **Waveshare
ESP32-S3-Touch-AMOLED-1.91-M** (SKU 28871). This page is the current state of
that work: what is done, what is verified and how, and what must not be done
yet. It is kept in the repository so that nothing essential lives only in a
person's notes or an assistant's memory.

Last updated: 2026-12-22, full-firmware preparation (Phase 4.2g, offline). **Milestone: the first PocketOS code booted on the 1.91-M V2.** The owner accepted the first results (`67f154ad`): the display, QIO flash, the initial memory stability and the initial thermal observations. Touch and the IMU are partial. Phase 4.2d (touchscreen validation): the revised diagnostic application (`32b81ec1`) was flashed with approval and the touch was measured; the owner stopped the guided tests part-way. The touch-map fix (`6d404f21`) and the investigation records are approved and pushed. **Full firmware: prepared offline, not flashed** ([PHASE42G-FULL-FIRMWARE-FLASH.md](PHASE42G-FULL-FIRMWARE-FLASH.md)): a clean build of `5a42dde7`, the flash procedure and the acceptance plan await the owner's approval. The remaining stand-alone diagnostic tests are deferred, not cancelled.

## Targets

| | |
| --- | --- |
| Framework | ESP-IDF **v6.1.1**, target `esp32s3` |
| Compiler | GCC 15.2.0 (`esp-15.2.0_20251204`) |
| C library | Newlib (selected in `sdkconfig.defaults`; ESP-IDF 6 defaults to Picolibc) |
| Crypto | Mbed TLS 4.1.1 / PSA Crypto |
| Branch | `migration/esp-idf-6.1` on GitHub (alucardnos1984/PocketOS); not merged into `main` |
| Hardware (port target) | Waveshare ESP32-S3-Touch-AMOLED-1.91-M: ESP32-S3 rev v0.2, 16 MB XMC flash, 8 MB embedded PSRAM (verified on the board); board version **V2** (SDMMC microSD on GPIO9/42/8, verified); microSD ≥ 8 GB (the owner's card: 32 GB); 1000 mAh LiPo (not connected) |

[HARDWARE.md](HARDWARE.md) maps the 1.91-M, marking each finding as verified
on the board, seen on the PCB, or taken from Waveshare's schematic and
examples, and compares it with the inherited 1.8" board. The owner's board was
identified with read-only commands and its full flash backed up and verified
([RECOVERY.md](RECOVERY.md)). The **code** still
describes the 1.8" board: no pin, panel or power assumption has been changed
yet, and the current firmware must not be flashed on the 1.91-M
([PHASE4-HARDWARE-REPORT.md](PHASE4-HARDWARE-REPORT.md)).

## Phases

| Phase | Scope | State |
| --- | --- | --- |
| 1 | Dependencies and build system for ESP-IDF 6.1.1 | done |
| 2 | Mbed TLS 4 / PSA (HTTPS, OTA and Store hashing, link keys, MD5), removed Wi-Fi FTM field, IDF 6 header moves | done; firmware builds |
| — | Move the working copy to a path without spaces | done (see below) |
| 3 | Dynamic module ABI and module build migration | done, reviewed — [MODULE-ABI.md](MODULE-ABI.md), [PHASE3-MODULE-REPORT.md](PHASE3-MODULE-REPORT.md) |
| 3.5 | Stabilization and independence: build compatibility identifier, PSRAM atomics, inherited defects, loader pin, Store/OTA/portal upload off and repointed, SPI bus-lock patch, app inventory | **done, approved 2026-12-22**, committed and pushed as a checkpoint — [PHASE35-STABILIZATION-REPORT.md](PHASE35-STABILIZATION-REPORT.md), [APP_INVENTORY.md](APP_INVENTORY.md), [DISTRIBUTION.md](DISTRIBUTION.md) |
| 4.1 | Hardware identification, factory backup, recovery procedure, board mapping, battery charging investigation, IRAM investigation, C++ SDK plan | **done, approved 2026-12-22**. Chip, flash, PSRAM and security identified on the board; 16 MB backup made twice, identical and verified; board version (V1/V2) not yet identified ([PHASE4-HARDWARE-REPORT.md](PHASE4-HARDWARE-REPORT.md), [HARDWARE.md](HARDWARE.md), [RECOVERY.md](RECOVERY.md), [CPP_MODULE_SDK.md](CPP_MODULE_SDK.md)) |
| 4.2a | Board-version test with the factory firmware, TE/SDO investigation, measurement equipment checklist, board-support plan | **done, approved 2026-12-22**, committed as `9f9d532e`. microSD test passed, and the USB console agrees with the V2 SDMMC code: **V2 is the working configuration**; TE/SDO wiring electrically unresolved ([PHASE42A-VERIFICATION-REPORT.md](PHASE42A-VERIFICATION-REPORT.md), [PHASE42-BOARD-SUPPORT-PLAN.md](PHASE42-BOARD-SUPPORT-PLAN.md), [HARDWARE.md](HARDWARE.md#equipment-checklist-phase-42a)) |
| 4.2b | Board layer for the 1.91-M (plan steps 4.2c and 4.2d): pins and safe GPIO init, RM67162, FT3168, QMI8658, SDMMC, battery ADC, stubs for the missing hardware, PocketOS names, security changes, bring-up image, flashing safeguards | **done, approved 2026-12-22**, committed (`e02132f3`…, see the report's section 16); compiled and statically verified; the bring-up image has since run on the board (Phase 4.2c). New module identifier `PCOMPAT1-93f75a5a…ddf5f4` (the display geometry is now an input), accepted. ([PHASE42B-IMPLEMENTATION-REPORT.md](PHASE42B-IMPLEMENTATION-REPORT.md)) |
| 4.2c | First flash of the bring-up image (plan step 4.2e) and its acceptance checklist | **flashed and tested 2026-12-22; first results accepted** (`67f154ad`). Touch investigation: [section 14](PHASE42C-FIRST-FLASH.md#14-touch-investigation-2026-12-22); Phase 4.2d: the revised diagnostic application (`32b81ec1`) is on the board; results in [section 15](PHASE42C-FIRST-FLASH.md#15-touchscreen-validation-phase-42d-2026-12-22). The image was written and verified, boots in QIO and ran for about an hour with no reset. I2C, the IMU chip, the display (colours, orientation, grid, brightness) and the touch mapping and range pass. **Still open:** a touch read error every ~3.4 s, touch accuracy, the IMU axes, the corner radius, the card and deep sleep. ([PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md#13-first-flash-and-diagnostic-results-2026-12-22)) |
| 4.2g | Full PocketOS firmware on the board (plan step 4.2g), ahead of the deferred card stress tests (4.2f) | **flashed 2026-12-22** with the owner's approval (NVS-only erase, `5a42dde7`, verified, designated **1.0.0-beta.1**): the first complete boot of the full firmware. **Acceptance paused by the owner on 2026-12-23**, not cancelled: F8 pass, F2 pass with layout defects, F1 and F12 fail (cold-boot freeze, no USB console), the rest partial or not run ([section 11](PHASE42G-FULL-FIRMWARE-FLASH.md#11-flash-and-acceptance-so-far-2026-12-22-to-23-paused)). Followed by **1.0.0-beta.2**, below |
| 4.2g, beta.2 | 1.0.0-beta.2 on the board: the 240 px layout fix `c63450d3`, the boot logo ([BOOT-LOGO.md](BOOT-LOGO.md)) and versioning ([VERSIONING.md](VERSIONING.md)) | **flashed 2026-12-23** with the owner's approval (application slot only, settings kept, verified, `088bd634`). V1–V3 pass; menu, Settings and quick tiles fit; five controlled restarts all good; About PocketOS page has two layout defects; the logo was too brief to judge. **1.0.0-beta.3** (`be165bb0`, the logo's two-second minimum) built offline, not flashed ([section 12](PHASE42G-FULL-FIRMWARE-FLASH.md#12-100-beta2-on-the-board-2026-12-23)) |
| Beta 1.1 | `1.0.0-beta.1.1`: category launcher, Minimal lock screen, Personalization and packages, System Monitor, File Manager, English only; decisions D-1 to D-22 taken ([BETA11-REPORT.md](BETA11-REPORT.md)) | **built and tested offline 2026-12-23, not flashed, not pushed**. Simulator and QEMU only; the image is 16.7 % smaller than Beta 3; the module symbol table and compatibility identifier are unchanged. Everything that needs the board is listed in the report |
| 4.2d– | Meter checks, stress tests, all 115 modules rebuilt (after orientation, touch and geometry are validated), the battery | not started; needs owner approval for each step that touches the board |

### Why the path must not contain spaces

`espressif/esp_audio_codec` passes its library directory to the linker without
quotes, so a checkout under a path with a space fails to link
(`cannot find …/lib/esp32s3`). The working copy was moved to a path without
spaces; nothing in the repository was patched around it. An upstream report
is drafted and **not filed**. The build scripts refuse a path with spaces.

## Building

* Firmware on Windows: `tools/build_firmware.ps1` (activates the given ESP-IDF
  for its own process; changes nothing global).
* Modules on Windows: `tools/build_apps.ps1`; macOS/Linux: `tools/build_apps.sh`.
  Both need the firmware built first. See [MODULE-ABI.md](MODULE-ABI.md).
* Everything else: [BUILDING.md](BUILDING.md).

Machine-specific locations (the ESP-IDF, tools and Python paths of the
development workstation) are recorded in the untracked
`docs/internal/ESP_IDF_6_MIGRATION_PROGRESS.md`, not here.

## Product direction

Approved at the checkpoint and recorded in
[PRODUCT_REQUIREMENTS.md](PRODUCT_REQUIREMENTS.md):

* PocketOS is a standalone handheld entertainment and utility device, not a
  smartwatch.
* Priorities:
  * games and retro emulation, including a Zuma-inspired marble shooter;
  * Wi-Fi and BLE discovery and authorized diagnostics;
  * clock, calendar, timers and utilities;
  * battery and system monitoring;
  * an app-oriented home screen.
* Exclusions:
  * no iPhone notifications or notification mirroring;
  * no Plants vs Zombies or Angry Birds.
* Watchfaces become apps, clock styles, widgets or screensavers, with
  removals approved one by one. None of this has started.
* The permanent language policy:
  * C for the firmware;
  * C and C++ for native apps and games (C++ modules need loader and build
    work first, see [MODULE-ABI.md](MODULE-ABI.md#c-modules));
  * Python for host tools;
  * HTML, CSS and JavaScript for the web interface;
  * Lua and MicroPython only as optional scripting.

## Verified, and how

Three kinds of validation are kept apart:

* **Static**: built, linked, inspected or checked by a host tool.
* **Emulator**: run in Espressif's QEMU for the ESP32-S3.
* **Hardware**: run on the physical board. The only hardware results so far are
  the read-only identification and the factory backup (Phase 4.1); no PocketOS
  code has run on a board.

| What | How | Kind |
| --- | --- | --- |
| Firmware builds | official build, exit 0, the same three warnings as before | static |
| Firmware fits | Phase 4.2b (`e3c17add`): `pocketos.bin` 4,384,752 B in a 5 MB OTA slot, 16.4 % free (Phase 3.5: `amoledos.bin` 0x43DF40) | static |
| Internal RAM | Phase 4.2b: DIRAM 41.90 % used at link time, 198,577 B free (Phase 3.5: 42.05 %); IRAM 100 % as before | static |
| Bring-up image (Phase 4.2b) | `tools/bringup` (`e3c17add`): 437,536 B; no Wi-Fi, BT, TinyUSB, LVGL or audio; builds with no warnings; writes to the card only on a console command | static |
| Flash arguments | `tools/check_flash.py build` passes for both images: files at their partitions' offsets, no overlap, headers match the arguments, no encryption, secure boot or virtual eFuses | static |
| Symbol table | 2,987 symbols (Phase 3: 2,978, plus the eight atomic libcalls and `aos_update_enabled`); regenerating from the build gives a byte-identical table; all defined in the ELF | static |
| Build compatibility identifier | Phase 4.2b: `PCOMPAT1-93f75a5a152a490b655eaddd94ddf5f4` (schema 2, with the display geometry); recomputed without it, it is exactly the Phase 3.5 identifier, so symbols, toolchain and ABI are unchanged; `tools/tests` 28/28; a 4-module smoke build passes. Phase 3.5: `PCOMPAT1-8abb21c3bac8a5c7805fae7f9f76947c`; the firmware's reader in Espressif's QEMU (ESP32-S3) 21/21 (4 real modules accepted; a Phase 3 module refused as legacy; a module of another build refused as a mismatch; 15 altered or synthetic files) | static, emulator |
| Modules | Phase 3.5 firmware: all 115 (74 apps, 40 watchfaces, 1 loader test) rebuilt and checked: **115/115 pass** every check, including the identifier and the atomics check; each grew by the 96–100 B identifier section only ([PHASE35-STABILIZATION-REPORT.md](PHASE35-STABILIZATION-REPORT.md)) | static |
| PSRAM atomics | no `S32C1I` left in DOOM, Game Boy, NES; the libcalls run from IRAM with an internal-RAM lock | static |
| Upstream independence | no upstream repository, release or manifest name in the firmware image; OTA download, Store install and portal firmware upload compiled off; `esp_ota_begin()` not linked | static |
| SPI bus-lock fix | ESP-IDF commit a16c0037 applied to a build-local copy, version- and hash-checked; ESP-IDF installation unchanged | static |
| Firmware reproducible (Phase 3) | a clean build into a fresh directory gives the same image apart from the compile time in the app descriptor and the hashes over it | static |
| TLS, OTA, Store, link (Phase 2) | code review of the PSA changes: certificate verification unchanged, hash failures refuse the image | static |
| Board identification and factory backup (Phase 4.1) | esptool/espefuse 5.7.0, read-only: ESP32-S3 v0.2, 8 MB PSRAM, 16 MB flash, no secure boot or encryption; two 16 MB reads byte-identical, `verify-flash` against the chip matched ([RECOVERY.md](RECOVERY.md)) | hardware (read-only) |

**No PocketOS code has run on a board.** Apart from the read-only board
identification, every result above is a build or inspection result; none
shows that the firmware boots or that a module runs.

## Open risks

| Risk | Where | Note |
| --- | --- | --- |
| Nothing has run on hardware | everything | the identifier gate, the atomics change and the SPI fix are verified statically and in the emulator only |
| No firmware authenticity | images and catalogues are not signed; no secure boot | every firmware install path (OTA download, portal upload, rollback to the other slot) is off by default until a design exists ([DISTRIBUTION.md](DISTRIBUTION.md)); serial flashing is unrestricted |
| Display adaptation | all modules | laid out for 368 × 448; the target is 240 × 536 ([APP_INVENTORY.md](APP_INVENTORY.md)) |
| No audio hardware | target board | the schematic has no codec, speaker, microphone or buzzer; audio modules must degrade |
| ESP-IDF upgrade | `tools/idf-patches` | the SPI patch refuses any version but 6.1.1, on purpose; drop it once the fix is released |
| GCC 15 code-generation changes reach modules | `project_so()` flags | `{0}` unions, `malloc` DCE; ESP-IDF restores the old behaviour for the firmware only |
| Panel TE/SDO wiring on V2 | GPIO9 (SD CLK), GPIO8 (SD D0) | the card works alongside the running panel, so neither line is held or driven; whether the panel pins are wired there is electrically unresolved; TE stays off and the panel is never read ([HARDWARE.md](HARDWARE.md#display-and-microsd-coexistence)) |
| Battery charging exceeds the policy as built | 4054-family charger, PROG 1 kΩ (schematic) | about 1 A against the approved 300 mA preferred / 500 mA ceiling ([PRODUCT_REQUIREMENTS.md](PRODUCT_REQUIREMENTS.md#battery-charging-policy-permanent-hardware-requirement)); not firmware-controllable; needs an approved resistor change and a measurement; charger identity unconfirmed; polarity printed but not measured; **do not connect the battery** |
| No PMU, RTC or power switch on the target | 1.91-M | battery by voltage only (GPIO1); no charge state; no cell temperature sensing; the firmware must cut off at low voltage |
| Inherited firmware unsafe on the target | `bsp_audio_init()`, 1.8" BSP pins | drives GPIO45/46 (IMU interrupts) and GPIO8/9 (card and panel); must not be flashed on the 1.91-M. Removed from the build in Phase 4.2b; the stale `build/amoledos.*` images were deleted, and `tools/check_flash.py` refuses an AmoledOS image |
| Battery presence undetectable | 1.91-M | no presence, VBUS or charger-state line reaches the ESP32; `CONFIG_AOS_BOARD_BATTERY_FITTED` (default no) declares it, and with no battery declared no voltage can trigger a warning or shutdown ([PHASE42B-IMPLEMENTATION-REPORT.md](PHASE42B-IMPLEMENTATION-REPORT.md#5-battery-what-the-firmware-does-and-does-not-know)) |
| Upstream names left | the simulator binary `amoledos_sim`; the scanner module's `amoledos.local/red` text | not flashing paths; the module text changes with the module rebuild |
| Remaining firmware warnings | `aos_hal_esp32.c` (deprecated `esp_sleep_get_wakeup_cause`), `aos_app_settings.c` (two unused functions) | harmless at build time |
| Untested tooling | `tools/build_apps.sh`, `tools/update_harness.c`, `tools/gen_store.py` end to end | written or updated, never run in this migration (no catalogue published) |
| C++ modules | `project_so()`, the loader, the symbol table | policy allows them; not supported yet ([MODULE-ABI.md](MODULE-ABI.md#c-modules)) |

### Open issues (updated 2026-12-23, not being fixed yet)

The board runs **1.0.0-beta.2** (`088bd634`). **1.0.0-beta.3** (`be165bb0`)
is built and checked offline, not flashed. By the owner's decision these
stay open and are not being worked on until approved:

| Issue | State | Where |
| --- | --- | --- |
| USB connectivity during normal operation | no console output after `app_main`; flashing tools cannot reach the chip while PocketOS runs; download mode needs BOOT held at plug-in. The port stays listed on the computer and the connection is never reported lost. Refined hypothesis (unverified): the 100 ms pad drop in `aos_usb_init()` is not seen as a detach, so the host keeps a stale state for a reset device | [PHASE42G 12.5](PHASE42G-FULL-FIRMWARE-FLASH.md#125-the-usb-console), F12 |
| Cold-boot freeze | seen once on beta.1; not reproduced in five controlled restarts on beta.2. The PSRAM timing tuning fails (falls back to a default point) on four of six starts, every one soon after the board had been running, and failed on the start that froze. A lead, not a proven cause | [PHASE42G 12.4](PHASE42G-FULL-FIRMWARE-FLASH.md#124-controlled-restarts), F1 |
| Boot logo checks | L1–L3 open: on beta.2 the logo was up for a fraction of a second. To be done on beta.3, which keeps it at least two seconds. L4 and L5 partial | [BOOT-LOGO.md](BOOT-LOGO.md#on-board-checks) |
| Layout defects at 240 px | About PocketOS: title wraps and is clipped, "Watchfaces (internal memory)" runs off the right edge (owner's photo and simulator). Simulator only: "Honeycomb" off the edge and the QR text broken mid-word on the Menu page, words split or cut on Battery and Diagnostics, one app name untranslated | [PHASE42G 12.3, 12.6](PHASE42G-FULL-FIRMWARE-FLASH.md#126-the-desktop-simulator) |
| Physical acceptance tests | F4 onward not run or partial (raw touch first, before any calibration); the card, module loading, sleep and IMU tests; V4 (portal) | [PHASE42G 11.3, 12.7](PHASE42G-FULL-FIRMWARE-FLASH.md#127-still-open-after-this-session) |
| OTA pre-release comparison | `aos_update_newer()` compares only MAJOR.MINOR.PATCH, so `-beta.N` and `-rc.N` are not ordered; OTA is disabled; fix before any update channel is enabled | [VERSIONING.md](VERSIONING.md#known-limitation-updates-and-pre-releases) |
| Generated translation sources | `components/aos_ui/aos_lang_embedded.c` is generated by `tools/gen_lang.py embed` from language packs that are not in the repository (`sim/sim_fs/` is ignored); the "About PocketOS" and "Build" entries were edited in the generated file. The packs must be restored or rebuilt before the next regeneration, or those edits are lost | `tools/gen_lang.py` |
| Desktop simulator on Linux | built and run for the first time on 2026-12-23 (Ubuntu under WSL), but only with build-time workarounds: mbedtls 3.x built locally (Ubuntu 24.04 ships 2.28), `SO_NOSIGPIPE` (macOS only) defined to Linux's equivalent, and the JPEG headers from the managed components. The Linux build is not supported as committed | `sim/` |

The beta.3 and beta.2 flash sets (`build/phase42j-beta3-be165bb0`,
`build/phase42j-beta2-088bd634`) and the beta.1 recovery image
(`build/phase42g-full-5a42dde7`) are kept locally, outside git, with their
checksums.

Resolved in Phase 3.5: atomics on PSRAM, the Store and updater pointing at
upstream, the ESP-IDF SPI patch, the two inherited module build defects, and
the loader version mismatch between firmware and modules.

## Storage architecture (constraint for later phases)

Not implemented in Phase 3; recorded so later work preserves it.

| Where | What |
| --- | --- |
| Flash (16 MB) | core OS, drivers, LVGL, essential services, the app loader, recovery, OTA |
| microSD (≥ 8 GB) | apps, games, watchfaces, emulators, ROMs, assets, media, themes, saves |

* Dynamic loading is mandatory: applications are modules on the card, not
  linked into the firmware.
* The OS must boot and offer recovery and settings **without a card**.
  Statically the code already tolerates it — the card mount result is kept as
  a flag, built-in apps (Settings among them) are registered regardless, and
  the chosen watchface is mounted from the flash partition — but it has not
  been tried on hardware.
* Today's layout (`partitions.csv`): two 5 MB OTA slots, a 5 MB `storage`
  partition (installed watchfaces), 512 KB core dump; about 384 KB of the
  16 MB is unallocated. There is no separate recovery image. A recovery
  partition is a later, approved change to the partition table, not part of
  Phase 3.

## Rules for this work

* Do not flash, erase or otherwise modify the physical board; do not change
  partitions on the device, eFuses, flash encryption or secure boot; do not
  assume GPIO mappings; do not connect the battery without confirming
  polarity.
* Before the first flash: identify the exact hardware, back up the full 16 MB
  flash, verify the backup reads back, document recovery, and get explicit
  approval.
* Commits and pushes go to `migration/esp-idf-6.1` only, with the owner's
  approval; never to `main` directly. No force-push, reset, rebase, history
  rewrite, branch deletion, release tag or firmware release. No external bug
  report without approval (the Espressif report stays a draft).
* Do not modify the global ESP-IDF or Python installation to fix application
  code.
* Never disable certificate verification or authentication, or add an insecure
  fallback, to make something build.
* Do not remove the loader or link apps statically to make the firmware
  compile; do not mass-update dependencies or remove features to silence
  errors.
* Keep machine-specific paths and settings out of tracked files.
* The pre-migration copy of the repository and its backup are kept untouched.

## Next

**Now (2026-12-23):** the board runs **1.0.0-beta.2** (`088bd634`), flashed
with the owner's approval and partly accepted
([PHASE42G-FULL-FIRMWARE-FLASH.md, section 12](PHASE42G-FULL-FIRMWARE-FLASH.md#12-100-beta2-on-the-board-2026-12-23)).
Built offline and awaiting approval to flash: **1.0.0-beta.3** (`be165bb0`),
which keeps the boot logo at least two seconds so that checks L1–L3 can be
done ([BOOT-LOGO.md](BOOT-LOGO.md#timing)).

**Main** has four documentation commits the branch does not:
`803da448`, `f9ba7966`, `4ea47e4e` and `ad1ee67e`, all in `README.md` and
`CHANGELOG.md`. They are to be merged into the branch at the next
synchronisation, with the owner's approval, keeping the branch's newer
entries. Nothing is merged now. After that, in order: the
rest of the acceptance plan from F4 (raw touch), the USB console and the
cold-boot freeze
([PHASE42G-FULL-FIRMWARE-FLASH.md, sections 11 and 12](PHASE42G-FULL-FIRMWARE-FLASH.md#12-100-beta2-on-the-board-2026-12-23)).

Phase 4.1 is approved and committed (`90c123b8`). Phase 4.2a is approved
and committed (`9f9d532e`). Phase 4.2b, the board layer and the bring-up
image, is approved and committed; it is compiled and statically verified,
not hardware tested ([PHASE42B-IMPLEMENTATION-REPORT.md](PHASE42B-IMPLEMENTATION-REPORT.md)).
The bring-up image was flashed on 2026-12-22 with the owner's approval and
has run on the board. The results and the open items are in
[PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md#13-first-flash-and-diagnostic-results-2026-12-22).
The owner accepted them; touch and the IMU stay partial.

The touch investigation is in [section 14](PHASE42C-FIRST-FLASH.md#14-touch-investigation-2026-12-22).

**Recurring read failure:**
- It is a failure of the touch-count read (0x02), about every 3.43 s
  while idle, and never during contact.
- By ESP-IDF's code it is a NACK, returned as `ESP_ERR_INVALID_RESPONSE`.

**Taps (corrected):**
- All seven inputs the owner made during the recording were detected.
- The earlier "missed taps" counts were wrong and are withdrawn. There
  is no confirmed missed press.

**Defect and fix:**
- A failed read is taken as a release, in both the bring-up image and the
  full firmware. This is fixed in the source (`97bd7672`, `32b81ec1`; the
  module identifier is unchanged).

**Phase 4.2d, touchscreen validation** ([section 15](PHASE42C-FIRST-FLASH.md#15-touchscreen-validation-phase-42d-2026-12-22)):
- **Confirmed:** the failure is `ESP_ERR_INVALID_RESPONSE` on the 0x02
  read, idle only. It is the same at 300 and 400 kHz and with
  Waveshare's or the driver's init, and it is tied to our polling. The
  immediate retry works (748 of 749). Every detected press had one
  release. Drags map across the whole panel.
- **Unresolved:** taps aimed inside the quarters read at the edges or
  were not detected. Where the finger was is not established. Also
  open: whether GPIO17 resets the touch controller.
- **Recommended:** keep the existing driver at 400 kHz, with the HAL
  fix.
- **Touch-map defect** (code review): the full firmware's map still has
  the 1.8" limits and would distort the lower third of the screen.
  Fixed in the local commit `6d404f21`, which awaits review; the module
  identifier is unchanged.
- **Not run:** the long tap, drag, idle and rotation tests (the owner
  stopped them). They are deferred, not cancelled.

**Full firmware, prepared** ([PHASE42G-FULL-FIRMWARE-FLASH.md](PHASE42G-FULL-FIRMWARE-FLASH.md)):
- A clean build of the approved source, `5a42dde7`. Every check passes;
  the module identifier is `PCOMPAT1-93f75a5a…` (unchanged).
- **Start-up review:**
  - the internal storage partition is formatted on the first boot
    (expected; it is blank);
  - the card is never formatted;
  - no network starts without a saved network;
  - Store, OTA and upload are off;
  - the battery is "not fitted".
- **The factory NVS at 0x9000** (24 KB, a format ESP-IDF 6.1 accepts)
  holds the factory demo's Wi-Fi station settings and radio
  calibration. Recommended: erase that partition only before the first
  boot. It can be restored from the backup.
- **Touch:** a bounded retry is optional. The recommended change is to
  count failures and rate-limit their logging, because the driver's
  per-failure line would fill the 64 KB log ring in under an hour. Not
  implemented; it awaits review.
- **Main:** the two authorised documentation commits on main conflict
  with the branch only in `README.md` and `CHANGELOG.md`. A merge plan
  that keeps the branch's newer entries awaits approval.
- **Nothing has been written to the board.**

The hardware items still open are listed in
[PHASE4-HARDWARE-REPORT.md](PHASE4-HARDWARE-REPORT.md#9-recommended-phase-42-work):

1. The board version is identified: **V2** (Phase 4.2a,
   [PHASE42A-VERIFICATION-REPORT.md](PHASE42A-VERIFICATION-REPORT.md)).
2. Run the meter checks with the power off: battery polarity, the charger
   pinout, the PROG resistor, D1.
3. Get the battery's datasheet.
4. ~~Copy the factory backup to a second medium.~~ Waived by the owner
   (2026-12-22), who accepted the risk.
5. Approve a change to the charge-current resistor before any battery is
   connected.

Every further hardware step needs the owner's explicit approval: the card
tests, deep sleep and the full firmware. The battery needs items 2, 3 and 5. No flash, erase, eFuse operation, soldering or
battery connection happens without explicit approval.
