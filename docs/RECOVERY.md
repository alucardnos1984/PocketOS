# Factory backup and recovery: Waveshare ESP32-S3-Touch-AMOLED-1.91-M

How the board's original 16 MB flash was backed up and verified, and how it
would be restored if ever needed. Written and executed in Phase 4.1
(2026-12-22).

**Status:**

- The backup is **made and verified**: two independent full reads,
  byte-identical, and the live flash verified against them ([section 6](#6-recorded-results)).
- **No restoration has ever been run.** Restoring writes the flash, so it
  needs the owner's explicit approval each time.

## 1. Rules

- The backup is read-only work: the commands below read flash and eFuses and
  write nothing.
- Never run `write-flash`, `erase-flash`, `erase-region`,
  `write-flash-status`, `write-mem`, `load-ram` or any `espefuse burn-*`
  command as part of a backup or a check.
- The factory image is kept **outside the repository**, in a dated backup
  folder whose path is in the internal notes. It is never committed,
  uploaded or attached to an issue. It holds:
  - this board's RF calibration and MAC-bound data (NVS);
  - Waveshare's factory firmware.
- The image is kept as read, read-only, and never edited. Copies are checked
  against the recorded SHA-256 (`sha256sum -c SHA256SUMS.txt` in the backup
  folder).
- Battery disconnected: power comes from USB only.

## 2. Tools

| Tool | Version | Where |
| --- | --- | --- |
| esptool | **5.7.0** | the ESP-IDF 6.1.1 Python environment (`python -m esptool`) |
| espefuse | **5.7.0** (ships with esptool) | the same (`python -m espefuse`) |
| ESP-IDF `gen_esp32part.py` | 6.1.1 | `components/partition_table/` of the ESP-IDF checkout, used offline only |
| SHA-256 | `Get-FileHash`, `certutil -hashfile <f> SHA256`, `sha256sum` | all three were used and agree |
| Byte compare | `fc.exe /b` | Windows |

Nothing was installed or upgraded for this.

## 3. Connecting and entering the bootloader

The USB-C port is the ESP32-S3's native USB, with no bridge chip. On Windows
the board enumerates as **VID 0x303A / PID 0x1001**, a composite device with
two parts:

- a "USB Serial Device (COMn)" CDC port;
- a "USB JTAG/serial debug unit".

The port number depends on the PC; esptool takes it with `-p COMx`.

- **Automatic, verified:** esptool resets the chip into its ROM download mode
  through USB-Serial-JTAG (`--before default-reset`). This worked on every
  command with the factory firmware running, and no buttons were needed.
- **Manual,** if the port does not appear or esptool cannot connect:
  1. Hold **BOOT** (GPIO0).
  2. Press and release **RESET**.
  3. Release BOOT.

  The ROM brings up USB-Serial-JTAG itself; the eFuses do not disable it.
  The COM number may change.
- **Strapping pins:**
  - GPIO46 (the IMU's `INT2`) must not be high while BOOT is held. It
    caused no problem on this board.
  - GPIO45's flash-voltage strapping is overridden by eFuse: VDD_SPI is
    forced to 3.3 V.
- The factory firmware's console is UART0 (GPIO43/44), **mirrored to
  USB-Serial-JTAG**. To capture its boot log (Phase 4.2a):
  1. Restart the chip with a read-only esptool command:
     `chip-id` with `--after hard-reset`.
  2. Open the COM port without toggling DTR or RTS as soon as it returns.

  Phase 4.1's first attempts opened the port too late and saw nothing. None
  of this affects download mode.

## 4. Backup procedure (as executed)

`COMx` is the port, `<dir>` the backup folder outside the repository.

0. **Find the port:**

   ```powershell
   [System.IO.Ports.SerialPort]::GetPortNames()
   Get-PnpDevice -PresentOnly | Where-Object InstanceId -match 'VID_303A'
   ```

1. **Identify the chip and features:**

   ```powershell
   python -m esptool --chip esp32s3 -p COMx chip-id
   ```

   `chip-id` also prints the MAC. The ESP32-S3 has no separate chip ID.

2. **Identify the flash:**

   ```powershell
   python -m esptool --chip esp32s3 -p COMx flash-id
   ```

3. **Security state:**

   ```powershell
   python -m esptool --chip esp32s3 -p COMx get-security-info
   python -m espefuse --chip esp32s3 -p COMx summary
   ```

   **Stop and report if any of these hold:**
   - flash encryption is enabled (`SPI_BOOT_CRYPT_CNT` has an odd number of
     bits set);
   - secure boot is enabled;
   - download mode is restricted (`DIS_DOWNLOAD_MODE`,
     `ENABLE_SECURITY_DOWNLOAD`);
   - USB-Serial-JTAG is disabled.

   With encryption, the image read back is ciphertext, not a recoverable
   backup in the usual sense. None of these held on this board.

4. **First full read** (16 MB = `0x1000000`), about 163 s over USB:

   ```powershell
   python -m esptool --chip esp32s3 -p COMx read-flash 0 0x1000000 <dir>\factory_flash_original.bin
   ```

5. **Second, independent read:** a new esptool session after the first one's
   hard reset. The factory firmware ran in between.

   ```powershell
   python -m esptool --chip esp32s3 -p COMx read-flash 0 0x1000000 <dir>\factory_flash_verification.bin
   ```

6. **Compare and hash:**

   ```powershell
   Get-FileHash <dir>\factory_flash_original.bin, <dir>\factory_flash_verification.bin -Algorithm SHA256
   fc.exe /b <dir>\factory_flash_original.bin <dir>\factory_flash_verification.bin
   ```

   - Both files must be 16,777,216 bytes, with identical SHA-256 hashes.
   - If they differ, read a third time and find the differing region. Do not
     trust either image until two reads agree.

7. **Check against the live chip** (read-only; it compares digests and
   writes nothing):

   ```powershell
   python -m esptool --chip esp32s3 -p COMx verify-flash 0x0 <dir>\factory_flash_original.bin
   ```

8. **Freeze:**
   - Write `SHA256SUMS.txt`, `hardware_identification.txt` and
     `backup_report.md` in the folder.
   - Keep each command's console output (`raw-*.txt`).
   - Mark every file read-only.
   - **Still to do by the owner:** copy the folder to a second drive or
     medium, and check the copy with `sha256sum -c SHA256SUMS.txt`.

9. **Offline inspection.** Work on extracted copies, never on the frozen
   files:
   - Partition table: extract 0x1000 bytes at offset 0x8000, then run
     `python gen_esp32part.py pt.bin`.
   - Bootloader (offset 0x0) and app (offset 0x10000): run
     `python -m esptool --chip esp32s3 image-info <file>`.

## 5. Restoration (proposed; not executed)

Restoring puts the board back exactly as it was read, including its partition
table and NVS. It is a **write**, and it needs explicit owner approval at the
time. PocketOS will occupy the same 16 MB, so this is the way back to the
factory state after any PocketOS flash.

1. **Verify the image first:**

   ```powershell
   cd <dir>
   sha256sum -c SHA256SUMS.txt     # or Get-FileHash, compare with the manifest
   ```

2. **Enter the bootloader** (section 3). The automatic reset is normally
   enough.
3. **Write the whole image:**

   ```powershell
   python -m esptool --chip esp32s3 -p COMx write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x0 <dir>\factory_flash_original.bin
   ```

   - The `keep` options stop esptool from rewriting the flash settings in the
     factory bootloader's header (DIO, 80 MHz, 16 MB), so the image goes back
     byte for byte.
   - esptool checks each written region with a digest.
   - A full 16 MB write takes several minutes over USB-Serial-JTAG. Do not
     unplug the board during it. If it is interrupted, simply run it again:
     the ROM download mode is not affected by flash contents.
4. **Verify after writing:**

   ```powershell
   python -m esptool --chip esp32s3 -p COMx verify-flash 0x0 <dir>\factory_flash_original.bin
   ```

   For a full check, read the 16 MB once more (section 4 step 4, to a new
   file name) and compare its SHA-256 with `SHA256SUMS.txt`.
5. **Post-restore check:**
   - Press RESET or replug the board. Waveshare's factory demo must start on
     the display: its tab view, which the BOOT button steps through.
   - It shows the IMU readings and the battery voltage, and the SD capacity
     if a card is present.
   - Then `chip-id` and `get-security-info` must report the same values as
     section 6: no eFuse changed.

**Second source.**

- Waveshare publishes the same factory firmware as
  `04_Firmware/ESP32-S3-AMOLED-1.91-Factory.bin` in
  <https://github.com/waveshareteam/ESP32-S3-AMOLED-1.91> (2,936,688 bytes,
  SHA-256 `ef7a3b8a…331543dd`).
- It matches this board's backup byte for byte in the bootloader, partition
  table, phy_init and the whole application. Only NVS differs: it is erased
  in Waveshare's file.
- Writing it at 0x0 restores the factory firmware, but **not** this board's
  NVS (RF calibration, which the firmware regenerates).
- The board's own backup is preferred. Waveshare's file is the fallback if
  the backup were lost.

## 6. Recorded results

Measured on 2026-12-22. Device identifiers (MAC, unique ID) are kept only in
the private backup folder.

| Field | Value |
| --- | --- |
| Date | 2026-12-22 |
| Power | USB-C only; no battery, no microSD |
| Serial port | one CDC COM port; VID 0x303A / PID 0x1001 (native USB-Serial-JTAG) |
| Chip and revision | ESP32-S3 (QFN56), **revision v0.2**; 40 MHz crystal |
| Features | Wi-Fi, BT 5 (LE), dual core + LP core, 240 MHz, **Embedded PSRAM 8MB (AP_3v3)** |
| MAC / unique ID | recorded in the private backup folder only |
| Flash | manufacturer **0x20**, device **0x4018**: **16 MB**; marking "XMC 25QH128" (owner); eFuse flash type quad, VDD_SPI forced 3.3 V |
| Flash encryption | **disabled** (`SPI_BOOT_CRYPT_CNT` = 0) |
| Secure boot | **disabled**; key blocks 0–5 empty, purpose USER; no revocations |
| Read/write protection | none (`RD_DIS` = 0, `WR_DIS` = 0) |
| Download mode restrictions | none (`DIS_DOWNLOAD_MODE`, `ENABLE_SECURITY_DOWNLOAD`, `DIS_FORCE_DOWNLOAD`, `DIS_USB_SERIAL_JTAG_DOWNLOAD_MODE` all 0) |
| USB-Serial-JTAG / JTAG | enabled |
| `factory_flash_original.bin` | 16,777,216 bytes; SHA-256 `ac6ad979fe3745d1…460bb3b1175e05cf` |
| `factory_flash_verification.bin` | 16,777,216 bytes; SHA-256 `ac6ad979fe3745d1…460bb3b1175e05cf` |
| Identical | **yes**: same SHA-256 with three tools, `fc /b` reports no differences |
| Against the live chip | `verify-flash`: digest matched |
| Factory partition table | `nvs` data/nvs 0x9000 24K · `phy_init` data/phy 0xF000 4K · `factory` app/factory 0x10000 6M |
| Factory bootloader | ESP32-S3 image, DIO, 80 MHz, 16 MB; validation hash valid |
| Factory app | `example_qspi_with_ram` v1, Nov 11 2024, ESP-IDF v5.1.4; validation hash valid; Waveshare's factory demo |
| Used flash | 0x000000–0x2CCF70; the rest is erased |
| NVS content | Waveshare's public demo Wi-Fi station settings and RF calibration; no owner credentials |
| Backup location | outside the repository (path in the internal notes) |

## 7. Limits of this recovery

- **eFuses are not in the backup and cannot be restored.** Burned eFuses
  (security, flash voltage, USB, JTAG) are permanent. PocketOS burns none,
  and none was changed.
- **This procedure cannot recover** a disabled download mode, an enabled flash
  encryption with an unknown key, or secure boot with a foreign key. Their
  state is recorded above, so any future change would be noticed.
- **Firmware that reassigns the native USB pins** (USB OTG modes, or a crash
  loop early in boot) can hide the automatic reset. The manual BOOT + RESET
  entry still works, because the ROM brings up USB-Serial-JTAG itself.
- **Hardware faults** are outside this procedure: a damaged USB connector, a
  failed flash chip, or a panel or regulator fault.
- **One board only.** The image restores the factory state of this one board.
  Its NVS is bound to this chip. It is not a general firmware, and it is not
  distributed.
- **Not yet a second copy.** Until the owner copies the backup folder to a
  second medium, it exists on one drive only.
