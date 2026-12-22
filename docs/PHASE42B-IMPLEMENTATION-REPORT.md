# Phase 4.2b: board support implementation report

The board layer for the Waveshare ESP32-S3-Touch-AMOLED-1.91-M V2, the
PocketOS names, the security changes and a separate bring-up image.

- Written 2026-12-22. Revised the same day after the owner's review
  ("Phase 4.2b review and first-flash preparation").
- As first written, everything here was **source code and offline builds
  only**.
- Since then, the bring-up image has been flashed and run on the board
  (2026-12-22, Phase 4.2c). Its results are in
  [PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md#13-first-flash-and-diagnostic-results-2026-12-22).
- The full firmware has still not run on the board.
- Committed on `migration/esp-idf-6.1` in logical groups (section 16) after
  the owner approved the review items.
- The plan it implements is
  [PHASE42-BOARD-SUPPORT-PLAN.md](PHASE42-BOARD-SUPPORT-PLAN.md), approved
  with the Phase 4.2a documents (commit `9f9d532e`).
- **Numbering:** the owner's "Phase 4.2b" covers steps 4.2c (board layer)
  and 4.2d (bring-up image) of the plan's table in section 9. The owner's
  "Phase 4.2c", the first flash, is the plan's step 4.2e:
  [PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md). The plan's own 4.2b,
  the meter checks with the power off, has not been done.

## 0. What kind of evidence each result is

Three levels are kept apart in every table of this report.

| Level | Meaning | What reached it |
| --- | --- | --- |
| **Compiled** | ESP-IDF 6.1.1 builds it with no new warning, and it links | the full firmware and the bring-up image, from commit `e3c17add` |
| **Statically verified** | checked without running on the board: unit tests, code review, the symbol table, the partition table and image headers (`tools/check_flash.py`), the `sdkconfig` security options, comparison with Waveshare's code | everything in sections 4.1, 7, 8, 9 and 11 |
| **Hardware tested** | run on the 1.91-M and observed | the bring-up image only (2026-12-22), and through it the board layer's boot, I2C, IMU, display, touch and battery-pin code. The full firmware: nothing yet. Results: [PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md#13-first-flash-and-diagnostic-results-2026-12-22) |

## 1. Summary

| Item | Result | Level |
| --- | --- | --- |
| Full firmware (`pocketos.bin`) | **builds**, no new warnings; 4,384,752 B, 16.4 % of the 5 MB app partition free | compiled |
| Bring-up image (`pocketos_bringup.bin`) | **builds**, no warnings; 437,536 B; no Wi-Fi, BT, TinyUSB, LVGL, audio or modules | compiled |
| Flash arguments of both | offsets, sizes, headers, partitions and security options agree (`tools/check_flash.py`) | static |
| Module compatibility identifier | **changes**: `PCOMPAT1-93f75a5a152a490b655eaddd94ddf5f4`, accepted by the owner. The display geometry is now one of its inputs (section 7). | static |
| Exported symbol table | regenerated from the final build: **identical** to the committed one, 2,987 symbols | static |
| Module smoke build | 4 of 4 built and checked against the new identifier: `hello_app`, `face_hello`, `gemas`, `flappy`. The full 115-module rebuild waits for the hardware checks. | compiled |
| Unit tests (`tools/tests`) | **28 of 28** pass (identifier, flash checks, symbol generator) | static |
| Display driver against Waveshare's | same bus encoding, pixel format and reset; differences documented and safe (section 4.1) | static |
| Security settings | no secure boot, no flash encryption, no eFuse code; Store, OTA and manual firmware upload stay off; device link off; hotspot only with a password from a documented true-random seed | static |
| Hardware tests (bring-up image) | boots in QIO, no reset in about an hour; I2C, IMU, display colours, orientation, grid and brightness pass; touch works with the right axes and the full range, but has two open items: a read error every ~3.4 s, and accuracy not measured; microSD, deep sleep, IMU axes and corner radius not tested | hardware |

## 2. Changed files

### New

| File | Content |
| --- | --- |
| `components/aos_board/Kconfig` | the "PocketOS board" menu: board choice, battery fitted (default no), SD clock (20 MHz), panel clock (40 MHz); the hidden `AOS_BOARD_HAS_USB_HOST` (n on this board) |
| `components/aos_board/include/aos_board_pins.h` | every pin of the board, the forbidden pins and the input-only pins, with a compile-time check |
| `components/aos_board/include/aos_board_hw.h` | the firmware-internal board API: safe GPIO init, I2C bus, display, touch, storage, battery ADC, boot guard. Not exported to modules. |
| `components/aos_board/aos_board_191m.c` | the board layer: safe GPIO init, I2C, battery ADC, IMU, "no PMU", "no RTC", deep sleep, the boot guard |
| `components/aos_board/aos_board_display.c` | RM67162 over QSPI, the single panel and touch reset, brightness, sleep; FT3168 touch |
| `components/aos_board/aos_board_storage.c` | SPIFFS on internal flash; microSD over SDMMC 1-bit, never formatted |
| `components/aos_board/axp2101_stubs.c` | the exported `axp2101_*` names, answering "not present" |
| `tools/bringup/` | the bring-up project: `CMakeLists.txt`, `partitions.csv`, `sdkconfig.defaults`, `main/bringup.c`, `main/CMakeLists.txt`, `main/idf_component.yml` |
| `tools/check_flash.py`, `tools/tests/test_check_flash.py` | the offline check of an image or a build folder before any flash (section 11) |
| `tools/tests/test_gen_symbols.py` | tests for the symbol generator's internal-header exclusion |
| `docs/PHASE42B-IMPLEMENTATION-REPORT.md` | this report |
| `docs/PHASE42C-FIRST-FLASH.md` | the proposed first-flash procedure |

### Removed from the build (kept in git history)

`components/aos_board/aos_board.c`, `axp2101.c` and `pcf85063.c`: the 1.8"
board, its PMU and its RTC chip.

### Modified

| File | Change |
| --- | --- |
| `CMakeLists.txt` | project `pocketos`: the image is `build/pocketos.bin` and `.elf` |
| `main/main.c` | `aos_board_gpio_safe_init()` is the first call of `app_main()`; log tag `pocketos` |
| `main/idf_component.yml` | Waveshare's 1.8" BSP and the PCF85063A driver removed. The panel, touch, LVGL port and codec components pinned exactly. LVGL stays at `==9.5.0`. |
| `sdkconfig.defaults` | the 1.91-M board options replace the 1.8" BSP's; QIO with the DIO fallback documented |
| `components/aos_board/CMakeLists.txt`, `include/aos_board.h` | new sources and requirements; the `AOS_BOARD_WAVESHARE_191M_V2` variant |
| `components/aos_hal/aos_hal_esp32.c` | the BSP calls replaced by the board layer; audio off; the battery policy (section 5); the credential generator and the hotspot rules (section 8); NVS namespace `pocketos`; the 1.8" TE-pin probe removed (GPIO13 is a free pin here); shutdown holds the LVGL lock |
| `components/aos_hal/include/aos_hal.h` | screen 240 × 536, radius 0, touch window: provisional, to be measured |
| `components/aos_hal/CMakeLists.txt` | the BSP replaced by the touch, LVGL-port and codec components; the panel-clock link wrap removed |
| `components/aos_hal/aos_link.c`, `aos_link_esp32.c` | the device link is disabled; its key is renamed |
| `components/aos_hal/aos_prefs_kv.c`, `aos_device_name.c`, `aos_scan.c`, `aos_tts.c` | board mount names; PocketOS names |
| `components/aos_usb/aos_usb.c`, `CMakeLists.txt`, `aos_usb_net.c` | the card through the board layer; PocketOS USB strings; USB host mode refused, and reported as unavailable (`host_ok`) |
| `components/aos_ble/aos_ble.c` | BLE name `PocketOS` |
| `components/aos_apps/aos_app_settings.c` | "PocketOS" in About; the battery-care switch removed; the charge current shows "--"; the USB host row not offered |
| `components/aos_ui/aos_access.c` | portal tokens, session ids and access codes from the credential generator; nothing is made without it |
| `components/aos_ui/aos_lang_embedded.c` | two translated strings renamed |
| `components/aos_dynapp/aos_dynapp.c`, `components/aos_web/aos_mem.c` | the board's mount names; the build line shows the board and its clocks |
| `components/aos_web/usb.html` | the USB host option hidden when the firmware reports `host_ok: false` |
| `components/aos_web/inicio.html`, `aos_web.c`, `components/aos_hal/aos_update.c` | `pocketos.bin` / `pocketos.elf` in a label and two comments |
| `tools/compat_id.py`, `tools/tests/test_compat_id.py`, `components/elf_loader/aos_module_contract.cmake` | the display geometry as an identifier input (schema 2), with tests |
| `tools/gen_symbols.py` | leaves the board layer's internal API (`aos_board_hw.h`) out of the module exports |
| `tools/install_fw.sh`, `gen_update.py` | run the image check first; refuse anything but a PocketOS image |
| `tools/coredump.sh`, `elf_keep.sh`, `ram_audit/try.sh`, `gen_site.py`, `update_harness.c`, `update_test_server.py` | `pocketos.bin/.elf/.map` and `pocketos.local` |
| `tools/build_firmware.ps1` | `-ProjectRoot` and `-ComponentCache`, to build the bring-up image with the same script |

## 3. GPIO ownership

Final, as implemented. The names are in `aos_board_pins.h`.

| GPIO | Owner | State and rules |
| --- | --- | --- |
| 0 | BOOT button | input, pull-up. The only deep-sleep wake source (RTC GPIO, ext1, low). |
| 1 | battery ADC (ADC1 channel 0) | reset, no pull, then analog. 100 k / 100 k divider. |
| 5, 7, 18, 48 | panel QSPI D3, D1, D0, D2 | SPI2 bus |
| 6 | panel CS | output **high** before the bus starts |
| 47 | panel QSPI clock | SPI2 bus |
| 17 | panel **and** touch reset | output high; pulsed once (10 ms low, 150 ms wait) before the panel init. Never pulsed again without re-initialising touch. |
| 8 | SD D0 | SDMMC, internal pull-up; untouched until the card driver |
| 9 | SD CLK | SDMMC; untouched until the card driver |
| 42 | SD CMD | SDMMC, internal pull-up; untouched until the card driver |
| 39, 40 | I2C SCL, SDA (400 kHz) | internal pull-ups as a backup. Touch at 0x38, IMU at 0x6B. |
| 41 | touch INT | input, pull-up (active low). Not an RTC GPIO: light-sleep wake only. |
| 45 | IMU INT1 | input, no pull. **Never an output** (compile-time check). |
| 46 | IMU INT2, unused | input, weak pull-down (as at reset). **Never an output** (compile-time check). |
| 19, 20 | USB-Serial-JTAG | console and download mode. TinyUSB only on demand in the full firmware; never in the bring-up. |
| 43, 44 | UART0 | ROM and bootloader log |
| 26, 27–32, 33–37 | in-package flash and octal PSRAM | **forbidden**: `AOS_PIN_IS_FORBIDDEN` |
| 2, 3, 4, 10–16, 21, 38 | free header pins | never configured |

A sweep of the components found no other hard-coded pin number.

**Bring-up image, reviewed again for the owner.** It initialises only:
the safe GPIO state above; the I2C bus with the touch and the IMU; the
panel's QSPI bus, CS and the shared reset; the touch INT input; GPIO1 as an
ADC input; the SDMMC slot (when a card is mounted); the BOOT input and its
RTC wake. No audio pin, no I2S, no speaker or microphone line, no USB host,
no TinyUSB, no radio, no LEDC and no free header pin is touched.

## 4. Drivers

| Device | Driver | Settings | Status |
| --- | --- | --- | --- |
| RM67162 AMOLED, 240 × 536 | `espressif/esp_lcd_co5300` 2.2.0 (QSPI framing 0x02 for commands, 0x32 for pixels, the same as the RM67162), driven by **PocketOS's own init table**: sleep-out, MADCTL 0x00, RGB565, brightness 0, display-on | 40 MHz QSPI (Kconfig, 10–80); no TE (0x35 is never sent); no panel read; 2-pixel-aligned windows | compiled; compared with Waveshare's (4.1); untested |
| FT3168 touch | `espressif/esp_lcd_touch_ft5x06` 1.1.1 at 0x38 | no reset pin (shared with the panel); INT 41; 240 × 536; starts at least 300 ms after the reset | compiled; untested |
| QMI8658C IMU | `waveshare/qmi8658` 2.x, through the inherited `qmi8658.c` | 0x6B | compiled; untested |
| microSD | ESP-IDF SDMMC host, FAT | 1-bit, CLK 9, CMD 42, D0 8, 20 MHz (Kconfig, 0.4–40); **`format_if_mount_failed = false`** | compiled; untested |
| SPIFFS | ESP-IDF | `storage` partition, internal flash; formats itself if empty (internal only, as before) | compiled; untested |
| Battery voltage | `esp_adc` oneshot and curve-fitting calibration | 12 dB, 32-sample average, × 2.0, optional per-board correction in NVS | compiled; untested |
| LVGL | `esp_lvgl_port` 2.9.3, LVGL 9.5.0 | one 40-row DMA buffer in internal RAM | compiled; untested |

**Departure from the plan:** the plan named `esp_lcd_sh8601`. The co5300
component was chosen because it was already in the build, so nothing new is
downloaded, and its protocol is identical. Its own default init table, which
enables TE, is never used.

### 4.1 The display path compared with Waveshare's RM67162 code

A line-by-line comparison of `esp_lcd_co5300` 2.2.0 plus PocketOS's board
code with Waveshare's RM67162 implementation for the 1.91" boards (its QSPI
panel driver and init table, as published in Waveshare's examples).
**Static review only:** what the panel really does is checked by the
bring-up image's step 5.

| Aspect | Waveshare | PocketOS | Why the difference is safe |
| --- | --- | --- | --- |
| QSPI framing | SPI mode 0, 32-bit command phase, 8-bit parameters, quad data; opcode 0x02 for commands, 0x32 for pixel data, command in bits 8–15 | the same, from `esp_lcd_co5300` (`CO5300_PANEL_IO_QSPI_CONFIG` values) | identical |
| Clock | 40 MHz | 40 MHz (Kconfig `AOS_BOARD_LCD_PCLK_MHZ`, default 40; 75 MHz is only a later stress-test step) | identical |
| Reset | GPIO17 low 10 ms, then 150 ms before the first command | the same timing, done by the board code on GPIO17; the panel driver gets `reset_gpio_num = -1` | identical on the wire. PocketOS never calls `esp_lcd_panel_reset()`, so co5300's software reset (sent only when it has no reset pin and is asked to reset) never goes out; the hardware pulse is the only reset. |
| Pixel format | 0x3A = 0x55, RGB565 | the same; `bits_per_pixel = 16` | identical |
| Colour order | RGB (MADCTL bit 3 clear) | RGB (`LCD_RGB_ELEMENT_ORDER_RGB`) | identical |
| Orientation | MADCTL 0xF0 (MY, MX, MV, ML): landscape, 536 × 240 | MADCTL 0x00: the panel's native portrait, 240 × 536 | PocketOS's UI is portrait. 0x00 is the panel's power-on default, so this is the orientation with the fewest assumptions. Step 5's corner marks confirm it; a mirrored result is fixed in MADCTL only. |
| Init order | sleep-out, 120 ms; MADCTL; COLMOD; CASET 0–535; RASET 0–239; brightness 0, 10 ms; display-on, 10 ms; brightness 0xFF | sleep-out, 120 ms; MADCTL 0x00; COLMOD 0x55; brightness 0, 10 ms; display-on, 10 ms. Brightness stays 0 until the first frame is drawn. | No CASET/RASET at init: every draw sets its own window (co5300's `draw_bitmap` sends 0x2A, 0x2B, then the memory write 0x2C). Brightness 0 first keeps uninitialised memory dark. |
| Address window | CASET/RASET per draw, no offset | the same, `x_gap = y_gap = 0` | identical. A visible offset in step 5 would be fixed with the gaps. |
| Alignment | even start and odd end coordinates (a rounder callback) | the same, in the HAL's invalidate-area callback, and in the bring-up's own drawing | identical |
| DMA | DMA-capable internal buffers, bytes swapped for the 16-bit bus | DMA-capable internal buffers (`MALLOC_CAP_DMA`); `swap_bytes` in `esp_lvgl_port`; the bring-up swaps its own colours | identical in effect |
| Sleep and wake | not part of the init code compared | brightness 0, display-off (0x28), sleep-in (0x10), 120 ms; wake: sleep-out, 120 ms (`AOS_PANEL_WAKE_MS`), as raw commands | standard RM67162 commands. co5300's own `disp_sleep()` is never called, so its deep-standby command (DSTBON, which it sends only when it owns a reset pin) never goes out: a deep standby could only be left through a reset, which would also reset the touch. |
| Tearing effect | the published table does not enable it | never sent (no 0x35); the GPIO13 TE probe of the 1.8" HAL removed | stricter |
| Panel reads | none in normal use | none anywhere. The `rx_param` calls in the HAL are touch reads on I2C, not panel reads. | stricter |

**Expected log lines.** `esp_lcd_co5300` sends its own MADCTL and COLMOD
first (RGB order, 16 bits), then PocketOS's table, which sets them again
(0x00 and 0x55). For each of the two it logs a warning, "The 36h command has
been used and will be overwritten by external initialization sequence" (and
the same for 3Ah), and adopts the table's value. The values are the same as
its own, so the warnings are expected and harmless.

## 5. Battery: what the firmware does and does not know

**Limitation: the board cannot detect a battery.** No line reports battery
presence, VBUS or the charger's state to the ESP32. With USB plugged in and
no cell, GPIO1 reads the charger's output (the Phase 4.2a card test showed
3.91 V), which looks like a charged battery. So the firmware is told:

