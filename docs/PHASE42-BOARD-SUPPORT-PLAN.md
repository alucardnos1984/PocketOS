# Phase 4.2: board support plan for the Waveshare ESP32-S3-Touch-AMOLED-1.91-M

A proposed implementation plan, written in Phase 4.2a (2026-12-22) for the
owner's review, and updated after the factory-firmware card test confirmed
the board's V2 SDMMC wiring. The owner approved it on 2026-12-22.

> **Status (2026-12-22): the source side is implemented, reviewed by the
> owner and committed.** That is sections 2–7: the board layer, the stubs,
> the names and the bring-up image. It is compiled and statically verified;
> nothing has been flashed or tested on the board. The first flash (step
> 4.2e below, the owner's "Phase 4.2c") is proposed in
> [PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md) and not yet authorised. The work, and where it departs from this
> plan, is in
> [PHASE42B-IMPLEMENTATION-REPORT.md](PHASE42B-IMPLEMENTATION-REPORT.md).
> The departures in brief:
>
> - the RM67162 runs on `espressif/esp_lcd_co5300` 2.2.0, not
>   `esp_lcd_sh8601` (section 4.1);
> - the module compatibility identifier **changes**: the display geometry is
>   now part of it (sections 2 and 9);
> - the device link is disabled, because its key is fixed (section 6);
> - a Kconfig option declares whether a battery is fitted, because the board
>   cannot detect one (section 4.5).

- No test firmware has been flashed.
- No change to the board's flash, eFuses or components is part of this work.

Inputs:

- [HARDWARE.md](HARDWARE.md): the board map, with each finding's evidence;
- [PHASE4-HARDWARE-REPORT.md](PHASE4-HARDWARE-REPORT.md): what was verified
  on the board;
- [RECOVERY.md](RECOVERY.md): the verified factory backup and the restore;
- [PRODUCT_REQUIREMENTS.md](PRODUCT_REQUIREMENTS.md): the product and the
  battery charging policy.

## 0. Preconditions and open decisions

| Item | State | Effect on this plan |
| --- | --- | --- |
| Board version | **V2, the working configuration**: the factory-firmware card test passed, and its USB console shows SDMMC 1-bit on 9/42/8 at 20 MHz ([HARDWARE.md](HARDWARE.md#this-boards-version-v2-working-configuration)) | the SD driver is SDMMC 1-bit on 9/42/8; the V1 SPI design is dropped |
| Panel TE/SDO wiring on V2 | electrically unknown. Functional evidence: the card ran with the panel active, so TE does not hold GPIO9 and SDO does not drive GPIO8 | TE is never enabled and the panel is never read |
| Charger within policy | no: about 1 A as built (schematic); R1 change pending approval | the firmware has no charge control; the battery stays disconnected for every step below until it is approved |
| Portrait or landscape | owner decision | the bring-up runs native portrait 240 × 536; landscape is a hardware rotation (MADCTL) later, at no cost |
| First flash | needs explicit approval | restore path verified ([RECOVERY.md](RECOVERY.md)) |

## 1. Principles

1. **Preserve the application architecture.**
   - The `aos_hal` API that modules and the built-in apps use keeps its
     names and meaning.
   - The module loader, the symbol table, the LVGL pin (9.5.0) and the
     storage layout stay as they are.
   - Board knowledge stays inside the board layer.
2. **Keep the build compatibility identifier unchanged in the first steps.**
   - The firmware exports `aos_board_*` and about 40 `axp2101_*` functions to
     modules. No module imports any of them (checked: none in `apps/` or
     `faces/`).
   - Removing them would still change the symbol table, and with it the
     identifier, forcing a rebuild of all 115 modules.
   - So in the first steps they stay exported, as stubs that report "not
     present". Their removal, if wanted, is one later contract change
     together with the C++ runtime exports ([CPP_MODULE_SDK.md](CPP_MODULE_SDK.md)).
3. **No probing to guess the board.** The board is selected at build time.
   The inherited revision detection (touch address 0x15 or 0x38) is not used:
   on this board it would misreport.
4. **Nothing that can burn eFuses.**
   - Secure boot, flash encryption, ROM download-mode restrictions and USB or
     JTAG disabling stay off in `sdkconfig`. They are checked before every
     image that is flashed.
   - No code calls `esp_efuse_write*` (checked: none in `components/` or
     `main/`).
5. **No UI redesign and no C++ SDK** in Phase 4.2. Modules laid out for
   368 × 448 run as they are; their adaptation is later work
   ([APP_INVENTORY.md](APP_INVENTORY.md)).
6. **Battery:** nothing in the firmware may imply that it controls charging.
   It reads the voltage, estimates, warns, and shuts down.

## 2. Structure of the change

| Piece | Where | What |
| --- | --- | --- |
| Board selection | `components/aos_board/Kconfig` (new) | `AOS_BOARD_WAVESHARE_AMOLED_1_91M` (default). The inherited 1.8" code stays in git history at `7baee202`, not in the build. |
| Board pin header | `components/aos_board/include/aos_board_pins.h` (new) | every GPIO of [HARDWARE.md](HARDWARE.md#pin-map) as named constants, plus a list of **forbidden pins** (26, 33–37 PSRAM; 27–32 flash; 45, 46 never outputs), checked by a static assertion in the drivers |
| Board layer | `components/aos_board/aos_board_191m.c` (new), replacing `aos_board.c`, `axp2101.c` and `pcf85063.c` in the build | the same `aos_board.h` API: IMU, battery from the ADC, "no PMU", "no RTC", the panel reset on GPIO17 |
| PMU symbol stubs | `components/aos_board/axp2101_stubs.c` (new) | the exported `axp2101_*` names, returning `ESP_ERR_NOT_SUPPORTED`, 0 or NAN. Keeps the identifier. |
| Display | in the board layer, called from `aos_hal_esp32.c`'s `display_start()` | the RM67162 over QSPI, replacing `bsp_display_new()` |
| Touch | board layer | FT3168, replacing `bsp_touch_new()` |
| microSD | board layer | `aos_board_sd_mount()` replacing `bsp_sdcard_mount()`: SDMMC 1-bit, V2 |
| Dependencies | `main/idf_component.yml` | remove `waveshare/esp32_s3_touch_amoled_1_8` and `waveshare/pcf85063a`. Add `espressif/esp_lcd_sh8601` (the driver Waveshare's own factory program uses for this RM67162), pinned. Keep `esp_lcd_touch_ft5x06`, `esp_lvgl_port`, `waveshare/qmi8658` and LVGL `==9.5.0`. The lock file changes; LVGL must not move. |
| HAL call sites | `aos_hal_esp32.c` (about 20 `bsp_*` calls), `aos_ui.c` (`bsp_display_set_x_gap`), `aos_usb.c` (`bsp_sdcard_mount`) | replaced by board-layer calls; no API change for modules |

## 3. Safe GPIO initialisation

The first thing `app_main()` does, before any driver starts, is
`aos_board_gpio_safe_init()`:

| GPIO | Initial state | Reason |
| --- | --- | --- |
| 0 | input, pull-up | BOOT button |
| 1 | analog (ADC1_CH0), no pull | battery divider; a pull would bias the reading |
| 6 (panel CS) | output high, before the SPI bus starts | no stray panel transaction during init |
| 17 | output, low for 10 ms, then high | one hardware reset of **both** panel and touch; it is never pulsed again without re-initialising touch |
| 5, 7, 18, 47, 48 | left to the SPI2 QSPI bus | panel data and clock |
| 8, 9, 42 | left untouched until the SD driver, then SDMMC with internal pull-ups on all three (as the factory firmware sets them) | SD D0, CLK and CMD |
| 39, 40 | I2C, 400 kHz, internal pull-ups as a backup | touch and IMU; external pull-ups to be confirmed |
| 41 | input, pull-up | touch interrupt, active low |
| 45 | input, no pull | IMU INT1; **never an output** |
| 46 | input, no pull (its strapping pull-down stays) | IMU INT2, not used; **never an output** |
| 2, 3, 4, 10–16, 21, 38 | unconfigured (reset state) | free header pins; nothing is connected |
| 19, 20 | USB | USB-Serial-JTAG |
| 43, 44 | UART0 | ROM log |
| 26, 33–37 | **never touched** | in-package octal PSRAM |

## 4. Drivers

### 4.1 RM67162 AMOLED

- **Bus:** SPI2 in QSPI mode with `SH8601_PANEL_BUS_QSPI_CONFIG`: CS 6,
  CLK 47, D0 18, D1 7, D2 48, D3 5. Reset is GPIO17, shared with touch.
- **Init:** Waveshare's verified table:
  - `0x11` sleep out, then 120 ms;
  - `0x36` = `0x00` for native portrait, instead of the examples' landscape
    `0xF0` (the exact value is confirmed in bring-up);
  - `0x3A` = `0x55` (RGB565);
  - `0x51` = 0 (brightness);
  - `0x29` display on.
  - **`0x35` (TE on) is never sent.**
- **Clock:** 40 MHz first (the inherited value). 75 MHz, as in Waveshare's
  examples, only after the stress test in section 7 passes at 40 MHz.
- **LVGL:**
  - Keep the inherited `lvgl_port_add_disp()` path, whose flush-ready comes
    from the transfer-done callback, not from the call's return (the fix
    documented in `aos_hal_esp32.c`).
  - Add a **rounder to even coordinates**, as Waveshare's example does
    (x1 and y1 even, x2 and y2 odd). The RM67162 needs 2-pixel-aligned
    windows.
  - Resolution: `hres` 240, `vres` 536.
- **Buffers:** the draw buffers stay in internal DMA-capable RAM, so DMA
  reads them directly.
  - Start at 40 rows: 240 × 40 × 2 B = 19.2 KB each, double-buffered.
  - Then size them against the free DMA heap measured at boot.
- **Brightness:** `0x51` through `esp_lcd_panel_io_tx_param`, replacing
  `bsp_display_brightness_set()`.
- **Off and sleep:** `0x28` (display off), then `0x10` (sleep in), before
  any deep sleep. The panel then drops its own ELVDD/ELVSS supply (the
  TPS65137 is enabled by the panel).
- **Never read from the panel.** Its SDO may share GPIO8 with the card.
- `bsp_display_set_x_gap()` (a CO5300 column offset) does not apply. A
  RM67162 offset, if any, is measured in bring-up.

### 4.2 FT3168 touch

- I2C 0x38 on 40/39, interrupt on GPIO41 (falling edge).
- Use `esp_lcd_touch_ft5x06`: the inherited code already drives an FT3168
  through it on the 1.8" v1. The reset GPIO is `-1`, because the reset is
  the panel's GPIO17.
- After the panel's reset, wait 200–300 ms before the first touch access.
- Map to 240 × 536. Apply the same rotation flags as the display when
  landscape is chosen.
- Light-sleep wake: GPIO41 low level, replacing `BSP_LCD_TOUCH_INT` (21).
- The inherited `touch_disable_autosleep()` targets the CST820 of the 1.8"
  v2. FT3168 power modes are checked in bring-up.

### 4.3 QMI8658C IMU

- I2C on 40/39, address **0x6B**, verified on the board: `WhoAmI` 0x05,
  revision 0x7C.
- The inherited `qmi8658.c` probes 0x6B first, then 0x6A, so it finds it
  unchanged.
- Reuse `components/aos_board/qmi8658.c` and the step detector unchanged.
  Only the I2C handle comes from the new board layer.
- INT1 on GPIO45: push-pull, active-high. It serves wake-on-motion from
  **light sleep only**: GPIO45 is not an RTC GPIO (RTC GPIOs are 0–21), so
  it cannot wake the chip from deep sleep. The same holds for touch on
  GPIO41.
- INT2 stays disabled in the IMU.

### 4.4 microSD

- **SDMMC host**, slot 1 through the GPIO matrix, 1-bit: CLK 9, CMD 42,
  D0 8, with internal pull-ups on all three.
  - This configuration is verified on the board: the factory firmware
    mounted a 32 GB SDHC/SDXC card this way at 20 MHz, with the display
    running.
  - Start at 20 MHz (`SDMMC_FREQ_DEFAULT`). 40 MHz (high speed) only after
    the stress test passes.
  - Mount FATFS at the inherited mount point, so `aos_hal_path_sd_root()`
    and modules are unchanged.
  - `format_if_mount_failed = false`: **PocketOS never formats a card on
    its own.**
- **No card detect.** Mount at boot, and remount on demand from Settings.
  The device boots and runs without a card (requirement).
- **The card on hand** is nominally 32 GB (above the 8 GB minimum). It is
  formatted by the factory firmware's test, and it is expendable. It serves
  for bring-up and the stress tests.
- The V1 SPI design (GPIO47 shared with the panel) is **dropped**: this
  board is V2.

### 4.5 Battery voltage on GPIO1

- **Reading:** `adc_oneshot` on ADC1 channel 0, 12 dB attenuation, with
  `adc_cali` curve fitting. The chip's eFuse has ADC calibration V1 (block
  version 1.4), which the ESP32-S3 curve-fitting scheme uses.
- **Scaling:**
  - Average 32 samples.
  - Scale by 2.0 for the 100 kΩ / 100 kΩ divider, with the 100 nF capacitor
    C26 on the node.
  - Apply a per-board correction factor, stored in NVS. It is measured once
    against the DMM in bring-up.
- **Timing:** ADC1 does not conflict with Wi-Fi (ADC2 would). Readings are
  taken at low load where possible, or with the load known from display
  brightness and Wi-Fi state.
- **USB present:** the pin then reads the charger's output, not the cell's
  resting voltage. There is no VBUS-sense line to the ESP32.
  - `usb_serial_jtag_is_connected()` detects a USB **host**, but not a
    plain charger.
  - So the charging state is an **estimate**: a rising voltage near 4.2 V,
    or a data host. The UI labels it that way.

### 4.6 Battery percentage and calibration

- Reuse the inherited model in `aos_soc.c` (`aos_soc_from_ocv`, the
  sag-corrected estimate). Its input becomes the ADC voltage instead of the
  AXP2101 gauge.
- The OCV curve starts as a generic LiPo table, 3.0–4.2 V.
- **Calibration**, after the battery is approved:
  - one supervised discharge from full to the firmware cut-off at a fixed
    load, logging voltage against time;
  - one charge log.
  - Both refine the curve and the sag factor, stored in NVS (`soc_sag`,
    `bat_cap`, as today).
- The percentage is shown only on battery power. With USB, the UI shows
  "charging (estimated)" or "USB".

### 4.7 Low-voltage protection

There is no PMU and no hardware cut-off on the board; the cell's own
protection circuit is the last line. The firmware's thresholds are
provisional, to be finalised from the cell's datasheet:

| Condition | Action |
| --- | --- |
| ≤ 3.50 V under load | low-battery warning; power saving on |
| ≤ 3.40 V | save state, close files on the card, stop Wi-Fi |
| ≤ 3.35 V | display off and sleep (`0x28`, `0x10`); IMU and touch to low power; deep sleep with **BOOT as the only wake source** (no timer), to minimise drain |
| At boot, on battery, ≤ 3.40 V | do not start the display or Wi-Fi; go straight to deep sleep |

- **Remaining drain in deep sleep:** the divider (about 21 µA), the LDO's
  quiescent current, the ESP32-S3 (about 8–10 µA) and the IMU and touch
  standby. Measured in Phase 4.2; this is why a storage switch is advisable
  ([HARDWARE.md](HARDWARE.md#power-charging-and-battery)).
- `aos_board_pmu_shutdown()` becomes this deep sleep: there is no true power
  off.

### 4.8 Unsupported hardware: disabled, not deleted

| Inherited function | On the 1.91-M |
| --- | --- |
| `bsp_audio_init()`, speaker, microphone, the tone task, PicoTTS output | not called. `s_speaker` and `s_mic` stay `NULL`, the path the HAL already takes when audio init fails. `aos_hal_beep()` becomes a no-op. Each audio-importing module's behaviour with no device is checked in bring-up. |
| AXP2101 (`aos_board_pmu_*`) | answered from the ADC: percent and vbat. `vbus`, `vsys` and `temperature` are NAN. `charging` is the estimate. `pmu_configure`, `charge_current_set` and `charge_target_set` return `ESP_ERR_NOT_SUPPORTED`. The Settings battery-care and charge-current controls are hidden. |
| `axp2101_*` exports | stubs (section 2) |
| PCF85063A RTC | `aos_board_rtc_present()` returns false. Time comes from NTP, or is set by hand. |
| TCA9554 expander | gone. The panel reset becomes GPIO17 directly. The power key and the PMU IRQ return "none". |
| USB host features (pendrive, keyboard, webcam) | unavailable without external VBUS: the board is device only. The menu entries are hidden. |

- **Timekeeping without an RTC chip.** The sdkconfig's `RTC_CLK_SRC_INT_RC`
  (136 kHz RC) drifts by percent-level amounts in deep sleep.
- **Bring-up measures** the drift of the RC source against the 8MD256
  option (`CONFIG_RTC_CLK_SRC_INT_8MD256`, more stable) and picks one.
- **The clock app** (a product priority) prefers light sleep, during which
  the 40 MHz crystal keeps time, and resynchronises with NTP whenever Wi-Fi
  is up.

## 5. USB-Serial-JTAG

- The console stays on USB-Serial-JTAG (`CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`).
  The auto-reset into download mode then works for every flash and every
  restore ([RECOVERY.md](RECOVERY.md#3-connecting-and-entering-the-bootloader)).
- `aos_usb` already starts in console mode. It switches to TinyUSB (CDC, MSC,
  HID, NCM) only on demand, and gives the PHY back to Serial-JTAG on exit.
  That stays.
- While TinyUSB owns the port, the Serial-JTAG console and auto-reset are
  gone. The manual BOOT + RESET entry still works, because the ROM brings up
  Serial-JTAG itself.
- **The bring-up image never starts TinyUSB.**

## 6. PocketOS names

These names are data, not exported symbols, so renaming them leaves the
compatibility identifier unchanged.

| Where | Today | Proposed |
| --- | --- | --- |
| CMake project and image (`CMakeLists.txt`) | `amoledos` (`amoledos.bin`, `amoledos.elf`) | `pocketos`. `tools/build_firmware.ps1`, `tools/gen_symbols.py` and any script reading `build/amoledos.*` change in the same commit. |
| Default device and mDNS name (`aos_device_name.c`) | `amoledos` (`amoledos.local`) | `pocketos` |
| softAP SSID (`aos_hal_esp32.c`) | `AmoledOS-XXXX` | `PocketOS-XXXX` |
| softAP password (`AOS_AP_PASS`) | a fixed `"amoledos"` | **a per-device random password**, generated on first boot, stored in NVS and shown on the device's screen. A fixed default password is a security weakness. |
| BLE name (`aos_ble.c`) | `AmoledOS` (8 characters; the advertisement is 31 of 31 bytes) | `PocketOS` (also 8 characters) |
| USB descriptor strings (`aos_usb.c`) | "AmoledOS", "AmoledOS watch", "AmoledOS console/keys/network" | "PocketOS", "PocketOS handheld", "PocketOS console/keys/network" |
| Settings "About" (`aos_app_settings.c`) | "AmoledOS %s" | "PocketOS %s" |
| NVS namespace (`aos_hal_esp32.c`) | `amoledos` | `pocketos`, **before the first flash**. The 1.91-M starts with no PocketOS settings, so nothing is lost now; later it would be. |
| Device link key (`aos_link*.c`) | the fixed PMK `"AmoledOS-link-01"` | renamed. A fixed shared key is also weak; replacing it with pairing is a separate security task. |

The upstream attribution (AmoledOS by Charlie Gallo) stays in the README,
licence and documentation. Only the device's own identity changes.

## 7. Minimal bring-up firmware

A separate, small ESP-IDF project, **not** the full OS: `tools/bringup/`. It
uses the same board layer and the same `sdkconfig` safety settings, and it
has no Wi-Fi, no TinyUSB, no loader and no card formatting.

| Step | Check | Pass |
| --- | --- | --- |
| 1 | boot log on USB-Serial-JTAG: chip, flash ID, PSRAM 8 MB, heap | as identified in Phase 4.1 |
| 2 | flash mode: QIO 80 MHz (PocketOS's setting) | the factory app already runs the XMC flash in QIO (`spi_flash: flash io: qio` in its log). DIO remains the fallback. |
| 3 | safe GPIO init; I2C scan | 0x38 (touch) and 0x6B (IMU) only |
| 4 | QMI8658 `WHO_AM_I` (0x05), samples; INT1 edge on motion | readings plausible; the interrupt reaches GPIO45 |
| 5 | RM67162 init, colour bars, brightness ramp, a 2-pixel alignment test pattern, portrait | correct colours and geometry; no tearing assumptions |
| 6 | FT3168 coordinates echoed on screen | corners map to 0/239 and 0/535 |
| 7 | battery ADC raw and calibrated mV, with no battery (charger output only) | a stable reading; logged for the calibration file |
| 8 | SD mount (SDMMC 1-bit, 9/42/8) and card info, with the expendable 32 GB card | mounts at 20 MHz as in the factory firmware; never formats |
| 9 | free internal, DMA and PSRAM heap; largest free blocks | recorded for the buffer sizing |
| 10 | deep sleep with BOOT wake; current drawn from USB | wakes; the figure recorded |

Flashing this image needs the owner's approval, and it overwrites the
factory firmware. Restoring is documented and verified-ready.

## 8. Display and microSD coexistence stress tests

They run on the bring-up image first, then on the full firmware.

1. **Concurrent load:** LVGL full-screen redraws at maximum rate, with SD
   sequential write and read of a 256 MB file with a CRC32 check, plus
   random 4 KB reads, for **30 minutes**.
   - Pass: no CRC error, no SDMMC timeout, no display corruption, no DMA or
     SPI error in the log.
2. **Module loading under drawing:** repeatedly load and unload the largest
   modules (DOOM, Game Boy, NES) from the card while an animation runs.
   - Pass: every load succeeds, and the frame time stays bounded.
3. **Wi-Fi on:** test 1 with Wi-Fi scanning, to cover heap and interrupt
   load.
4. **Speed steps:** repeat 1–3 at panel 40 then 75 MHz, and SD 20 then
   40 MHz. Keep the highest pair that passes with margin.
5. **Mount cycles:** 200 mount and unmount cycles, plus removing the card at
   a safe point while idle. The firmware must not crash, and must report
   the card as missing.
6. **Thermal:** the same load for 30 minutes inside the enclosure (later),
   recording the chip temperature.
7. **Panel-read guard:** a debug build asserts that no panel read command
   is ever issued while the SD driver is active. That guards the unresolved
   SDO wiring.

## 9. Order of work and approvals

| Step | Content | Needs |
| --- | --- | --- |
| 4.2a | card test with the factory firmware (**passed: V2**); equipment checklist; this plan | done; approved, committed `9f9d532e` |
| 4.2b | meter checks with the power off (polarity, charger, R1, D1) | owner approval of measurements |
| 4.2c | board layer, stubs, dependency change, names; builds statically. **Built, 2026-12-22.** The identifier **changes** (the geometry is now an input), so the module matrix is a full 115-module rebuild, after review; a 4-module smoke build passed. | done; approved and committed 2026-12-22 |
| 4.2d | bring-up image built; `sdkconfig` safety check (no secure boot, no flash encryption, no eFuse writes). **Built and checked, 2026-12-22.** The card write tests run only on a console command. | done; approved and committed 2026-12-22 |
| 4.2e | **first flash** of the bring-up image; checklist of section 7. Procedure: [PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md) | explicit owner approval to flash |
| 4.2f | stress tests (section 8) | — |
| 4.2g | full PocketOS firmware on the board; modules from the card | approval to flash |
| 4.2h | R1 change and charge measurement; then the battery | separate approvals for soldering, measurement and connection |

## 10. Risks specific to this plan

- **`esp_lcd_sh8601` and the RM67162.** The pairing works in Waveshare's
  factory program, but on ESP-IDF 5.1. The component's version for IDF 6.1.1
  must be checked before it is pinned. *Resolved in 4.2c:*
  `esp_lcd_co5300` 2.2.0, already in the build, uses the same QSPI framing
  and is driven with PocketOS's own init table.
- **The dependency change re-solves the component graph.** LVGL must stay at
  `==9.5.0`, or the modules and simulator break (see `main/idf_component.yml`).
  The lock-file diff is reviewed line by line.
- **QIO on the XMC flash.** The factory bootloader is DIO, but the factory
  app switches to QIO and runs that way **[board]**. A failure is still
  recoverable by restoring the backup.
- **The display's DMA buffers compete for internal RAM** with the existing
  firmware (DIRAM 198 KB free at link time). Measure before sizing.
- **Modules still assume 368 × 448.** They run, but look wrong, until the
  later UI work. That is accepted for Phase 4.2.
