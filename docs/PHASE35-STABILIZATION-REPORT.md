# Phase 3.5 — stabilization and project independence

Phase 3.5 sits between the module migration (Phase 3,
[PHASE3-MODULE-REPORT.md](PHASE3-MODULE-REPORT.md)) and the Waveshare
ESP32-S3-Touch-AMOLED-1.91-M hardware port. It closes what Phase 3 left open:
the module ABI decision, hardware atomics in PSRAM, two inherited build
defects, the loader version, the Store and updater still pointing at upstream
AmoledOS, and the ESP-IDF SPI bus-lock patch. It also adds an inventory of
every app and watchface for the new device.

**Every result here is a build, inspection or emulator result. Nothing ran on
a board.** No flashing, erasing, eFuse change, commit, push or external
submission was made.

Date: 2026-12-21. ESP-IDF v6.1.1, `esp32s3`, GCC 15.2.0
(`esp-15.2.0_20251204`), Newlib 4.5.0, branch `migration/esp-idf-6.1`.

## Results in brief

| # | Item | Result | Evidence |
|---|---|---|---|
| 1 | Repository safety | GitHub `main`'s documentation commits kept intact (six at the time of the review, seven at the checkpoint) and merged normally at the checkpoint; no reset, rebase or force-push | git |
| 2 | ABI option A | App ABI 3 and face ABI 1 kept. A deterministic build compatibility identifier is written into every module and checked before any load or install. Legacy modules are refused as unverified. | unit tests 11/11, emulator 21/21, module run |
| 3 | PSRAM atomics | 8 `__atomic_*_4` functions exported (all in internal IRAM); modules built with `-mdisable-hardware-atomics`; DOOM, Game Boy and NES have 0 `S32C1I` | disassembly, static protocol review |
| 4 | Inherited defects | `chatarra`: one component-local warning exception. `visor3d`: committed symlink removed from index and tree. Both build. | module run |
| 5 | ELF loader | All 115 module manifests pinned to the firmware's local, patched `components/elf_loader` | `dependencies.lock`, build component paths |
| 6 | Store and OTA | No upstream address left in the firmware; Store install and OTA download are off by default (Kconfig); PocketOS addresses configurable; no release asset assumed | image scan, sdkconfig, code review |
| 7 | SPI bus lock | Race confirmed in 6.1.1; fixed in ESP-IDF `master` (a16c0037). Applied as a project-managed, version- and hash-checked patched copy; ESP-IDF installation untouched | hash checks, disassembly |
| 8 | App inventory | [APP_INVENTORY.md](APP_INVENTORY.md): 20 built-in apps, 7 built-in faces, 74 apps, 40 faces, 1 test module, classified | generated |
| 9 | Final verification | Firmware builds; **115/115 modules** pass every check with the firmware's identifier; rejection tests pass; no upstream address in the image | build, emulator |
| 10 | Documentation | This report; PROJECT_STATUS, ARCHITECTURE, MODULE-ABI, BUILDING, DISTRIBUTION, STORE, UPDATE updated | — |

## 1. Repository safety

* All work is in the new working copy (path without spaces). The original copy
  and the backup made before the move were not touched.
* GitHub `main` carried six documentation-only commits made outside this work
  (`53c7200c` … `e4cf7b6b`: README, LICENSE, SECURITY). They were fetched,
  **not merged**. The migration branch still starts from `54e2f255`. No
  merge, reset, rebase or force-push was done. Reconciling the two is a
  normal merge for later, once the branch is reviewed and committed.
* Nothing was committed. The only index change is the staged removal of the
  `visor3d` symlink (item 4). Everything else is in the working tree.

## 2. Module ABI: option A and the build compatibility identifier

### Decision

`AOS_ABI_VERSION` stays **3** (apps, minimum 2) and `AOS_WATCHFACE_ABI` stays
**1**. Those numbers describe the structure the loader reads. They do not
change because the toolchain changed. What a module really depends on
(compiler, C library, LVGL configuration, exported symbols, loader, code
generation) is now captured by a separate **build compatibility identifier**.

### The identifier

