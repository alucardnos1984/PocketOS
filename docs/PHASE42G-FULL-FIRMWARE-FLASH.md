# Phase 4.2g: first flash of the full PocketOS firmware (performed; acceptance paused)

PocketOS is an independently developed fork of
[AmoledOS](https://github.com/charliejgallo/ESP32S3_AmoledOS) by Charlie
Gallo; PocketOS is developed by Klimis Pepes.

This document prepares the first boot of the **full** PocketOS firmware on
the Waveshare ESP32-S3-Touch-AMOLED-1.91-M V2. Sections 1–10 are the
preparation as written before the flash.

**Update 2026-12-23:** the flash was performed on 2026-12-22 with the
owner's approval. It was the first complete boot of the full firmware.
The acceptance tests were then paused by the owner. The results so far
and the open items are in section 11; nothing there that was not run is
marked passed.

- **The board now:** the bring-up diagnostic application `32b81ec1`
  (section 15 of [PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md)).
- **Deferred:** the remaining stand-alone diagnostic tests. They are
  deferred by the owner, **not cancelled and not passed** (section 9).
- **Kept as they are:** the battery stays disconnected and the microSD card
  stays out for the first boot.

Contents:

1. Build
2. Configuration checks
3. What the firmware does at its first boot
4. The factory settings partition (NVS at 0x9000)
5. Touch: a bounded retry, logging and counters (recommendation)
6. Repository synchronisation with main (plan)
7. The flash procedure
8. Acceptance plan for the full firmware
9. Deferred and unresolved items carried over
10. What was not done
11. Flash and acceptance so far (2026-12-22 to 23, paused)
12. 1.0.0-beta.2 on the board (2026-12-23)

## 1. Build

- **Source:** `migration/esp-idf-6.1` at `5a42dde7`, the approved and pushed
  tree. It includes the touch-map fix `6d404f21`.
- **Build:** from an empty build directory (`build/fresh-5a42dde7`), with
  ESP-IDF 6.1.1 through `tools/build_firmware.ps1`.
- **Flash set:** copied to `build/phase42g-full-5a42dde7/` (ignored by git),
  with `SHA256SUMS.txt`.
- **Warnings:** three, all present before this work:
  - `esp_sleep_get_wakeup_cause` is deprecated (`aos_hal_esp32.c`);
  - `style_cb` and `switch_row` are defined but not used
    (`aos_app_settings.c`).

| File | Offset | Size | SHA-256 |
| --- | --- | --- | --- |
| `bootloader/bootloader.bin` | 0x0 | 21,232 B | `c185ccab416c4e505b1a5a6b38fde4f955139a502df8dcc862da0ebfc88b895c` |
| `partition_table/partition-table.bin` | 0x8000 | 3,072 B | `3f9ba846c4c4ea0bbb4cd44f8c99c01e0fca25e07a8e7dec369413a9b74f4497` |
| `ota_data_initial.bin` | 0xF000 | 8,192 B | `7d2c7ac4888bfd75cd5f56e8d61f69595121183afc81556c876732fd3782c62f` |
| `pocketos.bin` | 0x20000 | 4,384,880 B | `4629f331fe419aa81a12d2d36f45fe1f34291cd3c9bfa8ca23fd1cfe11db4071` |
| `pocketos.elf` | — | 30,812,096 B | `8817b3e659b277efe6e66a85bb00625c119423b3f694071653c6bd986a8faa52` |

**Checks run on this build:**

| Check | Result |
| --- | --- |
| `tools/check_flash.py --project pocketos` | **OK**: version `5a42dde7` (no `-dirty`), ESP-IDF v6.1.1, configured QIO (header DIO; the bootloader switches), every file inside its partition |
| Application size | 4,384,880 B in the 5,242,880 B `ota_0` slot: 858,000 B (16.4 %) free |
| Static memory (`esp_idf_size`) | internal DIRAM 143,183 of 341,760 B used (41.9 %); IRAM 16,384 of 16,384; PSRAM `.bss` 344,880 B plus the 65,552 B log ring. The free heap at run time (Wi-Fi, Bluetooth and LVGL allocate) is measured on the board (test F7) |
| Exported symbols | regenerated from this build, byte-identical to the committed table: 2,987 symbols |
| **Module compatibility identifier** | **`PCOMPAT1-93f75a5a152a490b655eaddd94ddf5f4`**, unchanged, the accepted one (`aos_compat.json`) |
| `tools/tests` | 28 of 28 pass |
| Identifier reader in QEMU (`tools/compat_test/run.ps1`) | **19 of 19** cases as expected, against this build. Accepted: `hello_app.so` and `face_hello.so`, built for this identifier. Refused: a legacy module with no identifier (`globtest.so`), a module of the Phase 3.5 build (`simon.so`), another firmware's identifier and twelve malformed cases |
| Not runnable here | the C host harnesses, the simulator and the layout audit, which need a host C compiler or zsh. Not run, not passed |

## 2. Configuration checks

From the build's own `config/sdkconfig.json` and the source:

| Item | Setting or evidence | Result |
| --- | --- | --- |
| Target board | `CONFIG_AOS_BOARD_WAVESHARE_AMOLED_1_91M=y`; `aos_board_191m.c` | correct |
| Geometry | `AOS_SCREEN_W 240`, `AOS_SCREEN_H 536`, portrait, `AOS_SCREEN_RADIUS 0` (not measured) | correct; radius still open |
| Touch map | `6d404f21`: raw limits 239 × 535, anchors at columns 55/185 and rows 60/476, so an uncalibrated map is 1:1 | correct by code and a numerical check; **not yet run on the board** |
| Calibration crosses | (55, 96), (185, 96), (55, 440), (185, 440), (120, 268); the fit is refused outside a = 0.5–2.0 | inside the 240 × 536 panel and inside the anchors |
| Safe GPIO state | `aos_board_gpio_safe_init()` is the first call of `app_main()`, and again in `aos_hal_init()`; it drove the board safely in the bring-up image | correct; GPIO45/46 inputs only, as in the bring-up |
| Shared display and touch reset | at boot, the GPIO17 pulse comes before the panel's init table, and the touch driver starts at least 300 ms after it. At run time a reset is reachable only from the portal's diagnostic `?panelreset=1` | see 3.4 |
| Unsupported hardware | no PMU, RTC, audio codec, I/O expander or USB host: stubs (`axp2101_stubs.c`) and `AOS_BOARD_HAS_USB_HOST` not set | disabled |
| Battery | `CONFIG_AOS_BOARD_BATTERY_FITTED` not set | disabled, as required |
| Store | `CONFIG_POCKETOS_STORE_ENABLE` = n | disabled |
| OTA download | `CONFIG_POCKETOS_OTA_ENABLE` = n | disabled |
| Firmware upload in the portal | `CONFIG_POCKETOS_WEB_FW_UPLOAD_ENABLE` = n | disabled; with both off, `aos_hal_ota_begin()` refuses every caller |
| Hotspot | no fixed password. A 10-character password is drawn from the hardware random source on first use, stored in NVS and shown on the screen; WPA2-PSK. Without a secure random source the hotspot stays off | as designed in Phase 4.2b |
| Security | secure boot off, flash encryption off, no eFuse write in the build | unchanged |
| Partition table | identical to the one on the board (`3f9ba846…`): NVS 0x9000 (24 KB), OTA selector 0xF000, `phy_init` 0x11000, `ota_0` 0x20000 and `ota_1` 0x520000 (5 MB each), `storage` (SPIFFS) 0xA20000 (5 MB), `coredump` 0xF20000 (512 KB) | compatible |
| Bootloader | differs from the board's (`fdb7139c…`): the full firmware enables app rollback, so it needs its own bootloader | must be written |
| On a panic | print and **reboot** (the bring-up halted); a core dump goes to flash | see the stop conditions |
| Console | USB-Serial-JTAG | as the bring-up |

## 3. What the firmware does at its first boot

Read from the source, in boot order. "Writes" means writes to the board's
flash.

1. **The bootloader** (rollback enabled) finds the OTA selector blank and
   writes its first sector once: sequence 1, `ota_0` valid. That is the same
   as on the bring-up's first boot.
2. **NVS.** `aos_hal_init()` calls `nvs_flash_init()` and erases the whole
   NVS partition only if the partition is full or holds a newer format.
   - With the factory NVS still there, neither applies (section 4): the
     factory entries would be **inherited**.
   - With NVS erased beforehand (recommended), it initialises an empty
     partition.
3. **Settings.** PocketOS keeps its own settings in the `pocketos`
   namespace. On a clean NVS every setting is at its default:
   - brightness 80;
   - the screen dims after 60 s and turns off after 300 s;
   - light sleep on, panel sleep off, night deep sleep off;
   - **Wi-Fi "on" but with no saved network, Bluetooth off**;
   - the touch calibration is the identity.
4. **Internal storage.** `aos_board_spiffs_mount()` formats the `storage`
   partition (0xA20000–0xF1FFFF) when it does not mount.
   - The area is blank (all 0xFF) in the factory backup, and PocketOS has
     never written it, so **the first boot formats it**.
   - This is internal flash, not the card, and it is expected. It makes the
     first boot slower (the console shows `mount failed, … formatting...`).
5. **The card is never formatted** (`format_if_mount_failed = false`
   everywhere). With no card the firmware logs `microSD not available` and
   runs from internal flash.
6. **Network.**
   - With no saved network, `aos_hal_net_enable()` logs `no wifi credentials
     stored` and does **not** start the Wi-Fi stack.
   - Bluetooth stays off unless enabled.
   - No connection is attempted at boot.
   - The web portal starts only when a network exists (station, hotspot or
     USB network).
7. **Radio calibration.** `CONFIG_ESP_PHY_CALIBRATION_AND_DATA_STORAGE`:
   when the radio first starts, calibration data is read from NVS or
   written there. The `phy_init` partition (factory app bytes) is not read,
   because `CONFIG_ESP_PHY_INIT_DATA_IN_PARTITION` is off.
8. **Core dump.** The partition is blank. It is written only by a panic and
   erased only on request in the portal.
9. **Other writes.**
   - **NVS:** when the owner changes a setting, and the hotspot password on
     the hotspot's first use.
   - **Never written:** the card (it is out), no application image
     (OTA, Store and upload are off), and no eFuse.

### 3.1 Findings of this review

- **Inheriting the factory NVS would be a problem** (section 4).
  - PocketOS never sets the station configuration until the owner saves a
    network.
  - But ESP-IDF's Wi-Fi driver reads the stored station settings from NVS
    (`CONFIG_ESP_WIFI_NVS_ENABLED`). The firmware's own comment in
    `aos_wifi_scan_prepare()` notes that a start "would otherwise try to
    join whatever network the driver remembers".
- **Touch read period.** The full firmware reads the touch through LVGL at
  `LV_DEF_REFR_PERIOD` = **33 ms** while the screen is lit, and every
  **200 ms** while it is dimmed. The bring-up measured 30 ms; the owner's
  decision "30 ms polling" is in practice 33 ms in the full firmware.
  - The idle failure behaves the same at 20–50 ms (PHASE42C 15.2).
  - At 200 ms only some idle failures land on a read.
  - No change is proposed.
- **Panel recovery.** The comment in `aos_board_panel_hw_reset()` says the
  touch controller "returns in its factory state". That is not established
  (PHASE42C 15.3), but the measured registers are the same either way.
  - The portal's `?panelreset=1` calls the reset without the display lock
    the bring-up's `tinit` took. It is a diagnostic that needs a network.
  - Noted, not changed.
- **The FT3168 reader.** On this board the CST820-only code never runs:
  there is no INT-driven reader task and no sleep command. LVGL reads
  through the stock driver.

## 4. The factory settings partition (NVS at 0x9000)

- **Where.** NVS at 0x9000, 24,576 B (0x6000), in both the factory and the
  PocketOS partition tables.
- **On the board:** the factory NVS, untouched. A read-only read on
  2026-12-22 is byte-identical to the slice of the factory backup:
  SHA-256 `2766559543828169524611cd92563f33fc3b1a6c964554e2dc1a931a77e7939a`.
- **Format.** NVS format version 2, the format ESP-IDF 6.1 uses; both
  written pages pass their CRC. Two pages are in use, four are empty.
- **Contents.** Only names and types are listed here; the values stay in
  the private backup.

| Namespace | Entries | Relevance to PocketOS |
| --- | --- | --- |
| `nvs.net80211` | the Wi-Fi driver's saved state: mode, a station network name and password, cached access-point details, security flags | the factory demo's **example network settings** (not the owner's network). ESP-IDF's Wi-Fi driver would load them whenever the stack starts in station mode |
| `phy` | radio calibration data (1,904 B), the MAC it was taken with, calibration version 670 | harmless: re-used if valid, recalculated and overwritten if not |
| `misc` | declared, empty | none |
| `pocketos` | **absent** | PocketOS starts at its defaults either way |

- **Compatibility.** `nvs_flash_init()` would accept this partition as it
  is, so nothing would erase it automatically.
- **The conflict:** the inherited station settings (3.1).
- **Recommendation: start PocketOS with clean settings.** Erase the NVS
  partition, and nothing else, before the first boot:
  - **offset 0x9000, length 0x6000** (24,576 B, six 4 KB sectors);
  - `esptool erase-region 0x9000 0x6000`.
  - **Justification:** no factory demo network or mode is inherited, and
    the radio calibrates afresh for this firmware. A known, empty state
    also makes the "settings persistence" test meaningful.
- **What is lost:** only the factory demo's settings and calibration,
  restorable as below. Nothing of PocketOS's exists there yet.
- **The factory backup is intact:** `factory_flash_original.bin` and its
  verification copy match `SHA256SUMS.txt` (`ac6ad979…5e05cf`), checked on
  2026-12-22.
- **Restoring only the factory NVS:**
  1. Cut the slice from the backup:
     `dd if=<backup>/factory_flash_original.bin of=factory_nvs.bin bs=4096
     skip=9 count=6`.
  2. Check that its SHA-256 is `27665595…7939a`.
  3. Write it: `esptool write-flash 0x9000 factory_nvs.bin`.
  4. Verify it: `esptool verify-flash 0x9000 factory_nvs.bin`.

  The slice contains a hardware identifier and the demo's settings: keep it
  private and never commit it.
- **Restoring the whole factory firmware:** the full-image procedure of
  [RECOVERY.md](RECOVERY.md#5-restoration-proposed-not-executed), section 5,
  as repeated in [PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md), section
  9 (a 16 MB write of `factory_flash_original.bin` at 0x0 with
  `--flash-mode keep`). It is never run automatically, and only with the
  owner's approval.

## 5. Touch: a bounded retry, logging and counters (recommendation)

Nothing here is implemented. The owner asked for a recommendation first.

**What is known** (PHASE42C 15.2):

- 749 idle failures, all `ESP_ERR_INVALID_RESPONSE` on the 0x02 read, none
  during contact.
- An immediate retry succeeded 748 times. In the one exception, the next
  read 30 ms later succeeded.
- The full firmware already holds the last touch state over up to three
  failed reads (`32b81ec1`) and never returns an error to LVGL.

**A single bounded retry.** On `ESP_ERR_INVALID_RESPONSE`, call the
driver's read once more at once; never a second time, and never on another
error code.

| Effect | Assessment |
| --- | --- |
| Benefit | Small. Failures happen with no finger on the glass, where the hold already hides them from LVGL. A retry gives fresh data instead of a held frame: at most one LVGL period (33 ms) sooner for a press that begins exactly on a failure. No user-visible gain was measured |
| Latency | about 0.2 ms of extra I2C, once every ~3.4 s while idle |
| Bus contention | none worth counting. The bus is shared with the IMU (read on demand by games and one HAL path); ESP-IDF's I2C master serialises it, and a retry holds it for about 0.2 ms |
| Risk | low; it must stay bounded (one retry) so that a dead chip cannot stall LVGL's read |

**Logging is the real cost.**

- The driver logs every failure itself (`FT5x06: … I2C read error!`, from
  `ESP_RETURN_ON_ERROR`).
- Every log line also goes into the portal's 64 KB log ring, which survives
  a restart as "the previous boot".
- At about 1,040 lines an hour (~75 B each), the idle touch errors alone
  would fill the ring in under an hour. That would erase the record that
  exists to explain a crash.

**Recommendation.** The first two parts change only `aos_hal_esp32.c`, add
no exported symbol and leave the module compatibility identifier unchanged.

1. **Counters in the HAL:**
   - reads;
   - failures;
   - failures recovered by the retry;
   - failures with a finger down;
   - the longest run of consecutive failures.

   Expose them through the existing portal status JSON and the system
   information screen. Not through a new exported function: that would
   change the identifier.
2. **Rate-limited, never silent, logging:**
   - log the first failure after boot in full;
   - then one summary line at most once a minute (for example
     `touch: 17 read failures in 60 s, 17 recovered by one retry, 0 during
     contact`);
   - log at once and in full any failure the retry does not recover, any
     failure during contact, and any run of three.

   The driver's own per-failure line is then set to `ESP_LOG_NONE` for its
   tag (`FT5x06`) only, so that the HAL's lines replace it rather than hide
   it. Every failure stays counted and reported.
3. **The bounded retry:** acceptable and cheap, but **optional**. Adopt it
   together with 1 and 2, or not at all; it is not needed for correct
   behaviour.
4. **Not recommended:**
   - more than one retry;
   - hiding the failures without counting them;
   - a dedicated FT3168 driver;
   - an interrupt-driven reader. No evidence calls for one.

## 6. Repository synchronisation with main (plan)

**Facts.**

- `origin/main` carries two documentation commits made with the owner's
  authorisation after the branches split at `8dbccf85`:
  - `803da448` changes `README.md`;
  - `f9ba7966` changes `CHANGELOG.md`.
- The migration branch changed both files too. A trial merge, run with
  `git merge-tree` without touching the working tree, conflicts in exactly
  those two files and nowhere else.

**Plan (needs the owner's approval; nothing has been merged):**

1. **Bring main's two commits onto `migration/esp-idf-6.1`** with an ordinary
   merge commit (`git merge origin/main`). No rebase, no history rewrite, and
   main itself untouched.
2. **`CHANGELOG.md`:**
   - keep every migration-branch entry exactly as it is;
   - main's block "Development checkpoints — 2026-12-22" is a short summary
     of the Phase 3.5, 4.1, 4.2a and 4.2b entries the migration branch
     already records in detail. Part of it is out of date ("No PocketOS
     firmware has been flashed", "hotspot credential generation remains
     under review");
   - check it item by item against the migration entries, then replace it
     with a one-line pointer to those entries. Nothing newer is overwritten.
3. **`README.md`:**
   - main's version is newer than the branch's in its status line and its
     hardware table (V2, v0.2, the 32 GB card test, the battery note);
   - the branch's version is newer in its product, architecture and
     language-policy text;
   - combine the two, then bring the status line up to date: first PocketOS
     boot on the board, full firmware prepared and not flashed, "do not
     flash the firmware from main".
4. **Check:** after the merge, `git diff origin/main` on these two files
   shows only the intended changes.
5. **Later, separately approved:** integrating the migration branch into
   main (a pull request). Not part of this phase.

## 7. The flash procedure

Every step that touches the board needs the owner's approval of this
procedure first. `<port>` is the board's USB port and `<backup>` the private
backup folder; neither is written into the repository.

### 7.1 Preconditions

| # | Condition | How it is checked |
| --- | --- | --- |
| P1 | The owner has approved this procedure, including or excluding the NVS erase (7.5) | in writing |
| P2 | The battery is disconnected | owner |
| P3 | The microSD card is out | owner |
| P4 | The board is on its stand, nothing on the glass, USB-C connected | owner |
| P5 | The factory backup is intact | `sha256sum -c SHA256SUMS.txt` in `<backup>`: both images OK |
| P6 | The flash set is intact | `sha256sum -c SHA256SUMS.txt` in `build/phase42g-full-5a42dde7`; `check_flash.py build build/phase42g-full-5a42dde7 --project pocketos` OK |
| P7 | No console recorder holds the port | the recorder is stopped |

### 7.2 Board identity and state (read-only)

1. `esptool --port <port> chip-id`: ESP32-S3 (QFN56) v0.2, embedded PSRAM 8 MB.
2. `esptool --port <port> flash-id`: manufacturer 0x20, device 0x4018, 16 MB.
3. `esptool --port <port> get-security-info`: secure boot and flash
   encryption disabled, `SPI_BOOT_CRYPT_CNT` 0, all key blocks USER/EMPTY.
4. `esptool --port <port> read-flash 0x8000 0xC00 pt.bin`: its SHA-256 must
   be `3f9ba846…` (the partition table is the same).

Stop if any result differs.

### 7.3 Files and offsets

The four files of section 1, and nothing else:

| Offset | File | Erased by the write |
| --- | --- | --- |
| 0x0 | `bootloader/bootloader.bin` | 0x0–0x5FFF |
| 0x8000 | `partition_table/partition-table.bin` (identical to the board's) | 0x8000–0x8FFF |
| 0xF000 | `ota_data_initial.bin` (blank selector; the new bootloader initialises it) | 0xF000–0x10FFF |
| 0x20000 | `pocketos.bin` | 0x20000–0x44EFFF |

**Partition compatibility:**

- the table is unchanged;
- the application fits `ota_0` with 858,000 B to spare;
- the bootloader ends at 0x52EF, before the table;
- nothing is written to `ota_1`, `storage`, `coredump` or `phy_init`.

### 7.4 Required and optional erase operations

- **Required:** none beyond what the writes erase (7.3). **No chip erase.**
- **Optional, recommended:** the NVS partition, `erase-region 0x9000
  0x6000` (section 4). If the owner declines it, the factory NVS is
  inherited, and test F14 must check that no factory network is ever
  joined.
- **Done by the firmware itself:** the format of `storage` at the first
  boot (3, item 4), and NVS writes when settings change.

### 7.5 Commands

From `build/phase42g-full-5a42dde7`, at 460,800 baud:

1. (Optional, recommended) `python -m esptool --chip esp32s3 -p <port>
   --after no-reset erase-region 0x9000 0x6000`
2. `python -m esptool --chip esp32s3 -p <port> -b 460800 --before
   default-reset --after no-reset write-flash --flash-mode dio --flash-freq
   80m --flash-size 16MB 0x0 bootloader/bootloader.bin 0x8000
   partition_table/partition-table.bin 0xf000 ota_data_initial.bin 0x20000
   pocketos.bin`
   - These header options are the build's own: they set the bootloader's
     header to DIO, 80 MHz and 16 MB, and the bootloader then switches to
     QIO.

### 7.6 Read-only post-flash verification (before the first boot)

1. `python -m esptool --chip esp32s3 -p <port> --before no-reset --after
   no-reset verify-flash 0x0 bootloader/bootloader.bin 0x8000
   partition_table/partition-table.bin 0xf000 ota_data_initial.bin 0x20000
   pocketos.bin`: all four "digest matched".
2. If the NVS was erased: `read-flash 0x9000 0x6000 nvs-after.bin`, which
   must be all 0xFF.

Stop if either fails; do not boot.

### 7.7 First boot and the console

1. Start the console recorder (no time limit; it stops only on command).
2. Reset the board: `esptool --before no-reset --after hard-reset chip-id`.

**Expected, from the source** (not yet observed; exact text may differ):

- the ESP-IDF start-up lines, with `App version: 5a42dde7` and
  `flash io: qio`;
- `Waveshare ESP32-S3-Touch-AMOLED-1.91-M V2: safe GPIO state applied`;
- `PocketOS 5a42dde7 starting up` and `boot reason: …`;
- `no PMU on this board; battery pin … mV` (battery not fitted);
- `mount failed, … formatting...`, then `SPIFFS: … bytes used`: the
  internal storage being formatted, **first boot only**;
- `microSD not available`;
- `no wifi credentials stored`;
- the panel and `FT3168 touch at 0x38`; `touch calibration loaded:
  x = 10000/10000*raw + 0/100, y = …` (the identity);
- `board: …`, `watchfaces from modules: 0`, `dynamic apps loaded: 0`;
- then the home screen;
- about every 3.4 s, an `FT5x06 … I2C read error!` line. This is expected
  (section 5) and counted in the tests.

### 7.8 Stop conditions

Stop testing, leave the board powered on, and report if any of these
happens:

- more than two resets in the first 5 minutes, a boot loop, or any
  `PANIC`, `abort()`, watchdog or brownout reset;
- no image on the screen 60 s after the console shows the home screen
  started;
- abnormal heat, a smell, or a USB current far above the bring-up's;
- any attempt to join a Wi-Fi network that the owner did not save, or any
  network activity at boot;
- a write to the card (it is out, so any card error is a stop), or any
  firmware-update activity;
- touch read failures during contact, or far above ~1,040 an hour while
  idle;
- the internal-storage format failing (`SPIFFS … ESP_FAIL`): the firmware
  still runs, but report it before going on.

### 7.9 Recovery

In every case the ROM download mode stays reachable over USB-Serial-JTAG;
if esptool cannot connect, hold BOOT while plugging the cable in.

1. **Back to the known diagnostic image:** write the four files of
   `build/phase42c-touchdiag-32b81ec1` (its own bootloader, partition table,
   selector and application) at the same offsets, then verify.
2. **Factory settings only:** the NVS slice of section 4.
3. **Full factory firmware:** the 16 MB image, as in section 4
   (RECOVERY.md, section 5).
   - Never automatic; only with the owner's approval.
   - It also restores the original partition table, so the full image, not
     a part of it, must be written.

## 8. Acceptance plan for the full firmware

Status of every test: **not run**. Each is guided one at a time; recording
starts before the instruction and stops only when the owner says they have
finished; counts come from the owner, never assumed.

| # | Test | How | Pass when |
| --- | --- | --- | --- |
| F1 | Boot stability | first boot, then 3 resets and one USB unplug and replug; idle 30 min | no unexpected reset; boot reason correct each time |
| F2 | Home screen and navigation | open and close every built-in app reachable from the home screen; swipe back | each opens and returns; record any that does not fit 240 × 536 (layout adaptation is a later phase, so a misfit is noted, not failed) |
| F3 | Display rendering | colours, text, the status bar, brightness levels, dim and off timeouts | readable and correct; corner clipping noted for the radius |
| F4 | **Raw touch coordinates** (before any calibration) | Settings → Touch → Raw view; the five calibration crosses, the four quarter interiors, edges and corners; owner says where the finger is, the screen shows the raw value | the raw values are recorded. This settles PHASE42C 15.3. **No calibration before this** |
| F5 | Touch calibration | Settings → Touch → Calibrate, five crosses; then F4 again in normal mode | the fit is accepted (a and b logged), then touches land within the fingertip's own uncertainty; any rejection is recorded |
| F6 | Settings persistence | change brightness, a timeout and the language; reset; unplug and replug | all three kept |
| F7 | Memory | the system information screen and the portal's status after boot, after opening 5 apps, after 30 min | internal, DMA and PSRAM free are recorded; no steady fall |
| F8 | System information | the about or system screen | version `5a42dde7` and the board name are shown; the compatibility identifier where the screen or the portal shows it |
| F9 | Wi-Fi | scan; save the owner's network; connect; portal reachable; forget it | each step works; no other network joined |
| F10 | Hotspot | start the setup hotspot | the password is generated, shown with the QR, WPA2; joining works; it stops cleanly |
| F11 | Bluetooth | switch on, then off | starts and stops without error; off after a reset if left off |
| F12 | USB serial | console output and the portal over USB if offered | lines arrive; no disconnect loop |
| F13 | IMU | tilt in each direction; one motion app | the axes are mapped (the bring-up's open I2 item) |
| F14 | Missing hardware | volume, beep, the power menu, the battery display, an RTC time with no network | no crash; each shows "not available" or does nothing harmful; the battery is reported as not fitted |
| F15 | Without the card | all of F1–F14 run with no card | core services work; no card errors beyond "not available" |
| F16 | Card mounting and stress | later, **separate approval**: insert the expendable card; mount; then the stress tests of the Phase 4.2 plan (section 8) | it mounts without formatting; no corruption |
| F17 | Module loading | later, with the card: the four modules built for this identifier (`flappy`, `gemas`, `hello_app`, `face_hello`) load; a Phase 3.5 module and a legacy one are refused | gate works on the board. No 115-module rebuild |
| F18 | Sleep and wake | the screen's dim and off; light sleep with a touch to wake (INT on GPIO41); "power off" (deep sleep) and BOOT to wake | each wakes; after deep sleep the system's boot reason (`aos_hal_boot_reason()`) is "deep sleep" (the console's start-up line says "other" for it) |
| F19 | Touch read failures in use | the counts over F1–F18 | idle rate ~1,040 an hour, none during contact, no stuck or phantom touch |

## 9. Deferred and unresolved items carried over

These stay open. None is marked passed:

- **Bring-up tests not run** (PHASE42C 15.6):
  - 50 deliberate taps, 30 rapid taps, 10 long presses, 20 drags (4 done);
  - the first touch after a long idle, the 180° rotation test, test 1g;
  - touch tests at 300 kHz or with Waveshare's init.
- **Unresolved** (PHASE42C 15.3):
  - taps aimed inside the quarters read at the edges (F4 addresses it);
  - whether GPIO17 resets the touch controller;
  - the three-read hold, which was never exercised.
- **Hypotheses** (PHASE42C 15.5): the idle state of the controller, and
  register 0x86.
- **Earlier open items:**
  - the IMU axis directions (F13);
  - the corner radius;
  - the card tests (F16);
  - deep sleep current;
  - the bootloader's own log over USB;
  - the GPIO6 warning.

## 10. What was not done

- Nothing was written to the board, nothing was erased, and no eFuse was
  touched.
- The only board operation was a read-only read of the NVS (section 4).
- The battery is disconnected, the card is out, and nothing was soldered.
- Not done: the factory restoration, the 115-module rebuild, the
  application redesign and the C++ SDK.
- No merge into main and no change to main.

## 11. Flash and acceptance so far (2026-12-22 to 23, paused)

### 11.1 The flash

- **Preconditions** (section 7.1): all were confirmed before writing.
  - The factory backup verified against its checksums.
  - The board's identity, flash and security state were unchanged.
  - The partition table on the board matched the build's.
  - The battery was disconnected and the card was out.
- **Erase:** the NVS partition only (0x9000, length 0x6000), as
  recommended in section 4. It read back blank.
- **Write and verify:** the four files of the `5a42dde7` flash set; the
  read-only verification matched all four.
- **Not done:** no other erase, no eFuse change, no card formatting.

### 11.2 Boots and observations

- **First boot (2026-12-22): the first complete boot of the full
  firmware**, a milestone.
  - The console showed the version `5a42dde7`, PSRAM, QIO and the boot
    slot.
  - The internal storage partition was formatted, as expected (4.8 MB
    shown).
  - The interface started in Spanish, the base language, because the
    settings were erased. The owner switched it to English.
- **USB console:** nothing arrives after `app_main` starts. Flashing tools
  also cannot reach the chip while PocketOS runs.
  - Hypothesis, unverified: the USB start-up in `aos_usb_init()` drops
    the USB pad briefly, and the host never re-enumerates the port.
  - Until this is fixed, flashing needs download mode by hand: hold BOOT
    while plugging the cable in.
- **Cold boot after a USB unplug and replug (2026-12-23):**
  - the console showed an MSPI timing-tuning warning (the tuning fell
    back to a default point);
  - the interface then froze: dim, the clock stopped, touch ignored.
- **One press of the reset button** cleared the freeze. It produced two
  restarts about 15 s apart. After that the board ran normally. The
  reported boot reason was "power-on", not a crash, and there was no
  further restart while observed.
- **The owner's photos:**
  - the home screen is upright;
  - the menu labels and the Settings rows were broken mid-word at
    240 px;
  - About shows `5a42dde7` and the board name;
  - Diagnostics shows internal RAM, PSRAM and the CPU temperature.

### 11.3 Acceptance status (section 8), interim

| Status | Tests |
| --- | --- |
| Pass | F8 (system information), F2 (navigation; with layout defects, fixed since in `c63450d3`, not yet flashed) |
| Partial | F3, F6, F7, F14, F15, F18 |
| **Fail** | F1 (the cold-boot freeze and the double restart), F12 (the USB console) |
| Not run | F4 (raw touch), F5, F9, F10, F11, F13, F16, F17, F19 |

### 11.4 Paused, not cancelled

On 2026-12-23 the owner paused the hardware validation to give priority
to the boot logo ([BOOT-LOGO.md](BOOT-LOGO.md)). These stay open, and
none is marked passed:

- the remaining acceptance tests above, starting with F4: the raw touch
  coordinates, before any calibration;
- the USB console investigation (F12);
- the cold-boot freeze and the double restart (F1);
- everything in section 9.

The next firmware image combines the 240 px layout fix (`c63450d3`) and
the boot logo, so both are checked in one flash session.

Resumed on 2026-12-23 with that image, 1.0.0-beta.2: see section 12.

## 12. 1.0.0-beta.2 on the board (2026-12-23)

Installed with the owner's approval: 1.0.0-beta.2, build `088bd634`
([VERSIONING.md](VERSIONING.md)). Only the application slot was written.
The console and photo records are kept privately, outside the repository.

### 12.1 Before the flash (all passed)

- The flash set matched its checksums. `tools/check_flash.py` reported
  version `1.0.0-beta.2`, build `088bd634`, not dirty, flash mode QIO.
- The beta.1 recovery set and the factory backup verified against their
  checksums.
- Battery disconnected, no microSD card (owner).
- The buttons were identified before any press was asked for. BOOT
  (GPIO0) is the **right** button: a press woke the screen, a second went
  back a screen, and the board did not restart. RESET is the **left**
  button.
- Download mode by hand: BOOT held while the cable was plugged in. The
  screen stayed dark.
- Read-only checks, all identical to the factory records:
  - chip type and revision (v0.2), features and crystal;
  - flash identity, 16 MB;
  - security: secure boot and flash encryption disabled, no protection
    flags.
- The partition table read back identical to the build's. The OTA selector
  showed slot 0 valid, and the settings partition held data.
- The running image (beta.1, `5a42dde7`) verified against the recovery set
  before it was replaced.

### 12.2 The flash

- **Write:** `pocketos.bin` alone at `0x20000`, keeping the flash mode,
  frequency and size. Only the region the image covers was erased. The
  tool verified the written data's hash.
- **Read-back:** a separate `verify-flash` of the image matched.
- **Preserved:** the partition table, the OTA selector and the settings
  partition (NVS) read back byte for byte identical to before. The
  interface came back in English, the language the owner had chosen.
- **Not touched:** the bootloader, the partition table, the OTA data and
  NVS were not written. No full erase, no eFuse change.

**Restarting out of download mode (procedure finding).** With download mode
entered by hand, esptool's `--after hard-reset` (the RTS line) did **not**
restart the chip: the screen stayed dark. `--after watchdog-reset` did. Use
`watchdog-reset` after a flash in manual download mode.

### 12.3 Results

| Status | Item |
| --- | --- |
| **Pass** | Flash, hash and read-back verification; settings, partition table and OTA data preserved |
| **Pass** | V2 (photo): About PocketOS shows `PocketOS 1.0.0-beta.2`, `Build 088bd634`, `AMOLED-1.91-M V2` |
| **Pass** | V3: `App version: 1.0.0-beta.2` in the console, at every start captured (six) |
| **Pass**, owner-reported, no photo | V1 (the About row); the menu, Settings rows and quick tiles fit the 240 px screen (`c63450d3`); touch and navigation responsive, the BOOT button goes back |
| **Pass** | Five controlled restarts (12.4): each reached a working interface |
| **Fail** (layout) | About PocketOS page: the title wraps to two lines and is clipped by the status bar; "Watchfaces (internal memory)" runs past the right edge |
| **Partial** | L4 (starts are reliable, logo not judged), L5 (touch after boot fine, touch during the logo not tested) |
| **Open** | L1–L3: the logo was up for a fraction of a second, too short to judge. The owner asked for a minimum time; this is 1.0.0-beta.3, built and not flashed ([BOOT-LOGO.md](BOOT-LOGO.md#timing)) |
| **Open**, not run | V4 (portal; no network configured) |
| **Open** | F1, the cold-boot freeze: not reproduced in five tries, not ruled out (12.4). F12, the USB console: still no output after `app_main` (12.5) |

### 12.4 Controlled restarts

The console was recorded before each test. The owner watched the screen
and confirmed each test finished before the next one started. A test
counted only if the interface came up on its own; none needed help.

| # | How | Off for | PSRAM timing tuning | On screen |
| --- | --- | --- | --- | --- |
| 0 | first start after the flash: watchdog reset out of download mode | — | passed | logo very briefly, then the interface |
| 1 | USB unplugged and replugged | 10 s | **failed**, fell back to index 5 | normal; still alive and on time later |
| 2 | USB unplugged and replugged | 10 s | **failed** | normal; dimmed on its own after 60 s, one tap woke it |
| 3 | USB unplugged and replugged | 10 s | **failed** | as 2 |
| 4 | USB unplugged and replugged | 60 s | passed | as 2 |
| 5 | RESET (left) button, cable in | — | **failed** | one restart, no double restart; as 2 |

- **No freeze** in five tries. F1 stays open: it happened once on beta.1
  and has not been reproduced.
- **The PSRAM timing tuning** (`W MSPI Timing: tuning fail, best point is
  fallen back to index 5`) failed on four of six starts. In each of those
  the board had been running seconds before. It passed after a minute
  unpowered and after a long stay in download mode. The beta.1 start that
  froze (11.2) had the same warning. The PSRAM memory test that follows it
  passed every time.
- **Hypothesis, unverified:** the 80 MHz octal PSRAM timing is marginal
  while the chip is warm, and the fallback point is good enough most of
  the time but not always. The warning came with a freeze once and
  without one four times, so it is a lead, not a cause.
- **Not done, proposals for the owner:**
  - more restarts with the board warm, counting freezes against the
    warning;
  - logging the tuning point chosen;
  - a test build with PSRAM at 40 MHz, for comparison.

### 12.5 The USB console

- **The port stays listed.** While PocketOS runs, the computer still shows
  the board's USB serial/JTAG port as working. The recording's connection
  was never reported lost after start-up. Yet nothing arrives after
  `main_task: Calling app_main()`. Once, a single line more came through:
  the board layer's "safe GPIO state applied", the first thing `app_main`
  logs.
- **The silence starts where `aos_usb_init()` runs.** That function drops
  the USB pad for 100 ms on purpose, so a host still holding an earlier USB
  mode's address sees a detach.
- **Refined hypothesis, unverified:** the host does not register that short
  detach. The chip's USB serial side comes back reset, while the host keeps
  its old state for it. The result is a port that is listed but dead, which
  would also explain why the flashing tools cannot reach the chip.
- **Light sleep is not involved.** It is only allowed on battery, and with
  no battery declared the board always counts itself as on USB.
- **Not done, proposals for the owner:**
  - restarting the port from the computer's side while PocketOS runs;
  - a test build that skips the pad drop at a plain power-on;
  - confirming through the portal's log that the firmware keeps logging.
- No code was changed.

### 12.6 The desktop simulator

The project's desktop simulator was built and run for the first time in
this migration, on Ubuntu 24.04 under WSL.

- **Build workarounds, at build time only, no source change:**
  - mbedtls 3.6 built locally;
  - `SO_NOSIGPIPE` defined to Linux's equivalent;
  - the JPEG headers copied from the managed components.
- **What was audited:** the committed 1.0.0-beta.3 source, whose interface
  is the same as beta.2's. In English, with screenshots and the layout
  audit, it covered the home screen, the launcher in all three styles, the
  control centre, Settings and its 14 pages.
- **Agrees with the board:** the About PocketOS defects match the owner's
  photo, and the menu, Settings list and quick tiles fit.
- **Also found (open, not fixed):**
  - Settings → Menu: the "Honeycomb" style label runs off the right edge,
    and the portal explanation next to the QR code breaks words mid-word.
  - Settings → Battery: "plugged in" is split mid-word, and two row labels
    are cut to "Char…" and "Time on bat…". The simulator has a battery
    gauge that the 1.91-M does not, so this page differs on the board.
  - Settings → Diagnostics: row labels cut to "Fre…", "PMU pow…" and
    "Last …".
  - The launcher shows one app's Spanish name in English ("Reloj de
    ajedrez", the chess clock).
  - The honeycomb launcher has two icons partly past the screen edge,
    probably by design of its layout; to be confirmed.

### 12.7 Still open after this session

F1 and F12 (12.4, 12.5); L1–L3 and the logo parts of L4 and L5, on
1.0.0-beta.3; V4; the layout defects in 12.3 and 12.6; the acceptance
tests of section 11.3 not run yet, from F4 (raw touch); and everything in
section 9. None is marked passed.
