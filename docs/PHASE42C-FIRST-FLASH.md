# Phase 4.2c: first flash of the bring-up image

The procedure for the first PocketOS code to run on the Waveshare
ESP32-S3-Touch-AMOLED-1.91-M V2: the bring-up image of Phase 4.2b.

- **Milestone, 2026-12-22: the first PocketOS code booted on the board.**
  The owner accepted the results of section 13 (commit `67f154ad`):
  - accepted: the display, QIO flash, the initial memory stability and
    the initial thermal observations;
  - still partial: touch and the IMU.
  The touch investigation is in [section 14](#14-touch-investigation-2026-12-22).
- Written 2026-12-22 as a proposal. The owner authorised the flash of the
  bring-up image the same day, and it was carried out as described here:
  the results are in [section 13](#13-first-flash-and-diagnostic-results-2026-12-22).
- Anything beyond that flash still needs its own approval: the full
  firmware, an erase, the card write tests and deep sleep.
- In the board-support plan this is step 4.2e
  ([PHASE42-BOARD-SUPPORT-PLAN.md](PHASE42-BOARD-SUPPORT-PLAN.md#9-order-of-work-and-approvals)).
- The image itself, and why it is safe, is described in
  [PHASE42B-IMPLEMENTATION-REPORT.md](PHASE42B-IMPLEMENTATION-REPORT.md#10-the-bring-up-image).
- The way back to the factory firmware is
  [RECOVERY.md](RECOVERY.md#5-restoration-proposed-not-executed), unchanged.
- `COMx` is the board's port, `<backup>` the private factory-backup folder and
  `<images>` the folder of the files to flash (section 3). Their real paths
  are kept in the internal notes, not here.

**What this flash does.** It writes about 460 KB into four
regions of the 16 MB flash: the bootloader, the partition table, the OTA
selector and the bring-up application. It does **not** erase the chip, does
not touch eFuses or security settings, and connects no battery.

**What the bring-up image then does.** At boot it only reads and displays:
chip, memory, I2C, IMU, display patterns, touch, the battery pin and the
card's description. It writes nothing to the internal flash at any time. It
writes to the microSD card only when `sdtest` or `stress` is typed, and only
into its own new file `PKOS_BRINGUP.TMP`. It never formats the card. On a
crash it halts instead of rebooting.

## 1. Preconditions (all must hold; otherwise stop)

| # | Check | How | Pass |
| --- | --- | --- | --- |
| P1 | The factory backup is intact | in `<backup>`: `sha256sum -c SHA256SUMS.txt` (or `Get-FileHash` on both images) | `factory_flash_original.bin` and `factory_flash_verification.bin`: both **OK**, 16,777,216 bytes, SHA-256 `ac6ad979fe3745d106b67fa0bf64634df589bed2519bcc52460bb3b1175e05cf` |
| P2 | **A second physical copy exists** | the owner copies `<backup>` to a second drive or medium (not the same disk) and runs `sha256sum -c SHA256SUMS.txt` **on the copy** | OK on the copy; the owner confirms it in writing. RECOVERY.md section 7 records that this is still to do. |
| P3 | Waveshare's published factory image is at hand as the fallback | RECOVERY.md section 5, "Second source" | file present, SHA-256 as recorded there |
| P4 | Power | **battery disconnected**; USB-C to the PC only; nothing on the header pins | as stated |
| P5 | microSD | for the first boot: **no card**. Later: the owner's expendable card (nominally 32 GB), FAT32 or exFAT, with at least 12 MB free and nothing on it worth keeping | as stated |
| P6 | Tools | the ESP-IDF 6.1.1 Python environment with esptool 5.7.0 (RECOVERY.md section 2), in an ESP-IDF shell so the toolchain is on `PATH` | `python -m esptool version` prints 5.7.0 |
| P7 | The images | section 3 checks pass | as stated |

## 2. The right board and the right port

1. Connect **only this board** over USB-C. Disconnect any other ESP32 board.
2. List the ports (read-only):

   ```powershell
   [System.IO.Ports.SerialPort]::GetPortNames()
   Get-PnpDevice -PresentOnly | Where-Object InstanceId -match 'VID_303A'
   ```

   The board is **VID 0x303A / PID 0x1001** ("USB Serial Device" plus "USB
   JTAG/serial debug unit"), RECOVERY.md section 3. Exactly one such device
   must be present; its COM number is `COMx` below.
3. Confirm the chip and its security state (read-only; they restart the
   chip, which is harmless):

   ```powershell
   python -m esptool --chip esp32s3 -p COMx chip-id
   python -m esptool --chip esp32s3 -p COMx flash-id
   python -m esptool --chip esp32s3 -p COMx get-security-info
   ```

   | Field | Must be |
   | --- | --- |
   | Chip | ESP32-S3 (QFN56), revision **v0.2**, Embedded PSRAM 8 MB |
   | MAC | the one in `<backup>`'s `hardware_identification.txt` (compare privately; do not paste it into any tracked file or issue) |
   | Flash | manufacturer 0x20, device 0x4018, 16 MB |
   | Security | flash encryption off, secure boot off, download mode unrestricted: the values of RECOVERY.md section 6 |

   **Stop** on any difference.

## 3. The exact files

Built on 2026-12-22 from commit `e3c17add` (a clean checkout of
`migration/esp-idf-6.1`; app version `e3c17add`, not `-dirty`) with
`tools/build_firmware.ps1 -ProjectRoot tools\bringup`, ESP-IDF 6.1.1. The
files below were copied unchanged from that build into the untracked folder
`build/phase42c-bringup-e3c17add/` of the working copy: that folder is
`<images>`. (A rebuild gives other hashes, because the build time is in the
image: flash these files, or record new hashes for new ones.)

| Offset | File (in `<images>`) | Size | SHA-256 |
| --- | --- | --- | --- |
| `0x0` | `bootloader/bootloader.bin` | 22,128 B | `fdb7139c133c5bda0324dd5a7d73f161c2e06d4c45205bcc7895cd35e0af8bb5` |
| `0x8000` | `partition_table/partition-table.bin` | 3,072 B | `3f9ba846c4c4ea0bbb4cd44f8c99c01e0fca25e07a8e7dec369413a9b74f4497` |
| `0xF000` | `ota_data_initial.bin` | 8,192 B | `7d2c7ac4888bfd75cd5f56e8d61f69595121183afc81556c876732fd3782c62f` |
| `0x20000` | `pocketos_bringup.bin` | 437,536 B | `1e8208d9f9448ba63f3907b2fc4f3bd752d505ce476aad68c3eebcfa9eb538ab` |

Also in `<images>`, not flashed: `pocketos_bringup.elf` (for decoding a
backtrace, SHA-256 `c119a5ca4db709a733bfb00c5792c33fb81715a3146abc7366f9cfddbc2c9d68`), `flasher_args.json`, `flash_args`,
`config/sdkconfig.json` and `SHA256SUMS.txt` (the hashes above).

**Do not flash any other image.** In particular not `build/pocketos.bin` (the
full firmware, a later step with its own approval), not an older build of
`tools/bringup`, and never an AmoledOS image (`amoledos.bin`), which drives
GPIO45/46 and the 1.8" board's pins.

### 3.1 Checks before the flash (offline, write nothing)

From the repository root:

```powershell
python tools\check_flash.py build build\phase42c-bringup-e3c17add --project pocketos_bringup
cd build\phase42c-bringup-e3c17add; sha256sum -c SHA256SUMS.txt; cd ..\..
```

`check_flash.py` must end with `OK … every check passed` and print **no**
`WARNING: built from uncommitted changes`. Its hashes must equal the table
above. It checks:

- the project is `pocketos_bringup` and the image carries the board name
  "Waveshare ESP32-S3-Touch-AMOLED-1.91-M V2";
- the four regions do not overlap and lie inside 16 MB;
- the bootloader starts at 0 and ends (0x566F) before the partition
  table at 0x8000;
- the partition table parses (MD5 included) and its partitions do not
  overlap;
- `ota_data_initial.bin` sits exactly on `otadata` (0xF000, 8 KB) and the app
  inside `ota_0` (0x20000, 5 MB);
- the headers say DIO, 80 MHz, 16 MB, matching the esptool arguments;
- no encryption, no secure boot, no virtual eFuses in the build's
  configuration.

### 3.2 The partition layout, and what stays of the factory flash

| Range | Factory content | After this flash | Used by the bring-up |
| --- | --- | --- | --- |
| 0x0000–0x5FFF | factory bootloader | **PocketOS bootloader** (22,128 B to 0x566F; the rest of its last sector erased) | yes |
| 0x6000–0x7FFF | no partition (any tail of the factory bootloader, or erased) | unchanged | no |
| 0x8000–0x8FFF | factory partition table | **PocketOS partition table** (3 KB, then erased to the sector end) | yes |
| 0x9000–0xEFFF | factory NVS (Waveshare's demo Wi-Fi settings, RF calibration) | unchanged; PocketOS's `nvs` partition | **no**: the bring-up never initialises NVS |
| 0xF000–0x10FFF | factory `phy_init` and the start of the factory app | **OTA selector** (all 0xFF: boot `ota_0`) | yes |
| 0x11000–0x1FFFF | factory app | unchanged; PocketOS's `phy_init` (0x11000, 4 KB) | no: no radio |
| 0x20000–0x8AFFF | factory app | **bring-up app** (437,536 B to 0x8AD1F; the rest of its last sector erased) | yes |
| 0x8B000–0x2CCF6F | the rest of the factory app | unchanged | no |
| 0x2CCF70–0xFFFFFF | erased (unused by the factory image) | unchanged; includes `ota_1` 0x520000, `storage` 0xA20000, `coredump` 0xF20000 | no (core dumps are off in this image) |

esptool erases whole 4 KB sectors, so each region is rounded up to its sector end. Nothing outside those four ranges changes. The leftovers are never
executed or read by the bring-up image, and the factory restore (section 9)
rewrites all 16 MB anyway.

## 4. The flash (needs approval)

From `<images>`, with the board connected and section 2 passed:

```powershell
python -m esptool --chip esp32s3 -p COMx -b 460800 --before default-reset --after no-reset `
  write-flash --flash-mode dio --flash-freq 80m --flash-size 16MB `
  0x0 bootloader/bootloader.bin `
  0x8000 partition_table/partition-table.bin `
  0xf000 ota_data_initial.bin `
  0x20000 pocketos_bringup.bin
```

- Exactly these four files and offsets. No `erase-flash`, no
  `--erase-all`, no `@flash_args` shortcut, no other file.
- `--after no-reset` leaves the chip in download mode, so the next command
  checks the flash before the image ever runs.
- esptool verifies each region with a digest as it writes. It must report
  `Hash of data verified.` four times.
- If esptool cannot connect: the manual entry (hold BOOT, press and release
  RESET, release BOOT), RECOVERY.md section 3. If it still fails, **stop**.

Then, read-only, the same files against the chip:

```powershell
python -m esptool --chip esp32s3 -p COMx --after no-reset verify-flash `
  0x0 bootloader/bootloader.bin `
  0x8000 partition_table/partition-table.bin `
  0xf000 ota_data_initial.bin `
  0x20000 pocketos_bringup.bin
```

All four must report `-- verify OK (digest matched)`.

## 5. First boot and the expected console output

Start the monitor; it resets the chip into the image. Save the log:

```powershell
python -m esp_idf_monitor -p COMx --target esp32s3 --toolchain-prefix xtensa-esp32s3-elf- --timestamps --save-log <images>\pocketos_bringup.elf
```

The log is kept in the internal records only (it contains the MAC). Expected,
in this order (timestamps and addresses vary):

```text
ESP-ROM:esp32s3-20210327
...
I (…) boot: ESP-IDF v6.1.1 2nd stage bootloader
I (…) boot.esp32s3: SPI Speed      : 80MHz
I (…) boot.esp32s3: SPI Mode       : QIO
I (…) boot.esp32s3: SPI Flash Size : 16MB
I (…) boot: Partition Table:
        … nvs 0x9000, otadata 0xf000, phy_init 0x11000, ota_0 0x20000, ota_1 0x520000, storage 0xa20000, coredump 0xf20000
I (…) boot: Loaded app from partition at offset 0x20000
…
I (…) app_init: Project name:     pocketos_bringup
I (…) app_init: App version:      e3c17add
I (…) esp_psram: Found 8MB PSRAM device
…
I (…) bringup: safe GPIO state applied before any driver
BRINGUP start: PocketOS bring-up image for the Waveshare ESP32-S3-Touch-AMOLED-1.91-M V2
BRINGUP 1 boot: PASS …
BRINGUP 2 flash_mode: INFO built for QIO 80m …
BRINGUP 0 usb_console: PASS this line arrived over USB-Serial-JTAG; host seen: yes; commands enabled
BRINGUP 3 i2c_scan: PASS …0x38…0x6B…
BRINGUP 4 imu: PASS …
I (…) co5300: version: 2.2.0
W (…) co5300: The 36h command has been used and will be overwritten by external initialization sequence
W (…) co5300: The 3Ah command has been used and will be overwritten by external initialization sequence
I (…) aos_panel: RM67162 240x536 portrait, QSPI 40 MHz, TE off, never read
BRINGUP 5 display: showing full-screen red … green … blue … white … black
BRINGUP 5 display: brightness ramp 0 -> 100 -> 60
BRINGUP 5 display: INFO …
BRINGUP 6 touch: INFO FT3168 ready; touch the five targets …
BRINGUP 7 battery_adc: INFO …
BRINGUP 8 sd: SKIP no card answered (…). Nothing was formatted or written. …
BRINGUP 9 display_sd: SKIP not run at boot: it writes to the card. Type stress
BRINGUP 11 memory: INFO …
BRINGUP 10 deep_sleep: INFO hold BOOT for 3 s, or type sleep (BOOT wakes it)
BRINGUP summary: … PASS, 0 FAIL; steps 2, 5, 6, 7, 10 need the owner's eyes or meter; …
BRINGUP commands (type, then Enter): …
BRINGUP live: imu ok … g; battery pin … mV, scaled … mV; usb host yes
```

The two `co5300` warnings are expected (report section 4.1). A
`BRINGUP live` line follows every 10 s. Each touch prints
`BRINGUP touch x y`.

**If `SPI Mode : QIO` is missing**, or flash read errors or resets appear
here: section 8.

## 6. The session, step by step

| Order | Action | Look for |
| --- | --- | --- |
| 1 | watch the boot (no card) | the lines of section 5; no reset loop; squares on the screen |
| 2 | look at the screen during step 5, then type `display` to see it again | colours, orientation, corners, grid, brightness (checklist D1–D6) |
| 3 | touch the five yellow crosses, then the four screen edges | `BRINGUP touch x y` lines (T1–T2) |
| 4 | turn the board slowly; watch `BRINGUP live` | the IMU axes follow (I2) |
| 5 | type `status` | summary, memory, a live line |
| 6 | unplug USB; insert the expendable card; plug USB back in | at boot: `BRINGUP 8 sd: PASS mounted, nothing written …` and the card info |
| 7 | (optional) note the card's files on a PC first, to compare later | — |
| 8 | type `sdtest` | `BRINGUP 8 sd_write: PASS …` with write and read speeds and a CRC32 |
| 9 | type `stress` (3 passes) | `BRINGUP 9 display_sd: PASS …`; the animation runs all through |
| 10 | (if a leftover is reported) type `sdclean` | it deletes only a file with the test header |
| 11 | type `sleep` (or hold BOOT 3 s); then press BOOT | the screen goes dark; BOOT restarts the image (step 1 again, no test runs by itself) |
| 12 | unplug USB | end of the session |

The 30-minute stress (`stress 30m`), clock changes and mount cycles are the
next step (plan section 8), after this checklist is accepted.

Console commands: `help`, `status`, `display`, `sdmount` (mounts a card
inserted later; never formats, writes nothing), `sdtest`, `stress [N|Nm]`
(any key stops it), `sdclean`, `sleep`.

## 7. Acceptance checklist

To be filled in on the board. Record the log and photos in the internal
records. The results of 2026-12-22 are in
[section 13.4](#134-checklist-results-section-7).

**Boot and console**

- [ ] B1 esptool wrote and verified the four regions; `verify-flash` matched
- [ ] B2 `BRINGUP start` and every step line arrive over USB; no reboot loop
- [ ] B3 step 1: ESP32-S3 v0.2, flash 16 MB (manufacturer 0x20), PSRAM 8 MB; reset reason recorded
- [ ] B4 the bootloader logs `SPI Mode : QIO` (or the DIO fallback is applied and recorded, section 8)
- [ ] B5 app version `e3c17add`, project `pocketos_bringup`

**Buses and sensors**

- [ ] I1 step 3: 0x38 and 0x6B only
- [ ] I2 step 4: `WHO_AM_I` 0x05; |a| ≈ 1 g at rest; record which way +X, +Y and +Z point when the board is turned

**Display** (step 5; the owner's eyes)

- [ ] D1 each full colour is correct (red is red: RGB order)
- [ ] D2 the colour bars are in order
- [ ] D3 the corner marks are red top-left, green top-right, blue bottom-left, white bottom-right (orientation, no mirroring), with the USB-C port's side recorded
- [ ] D4 the grid lines are straight and continuous, no offset at any edge (column and row gap 0)
- [ ] D5 the brightness ramp is smooth; no flicker or tearing that matters
- [ ] D6 the visible corner radius, in pixels (for `AOS_SCREEN_RADIUS`)

**Touch** (step 6)

- [ ] T1 each of the five targets echoes within ±5 px of 12/12, 227/12, 120/268, 12/523, 227/523
- [ ] T2 the edges reach about 0–239 and 0–535: record the real range (for the touch window)

**Battery pin** (step 7; no battery connected)

- [ ] A1 the reading is stable (spread under about 30 mV); value recorded. It is the charger's output, **not** a battery voltage.

**microSD**

- [ ] S1 with no card: step 8 is SKIP, nothing hangs, nothing is formatted
- [ ] S2 with the card: it mounts at 20 MHz; card info and free space recorded
- [ ] S3 `sdtest`: PASS; `PKOS_BRINGUP.TMP` is gone afterwards; the card's other files are unchanged
- [ ] S4 `stress`: 3 passes, no CRC, SDMMC or SPI error, the animation keeps running

**Sleep and memory**

- [ ] Z1 `sleep`: the display goes dark; BOOT wakes it and the image boots again with no test running. The USB current in deep sleep, if a USB meter is available.
- [ ] M1 step 11: free internal, DMA and PSRAM figures recorded
- [ ] H1 after 10 minutes the board is no warmer than with the factory demo

## 8. QIO and the DIO fallback

The image is configured for **QIO at 80 MHz**, like the factory firmware,
which already runs this XMC flash in QIO. The header says DIO and the
bootloader switches to QIO itself, which is why esptool is given
`--flash-mode dio`.

If the bootloader does not print `SPI Mode : QIO`, or if there are flash read
errors, a boot loop or a hang before `BRINGUP start`:

1. Stop and unplug. Keep the log.
2. On the PC: set `CONFIG_ESPTOOLPY_FLASHMODE_DIO=y` (and remove
   `CONFIG_ESPTOOLPY_FLASHMODE_QIO=y`) in `tools/bringup/sdkconfig.defaults`,
   delete `tools/bringup/sdkconfig` and `tools/bringup/build`, rebuild from a
   committed tree, and run section 3.1 on the new folder. Record its new
   hashes.
3. Flash it as in section 4 (the same four offsets), **with a new approval**.
4. If DIO fails too: restore the factory image (section 9) and stop.

## 9. Restoration to the factory firmware

[RECOVERY.md](RECOVERY.md#5-restoration-proposed-not-executed) section 5,
unchanged, with its own approval:

1. `sha256sum -c SHA256SUMS.txt` in `<backup>` (P1).
2. `python -m esptool --chip esp32s3 -p COMx write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x0 <backup>\factory_flash_original.bin`
3. `python -m esptool --chip esp32s3 -p COMx verify-flash 0x0 <backup>\factory_flash_original.bin`
4. RESET: Waveshare's demo starts; `chip-id` and `get-security-info` match
   RECOVERY.md section 6.

The full 16 MB write covers every region the bring-up flash touched. The
bring-up image changes no eFuse and no security setting, so nothing else
needs restoring. The ROM download mode cannot be disabled by any flash
content: the manual BOOT + RESET entry always works.

## 10. Stop conditions

Stop at once, unplug USB and keep the log, if any of these happens. Do not
retry a write; the owner decides the next step.

- Section 1 or 2 does not pass exactly (backup hashes, second copy, chip,
  MAC, flash, security state, more than one matching device).
- `check_flash.py` fails, warns `-dirty`, or a hash differs from section 3.
- esptool reports an error, or `Hash of data verified` / `verify OK` is
  missing for any region.
- Any sign of a write outside the four regions, or any eFuse or security
  message.
- A boot loop, a panic (`Guru Meditation`, a backtrace: the image halts), a
  brownout reset, or no `BRINGUP start` within 10 s of reset.
- A FAIL in steps 1, 3 or 4, or the display showing nothing at all after
  step 5.
- The board, the panel or the USB connector getting hot, any smell, or the
  USB port dropping off the PC repeatedly.
- `sdtest` or `stress` reporting a CRC, SDMMC or I/O error, or any change to
  the card other than the temporary file: no further card writes.
- Anything that would need a battery, a measurement on the board, soldering
  or an eFuse operation. None of these is part of this step.

A stop is followed by a report. If the board does not return to a known state
by a reset, the factory restoration (section 9) is the way back, with its
own approval.

## 11. After this step

- The checklist results set the panel orientation, the corner radius and
  the touch window. If they change `aos_hal.h`, the module identifier is
  recomputed, and only then are the 115 modules rebuilt.
- The full firmware (plan step 4.2g) is a separate flash with its own
  approval. Two things matter there and not here:
  - the factory NVS at 0x9000 holds Waveshare's demo Wi-Fi station
    settings. PocketOS would read it as its own `nvs` partition. Erasing that
    one region (`erase-region 0x9000 0x6000`) before the first PocketOS boot
    is recommended; that is an erase, with its own approval;
  - the full firmware writes core dumps to the `coredump` partition on a
    crash, and keeps settings in NVS and SPIFFS: it does write the flash,
    unlike the bring-up image. Its PHY calibration data is built into the
    app, so the factory bytes left at 0x11000 are not read.
- The battery stays disconnected until its own approvals (charge-current
  resistor, measurements, connection).

## 12. Pre-flash record (2026-12-22)

Read-only checks, run with the board on USB and the factory firmware still on
it. Nothing was written to the board. The raw outputs are in the internal
records only (they contain the MAC).

| Check | Result |
| --- | --- |
| P1 factory backup | **pass**: both images 16,777,216 B, SHA-256 `ac6ad979…5e05cf`, equal to `SHA256SUMS.txt`; all 13 files of the folder read-only |
| P2 second physical copy | **waived by the owner**, who accepted the risk. The verified factory backup (P1) and the Waveshare fallback (P3) stand. |
| P3 Waveshare fallback | **pass**: downloaded from Waveshare's public repository (branch `main`); 2,936,688 B, SHA-256 `ef7a3b8acefd2946e84ef2ad61a09e9836315049e694c44b3b91c3e8331543dd`, which matches the recorded `ef7a3b8a…331543dd`. Compared with the board's backup it differs only inside NVS (0x9000–0xA07B), and the backup is erased beyond the file's end. Kept read-only outside the repository. |
| P4 power | battery disconnected (owner); USB only |
| P5 microSD | **pass**: removed by the owner before the flash |
| P6 tools | **pass**: esptool 5.7.0 |
| P7 images | **pass**: `check_flash.py` OK for `build/phase42c-bringup-e3c17add` (version `e3c17add`, no `-dirty`); `SHA256SUMS.txt` OK for all five files; every hash equals section 3 |
| Port | **pass**: exactly one VID 0x303A / PID 0x1001 device |
| Chip | **pass**: ESP32-S3 (QFN56) revision v0.2, 40 MHz crystal, embedded PSRAM 8 MB; USB mode USB-Serial/JTAG |
| MAC | **pass**: equal to the private record (compared by script, not printed) |
| Flash | **pass**: manufacturer 0x20, device 0x4018, 16 MB |
| Security | **pass**: `get-security-info` and the full `espefuse summary` identical, line for line, to the Phase 4.1 records: secure boot off, flash encryption off (`SPI_BOOT_CRYPT_CNT` 0), no read or write protection, download mode and USB-Serial-JTAG enabled |
| Flash content | **pass**: `verify-flash 0x0 factory_flash_original.bin`: digest matched, so the board still holds exactly the backed-up factory image |
| Partition offsets | **pass** (`check_flash.py`): bootloader 0x0 (ends 0x566F), partition table 0x8000, `otadata` 0xF000, `ota_0` 0x20000; no overlap; headers DIO / 80 MHz / 16 MB |

## 13. First flash and diagnostic results (2026-12-22)

The owner authorised the flash of the bring-up image, and only that. Before
it, the owner waived the second backup copy (P2) and removed the microSD card
(P5); the battery stayed disconnected. Raw logs and photos are kept in the
internal records only, because the esptool logs contain the MAC.

### 13.1 Checks just before the flash

All read-only, repeated minutes before the write, with the factory firmware
still on the board:

- the port: one VID 0x303A / PID 0x1001 device;
- the MAC: equal to the private record;
- the chip: ESP32-S3 (QFN56) revision v0.2;
- security: identical to the Phase 4.1 records, line for line;
- the factory backup: `SHA256SUMS.txt` OK for both images;
- the Waveshare fallback: SHA-256 OK;
- the images: `check_flash.py` OK for `e3c17add` (not dirty), and
  `SHA256SUMS.txt` OK for all five files.

### 13.2 The flash

The command of section 4: esptool 5.7.0 at 460,800 baud, `write-flash
--flash-mode dio --flash-freq 80m --flash-size 16MB`, `--after no-reset`.

| Region | Erased | Written | esptool |
| --- | --- | --- | --- |
| bootloader | 0x0–0x5FFF | 22,128 B at 0x0 | hash verified |
| partition table | 0x8000–0x8FFF | 3,072 B at 0x8000 | hash verified |
| OTA selector | 0xF000–0x10FFF | 8,192 B at 0xF000 | hash verified |
| bring-up app | 0x20000–0x8AFFF | 437,536 B at 0x20000 | hash verified |

- Nothing else was erased: the erase ranges are exactly those of section 4.
- The read-only `verify-flash` of the same four files then reported "digest
  matched" for each.
- The factory application, which started at 0x10000, is now partly
  overwritten. The way back to it is still
  [RECOVERY.md](RECOVERY.md#5-restoration-proposed-not-executed), with the
  unchanged backup.

### 13.3 First boot

**How the console was captured.** On this board the USB port stays listed
across a reset, but a reset through the RTS line alone does nothing. So the
capture used esptool's own hard reset (`chip-id --after hard-reset`), then
reopened the port at once with DTR and RTS released. The ROM and bootloader
lines are printed before the port reopens, so they are not in the capture.
The application log is complete from about 0.1 s.

**What the log shows:**

- project `pocketos_bringup`, version `e3c17add`, ESP-IDF v6.1.1; the ELF
  SHA-256 prefix matches section 3;
- `spi_flash: flash io: qio`: the flash runs in QIO, so no DIO fallback was
  needed;
- every step line arrived; the summary was 3 PASS, 0 FAIL.

**Warnings:**

- `spi_common: GPIO 6 is conflict with others and be overwritten`. GPIO6
  is the panel's CS. The safe initialisation drives it high before the SPI
  bus takes it over as CS, and the bus driver reports the takeover. Harmless.
- The two `co5300_spi` notes about commands 36h and 3Ah. These are expected:
  the board's init sequence sets them.
- A recurring touch read error, described in 13.5.

**Stability:** the board ran for about 62 minutes, through three display
replays, the touch tests and `status` commands:

- no reset, no panic, no reboot loop;
- free internal memory was 339,115 B at boot and 339,019 B at the end.

### 13.4 Checklist results (section 7)

| Item | Result |
| --- | --- |
| B1 | **pass**: four regions written and hash-verified; `verify-flash` matched |
| B2 | **pass**: `BRINGUP start` and every step line over USB; no reboot loop |
| B3 | **pass**: ESP32-S3 v0.2, two cores, flash ID 0x204018 (16 MB), PSRAM 8 MB. Reset reason 11 (the USB peripheral: esptool's reset); wake causes 0x1 |
| B4 | **pass, by another route**: the bootloader's `SPI Mode` line cannot be captured over USB-Serial-JTAG (13.3), but the application reports `flash io: qio`. No DIO fallback |
| B5 | **pass**: `pocketos_bringup`, `e3c17add` |
| I1 | **pass**: 0x38 and 0x6B only |
| I2 | **partial**. **Pass:** `WHO_AM_I` 0x05, revision 0x7C, \|a\| 0.972 g at rest, 30.1 °C; the readings follow the board when it is handled. **Not done:** the axis directions; the owner skipped the position test. One data point: on its stand, upright with USB-C down, Y reads −0.94 g. An accelerometer at rest reads +1 g on the axis pointing up, so +Y probably points toward the USB-C end. X and Z are not determined. |
| D1 | **pass** (owner): red, green, blue, white and black are correct, so the RGB order is right |
| D2 | **pass** (owner's photo): white, yellow, cyan, green, magenta, red, blue, left to right; the black bar merges with the bezel. The camera showed yellow as greenish; the owner confirmed it is yellow by eye |
| D3 | **pass** (owner's photos): red top-left, green top-right, blue bottom-left, white bottom-right, with USB-C at the bottom. No mirroring: MADCTL 0x00 is right |
| D4 | **pass** (owner's photo): the grid is even and continuous to all four edges, with no visible offset. A 1–2 px offset would not show at the photo's resolution |
| D5 | **pass** (owner): the brightness ramp is smooth |
| D6 | **not measured**. The crosses 12 px from the edges and the 40 px corner squares are fully visible. `AOS_SCREEN_RADIUS` stays 0 |
| T1 | **partial**. **Pass:** the axes are neither swapped nor mirrored; the owner saw each echo square appear under the finger. **Not met:** the ±5 px target. Finger presses read top-left (41, 1), top-right (239, 1), middle (121, 254), bottom-right (231, 535), and bottom-left between (4, 529) and (40, 535) over seven presses. The edge targets sit about 1 mm from the glass edge, so presses there read at the edge. The middle one was 14 px off in y |
| T2 | **pass**: x 4–239 and y 1–535 were reached, i.e. the whole panel. The touch window stays the full panel |
| A1 | **pass**: 2,075–2,082 mV at the pin (4,150–4,164 mV scaled), a 7 mV spread over an hour. This is the charger's output, **not** a battery voltage |
| S1 | **pass**: step 8 SKIP (`ESP_ERR_TIMEOUT`); nothing hung, nothing formatted |
| S2–S4 | **not run**: no card; the card tests need their own approval |
| Z1 | **not run** |
| M1 | **pass**: internal 339,115 B free (largest block 249,856), DMA 331,435, PSRAM 8,385,492 (largest block 8,257,536) |
| H1 | **pass** (owner): cool to slightly warm after about 35 minutes |

None of the stop conditions of section 10 occurred.

### 13.5 Findings and open items

Items 1 to 3 are investigated in [section 14](#14-touch-investigation-2026-12-22).

1. **Touch read errors.** `FT5x06: I2C read error!` appears every 3.4–3.45 s
   from boot onwards while the screen is idle: about 1,050 an hour.
   (Corrected: this first said "whether or not the screen is touched";
   14.3 found that it never happens during contact.)
   - Each one costs a single 30 ms poll; touch keeps working.
   - The cause is not confirmed. A likely one is the FT3168 not answering
     while it changes power mode.
   - Next steps: read the chip's power-mode register, and read on the
     interrupt line (GPIO41) instead of polling.
2. **Missed presses: not confirmed** (corrected 2026-12-22; see 14.4).
   - In one run, five presses and four edge drags produced only 4 touch
     events. That run was recorded in a fixed time window, which could
     close before the owner had finished, so the count is not evidence
     of a missed press.
   - In the follow-up, all five presses registered.
3. **Touch accuracy.** It is not established at the ±5 px level. A stylus,
   or targets farther from the edges, would separate finger error from a
   real offset.
4. **IMU axes and the corner radius** are still to be measured (I2, D6).
5. **The bootloader's log** cannot be captured over USB-Serial-JTAG this way.
   QIO is confirmed by the application instead.
6. **The GPIO6 warning** is harmless (13.3). It could be silenced by
   releasing the pin before the SPI bus starts.

No value in `aos_hal.h` changes from these results. The module compatibility
identifier therefore stays `PCOMPAT1-93f75a5a152a490b655eaddd94ddf5f4`, and
the 115-module rebuild still waits. A measured corner radius would change
the identifier.

### 13.6 What was not done

- No full firmware, no erase beyond the four regions, and no eFuse or
  security change.
- No battery connected, no card test, no deep sleep, no DIO fallback, no
  recovery, and no module rebuild.
- The board now runs the bring-up image. The application writes nothing
  to its flash. (ESP-IDF's bootloader did write the OTA selector's first
  sector once on the first boot; see 15.1.)

## 14. Touch investigation (2026-12-22)

The owner accepted the results of section 13 and asked for this
investigation. It used the image already on the board where it could; the
board was not flashed again. The battery stayed disconnected and the microSD
card stayed out.

### 14.1 Method

- **Recording.** A recorder with no time limit (it stops on a command) put
  the PC's time on every console line and a marker at the start and end of
  each test. No test window could expire before the owner was ready.
- **Counts.** The owner reported how many touches were actually made. The
  log gives how many were detected.
- **Waveshare's reference:** the factory program in
  `waveshareteam/ESP32-S3-AMOLED-1.91`, commit `e134d305`, folder
  `02_Example/ESP-IDF/07_FactoryProgram`: `components/esp_touch/touch_bsp.c`,
  `components/i2c_bsp/i2c_bsp.c` and `main/example_qspi_with_ram.c`.
- **Error paths:** ESP-IDF 6.1.1, `esp_driver_i2c/i2c_master.c` and
  `esp_lcd/i2c/esp_lcd_panel_io_i2c.c`.

### 14.2 Our FT3168 path compared with Waveshare's

| Item | PocketOS (`aos_board_touch_new()`, `esp_lcd_touch_ft5x06` 1.1.1) | Waveshare factory program |
| --- | --- | --- |
| I2C driver and clock | ESP-IDF's new `i2c_master` driver at 400 kHz (`AOS_I2C_HZ`), glitch filter 7, internal pull-ups | the legacy driver at 300 kHz, internal pull-ups |
| Transaction timeout | none: esp_lcd waits forever; the controller's SCL timeout still ends a stuck transfer | 1,000 ticks (1 s), but the result is ignored |
| Init writes | nine FT5x06 settings: 0x80 = 70, 0x81 = 60, 0x82 = 16, 0x83 = 60, 0x84 = 10, 0x85 = 20, 0x87 = 2 ("enter monitor after 2 s"), 0x88 = 12, 0x89 = 40 | only 0x00 = 0 (normal mode) |
| Read sequence | 1 byte at 0x02; if 1..5, 6 bytes per point from 0x03 | 1 byte at 0x02; if non-zero, 4 bytes from 0x03 |
| What counts as a touch | 0x02 between 1 and 5 | any non-zero 0x02 |
| Coordinates | x from 0x03–0x04 (0–239), y from 0x05–0x06 (0–535), portrait | the same registers, turned into landscape 536 × 240 |
| INT (GPIO41) | an input with a falling-edge type and no handler: unused | unused |
| Poll | every 30 ms (bring-up loop; LVGL's port in the full firmware); FreeRTOS tick 100 Hz | LVGL every 30 ms; FreeRTOS tick 1 kHz |
| Reset | GPIO17, shared with the panel: 10 ms low, then 150 ms plus up to 300 ms before the first touch access | GPIO17 through the panel's reset; no wait specified for the touch controller |
| A failed read | logged by the driver; taken as "no finger" by the bring-up loop and by the full firmware, which also returns success to LVGL | the return value is ignored; a failed 0x02 read leaves an uninitialised byte |

Two further findings:

- The full firmware's panel recovery (`aos_board_panel_hw_reset()`) resets
  the touch controller too, and does not write the nine settings again. So
  after such a reset the controller runs with its own defaults; before it,
  with the FT5x06 values.
- Whether the FT3168 gives registers 0x80–0x89 the FT5x06 meanings is not
  documented in anything we have. Waveshare writes none of them.

### 14.3 The recurring read failure

- **Which transaction.** Always the first read of a poll: register 0x02,
  the touch count (`esp_lcd_touch_ft5x06_read_data`, line 186). Never the
  coordinate read at 0x03.
- **Error code.** The image does not print it. ESP-IDF's code narrows it
  down:
  - the component sets no transfer timeout, so the software-timeout path
    cannot run;
  - a hardware SCL timeout is logged at error level ("I2C transaction timeout
    detected"), and that line never appeared;
  - the remaining path is a NACK. ESP-IDF logs a NACK only at debug level
    and returns it as `ESP_ERR_INVALID_RESPONSE` (0x108).

  This is inferred, not observed. Which byte was not acknowledged (the
  address, the register, or the address after the repeated start) is not
  known.
- **Timing.**
  - While idle: every 3,434.9 ms on average, standard deviation 15 ms, over
    456 intervals in 27 minutes. The 3.42 s and 3.45 s steps in the log are
    the 30 ms poll.
  - About 1,020 an hour, from boot on.
- **Relation to touch.**
  - No failure happened while a finger was on the glass. Two 10 s holds had
    none; the failures came back 3 to 4 s after lift-off.
  - During tapping they stop, then resume. The gaps were 2 to 5 periods
    long, and some were not whole multiples of the period.
- **Excluded.**
  - Another bus user: the only other I2C traffic in the image is the IMU
    read every 10 s, in the same task.
  - The console: a failure costs one poll and its two log lines; no press
    went missing next to a failure.
- **Not established.** What the controller does in that moment. A
  power-mode change is one candidate, but there is no evidence for it yet.
  The A/B test in 14.7 (Waveshare's single init write against the driver's
  nine) is the first test that can show it.

### 14.4 Guided tests on the current image

The current image logs only the start of a press: no release, no raw
register value, no move. So drags, release detection and the cause of a
missed press cannot be measured with it. It can count presses and place
them.

| Test | Made (owner) | Detected | Missed | Failures while touching | Notes |
| --- | --- | --- | --- | --- | --- |
| T1 centre taps | not counted ("spammed") | 9 | unknown | 0 | two taps 249 ms apart were both detected |
| T2 long presses, 10 s | 2 | 2 | 0 | 0 | **no false release** in either hold |
| T3 single taps, 6 s apart | **2** (corrected) | 2 | 0 | — | the owner made 2 taps, not 3 |
| T4 rapid taps | **3** captured (corrected) | 3 | 0 | — | the owner's other 10 taps came after a long pause, when the recording no longer covered them: they say nothing about detection |
| First session (section 13) | 5 presses + 4 drags; then 5 presses | 4; then 7 | — | — | **not usable**: recorded in fixed time windows that could close before the owner had finished |

**Correction (2026-12-22).** The first version of this table read the
owner's description of a sequence as the number of taps made while the
recorder was capturing. The owner has since confirmed: 2 long presses,
2 single taps and 3 rapid taps were made in the recording, and **all
seven were detected**, each once. The earlier "1 of 3" and "10 of 13"
missed taps, and the link drawn between the "missed" tap and a missing
periodic failure, are withdrawn. **There is no confirmed evidence of a
missed press.** No driver change is based on those counts.

Not run on this image, because it can't measure them: the quadrants, the
four edge midpoints, slow and fast drags, and release detection. They are
in the test sheet of 14.7.

**Whether presses are ever missed** is still open: seven presses are too
few to show a small rate. Phase 4.2d tests it with larger counts.
If one is missed, the candidates are a touch reported for
less than one 30 ms poll, a 0x02 value outside 1–5 (which the driver
drops), a tap the controller did not report, or a late release merging
rapid taps.

### 14.5 Position: finger placement against calibration

- **Centre cross (120, 268), 16 presses:** mean (127.8, 267.3), so an
  offset of **+7.8 px in x** and −0.7 px in y.
- **Spread:** a standard deviation of 10.6 px in x and 16.2 px in y; the
  standard error of the mean is 2.6 px and 4.1 px.
- **x:** the offset is about three standard errors, so it is real. It is
  about 0.65 mm: the panel has about 12.1 px per mm.
- **y:** no offset.
- **Placement uncertainty of a fingertip:** about ±1–1.5 mm, i.e. ±11–16 px.
- **The corner and edge crosses** are 12 px (1 mm) from the edge, so
  presses there read at the edge (1, 239, 535). They cannot be used to
  calibrate.

One finger in one orientation cannot tell a finger bias from a sensor offset.
The test sheet in 14.7 separates them:

- **Rotation:** turn the board 180°. A finger's bias then flips sign in
  screen coordinates; a sensor offset stays where it was.
- **Targets away from the edges**, ideally pressed with a fine stylus.

No coordinate offset is applied.

### 14.6 Defects and differences

| # | Finding | Evidence | Effect |
| --- | --- | --- | --- |
| D1 | A failed read is taken as a release: the bring-up loop, and the full firmware's `touch_read_frame()`, which also returns success to LVGL | code review (not the tap counts corrected in 14.4) | a failure during a press would give a false release, then a new press: a stray click, or a broken drag or long press. Not observed yet: no failure has happened during contact |
| D2 | The nine FT5x06 init writes, which Waveshare does not make; and the full firmware's panel recovery quietly drops them | code comparison | unknown; tested by `tinit` in 14.7 |
| D3 | A non-zero 0x02 outside 1..5 is dropped by the driver; Waveshare would take it as a touch | code comparison | unknown; the revised image logs every such value |

### 14.7 Proposed correction and revised diagnostic image

**Source changes** (committed locally on `migration/esp-idf-6.1`, not
pushed):

- **`97bd7672` test(bringup):** the touch instrumentation in
  `tools/bringup/main/bringup.c`.
  - The idle loop reads the controller itself, with the driver's sequence.
  - It logs `TOUCH down|move|up` with times, the raw 0x02 byte, the event and
    id bits, the INT level and its edges.
  - It logs `TOUCH err` with the `esp_err_t`, the duration and one immediate
    retry; the retry's result is logged, not used.
  - It logs `TOUCH raw` for each dropped 0x02 value.
  - A failed read holds the state for up to three reads, then releases and
    logs "forced".
  - New commands: `tstat`, `tregs` (read-only), `tpoll`, `tclk`, `tmoves`
    and `tinit ws|drv`. `tinit` resets the panel and the touch controller
    through GPIO17, then writes the touch controller's runtime registers:
    either Waveshare's single write or the driver's nine. It is the only new
    command that writes to a chip.
- **`32b81ec1` fix(hal):** D1 in the full firmware.
  - On a failed read, the last frame is kept for up to three LVGL reads
    (about 100 ms), then released.
  - The driver's error log is unchanged, and LVGL's port still never gets an
    error.
  - The full firmware is **not** proposed for flashing; this is for review.

**Offline verification.**

- Both images build with ESP-IDF 6.1.1 and no new warning; the only one is
  the known `esp_sleep_get_wakeup_cause` deprecation.
- The full firmware grows by 144 B, to 4,384,896 B.
- The exported symbol table regenerated from the new build is
  byte-identical to the committed one: 2,987 symbols.
- **The module compatibility identifier is unchanged:**
  `PCOMPAT1-93f75a5a152a490b655eaddd94ddf5f4`. Neither change touches
  `aos_hal.h`, an exported symbol or the ABI.
- `tools/tests`: 28 of 28 pass.
- This machine has no host C compiler, so the new logic itself could not be
  unit-tested off the board. Its behaviour is to be checked on the board.

**The revised image** (`build/phase42c-touchdiag-32b81ec1`):

- `check_flash.py`: OK. Project `pocketos_bringup`, version `32b81ec1` (not
  dirty), QIO, print and halt on a panic.

| File | Offset | Size | SHA-256 | Compared with the board |
| --- | --- | --- | --- | --- |
| `bootloader/bootloader.bin` | 0x0 | 22,128 B | `d728c4f4632eb313b488167ae0f15d539cfa34ce566f9848d4f393b6b8b82afb` | differs only in its build time and checksum: **not to be written** |
| `partition_table/partition-table.bin` | 0x8000 | 3,072 B | `3f9ba846c4c4ea0bbb4cd44f8c99c01e0fca25e07a8e7dec369413a9b74f4497` | identical: not to be written |
| `ota_data_initial.bin` | 0xF000 | 8,192 B | `7d2c7ac4888bfd75cd5f56e8d61f69595121183afc81556c876732fd3782c62f` | identical: not to be written |
| `pocketos_bringup.bin` | 0x20000 | 440,368 B | `9adfe65e7637edbc5285cef2d452e100cf2b1daea4a49522c790b6e700a92d20` | **the only file to write** |
| `pocketos_bringup.elf` | — | 6,712,028 B | `3386ab8c99d907993f55223f1cb10ecba9d8af72f08aaa27531c912bd77afad3` | for decoding a backtrace |

**Proposed flash (needs the owner's approval).**

- One region: the application at 0x20000. esptool erases 0x20000–0x8BFFF
  and writes it.
- No erase of the chip, no other region, no eFuse change.
- Then a read-only `verify-flash 0x20000`, and a boot capture as in
  section 13.3.

**Test sheet for the revised image.** Start each test with `tstat reset`
and end it with `tstat`. Record:

- the touches made (owner) against `TOUCH down` lines;
- missed touches and extra touches;
- forced releases;
- failures, with their code and retry result;
- INT edges against presses;
- position: the mean and spread against the target.

The tests:

1. Idle for 2 minutes, then `tregs`.
2. Centre cross: 10 taps about 1 s apart.
3. Rotation: the board turned 180°, 10 taps on the centre cross.
4. Quadrants: 3 taps at the middle of each quarter of the screen.
5. Edges: 3 taps at the middle of the left, right, top and bottom edges.
6. Drags: 3 slow ones (about 3 s) and 3 fast ones (about 0.3 s), top to
   bottom through the centre.
7. Long presses: 3 of 10 s each.
8. Rapid taps: 10, about 3 per second, counted.
9. Single taps: 6, each after a 6 s pause.
10. Release detection: every `down` must have its `up`; durations against
    the owner's.
11. A/B: tests 1, 8 and 9 again after `tinit ws`, then after `tinit drv`;
    then, if useful, after `tpoll 10` and `tclk 300`.

**How the cause of a missed press will be read from the log:**

- INT fell but no `down` was logged: lost on our side (poll, timing or the
  0x02 rule; `TOUCH raw` shows the last).
- Neither: the controller did not report the touch.
- A `down` without an `up` across several taps: a late release.

## 15. Touchscreen validation, Phase 4.2d (2026-12-22)

The owner corrected the counts of section 14.4 (no press was missed),
approved pushing the touch work, and approved flashing the revised
diagnostic application. The battery stayed disconnected and the microSD card
stayed out throughout (confirmed by the owner before the flash). The owner
stopped the guided tests part-way; what was not run is listed in 15.6.

Each subsection below is one kind of result: **confirmed** (15.2),
**unresolved** (15.3), **invalid or withdrawn** (15.4), **hypotheses**
(15.5) and **not run** (15.6).

### 15.1 Flash of the revised diagnostic application

| Check | Result |
| --- | --- |
| Factory backup | `factory_flash_original.bin` and its verification copy match their recorded SHA-256 (`ac6ad979…`) |
| Board identity | ESP32-S3 (QFN56) v0.2, 40 MHz crystal, USB-Serial/JTAG, embedded PSRAM 8 MB; flash 0x20 / 0x4018, 16 MB: as before |
| Security | secure boot and flash encryption disabled, `SPI_BOOT_CRYPT_CNT` 0, all six key blocks USER/EMPTY: as before |
| Image | `pocketos_bringup.bin` `9adfe65e…92d20` (440,368 B); `SHA256SUMS.txt` and `check_flash.py` OK (`32b81ec1`, not dirty, QIO, halt on panic) |
| Installed bootloader | read back: `fdb7139c…`, the bootloader written in section 13 |
| Installed partition table | read back: `3f9ba846…`, identical to the new build's |
| Build configuration | the new and the installed builds have an identical `sdkconfig.json`; rollback, secure boot and flash encryption off |
| OTA selector | read back: **not** the all-0xFF image written in section 13. Sector 0 holds sequence 1, state VALID, CRC `0x4743989A`: ESP-IDF's bootloader writes this once on the first boot when there is no factory partition (`set_actual_ota_seq()` in `bootloader_utility.c`). It selects `ota_0`, where the new application goes, so it is compatible and was left as it is |

- **Written:** the application only. esptool erased 0x20000–0x8BFFF and
  wrote 440,368 B, with `--flash-mode keep --flash-freq keep --flash-size
  keep`, so no header was changed. Its own hash check passed.
- **Verified, read-only:** `verify-flash` matched the application at
  0x20000, the bootloader at 0x0, the partition table at 0x8000 and the
  selector at 0xF000 as read before the flash.
- **Boot:** `pocketos_bringup` `32b81ec1`, `flash io: qio`, the same
  results as section 13 for steps 1 to 11.
- **Correction to 13.6:** the bring-up *application* writes nothing to its
  flash, but the *bootloader* wrote the selector's first sector once, on the
  first boot.

### 15.2 Confirmed findings

**The read failure.**

- **Error code, observed:** every failure is `0x108`
  `ESP_ERR_INVALID_RESPONSE`, a NACK. That is 749 failures in about 46
  minutes over two boots.
- **Which transaction:** always the touch-count read at 0x02, never the
  coordinate read at 0x03. None happened during contact.
- **Duration:** at 400 kHz a failed transaction took 144–215 µs and a
  successful retry 169–181 µs. A failure does not stall the bus.
- **The immediate retry** succeeded 748 times out of 749. The one time it
  failed, the next poll 30 ms later succeeded.
- **The INT line** stays high, with no edge, while idle and at every
  failure.

**The four configurations.** Each step reset the panel and the touch
controller (`tinit`), then idled for 183 s. One variable changed at a time;
the last step repeats the first.

| Configuration | Failures | Code | Interval |
| --- | --- | --- | --- |
| driver's nine writes, 400 kHz | 53 | all 0x108 | 3,450 ms, SD 0 |
| driver's nine writes, 300 kHz | 53 | all 0x108 | 3,450 ms, SD 0 |
| Waveshare's single write, 300 kHz | 54 | all 0x108 | 3,449 ms, SD 6 |
| Waveshare's single write, 400 kHz | 53 | all 0x108 | 3,449 ms, SD 6 |
| driver's nine writes, 400 kHz, again | 53 | all 0x108 | 3,450 ms, SD 0 |

Neither the I2C clock nor the register set changes the failure. **The
factory configuration is not more reliable.**

**The registers** (read-only `tregs`, one byte at a time) were the same at a
fresh boot and after every `tinit`, with either init:

`00=00 01=00 02=00 80=3C 81=3C 82=10 83=3C 84=0A 85=14 86=01 87=02 88=0C
89=28 A0=03 A1=00 A2=0D A3=64 A4=01 A5=00 A6=03 A7=00 A8=11 A9=06 AF=03`

- Registers 0x81–0x89 already hold the values the driver writes, whether
  or not it writes them.
- 0x80 (the driver writes 70 = 0x46) read 0x46 once, right after the first
  `tinit drv`. Three minutes later it read 0x3C with no write in between.
  After every later write of 70 it read 0x3C at once. So the controller
  does not keep the driver's 0x80.
- **The nine writes have no lasting effect that can be measured:** eight
  rewrite the values already there, and the ninth does not hold. Whether
  that is because they match the chip's defaults depends on whether GPIO17
  resets the controller, which is not established (15.3).

**The timing follows our polling, not a free-running timer in the
controller.**

| Poll period | Interval between failures |
| --- | --- |
| 20 ms | 3,440 ms (SD 3) |
| 30 ms | 3,450 ms (SD 0) |
| 50 ms | 3,450 ms (SD 0) |
| 100 ms | 3,500 ms; 3 of 37 cycles not seen |

- It is not a count of reads: at 20 ms that would give 2.3 s.
- It is not a free-running timer either, because the average interval
  changes with the poll period.
- The phase did not move across three resets of the touch controller:
  669 ms modulo 3,450 each time. The first failure after a reset came
  anywhere from 1.2 to 2.5 s later.

**Touch detection and release.**

- **Releases:** every one of the 65 presses detected in this session had
  exactly one release.
- **No anomalies:** no forced release, no press held over a failure
  (none happened during contact), and no 0x02 value outside 1..5.
- **INT:** during contact it falls about twice per 30 ms poll; register
  0xA4 = 01 (trigger mode). It can be used as a touch interrupt.
- **Centre cross:** 5 taps, 5 detected, mean (129.8, 264.2) against the
  cross at (120, 268).
- **Drags:** 4 slow drags, from the centre to each edge, about 2–3 s each.
  Each was one press and one release, with no break. They moved smoothly
  and evenly over the whole range: y 277 → 2 upwards, 279 → 531
  downwards, x 111 → 2 to the left and 106 → 235 to the right. **When a
  touch starts at the centre, the controller reports positions across the
  panel correctly.**
- **Corner crosses**, 1 mm from the edge of the glass (owner's counts):

  | Corner | Made | Detected |
  | --- | --- | --- |
  | top-left (test 1) | 5 | 0 |
  | top-right (test 1) | 5 | 0 |
  | bottom-left (test 1) | 5 | 3 |
  | bottom-right (test 1) | 5 | 6 |
  | top-left (test 1b) | 5 | 5 |

  In the bottom-right run, six separate presses of 130–310 ms came
  610–940 ms apart, against the owner's five taps.

### 15.3 Unresolved

- **Taps aimed inside the quarters.** In four runs of 20 taps, the owner
  aimed at points inside the four quarters, well away from the edges. Only
  8 to 16 taps were detected per run, and every detected tap read at a
  corner or on an edge.

  | Run | Board | Made | Detected | Read at | Squares (owner) |
  | --- | --- | --- | --- | --- | --- |
  | 1c, "halfway between the centre and a corner cross" | on its stand | 20 | 16 | the top corners (6) and the middles of the side edges (10) | under the finger |
  | 1d, "5 mm from the side, 11 mm from the top or bottom" | on its stand | 20 | 8 | the top-right corner (2) and the bottom edge (6) | at the corners and the bottom edge |
  | 1e, as 1d after a clean restart | on its stand | 20 | 8 | the top corners (5) and the bottom edge (3) | not where tapped |
  | 1f, as 1d | flat on a table | 20 | 10 | the bottom edge only | under the finger |

  Two explanations remain, and these runs do not separate them:
  - the finger was not where intended: the screen is black except for the
    five crosses, so the edges of the active area are not visible;
  - or the controller reports a touch that starts inside a quarter at an
    edge, or not at all.

  The drags in 15.2 show that it reports interior positions correctly when
  the touch starts at the centre. The owner's descriptions of the squares
  disagree from run to run. A single tap on a cleared screen (test 1g) was
  prepared but not performed.
- **Whether GPIO17 resets the touch controller.** Nothing observed changed
  across a reset: not the registers, not the phase of the failure. Either
  the reset reaches the controller and its defaults equal the driver's
  values, or it does not reach it. This image cannot tell the two apart.
  So it is also open whether the full firmware's panel recovery leaves
  the controller initialised: if the reset does reach it, the chip comes
  back in the same state as after `tinit ws`, which is the same as after
  `tinit drv`.
- **The three-read hold** was never exercised: no failure happened during
  contact. There were no stuck touches and no phantom clicks. The full
  firmware's version (`32b81ec1`, the HAL) is not on the board.

### 15.4 Invalid or withdrawn measurements

- The tap counts of section 14.4 (corrected there, commit `e7d3e4e3`).
- The quarters of test 1: the owner tapped the corner crosses, not the
  middles of the quarters. They are recorded as corner-cross data in 15.2.
- The positions of tests 1c–1f are not position measurements. Where the
  finger was is not established (15.3). Only their detection counts, as
  reported by the owner, are kept.

### 15.5 Hypotheses (not established)

- **What the controller does.** The intervals fit one model: about
  3.42–3.44 s after our previous failed access, the controller enters a
  short state; it NACKs the first access in that state, and that access
  ends it. Left alone, the state lasts about 60–80 ms, which is why a
  100 ms poll sometimes misses it.
- **Register 0x86 = 01.** On the FT5x06 family this means "switch to
  monitor mode when there is no touch", and neither init changes it. That
  makes it a candidate. This image cannot write 0x86, so the candidate is
  untested. Testing it needs a command that writes one register, in a new
  image with its own approval. It is not assumed to be the cause.

### 15.6 Not run

The owner stopped the tests before these were run:

- 50 deliberate taps;
- 30 rapid taps;
- 10 long presses;
- 20 drags (4 were done);
- the first touch after a long idle;
- the 180° rotation test;
- test 1g;
- touch tests at 300 kHz or with Waveshare's init. The register state is
  the same with either init, so the idle comparison suggests these would
  not differ.

### 15.7 Recommended permanent touch configuration

- **Keep the existing implementation:** `esp_lcd_touch_ft5x06` 1.1.1 at
  400 kHz, polled every 30 ms, with the driver's rule that 0x02 must be
  1..5.
  - 300 kHz and Waveshare's single write measured no better.
  - The driver's nine writes are harmless and, as far as measured,
    unnecessary. Removing them would mean patching a managed component,
    for no measured gain.
- **Keep the HAL fix `32b81ec1`:** a failed read keeps the last state for
  up to three reads. A failure costs one poll (twice, in one case of 749),
  so the hold covers every failure seen.
- **Keep logging every failure.** The rate is now known and stable: about
  1,040 an hour when idle. A rate above that, or a failure during contact,
  is the sign of a new problem.
- **Correct the touch map before the full firmware is used (`6d404f21`,
  15.8).**
- **Not recommended:**
  - Waveshare's "any non-zero 0x02 is a touch": no value outside 1..5 was
    seen;
  - an arbitrary coordinate offset;
  - a change to 0x86 without a measurement;
  - interrupt-driven reading. INT works, but polling at 30 ms already
    detects every confirmed press.

### 15.8 Source change: the touch map (`6d404f21`, local, not pushed)

**The defect: found by code review, not yet run on the board.**

- `aos_ui_touch_map()` in `components/aos_ui/aos_ui.c` still holds the
  1.8" CST820's raw limits (367 × 447) and anchors (columns 313, rows 350).
- On the 1.91-M, whose FT3168 reports 1..239 × 1..535 (15.2), the bezel
  ramp then stretches raw rows 350..447 over 350..535. Every row past 447
  goes to the bottom edge, **even with no calibration stored**: raw 400
  lands on 445, raw 440 on 522.
- Settings' calibration puts its lower crosses at the 1.8"'s row 350, so the
  lower 186 rows would fall outside the fit.

**The change.**

- The raw limits become the panel's (`AOS_SCREEN_W - 1`, `AOS_SCREEN_H - 1`).
- The anchors keep the 1.8"'s insets from the far edges (column 185,
  row 476).
- The calibration's bottom crosses move to `AOS_SCREEN_H - 96` (row 440).

With no calibration the map is now exactly 1:1, checked numerically with the
function ported line for line. With a fit it stays continuous and monotonic
up to the edges. It does not touch the driver, an exported symbol, an ABI
header or `aos_hal.h`.

**Offline verification.**

- The full firmware builds with ESP-IDF 6.1.1 (version `6d404f21`): 4,384,880 B,
  16 B less than with `32b81ec1` alone.
- The build shows two warnings, both for functions in
  `aos_app_settings.c` that were already unused before this change
  (`style_cb`, `switch_row`). They appear because the change recompiled
  that file.
- The exported symbol table regenerated from this build is byte-identical
  to the committed one: 2,987 symbols.
- **The module compatibility identifier is unchanged:**
  `PCOMPAT1-93f75a5a152a490b655eaddd94ddf5f4` (`build/aos_compat.json`).
- `tools/tests`: 28 of 28 pass.
- The bring-up image does not use this code, so it is not rebuilt.
- **Approved by the owner** and pushed (`6d404f21`, `5a42dde7`), together
  with the recommended configuration of 15.7. The next step, the full
  firmware, is prepared in
  [PHASE42G-FULL-FIRMWARE-FLASH.md](PHASE42G-FULL-FIRMWARE-FLASH.md). The tests of 15.6 are deferred, not cancelled.
- **Not flashed.** Running it needs the full firmware, which is not
  approved.

**Calibration in Settings.** The full firmware already has it: Settings →
Touch → Calibrate (five crosses, a least-squares fit of offset and scale per
axis, refused outside 0.5–2.0) and Raw view, which shows the controller's
uncorrected readings. With `6d404f21` both fit this panel. Raw view is also
the way to settle 15.3 on the full firmware.