`tools/compat_id.py` turns these inputs into canonical JSON, hashes it with
SHA-256, and keeps 128 bits: `PCOMPAT1-<32 hex>`.

| Input | Source |
|---|---|
| ESP-IDF version | `IDF_VERSION_MAJOR/MINOR/PATCH` |
| Target and architecture | `esp32s3`, `xtensa` |
| Compiler | `gcc -dumpfullversion`, `-dumpmachine`, crosstool build id |
| C library | every `CONFIG_LIBC_*` in the firmware's sdkconfig |
| LVGL | version from `lv_version.h`, every `CONFIG_LV_*` |
| Exported symbol contract | count and SHA-256 of the sorted `ESP_ELFSYM_EXPORT` names in `aos_symbols.c` |
| Loader | `elf_loader` version, the relocation types `esp_elf_xtensa.c` handles, a contract revision |
| Module code generation | `AOS_MODULE_CODEGEN_FLAGS` (`-fPIC -Os -ffunction-sections -fdata-sections -mdisable-hardware-atomics`) |
| ABI numbers | from `aos_app.h` and `aos_watchface.h` |

The inputs contain no timestamps and no absolute paths. Line endings and
unrelated sdkconfig options don't change the identifier, nor does symbol
order. Each listed input does. Unit tests check all of this.

The firmware now built has
**`PCOMPAT1-8abb21c3bac8a5c7805fae7f9f76947c`**.

* **Firmware.** `components/aos_dynapp/CMakeLists.txt` generates
  `aos_compat_id.h` at configure time and compiles the identifier in.
* **Modules.** `elf_loader.cmake` computes the same identifier from the
  module project's own inputs. After stripping, it adds it as a
  non-allocated section, `.pocketos.compat`. The loader only maps allocated
  sections, so the section costs no RAM and the module ABI is unchanged.
* **`tools/compat_id.py diff A.json B.json`** lists which inputs differ.

### Where it is enforced

| Point | Code | On missing / malformed / mismatched |
|---|---|---|
| Opening an app | `aos_dynapp.c` `module_open`, before `dlopen` | refused, reason logged |
| Opening a watchface | `aos_dynapp.c` `face_open`, before `dlopen` | refused |
| Copying watchfaces from the card to flash | `faces_sync_from_card` | file skipped |
| Store download (when enabled) | `aos_store.c` `fetch_into`, before the file is put in place | part file deleted, install fails |
| Building | `tools/check_module.py` (`compat` check) | module fails, differing inputs listed |
| Publishing to the Store | `tools/gen_store.py` | refused |

The firmware's reader (`aos_dynapp_compat.c`) checks the ELF header and the
section table within the file's bounds. It requires exactly one
`.pocketos.compat` section, 2–64 bytes, NUL-terminated, printable. A module
**without** the section (every module built before this phase, including all
upstream AmoledOS modules) is reported as *missing*. The loader treats
missing as a refusal: such a module is unverified, and there is no bypass
switch.

### Tests

* **Unit tests**, `tools/tests/test_compat_id.py`: **11/11 pass**. They
  cover the identifier format, determinism, path, line-ending and
  unrelated-option independence, symbol order, a change in each input,
  `diff`, and the Python reader on valid, missing and malformed synthetic
  ELFs.
* **Firmware reader in the ESP32-S3 emulator**, `tools/compat_test/run.ps1`:
  **21/21 pass** against the final firmware. The test project compiles the firmware's own
  `aos_dynapp_compat.c` against the firmware build's identifier and runs it
  in Espressif's QEMU 9.2.2 (machine `esp32s3`). The cases are:

  | Case | Expected |
  |---|---|
  | `chatarra.so`, `face_agua.so`, `doom.so`, `gameboy.so` from the final module run | OK |
  | `globtest.so` built in Phase 3 (a real legacy module) | MISSING |
  | `globtest.so` built in this phase for an earlier firmware build (`PCOMPAT1-37ba0b60…`) | MISMATCH |
  | identifier changed by one digit | MISMATCH |
  | no NUL, NUL inside, control character | MALFORMED |
  | section size 200, section offset past the end | MALFORMED |
  | wrong machine (RISC-V), 64-bit class | MALFORMED |
  | truncated file, not an ELF, 10 bytes | MALFORMED |
  | two identifier sections | MALFORMED |
  | minimal ELF with the right identifier | OK |
  | minimal ELF without one | MISSING |
  | a path that does not exist | UNREADABLE |

  This proves the reader's decisions on real ESP32-S3 code. It does not
  exercise the `dlopen` call sites, the card or the Store on hardware.