- `CONFIG_AOS_BOARD_BATTERY_FITTED` (menuconfig, "PocketOS board"), default
  **no**.

| | Battery fitted = no (now) | Battery fitted = yes (after approval) |
| --- | --- | --- |
| USB present | always yes | `usb_serial_jtag_is_connected()`: a USB **data host** only. A plain charger is not seen. |
| Percentage | none (−1); the UI shows no percentage | a generic LiPo curve, 4.20 V = 100 % to 3.30 V = 0 %, on battery only |
| Charging | no | estimated: a data host and under 4.15 V |
| Low-voltage warning, saving, shutdown | **never**, whatever the voltage | provisional thresholds (below), on battery only |
| Boot guard | never | at ≤ 3.40 V with no USB host: straight to deep sleep before the display or Wi-Fi |

Provisional thresholds, to be set from the cell's datasheet before the
battery is approved:

| Threshold | Action |
| --- | --- |
| ≤ 3.50 V | low-battery warning; power saving on |
| ≤ 3.40 V, once | save the counters and settings; stop Wi-Fi (not saved as a preference) |
| < 3.35 V, three readings in a row | the clean shutdown: display off and sleep-in, IMU down, deep sleep with BOOT as the only wake source |

**None of this has been validated.** Not the charge current, not battery
presence and not the percentage. The ADC is uncalibrated against a meter.
The charger runs at about 1 A as built, outside the 300 mA preferred / 500 mA
maximum policy, and the firmware cannot change that
([HARDWARE.md](HARDWARE.md#power-charging-and-battery)). With "fitted = no",
USB-only operation cannot trigger a battery shutdown. Every warning, save and
shutdown path requires `battery_present && !usb_present`, which is never true
then. The battery stays disconnected.

## 6. Hardware the board does not have

| Function | Behaviour now | Checked |
| --- | --- | --- |
| AXP2101 PMU (`aos_board_pmu_*`) | read: ADC voltage; vbus, vsys and temperatures NaN; `valid` true. Configure and the charge setters: `ESP_ERR_NOT_SUPPORTED`. Rails, registers, IRQs and the power key: none. Shutdown: deep sleep. | code review; the full firmware builds and links |
| `axp2101_*` exports | init `ESP_ERR_NOT_FOUND`; readings −1 or NaN; setters `ESP_ERR_NOT_SUPPORTED`; names "no PMU" | every function in `axp2101.h` has a stub; the symbol table is unchanged |
| PCF85063A RTC | "not present"; `aos_rtc_start()` returns false. Time comes from NTP or is set by hand. | compiled |
| Audio (speaker, microphone, tones, PicoTTS output) | not initialised; the HAL's existing "no codec" path. `aos_hal_mic_open()` returns true, then its capture task finds no device, logs it, resets its state and ends; reads return no samples. Beeps and speech are silent. | compiled; each audio module's behaviour is to be checked on the board |
| TCA9554 expander | gone: the panel reset is GPIO17 directly | compiled |
| USB host (pendrive, keyboard, webcam) | the board cannot supply VBUS. `aos_usb_mode_set(AOS_USB_HOST)` refuses (`CONFIG_AOS_BOARD_HAS_USB_HOST` is n); Settings does not offer the row; the portal hides the option (`host_ok: false` in `/api/usb`). No module asks for host mode; the two built-in apps that switch modes use keyboard (device) mode. | compiled; code review |
| Settings: battery care, charge current | the switch is removed; the current shows "--" | compiled |
| Night deep sleep (inherited) | only on battery, so never with "fitted = no"; it wakes by timer and BOOT. It relied on the RTC chip to correct drift. | to be revisited before the battery |

## 7. Module compatibility identifier

**Result: a new identifier, accepted by the owner on 2026-12-22.**

- Phase 3.5: `PCOMPAT1-8abb21c3bac8a5c7805fae7f9f76947c`
- Now: `PCOMPAT1-93f75a5a152a490b655eaddd94ddf5f4`
- The review's corrections changed no input: the final builds print the same
  identifier.

**Why.**

- The identifier hashed the exported symbols, the toolchain, the C library,
  the LVGL configuration, the loader, the compile flags and the ABI numbers.
  None of them changed.
  - Recomputing today's inputs with the old schema gives exactly the Phase 3.5
    identifier. That proves the 2,987 exported symbols and the rest are
    identical.
- But a module also depends on a **behavioural contract** that no symbol
  carries: the screen geometry and the touch window. `AOS_SCREEN_W/H`,
  `AOS_SCREEN_RADIUS`, `AOS_TOUCH_Y_MIN/MAX` and `AOS_TOUCH_LAND_*` are
  compiled into each module as constants. They changed:
  - 368 × 448 → 240 × 536;
  - the corner radius → 0, provisional;
  - the touch window → the full panel, provisional.
  - A module built for the 1.8" would load and then draw and hit-test with
    the wrong numbers.
- Keeping the identifier only because the symbols are unchanged would have
  hidden exactly that. So `tools/compat_id.py` now hashes these macros as a
  "display" input (schema 2). Comments and spacing do not count, a missing
  macro stops the build, and there are unit tests for each case.

**The symbol table.** Regenerating the export table from a build of this
tree first gave 3,004 symbols: the 17 functions of the new internal header
`aos_board_hw.h` (the HAL's board API) had joined the module exports.
`tools/gen_symbols.py` now reads that header and leaves its functions out,
as it already leaves out `_`-prefixed and `aos_access_` names. The table
regenerated from the final build is byte-identical to the committed
`aos_symbols.c` (2,987 symbols), so the identifier's symbol input is
unchanged. The credential function `aos_access_random()` is excluded by its
prefix: modules cannot call it.

**Module rebuild plan.** Not yet: the owner asked to wait until the
orientation, the touch and the geometry are validated on the board, because
those values are inputs of the identifier and may still change.

1. After the bring-up checks (steps 5 and 6), set the final radius and touch
   window in `aos_hal.h`. If they change, the identifier changes again; it is
   recomputed by the build.
2. Then rebuild all 115 modules with the build-apps tool, with
   `-IncludeTests` (about 3¼ hours). Every module must report `ok`, the
   identifier of that firmware and no warnings.
3. Keep the matrix (`modules.md`, `modules.csv`) as the Phase 4.2 record.
4. Install modules only from that build. The loader refuses any module with
   another identifier.
5. The layouts are still drawn for 368 × 448. Adapting them is later UI
   work, outside Phase 4.2.

**Historical evidence kept.** The Phase 3.5 module matrix (235 files, 115/115
pass) and its logs are copied into the internal records, unchanged. The
Phase 4.2b smoke-build report and log are kept there too. One thing was not
kept: the four smoke-built modules were written into their `build/` folders
over their Phase 3.5 builds. Their Phase 3.5 check results, sizes and hashes
survive in the matrix (each module's `check.json`), but not the binaries:

| Module | Phase 3.5 binary (overwritten; identifier `PCOMPAT1-8abb21c3…`) | Binary now in `build/` (identifier `PCOMPAT1-93f75a5a…`) |
| --- | --- | --- |
| `apps/hello_app` | 3,320 B, `e231b3a6f421f30737e13b6510191900fd14d37af2db64dd53860295ec691217` | 3,320 B, `6040ee031b35d594939ae081702e56885292bbbbc7a95f047a09b569e8c914b0` |
| `faces/face_hello` | 4,376 B, `8054f5525f0d1c9b4e73b1b4984f9b25f1fc971f917ce02c36ea3c92ba5d49c6` | 4,376 B, `4f7c811d40fdc15327363d1276e0c054ab050b4fbc074fdd2665d42e799e522a` |
| `apps/gemas` | 35,772 B, `81656ddd00dbfc2bd00ad9bccb014f161ba95ef3e94a45c69e6add8bae408e76` | 35,776 B, `75512b211af236164cac3906493aa326c41c16d396ac51d49334b22db20533fc` |
| `apps/flappy` | 8,232 B, `e9ded294e70eb9ea22b256fdfb54dfcf410f599da27521d3d01f466e0d6092b0` | 8,232 B, `2f1a1229737aa0ef43af04ebbe565444fb1b561ec5425d244df2042810e81c4d` |

The Phase 3.5 binaries can be rebuilt from commit `7baee202` if they are ever
needed. The other 111 are intact, checked against the recorded hashes on
2026-12-22: the 110 app and watchface binaries in their `build/` folders are
unchanged, and the loader-test module `globtest`, which only exists during a
test build, is kept in the record itself with its recorded hash. The full
rebuild waits, as above.

## 8. Security changes

| Inherited item | Change | Level |
| --- | --- | --- |
| softAP password: the fixed `"amoledos"`, the same on every device | **removed**. Each device makes its own password on first use from the credential generator below: 10 characters from the existing unambiguous 56-character alphabet, by rejection sampling, about 58 bits. It is kept in NVS and shown on the device with the QR. An owner-set password still takes precedence. | static |
| softAP with no secure password | **refused**: `aos_hal_net_ap_start()` does not start the hotspot unless the password is at least 8 characters, owner-set or generated. If the generator is unavailable nothing is stored, the hotspot stays off and the log says why. Never an open network, never a fixed key. | static |
| The password in the log | **removed** from the "access point up" line: the log is readable at the portal's `/registro`. | static |
| Portal tokens, session ids, access codes (`aos_access.c`) | from the same generator. On failure no token, session or request is created; a failed session id refuses the request rather than evicting a session. (The simulator keeps `rand()`.) | static |
| Device link: a fixed shared key (`"AmoledOS-link-01"`) | **disabled** (`AOS_LINK_ENABLED 0`; `aos_hal_link_start()` returns false); the key is renamed. Re-enabling it needs pairing, a separate security task. | static |
| Store, OTA, manual firmware upload | stay **off** (`CONFIG_POCKETOS_OTA_ENABLE`, `STORE_ENABLE`, `WEB_FW_UPLOAD_ENABLE` not set) | static: both final `sdkconfig`s |
| USB host mode | refused and hidden (section 6) | static |
| Secure boot, flash encryption, eFuses | both final `sdkconfig`s: secure boot **not set**, flash encryption **not set**, `SECURE_ROM_DL_MODE_ENABLED=y`, virtual eFuses not set. No eFuse write, burn, flash-encryption or secure-boot call anywhere in the code. `check_flash.py` checks the same options in each build. | static |
| Identity | device name and mDNS `pocketos`, SSID `PocketOS-XXXX`, BLE `PocketOS`, USB strings "PocketOS …", NVS namespace `pocketos`. The upstream attribution stays in the README, licence and docs. | static |

### 8.1 The credential generator and ESP-IDF's randomness rules

ESP-IDF's documentation (*API reference → System → Random Number
Generation*, v6.1) says that on the ESP32-S3 the hardware RNG gives true
random numbers only while one of these holds:

1. Wi-Fi or Bluetooth is enabled;
2. the internal entropy source (SAR ADC) is enabled by
   `bootloader_random_enable()` and not yet disabled by
   `bootloader_random_disable()`;
3. the second-stage bootloader is running.

Otherwise the output "should be considered as pseudo-random only". The
entropy source must be disabled again before the ADC, I2S or the radio is
used. For a continuous supply without a permanent entropy source, the
documentation recommends a software generator seeded from true random
numbers.

The inherited code called `esp_random()` just before `esp_wifi_start()`,
when none of the three holds. PocketOS now does this
(`aos_hal_esp32.c`, "Randomness for credentials"):

- **Seed.** In `aos_hal_init()`, after the safe GPIO state and **before**
  `aos_board_init()` starts the battery ADC and before any Wi-Fi or I2S:
  `bootloader_random_enable()`, 32 bytes from `esp_fill_random()`,
  `bootloader_random_disable()`. Condition 2 holds for the whole read.
- **Expansion.** Each request is SHA-256 (through PSA Crypto) over the seed,
  a counter that never repeats in a boot, and 16 fresh bytes of
  `esp_fill_random()`. That is a hash construction in the spirit of the
  documented recommendation, not a certified NIST DRBG; its security rests on
  the 256-bit seed.
- **Failure.** If the seed was not taken or the hash fails, the generator
  returns false and every caller makes nothing (section 8 table).

**What is not proven.** The amount of entropy the SAR ADC gives on this
board has not been measured, and the ESP-IDF documentation does not
quantify it; the design follows the documented conditions. This is compiled
and reviewed, not tested on the board. The hotspot remains **unused** until
the full firmware is approved for the board.

## 9. Builds and memory

ESP-IDF 6.1.1, GCC 15.2.0, both built with `tools/build_firmware.ps1` from
commit `e3c17add` in a clean checkout, with the firmware's component cache.
Level: **compiled** and **statically verified** (`tools/check_flash.py`).

**Full firmware**

| | Phase 3.5 | Now |
| --- | --- | --- |
| `pocketos.bin` (was `amoledos.bin`) | 4,447,040 B | **4,384,752 B**; 858,128 B (16.4 %) of 5 MB free |
| Internal RAM (DIRAM) static | 42.05 % used, 198,065 B free | **41.90 %, 198,577 B free** |
| IRAM | 16,384 B (fixed slice, full) | the same |
| Flash code / read-only data | — | 2,569,080 B / 1,670,496 B |
| Warnings | — | the three pre-existing ones only: `switch_row` and `style_cb` unused in `aos_app_settings.c`; `esp_sleep_get_wakeup_cause` deprecated in the HAL |
| Build compatibility identifier | `PCOMPAT1-8abb21c3…` | `PCOMPAT1-93f75a5a152a490b655eaddd94ddf5f4` |
| SHA-256 (version `e3c17add`) | — | `pocketos.bin` `acca4ef3fc44ea8cbef3d8a339ad5dc0121b5c3d114de4d1f31f1b3cddc78cd8`; bootloader `b7a61a323eba8c847905734accfca4df0f239578eeaf36332e87681058ce23ce`. A record only: this image is not to be flashed in Phase 4.2c, and a rebuild gives other hashes (the build time is in the image). |

**Bring-up image**

| | |
| --- | --- |
| `pocketos_bringup.bin` | **437,536 B** (91.7 % of the 5 MB app partition free) |
| Bootloader | 22,128 B |
| Internal RAM (DIRAM) static | 22.46 % used, 265,010 B free |
| Components | the board layer, `esp_lcd_co5300`, `esp_lcd_touch`, `esp_lcd_touch_ft5x06`, `waveshare/qmi8658`; no Wi-Fi, BT, TinyUSB, LVGL or audio code in the image: ESP-IDF offers its Wi-Fi libraries to the linker, and `nm` finds none of their symbols in the ELF |
| Warnings | none |

The SHA-256 of every file to be flashed is in
[PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md).

**Flash mode.** Both images are configured for QIO at 80 MHz. ESP-IDF writes
DIO into the image header and lets the bootloader switch to QIO, as the
factory firmware does; that is why the generated `flash_args` says
`--flash-mode dio`. The fallback is `CONFIG_ESPTOOLPY_FLASHMODE_DIO=y`.

## 10. The bring-up image

`tools/bringup/`: a separate ESP-IDF project that uses the same board layer
and the same partition table.

- **At boot it writes nothing anywhere.** No NVS, no SPIFFS, no OTA data, and
  nothing on the card. It runs the same with or without a card.
- **Card writes happen only on a console command** (`sdtest`, `stress`), and
  only into one new file, `/sdcard/PKOS_BRINGUP.TMP`:
  - it checks for 4 MB + 8 MB of free space first;
  - it creates the file with `O_EXCL`, so an existing file of that name is
    never opened, let alone overwritten;
  - it writes a 32-byte header (`PKOS-BRINGUP-TMP` and the seed) and 4 MB of a
    seeded pattern, syncs, reads it all back, compares every word and a CRC32;
  - it deletes the file only if this call created it;
  - `sdclean` deletes a leftover only if it carries the header.
- **The card is never formatted.** A card that does not answer is SKIP ("no
  card answered"); any other mount error is FAIL. Neither writes anything.
- **No reboot loop.** On a crash it prints the backtrace and **halts**
  (`CONFIG_ESP_SYSTEM_PANIC_PRINT_HALT`). After any reset the image starts
  over with the write-free checks only: no test ever starts by itself, so a
  failing test cannot repeat.

Every result is a console line `BRINGUP <step> <name>: PASS|FAIL|INFO|SKIP …`.
Steps 1–10 also appear as squares on the screen (green pass, red fail, blue
needs the owner's eyes, grey skipped).

| Step | Name | When | What it does | Pass |
| --- | --- | --- | --- | --- |
| 0 | `usb_console` | boot | the line arrives over USB-Serial-JTAG; the console input is ready | the line is seen; "commands enabled" |
| 1 | `boot` | boot | chip, revision, flash ID and size, PSRAM, reset reason, wake causes | ESP32-S3 v0.2, 16 MB flash, 8 MB PSRAM |
| 2 | `flash_mode` | boot | the configured mode (INFO) | the bootloader logs `SPI Mode : QIO` |
| 3 | `i2c_scan` | boot | scans the bus | 0x38 and 0x6B, nothing else |
| 4 | `imu` | boot | `WHO_AM_I` = 0x05, 20 samples, INT pin levels | \|a\| between 0.8 and 1.2 g at rest |
| 5 | `display` | boot; `display` | full red, green, blue, white, black; 8 colour bars; corner marks (red top-left, green top-right, blue bottom-left, white bottom-right); a 2-pixel grid every 20 px; brightness ramp | the owner sees correct colours, orientation, no offset |
| 6 | `touch` | boot | FT3168 start; then 5 targets, each touch echoed on screen and as `BRINGUP touch x y` | the corners read about 12/12, 227/12, 12/523, 227/523; the centre 120/268 |
| 7 | `battery_adc` | boot | 16 readings: raw, pin mV, scaled mV | stable. **With no battery it is the charger's output, not a battery voltage.** |
| 8 | `sd` | boot; `sdmount` | mounts (never formats) and describes the card; writes nothing | mounted at 20 MHz, or SKIP with no card |
| 8 | `sd_write` | `sdtest` only | the 4 MB temporary-file test above | data identical, file gone |
| 9 | `display_sd` | `stress [N\|Nm]` only | an animation on core 1 while N integrity passes (default 3; up to 1000, or 1–120 minutes) run on the card; any key stops it | no CRC error, no SDMMC or SPI error, the animation keeps running |
| 11 | `memory` | boot; `status` | free internal, DMA and PSRAM heap and largest blocks | recorded |
| 10 | `deep_sleep` | hold BOOT 3 s, or `sleep` | display off, IMU down, deep sleep; BOOT wakes it | it sleeps and wakes, and reboots into the image |

Console commands (type, then Enter): `help`, `status`, `display`, `sdmount`,
`sdtest`, `stress [N|Nm]`, `sdclean`, `sleep`. After the boot steps the touch
echo keeps running and a `BRINGUP live` line (IMU, battery pin, USB host
seen) is printed every 10 s.

## 11. Flashing safeguards (static)

- **Stale images removed.** `build/amoledos.bin`, `.elf`, `.map` and their
  CMake folder were the Phase 3.5 build of the 1.8" firmware (project
  `amoledos`, version `7baee202`). They were confirmed by their app
  descriptor and deleted, so no `amoledos.*` image is left in the build
  folder. Nothing else was deleted: the factory backups, the recovery images
  and the earlier repository backups are untouched.
- **`tools/check_flash.py`.** Writes nothing; reads files only.
  - `image <file> --project pocketos|pocketos_bringup` checks one app image:
    the ESP32-S3 header, the app descriptor, the project name, and the board
    name "Waveshare ESP32-S3-Touch-AMOLED-1.91-M V2" in the image. An
    AmoledOS image is refused by name.
  - `build <dir> --project …` checks a whole build folder against its
    `flasher_args.json`: every file present; no two regions overlapping and
    all inside 16 MB; the bootloader at 0 and ending before the partition
    table; the partition table parsed (entries and MD5) with no overlapping
    partitions; `ota_data_initial.bin` and the app at their partitions'
    offsets and inside them; the headers' flash mode, size and frequency equal
    to the arguments; nothing encrypted; secure boot, flash encryption and
    virtual eFuses off in the build's `sdkconfig`. It prints each file's
    offset, size and SHA-256, the partitions, a warning for a `-dirty`
    version, and the esptool command with a placeholder port.
  - Unit-tested with synthetic images, tables and build folders.
- **Every flashing path now names the PocketOS image.**
  - `docs/BUILDING.md`: run the build check before `idf.py flash`; the first
    flash on the 1.91-M is the bring-up image, by its own procedure.
  - `tools/install_fw.sh` (OTA push) and `tools/gen_update.py` (release
    manifest) run the image check and refuse anything else. Both concern OTA,
    which is off in this firmware.
  - The OTA, coredump, ELF-archive and RAM-audit scripts use
    `pocketos.bin/.elf/.map` and `pocketos.local`.
  - Remaining `amoledos` names are not flashing paths: the desktop
    simulator's binary `amoledos_sim` and the scripts that run it; the
    language-pack header `amoledos-lang 1` (a file format tag); the PC-only
    portal mock server and the QR unit test, which use the old string as test
    data; one module, the network scanner, that shows `amoledos.local/red`
    (changed with the module rebuild); history in `CHANGELOG.md` and the
    1.8"-era measurement documents.

## 12. Proposed first flash, recovery and acceptance

Moved to [PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md): backup checks,
the exact files, hashes and offsets, the flash command, QIO and the DIO
fallback, the expected console output, the acceptance checklist, the stop
conditions and the restoration. The flash of the bring-up image was
authorised and carried out on 2026-12-22; anything beyond it needs its own
approval.

The recovery procedure itself is unchanged:
[RECOVERY.md](RECOVERY.md#5-restoration-proposed-not-executed). The
bring-up image changes no eFuse and no security setting, so restoring the
16 MB factory image undoes it completely.

## 13. Hardware acceptance checklist

The checklist for the bring-up image is in
[PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md#7-acceptance-checklist).
These come after it, each with its own approval:

**Stress (plan section 8, on the bring-up image first)**

- [ ] `stress 30m`: 30 minutes of drawing with continuous card I/O: no CRC error, no timeout, no corruption
- [ ] panel 40 → 75 MHz and SD 20 → 40 MHz, one step at a time (a rebuild each): the highest passing pair is recorded
- [ ] 200 mount and unmount cycles; card removal while idle is reported, not a crash

**Full firmware (plan step 4.2g, after its own approval)**

- [ ] it boots to the watchface; touch and BOOT work
- [ ] no battery warning, no percentage and no shutdown on USB only, over at least an hour
- [ ] settings survive a reboot (NVS `pocketos`)
- [ ] the softAP shows `PocketOS-XXXX` and a per-device password; the log does not print it; Store, OTA and upload are absent; the USB host option is not offered
- [ ] modules from the card load with the new identifier; one with the old identifier is refused
- [ ] each audio-importing module opens with no sound and does not crash

## 14. Remaining hardware uncertainties

| Item | Why it is open | Resolved by |
| --- | --- | --- |
| ~~Panel orientation (MADCTL 0x00), RGB order, column and row offset~~ | **resolved 2026-12-22**: colours, corners (red top-left with USB-C at the bottom) and the grid are right (owner, with photos) | step 5 |
| Corner radius | still 0; not measured in the first session (the content 12 px from the edges is visible) | a photo or a test pattern |
| ~~Touch window~~ | **resolved 2026-12-22**: touch reaches x 4–239 and y 1–535, the whole panel, with no axis swap or mirroring | step 6 |
| Touch accuracy | finger presses read up to 29 px from the edge targets and 14 px from the middle one; not established at ±5 px | a stylus, or targets away from the edges |
| Touch map of the full firmware | **found 2026-12-22 (Phase 4.2d, code review)**: `aos_ui_touch_map()` kept the 1.8" raw limits and anchors and would stretch rows 350–447 over 350–535 on this panel; the calibration's lower crosses sat at row 350 | fixed in `6d404f21` (awaiting review); to be confirmed on the full firmware with Settings' raw view |
| FT3168 power modes and its auto-sleep | the inherited auto-sleep fix is for a CST820 at 0x15 and skips itself here. On the board a read fails every 3.4–3.45 s while idle, never during contact; the cause is not established, and a power-mode change is only one candidate (PHASE42C-FIRST-FLASH.md, section 14). An early report of missed presses was not confirmed | the chip's power-mode register; reads on the INT line; light-sleep tests |
| External pull-ups on I2C and SD | unconfirmed; internal pull-ups are on as a backup | steps 3, 8 and 9; a meter later |
| Panel TE and SDO wiring on V2 | electrically unknown; TE is never enabled, the panel never read | stays a rule until the schematic or a meter settles it |
| ~~QIO on this XMC flash under PocketOS's bootloader~~ | **resolved 2026-12-22**: the application logs `flash io: qio`. The bootloader's own line cannot be captured over USB | step 2 |
| IMU axis directions | not mapped: the position test was skipped. On the stand, Y reads −0.94 g with USB-C down | a position test |
| Panel at 40 MHz, SD at 20 MHz, with both active | not yet measured | step 9 and the stress tests |
| IMU INT1 on GPIO45 | the edge is not tested; nothing uses it yet | a later motion test |
| SAR-ADC entropy at boot | follows ESP-IDF's documented conditions; not measured | stays a design assumption |
| Battery presence | **cannot be detected**; it is declared in Kconfig | a design limit; a VBUS-sense line would need a hardware change |
| A charger without data lines | not detected as USB (only a data host is) | a design limit, with "fitted = yes" only |
| Battery thresholds, curve, ADC correction | provisional, unmeasured | the cell's datasheet, a meter, a supervised discharge |
| Charge current | about 1 A as built, outside policy | the R_PROG change, approved separately |
| RC slow clock drift in deep sleep (no RTC chip) | unmeasured | step 10, a timed sleep |
| Deep-sleep current | unmeasured | step 10 with a USB meter |

## 15. Follow-ups

Resolved in the review (2026-12-22):

- ~~stale `build/amoledos.*` images~~: removed (section 11);
- ~~tools still naming `amoledos.*`~~: renamed, with the image check (section 11);
- ~~USB-host menu entries visible~~: hidden (section 6);
- ~~softAP password entropy at first boot~~: the credential generator (section 8.1);
- ~~the bring-up's automatic 4 MB card write at every boot~~: command-only (section 10).

Open:

- The night deep sleep without an RTC chip (section 6).
- The scanner module's `amoledos.local/red` text and its translations, with
  the module rebuild.
- The simulator's binary name `amoledos_sim`.
- Pre-existing warnings, unchanged: two unused functions in
  `aos_app_settings.c` (`switch_row`, `style_cb`), and the deprecated
  `esp_sleep_get_wakeup_cause` in the HAL.

## 16. Commits

On `migration/esp-idf-6.1`, after `9f9d532e`:

| Commit | Content |
| --- | --- |
| `e02132f3` | feat(board): add Waveshare 1.91-M V2 hardware support |
| `ea2f7042` | security: disable unsupported interfaces and inherited insecure services |
| `6004f3eb` | build: include target display geometry in module compatibility |
| `1de9ac43` | build: make every flashing path target the PocketOS V2 image |
| `e3c17add` | test: add minimal V2 hardware bring-up firmware |
| next | docs: record Phase 4.2b implementation and validation (this report and the status documents) |
| next | docs: propose the Phase 4.2c first flash of the bring-up image ([PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md)) |

Each code commit leaves a tree that builds on its own terms: the board
commit still carries the inherited fixed hotspot password, which the
security commit removes; neither was ever flashed.
