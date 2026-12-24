# Pocket Underground: Phase 0 report

Repository and hardware investigation, 2026-12-24. Sources: the PocketOS tree
at `D:\PocketOS` (branch `migration/esp-idf-6.1`, HEAD `b760ead1`), its
documents (`docs/HARDWARE.md`, `APP-GUIDE.md`, `APP-API.md`, `RAM-AUDIT.md`,
`PROJECT_STATUS.md`, `APP_INVENTORY.md`, `BETA112-REPORT.md`) and the Turbo
racer in `apps/turbo`. **Nothing was run on the board.** Every hardware
figure below is marked with where it comes from.

## 1. Hardware capability report

| Item | Finding | Evidence | Consequence for the game |
| --- | --- | --- | --- |
| Board | Waveshare ESP32-S3-Touch-AMOLED-1.91-M, board version V2 | HARDWARE.md (read from the board) | — |
| CPU | ESP32-S3 rev 0.2, 2 × Xtensa LX7 at 240 MHz, single-precision FPU | board (esptool) | `float` math is cheap; `double` is software, and the module symbol table does not export the double arithmetic helpers (`__adddf3`, `__muldf3`…), so **the core is float-only** (enforced by `-Wdouble-promotion` in the tests) |
| Internal RAM | 512 KB SRAM, most of it used by the firmware | RAM-AUDIT.md (older board, v0.3.3: 94 KB free at idle) | the game keeps its internal RAM under ~24 KB: one render band and the worker's stack |
| PSRAM | 8 MB octal, 80 MHz | board | frames, assets, the track and the career live here |
| Flash | 16 MB; two 5 MB OTA slots | board, partitions.csv | the game is **not** in flash: it is a card module |
| Display | 1.91" AMOLED, 240 × 536 portrait, RGB565, QSPI; driven through `esp_lcd_co5300`-compatible commands (the schematic names an RM67162) | HARDWARE.md, the board layer | the logical frame is 536 × 240 (landscape) or 240 × 536 (portrait); see section 4 |
| Frame push | `aos_hal_display_blit()`: big-endian RGB565 straight to the panel, skipping LVGL; must be called from LVGL's task | aos_hal.h | the PocketOS backend presents with it; measured 16.5 ms for 368 × 448 on the older board, **not measured on this one** (est. ~13 ms for 240 × 536 at the same bus rate) |
| Touch | FT3168, I2C 0x38, one finger used through LVGL's input device | HARDWARE.md; board tests | known issues on this board: idle read NACKs (counted, not fatal), taps aimed inside the quarters read near the edges (unresolved). The gesture machine must tolerate a jittery position: brake/NOS do not depend on where the finger is |
| Motion | QMI8658C accelerometer + gyro, I2C 0x6B; `aos_hal_imu_read()` gives g and dps | board (WhoAmI read) | tilt steering works from the accelerometer. **The IMU's axes against the panel are not verified on this board**: axis and sign are settings |
| microSD | SDMMC 1-bit, FAT; mounted at `aos_hal_path_sd_root()` | board (factory test) | storage through stdio; FAT cannot rename over a file (handled by the save protocol) |
| Audio | **none**: no codec, speaker, buzzer or microphone | schematic | no-op audio backend on PocketOS; the platform interface keeps `sfx`/`engine` for Android |
| Battery | 1000 mAh LiPo planned, **not connected** (charge current above the owner's policy) | PRODUCT_REQUIREMENTS, owner policy | battery behaviour cannot be measured; the game's power cost is measured as CPU load instead |
| Vibration | none | schematic | the setting is omitted on PocketOS |

## 2. Software platform

| Item | Finding |
| --- | --- |
| OS | PocketOS 1.0.0-beta.1.1.2 (ESP-IDF 6.1.1, GCC 15.2, LVGL 9.5.0) |
| App model | an `aos_app_t` with `create/destroy/show/hide/back/button/tick`; flags `KEEP_AWAKE`, `FULLSCREEN`, `NO_SWIPE`, `LONG_DRAG`, `PERFORMANCE` |
| Loading from microSD | **yes**: the firmware `dlopen()`s `.so` modules from `<card>/apps` (patched Espressif `elf_loader`), resolving every import from its exported symbol table and checking a compatibility identifier. Product rule: applications are card modules, not linked into the firmware |
| Status of that mechanism on this board | built and checked statically (115/115 modules), the identifier reader tested in QEMU (21/21); **no module has yet been loaded on the physical 1.91-M** (acceptance test F17 is open, the card has no `apps/` folder) |
| Categories | the launcher's Games category comes from a firmware table (`components/aos_ui/aos_shell_categories.c`) or a card override line in `<card>/pocketos/categories.txt` |
| Rendering available to modules | all of LVGL (software renderer), `aos_hal_display_blit()`, a background worker pinned to a chosen core (`aos_hal_worker_start_on`) |
| Existing games | 44 card games; **Turbo** (`apps/turbo`) is a pseudo-3D racer at 25–31 fps on the older 368 × 448 board, with the render in a core-0 worker, 3–4 PSRAM frames, band rendering and Blender-rendered sprites. Its measured lessons (APP-GUIDE 6.8) are the starting point for Phase 2 |
| Desktop testing | the SDL simulator (`sim/`, built in WSL Ubuntu 24.04) compiles every `apps/*/main/*.c` in, so the same backend runs on the desktop; `aos_hal_display_blit()` returns false there and frames go through an LVGL canvas |
| QEMU | Espressif's ESP32-S3 QEMU runs the firmware's module-identifier reader; it does not emulate the panel, touch, IMU or card |
| Toolchain on this machine | ESP-IDF 6.1.1 at `C:\esp-pocketOS\v6.1.1\esp-idf`; module builds with `tools/build_apps.ps1`; host gcc 13.3 in WSL for unit tests |

## 3. Integration approach

1. **A card module**, `underground.so` in `<card>/apps/`, id `aos.underground`,
   like every other PocketOS game. No firmware change is needed to run it.
2. **Data on the card** in `<card>/games/pocket_underground/` (the
   specification's layout; `config/`, `data/`, `assets/`, `saves/`).
3. **The Games category** by a card override line
   (`aos.underground = games`) now, and one line in the firmware table at the
   next firmware update the owner approves.
4. **No PocketOS functionality is removed or changed.** The firmware is not
   touched in Phase 0 or 1.

Risk: the first time any module is loaded on this board is a PocketOS
milestone (F17), not a game one. If loading fails there, the fix belongs in
the loader, and the game waits; it can be tested meanwhile in the simulator
and on the host.

## 4. Architecture proposal

Detailed in [ARCHITECTURE.md](ARCHITECTURE.md). In short:

- **Portable C99 core** (`main/pu_*.c` except `pu_pocketos.c`): game state,
  input interpretation, saves, configuration, later the physics, AI, career,
  tuning and the renderer. It includes no ESP-IDF, PocketOS, LVGL or Android
  header and uses `float` only.
- **Platform interface** (`pu_platform.h`): clock, memory, log, storage,
  entropy, audio, exit. Input is pushed into the core (`pu_game_touch`,
  `pu_game_accel`); frames are pulled (`pu_game_frame` into a surface of any
  size).
- **Backends**: PocketOS (`pu_pocketos.c`), host tests
  (`platform/host/pu_host.c`), Android later (NDK, same core).
- C, not C++: the module loader and `project_so()` do not support C++
  modules yet (MODULE-ABI.md).

**Orientation.** Tilt steering "like a wheel" wants the device held
landscape. The core draws any size; the PocketOS backend defaults to
**landscape 536 × 240 with the USB-C on the left** (the boot logo's
orientation) and rotates into the portrait panel while it byte-swaps, in one
pass. Portrait 240 × 536 is a compile-time switch. This is a product choice
for the owner (HARDWARE.md says so); see the open questions.

## 5. File structure

```text
apps/underground/
    CMakeLists.txt, sdkconfig.defaults     the module build (project_so)
    main/
        pu_platform.h                      the platform interface
        pu_game.[ch]                       states, fixed-step loop, screens
        pu_input.[ch]                      touch gestures, tilt filter
        pu_gfx.[ch]                        surface, primitives, dev font
        pu_save.[ch]                       save container (CRC, rotation)
        pu_json.[ch]                       data-file reader
        pu_profile.[ch]                    career and settings records
        pu_util.[ch]                       memory, PCG32, CRC-32, serialisation
        pu_pocketos.c                      PocketOS backend (the only one with OS headers)
    platform/host/pu_host.[ch]             desktop backend for tests and screenshots
    tests/run_tests.sh, test_core.c        unit tests (gcc, ASan, UBSan)
    card/                                  the microSD package's files
    tools/                                 asset pipeline (Phase 3)
    assets_src/                            editable master art (Phase 3)
    docs/                                  this report and the design documents
```

## 6. Memory budget

PSRAM figures are allocations by the game; the system's free PSRAM while an
app runs has not been measured on the 1.91-M (the backend logs it at every
open: `opening | internal N B, psram N B`).

| Use | Phase 1 (now) | Phase 2+ target | Notes |
| --- | ---: | ---: | --- |
| Logical frame 536 × 240 RGB565 | 257 KB | 0 | Phase 2 renders in bands straight into panel frames |
| Panel frames 240 × 536 BE | 2 × 257 KB | 3 × 257 KB (+1 when free) | Turbo's ring: one on the panel, one ready, one being drawn |
| Core state, scratch, JSON tokens | 6 KB | ≤ 64 KB | |
| Track (segments) | — | ≤ 256 KB | a 10 km route at 2 m segments, 16 B each = 80 KB |
| Sprites resident in a race | — | ≤ 2.5 MB | player car all angles + layers, 7 opponents' far/near mips, 1 environment's props and backdrop |
| Menus / garage art | — | ≤ 1.5 MB | loaded when the garage opens, freed for a race |
| **Total PSRAM peak** | **~0.8 MB** | **≤ 4 MB** | leaves ≥ 3 MB of the 8 MB for the system |
| Internal RAM | < 1 KB | ≤ 24 KB | an 8-row render band (8.5 KB), the worker's stack (8 KB), small blocks |
| microSD | < 4 KB | ≤ 12 MB | assets, configuration and saves |

Nothing is allocated per frame. Assets load when a scene starts, never during
a race (no per-frame card reads).

## 7. Graphics strategy

- **Native resolution, pixel art at 1:1.** 536 × 240 is close to a 16-bit
  console's line count doubled horizontally; sprites are drawn for it, not
  upscaled. No LVGL in the race: the core draws into its own buffers.
- **Pseudo-3D road** by rows, as in Turbo: a per-frame projection of track
  segments, then the road, rumble strips, lane marks and fog per screen row,
  then a draw list of scaled sprites back to front.
- **Rendering in bands into the panel's orientation.** A band of 8 logical
  rows is drawn in internal RAM, then rotated and byte-swapped into the PSRAM
  panel frame in one pass; this replaces the separate present pass of Phase 1.
- **Sprites**: RGB565 with a 1-bit or 4-bit alpha mask, pre-scaled mip levels
  for distance (no per-pixel filtering), and **palette substitution** for
  paint: car bodies are indexed (region + shade), coloured through a LUT per
  paint, as Turbo does. Visual parts are layers with attachment points.
- **Night palette**: purple/blue ambient, orange sodium lamps, neon accents,
  wet-road reflections as mirrored, darkened rows of the roadside sprites.
- **Assets** from a reproducible pipeline (Python, no third-party packages)
  from PNG masters in `assets_src/` to packed runtime files with a manifest;
  see [ASSET_PIPELINE.md](ASSET_PIPELINE.md).
- **Effects scale**: a low-effects setting drops reflections, particles and
  fog blending first.

Performance target, to be measured on the board: 30 fps, render ≤ 25 ms on
core 0 overlapping the blit on core 1.

## 8. Roadmap

As the specification's phases 1–13. Phase 1 is done with this report (see
[DEVELOPMENT_STATUS.md](DEVELOPMENT_STATUS.md)). Phase 2 next: the racing
engine with temporary art.

## 9. Open questions for the owner

1. **Orientation**: landscape (recommended, USB-C left) or portrait?
2. **Commits**: the working tree holds another session's staged work (the
   Clock Styles move); this game's files are left uncommitted until the owner
   says how to checkpoint them.
3. **Board tests** (each needs approval): copying `underground.so` and the
   card package, then a launch/exit check, the IMU axis check, and the
   frame-time measurement.
4. **Firmware table line** for the Games category, at the next firmware
   update.