* **Host-side `check_module.py`**:
  * a module built in this phase passes;
  * the same module with the section removed fails ("an unverified legacy
    build");
  * with the identifier altered, it fails and states that the inputs match,
    so the file was altered;
  * a Phase 3 module fails as legacy.

The emulator needed one test-only setting: `CONFIG_ESP_CONSOLE_SECONDARY_NONE`.
QEMU does not model the BBPLL calibration that the USB-Serial-JTAG connection
monitor waits on, so startup hung in `rtc_clk_bbpll_configure`. The firmware
configuration is unchanged.

## 3. Hardware atomics on PSRAM

Phase 3 found that modules compile `std::atomic`/`__atomic_*` operations to
the Xtensa `S32C1I` instruction. Module data lives in PSRAM
(`__wrap_esp_elf_malloc`), and `S32C1I` is not guaranteed atomic on external
RAM on the ESP32-S3. DOOM had 8 sequences, Game Boy 10 and NES 7.

**Change.**
* `tools/gen_symbols.py` exports the firmware's eight libcalls
  (`__atomic_exchange_4`, `__atomic_compare_exchange_4`,
  `__atomic_fetch_{add,sub,and,or,xor,nand}_4`).
* The symbol table grows from 2,978 to **2,987**: those eight, plus
  `aos_update_enabled()` from item 6. The generator exports every global
  function of the firmware's libraries, and a regeneration from the final
  build gives a byte-identical table.
* Module code generation gains `-mdisable-hardware-atomics`. That flag is now
  part of the identifier, so a module built without it is refused.

**Static verification.**

| Question | Answer |
|---|---|
| Where the functions live | `nm` on `amoledos.elf`: all eight in internal IRAM, 0x40382aa4–0x40382cb4. Their lock `s_atomic_lock` is in internal DRAM (0x3fc9e108). |
| What they call | only `__atomic_s32c1i_*` on the internal lock word, `xPortInIsrContext`, `xPortEnterCriticalTimeout`, `vPortExitCritical`; all IRAM. No recursion, no PSRAM access except the target word itself, under the critical section. |
| Contexts | task and ISR (the ISR path is selected by `xPortInIsrContext`); a cross-core spinlock. |
| Unresolved imports | every module import resolves against the 2,987-symbol table (`check_module.py`, all modules). |
| Remaining `S32C1I` in modules | **0** in DOOM, Game Boy and NES (`check_module.py` `atomics` check, and objdump). |
| Imports now used | DOOM and NES: `__atomic_compare_exchange_4`. Game Boy: `compare_exchange_4`, `exchange_4`, `fetch_add_4`, `fetch_or_4`. |
| Semantics | In the frame-handoff state machines (`dg_video.c`, `gb_run.c`, `na_run.c`), plain stores happen only from states the writer owns (WRITING→READY, SHOWN→FREE), and no compare-and-swap expects WRITING or SHOWN. A plain store can therefore never race a libcall on the same transition. Game Boy's command word is touched only by read-modify-write libcalls; NES's only by stores. |

This is static verification. **It is not runtime validation.** The
emulators must still be run on the board (frame pacing, input, audio if the
board has it) before the change can be called proven.

## 4. Inherited defects

Both defects come from the upstream repository. They are not regressions of
the ESP-IDF 6 migration.

* **`chatarra`.** GCC 15 turns `missing-field-initializers` into an error
  for `ch_world.c`'s partial struct initialisers. The zero defaults are
  intentional, and the source now says so. The fix is one line in
  `apps/chatarra/main/CMakeLists.txt`:
  `target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)`.
  It is limited to that component; no global warning setting changed. One
  unrelated, non-fatal warning remains: an unused variable at
  `ch_ui.c:597`, inherited.
* **`visor3d`.** `apps/visor3d/managed_components` was a committed symbolic
  link to a folder on the upstream author's disk. It is removed from the
  index (`git rm --cached`, staged) and from the working tree.
  `.gitignore` already covers `apps/*/managed_components`, so the build now
  downloads its own copy.

## 5. ELF loader pinning

The firmware uses the project's patched `components/elf_loader` (1.3.3). In
Phase 3 the module projects resolved the registry's `espressif/elf_loader`
1.3.5. All 115 module manifests now say:

```yaml
espressif/elf_loader:
  version: "^1.3.3"
  override_path: "../../../components/elf_loader"
```

Verified on DOOM:
* `dependencies.lock` records `source: type: local, path: ../../components/elf_loader`;
* the build's component paths contain only the local loader;
* the firmware's own lock also resolves it locally.

An older registry copy may still sit in a module's `managed_components`
folder from Phase 3. It is ignored, and the build does not use it. The
loader version and its relocation handling are inputs of the identifier.

## 6. Store and OTA independence

PocketOS must never install upstream AmoledOS firmware, and must never
install unverified modules automatically. Before this phase the Store
catalogue (`aos_store.c`) and the update manifest (`aos_update.h`) pointed at
`charliejgallo/ESP32S3_AmoledOS` releases.

**Now:**
* `components/aos_hal/Kconfig` adds:
  * `POCKETOS_RELEASES_URL`, default
    `https://github.com/alucardnos1984/PocketOS/releases/`;
  * `POCKETOS_OTA_ENABLE`, default **off**;
  * `POCKETOS_STORE_ENABLE`, default **off**.
* With them off:
  * the updater returns `AOS_UPD_E_DISABLED` before any network access;
  * the automatic check does not run;
  * the Store refuses refresh and install (HTTP 409 from the portal);
  * Settings shows "disabled" in place of the custom-source note.
* The manifests are renamed `pocketos-update.json` and `pocketos-store.json`,
  so an AmoledOS release file is not picked up even at a matching address.
* `gen_store.py`, `gen_update.py` and `coredump.sh` default to the PocketOS
  repository. `gen_store.py` refuses modules without the firmware's
  identifier.
* **No release asset is assumed.** No PocketOS release exists yet;
  [DISTRIBUTION.md](DISTRIBUTION.md) says so, and describes the steps to
  turn either feature on.

**Audit.**
* `git grep` over `components/` and `main/` finds no upstream release or
  repository URL. Six comment lines in font-generation notes name the
  upstream author's local path (inherited, not executable).
* The built image contains neither `charliejgallo` nor `ESP32S3_AmoledOS`,
  nor the old manifest names, nor `api.github.com`. It does contain the
  PocketOS address and the identifier.
* Outside the firmware, the static site (`site/`, `gen_site.py`), the Pages
  workflow and the map-pack tool's User-Agent still carry upstream branding.
  They are listed in DISTRIBUTION.md, but they don't install anything.

**Known limits, documented:**
* At the time of the review, the web portal's manual firmware upload
  (`/api/ota`) accepted any valid ESP-IDF image. It is off by default since
  the checkpoint (see the addendum).
* There is no firmware signing yet.

## 7. SPI bus-lock race (ESP-IDF)

`tools/idf-patches/0001-…` came from upstream AmoledOS for ESP-IDF 5.5.
Against the installed v6.1.1, the race is **still present**.
`spi_bus_lock_bg_exit` reads the volatile `acquiring_dev` three times, and
resumes `lock->acquiring_dev` at line 591. ESP-IDF `master` fixes it in
commit **a16c00376b85ffcf48b1ba53e96d83dd47f76fd5** ("fix(hw_support): spi
bus lock fixed toctou race issue in lock_bg_exit", 2026-09-17). That commit
is the only difference in this file between v6.1.1 and `master`.

**How it is applied** (`tools/idf-patches/`, included from the top
`CMakeLists.txt`):

1. `spi_bus_lock.py` requires ESP-IDF **exactly 6.1.1**. It requires the
   installed file's SHA-256 to be the pristine
   `fc0d43dc…92d31e8`.
2. It applies the upstream fix's three hunks, each of which must match
   exactly once.
3. It requires the result to equal the upstream-fixed file
   (`f440987d…be0c431a`). With an explanatory header, the result is
   `39d66307…10b507607`.
4. It writes `build/idf_patches/spi_bus_lock.c` only if the content changed,
   so it is idempotent.
5. `idf_patches.cmake` swaps that one source in the `esp_hw_support`
   component, and fails the configuration if anything doesn't match.

**The global ESP-IDF installation is never modified.**

**Verification.**
* The archive member is byte-identical to the patched object.
* The disassembly shows a single load of `acquiring_dev`, used for both the
  mask and the resume, plus the new `assert(desired_dev)`.
* A rerun reports "up to date".
* A fake version 6.1.2 fails with a clear message.
* The installed file still has the pristine hash after all builds.
* `tools/idf-patches/apply.sh` now only reports (`--check`); it no longer
  writes into ESP-IDF.

**Upgrade path.** When a release contains a16c0037, the version check fails
on purpose. Remove the patch at that point instead of extending it.

## 8. Application inventory

[APP_INVENTORY.md](APP_INVENTORY.md) covers every module and built-in, with
this information for each:

* ID and purpose;
* what it imports: network, BLE, ESP-NOW, audio, IMU, multitouch, card,
  notifications;
* card assets;
* the Phase 3.5 build result and size;
* how much the layout must change for 240 × 536;
* a recommendation.

Speaker, beeper and microphone are marked as **unconfirmed on the target**:
the board's published specification lists no audio hardware.

The recommendations follow the product direction: a standalone handheld, no
phone mirroring, an app-oriented home screen, games and utilities and
wireless exploration first, core in flash and optional content on the card.
**Nothing has been removed or moved.**

Count: 74 apps + 40 watchfaces + 1 loader test = **115** modules.
`faces/common` is shared header code, not a module. It is why an earlier
count said 116.

## 9. Final verification

### Firmware

| | Phase 3 | Phase 3.5 | Change |
|---|---|---|---|
| `amoledos.bin` | 0x43EA80 | 0x43DF40 | −2,880 B |
| Free in 5 MB slot | 15 % | 15 % | — |
| DIRAM used | 143,487 B | 143,695 B (42.05 %) | +208 B |
| IRAM | 16,384 B (100 %) | 16,384 B (100 %) | — |
| Flash `.text` | 2,622,796 B | 2,618,952 B | −3,844 B |
| Flash `.rodata` | 1,682,692 B | 1,683,188 B | +496 B |
| External RAM, static | 415,040 B | 412,224 B | −2,816 B |
| Exported symbols | 2,978 | 2,987 | +9 |
| Warnings | 3 | 3 (same) | — |

Each row has a cause:
* The internal RAM grows by the reader and the atomic lock.
* Flash and PSRAM shrink because the OTA download, the Store download and
  (since the checkpoint) the firmware writer are compiled out while
  disabled. `.rodata` grows by the refusal messages and the portal text.

Measured on the final checkpoint build (`esp_idf_size` on `amoledos.map`;
total image 4,447,935 B).

### Modules

`tools/build_apps.ps1 -IncludeTests`, all 115 modules, 3.25 h, report in
`build/module-report-phase35/` (Phase 3's report kept beside it).

| | Phase 3 | Phase 3.5 |
|---|---|---|
| Pass every check | 113/115 | **115/115** |
| Apps / watchfaces / loader test | 72/74, 40/40, 1/1 | 74/74, 40/40, 1/1 |
| Identifier | — | all `PCOMPAT1-8abb21c3bac8a5c7805fae7f9f76947c` |
| `S32C1I` sequences | DOOM 8, Game Boy 10, NES 7 | **0** in all 115 |
| Unresolved imports, embedded local paths | 0, 0 | 0, 0 |
| Total size | 5,082,252 B (113 modules) | 5,311,880 B (115); the same 113: 5,093,392 B |
| Per module | — | +96 to +100 B each, the identifier section (42 B identifier, 40 B section header, 17 B name), and nothing else; DOOM, Game Boy and NES included |
| Module warnings | | DOOM 1 (`dg_system.c:433`, a `noreturn` function that returns; inherited). `chatarra` has an unused static function (`ch_ui.c:597`, inherited), reported when its component compiles from scratch |

Checks per module: entry symbol, ABI, symbols, relocation types, local paths,
C library, compatibility identifier, atomics.

Every module, old and new, carries an empty `DYNAMIC` program header that
`readelf` complains about. It comes from the existing strip step, is the same in
Phase 3 modules, and is not read by the loader.

**115 against 116.** The module count is 74 + 40 + 1 = 115. A count of 116
came from including `faces/common` (shared header code) or a temporary copy
of the loader test in `apps/`. `build_apps.ps1` now lists only directories
with a `main` component.


### Not tested

* `tools/build_apps.sh` (macOS/Linux) was **not run**. Only the PowerShell
  script was used.
* `tools/update_harness.c` was updated but **not compiled**; there is no
  host C compiler here. The same applies to the simulator, so `gen_store.py`
  could not be run end to end. Its compatibility gate is the
  `compat_id.module_identifier` function that the unit tests cover.
* `docs/APP_INVENTORY.md` is generated by scripts kept in the untracked
  `docs/internal/` folder, with hand-written classifications. The tracked
  file is the result to review.
* No module was loaded by `dlopen` on a device. The refusal paths in
  `aos_dynapp.c` and `aos_store.c` were checked by code review. The decision
  they rely on was checked in the emulator.

## Files changed in this phase

New:
* `tools/compat_id.py`
* `tools/tests/test_compat_id.py`
* `tools/compat_test/`: emulator test (`-Other` for a module of another build), with `CMakeLists.txt`, `main/`,
  `make_blobs.py`, `run.ps1` and `sdkconfig.defaults`
* `components/elf_loader/aos_module_contract.cmake`
* `components/aos_dynapp/aos_dynapp_compat.c`
* `components/aos_hal/Kconfig`
* `components/aos_hal/include/aos_distribution.h`
* `tools/idf-patches/spi_bus_lock.py`
* `tools/idf-patches/idf_patches.cmake`
* `docs/DISTRIBUTION.md`
* `docs/APP_INVENTORY.md`
* this report

Changed:
* Build:
  * top `CMakeLists.txt` (includes the ESP-IDF patches)
  * `sdkconfig.defaults` (distribution options)
  * `components/elf_loader/elf_loader.cmake` (module flags, identifier section)
  * `components/aos_dynapp/CMakeLists.txt`
* Loader and identifier:
  * `components/aos_dynapp/include/aos_dynapp.h`
  * `components/aos_dynapp/aos_dynapp.c`
  * `components/aos_dynapp/aos_symbols.c` (regenerated, +9)
  * `tools/gen_symbols.py`
* Store and updater:
  * `components/aos_web/aos_store.c`
  * `components/aos_web/aos_web.c`
  * `components/aos_hal/include/aos_update.h`
  * `components/aos_hal/aos_update.c`
  * `components/aos_apps/aos_app_settings.c`
* Tools:
  * `tools/check_module.py` (`compat` and `atomics` checks)
  * `tools/build_apps.ps1` (115 modules, compat column)
  * `tools/gen_store.py`
  * `tools/gen_update.py`
  * `tools/coredump.sh`
  * `tools/update_harness.c`
  * `tools/update_test_server.py`
  * `tools/idf-patches/0001-…patch` (now the upstream fix)
  * `tools/idf-patches/apply.sh` (report only)
* Modules:
  * all 115 `main/idf_component.yml` (loader pin)
  * `apps/chatarra/main/CMakeLists.txt`
  * `apps/chatarra/main/ch_world.c` (comment)
  * `apps/visor3d/managed_components` (removed)
* Docs:
  * `MODULE-ABI.md`
  * `BUILDING.md`
  * `ARCHITECTURE.md`
  * `PROJECT_STATUS.md`
  * `STORE.md`
  * `UPDATE.md`

## Checkpoint addendum (2026-12-22)

Phase 3.5 was approved and committed as a checkpoint on
`migration/esp-idf-6.1`. Changes made for the checkpoint:

* **Firmware installation off by default.**
  `CONFIG_POCKETOS_WEB_FW_UPLOAD_ENABLE` (off) gates the portal's
  `POST /api/ota`. `aos_hal_ota_begin()` refuses every caller, loadable
  modules included, unless the OTA download or the portal upload is
  enabled. Going back to the other OTA slot is refused while neither is,
  because PocketOS has then never written that slot.
  * In this build `esp_ota_begin()` is not linked at all.
  * The symbol table and the compatibility identifier are unchanged
    (`PCOMPAT1-8abb21c3bac8a5c7805fae7f9f76947c`, 2,987 symbols).
  * Re-verified on the final firmware: `check_module.py` on every built
    module (114 in place; the loader test passed in the full run, its
    temporary build folder is gone), QEMU 21/21, unit tests 11/11.
  * [DISTRIBUTION.md](DISTRIBUTION.md) now separates build compatibility,
    integrity and authenticity.
* **GitHub `main`.** It had seven documentation commits by then, ending
  with `8dbccf85` (the changelog split). They were merged normally into
  the branch.
* **Branding.** The inherited AmoledOS project page is replaced by a
  PocketOS development page with no installer.
  * The Pages workflow runs only by hand, and only with the repository
    variable `POCKETOS_PAGES_ENABLE`.
  * `gen_site.py` refuses a catalogue or a firmware without a PocketOS
    identifier.
  * The upstream owner's Search Console verification file was removed.
* **Product direction and languages.**
  [PRODUCT_REQUIREMENTS.md](PRODUCT_REQUIREMENTS.md) and a PocketOS
  [ROADMAP.md](ROADMAP.md) record the approved product direction and the
  permanent programming-language policy.
  * C++ modules are policy but not yet supported by the loader or the
    module build ([MODULE-ABI.md](MODULE-ABI.md#c-modules)).

## Remaining risks

| Risk | Note |
|---|---|
| Nothing has run on hardware | the identifier gate, atomics and SPI fix are verified statically and in the emulator only |
| No firmware authenticity | no signed images, no secure boot; every install path is off until a design exists. Serial flashing is unrestricted |
| Atomics behaviour under load | protocol reviewed, not measured; run the three emulators on the board |
| Display adaptation | every module is laid out for 368 × 448; the inventory's estimate is static |
| Audio hardware unknown on the target | modules that use the speaker or microphone may lose function |
| ESP-IDF upgrade | the SPI patch blocks any version but 6.1.1 by design; drop it when the fix is released |
| Upstream names inside the firmware | the image and CMake project are still `amoledos`, as are the mDNS name and the USB product string; renaming them is a separate change |
| C++ modules not supported | `project_so()` compiles `*.c` only, the loader runs no `.init_array`, no C++ runtime is exported; the work changes the identifier |
| Untested tooling | `tools/build_apps.sh`, the desktop simulator, `tools/update_harness.c` and `tools/gen_store.py` end to end have not been run in this migration |

## Next steps (each needs approval)

1. Done: the report was reviewed and Phase 3.5 approved on 2026-12-22.
2. Done at the checkpoint: the branch is committed in reviewable pieces,
   merged with `main`'s documentation commits and pushed to
   `origin/migration/esp-idf-6.1`. It is not merged into `main`.
3. Hardware port, starting without flashing:
   * identify the connected board;
   * read and verify a full backup of its 16 MB flash;
   * write a recovery procedure;
   * then get approval for a first flash.
4. On the board, check:
   * that the firmware boots without a card;
   * that a Phase 3.5 module loads and a legacy one is refused;
   * DOOM, Game Boy and NES under load.
5. Run `tools/build_apps.sh` once on macOS or Linux; build and run the
   simulator, `tools/update_harness.c` and `tools/gen_store.py` end to end.
6. Decide on the inventory's recommendations before moving or removing
   anything.
