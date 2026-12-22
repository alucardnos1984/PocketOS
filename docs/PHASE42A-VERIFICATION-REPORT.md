# Phase 4.2a: board-version verification and board-support plan

Phase 4.2a of the port of PocketOS to the **Waveshare
ESP32-S3-Touch-AMOLED-1.91-M**. Branch `migration/esp-idf-6.1`, after the
Phase 4.1 documentation commit `90c123b8`. Date: 2026-12-22.

**What was not done:**

- Nothing was flashed, erased or burned; no firmware was installed.
- The board ran its own unmodified factory firmware throughout. After the
  test, the whole flash was verified against the factory backup
  (`verify-flash`: digest matched).
- No soldering, no electrical measurement. The battery stayed disconnected.

## Results in brief

| Item | Result | Evidence |
| --- | --- | --- |
| microSD test with the factory firmware | **passed**: the card mounted, its capacity was shown, and the display kept working | owner (screen) + board (USB console) |
| Board version | **V2: the working hardware configuration** (SDMMC 1-bit on GPIO9/42/8) | the console and the factory code agree |
| Card on hand | nominally **32 GB** SDHC/SDXC ("SE32G"), 29.72 GiB usable; above the 8 GB minimum | board |
| Display with the card mounted | working (33 FPS, CPU 7 % in the factory demo) | owner |
| Touch with the card mounted | **not reported**; to confirm on the factory UI's Touch tab | — |
| Errors or unexpected behaviour | none reported; no error in the console | owner + board |
| Panel TE/SDO wiring on V2 | functionally not interfering; **electrically unresolved** | board (functional) |
| Newly verified on the board | octal PSRAM (AP gen 3, 80 MHz); the flash in QIO under the factory app; IMU at 0x6B; console mirrored to USB-Serial-JTAG | board |
| Equipment checklist (battery and power path) | written ([HARDWARE.md](HARDWARE.md#equipment-checklist-phase-42a)) | — |
| Board-support plan | written and updated for V2 ([PHASE42-BOARD-SUPPORT-PLAN.md](PHASE42-BOARD-SUPPORT-PLAN.md)) | — |

## 1. The microSD test

**Procedure:**

1. The owner was warned that the factory firmware formats a card it cannot
   mount.
2. With USB unplugged, the owner inserted an expendable, empty microSD card.
3. The owner reconnected USB and read the factory demo's "Argument" tab.

The battery was not connected.

**On the screen [owner]:**

| Field | Shown | Note |
| --- | --- | --- |
| Flash | 16M | matches the identification |
| PSRAM | 8M | matches |
| SD_Card | **29.72 G** | the card mounted |
| Temperature | 30.15 °C | the ESP32-S3's internal sensor |
| ADC_Voltage | 3.91 V | **not a battery voltage**: no battery is connected (section 4) |
| QMI8658C | ax 5.31, ay −2.01, az 8.51 | the IMU responds; the board is at rest, tilted |
| Display | 33 FPS | running while the card is mounted |
| CPU | 7 % | — |

**USB console of the same firmware [board].** Captured read-only:

- **How:** an esptool hard reset (a `chip-id` read) restarted the chip into
  normal boot; a listener opened the port as it came back. Nothing was
  written. The full log, which contains the MAC, is kept in the private
  backup folder.
- **SD lines:** GPIO9, GPIO42 and GPIO8 are configured with pull-ups
  (`gpio: GPIO[9]|… Pullup: 1`, likewise for 42 and 8), at about 4.5 s into
  boot.
- **Card:** `Name: SE32G`, `Type: SDHC/SDXC`,
  `Speed: 20.00 MHz (limit: 20.00 MHz)`, `Size: 30436MB`,
  `capacity=62333952` sectors of 512 B, `SSR: bus_width=1`.

**Console against the factory code:**

| Factory code (`sd_card_bsp.c`, `VersionControl_V2`) | Console | Agree |
| --- | --- | --- |
| SDMMC host (`SDMMC_HOST_DEFAULT`), slot width 1 | `bus_width=1`, SDMMC card info printed | yes |
| CLK GPIO9, CMD GPIO42, D0 GPIO8 | GPIO9, GPIO42, GPIO8 configured with pull-ups | yes |
| default frequency (20 MHz; high speed commented out) | `Speed: 20.00 MHz (limit: 20.00 MHz)` | yes |
| capacity = `csd.capacity / 2048 / 1024` GB | 62,333,952 / 2048 / 1024 = 29.72 | yes; matches the screen |

**Conclusion.**

- The physical board runs the V2 SDMMC configuration.
- **V2 is PocketOS's working hardware configuration.** The V1 SPI design,
  with the card's clock shared with the panel on GPIO47, is dropped.
- A successful V2 mount is strong evidence, but not a wiring proof. The
  remaining electrical questions are below.

## 2. Panel TE and SDO wiring

- **TE (GPIO9).** The RM67162 holds its TE pin low while tearing-effect
  output is off, per its datasheets
  ([Rev 0.5](https://orientdisplay.com/wp-content/uploads/2022/08/RM67162.pdf),
  [Rev 0.0](https://ifan-display.com/wp-content/uploads/2023/08/RM67162-DataSheet_V0.0_20160516.pdf)).
  - The card's clock on GPIO9 ran at 20 MHz with the panel active, so
    nothing holds that line low.
  - TE is therefore most likely not connected to GPIO9 on V2, or only
    through a high series resistance.
- **SDO (GPIO8).** The card's data line worked while the panel ran, so the
  panel's SDO does not drive GPIO8 in normal operation.
- **Unresolved:** whether either panel pin is wired to those GPIOs at all.
  - Waveshare's Arduino examples (2024-11-01) still declare `TFT_TE 9` and
    `TFT_SDO 8`, probably copied from V1.
  - The definitive answer is a power-off continuity check between the panel
    FPC's TE and SDO contacts and the TF socket's CLK and DAT0 contacts, or
    a V2 schematic from Waveshare.
- **Rule kept in the plan:** TE is never enabled and the panel is never
  read; a debug guard asserts it.

## 3. Other findings from the same run

These were verified on the board, from the factory firmware's boot log:

- **PSRAM:**
  - `octal_psram: vendor id 0x0d (AP)`, generation 3, 64 Mbit (8 MB), 3 V;
  - timing tuned at 80 MHz; memory test OK.
  - Octal mode is now physically verified. It was datasheet-derived in
    Phase 4.1.
- **Flash:** `spi_flash: flash io: qio`.
  - The factory bootloader header is DIO, but the app switches the XMC flash
    to QIO at 80 MHz and runs that way.
  - PocketOS's QIO setting is therefore expected to work. DIO stays the
    fallback.
- **IMU:** `WhoAmI` = 0x05 at address **0x6B**, revision 0x7C.
  - The log's `slave=0x6a` is a label from Waveshare's probe loop; its read
    and write functions are hard-wired to 0x6b.
  - The factory firmware enables both IMU interrupt outputs
    (`Ctrl1` = 0x78). Download mode was still entered reliably while it ran,
    which supports GPIO46 not being held high at reset.
- **Console:** the factory firmware mirrors its console to USB-Serial-JTAG.
  Phase 4.1's "nothing on USB" was a capture-timing problem, now corrected
  in [RECOVERY.md](RECOVERY.md) and [HARDWARE.md](HARDWARE.md).
- **Flash unchanged:** `verify-flash` against the factory backup matched
  after the test. The factory firmware wrote nothing to flash, not even
  NVS, during these boots.

## 4. The 3.91 V ADC reading

**It must not be read as a battery voltage. No battery is connected.**

- What the factory demo shows is the GPIO1 divider measuring the charger's
  BAT node, which is open and has only its capacitor on it.
- A 4054-family charger with no cell typically floats or cycles near its
  4.2 V regulation, and an averaged ADC reading of such a node can land
  anywhere below that. That explanation is not verified.
- The value is recorded only as an observation. The battery ADC is
  calibrated in bring-up against a meter, and real battery readings exist
  only after the battery is approved and connected.

## 5. Battery safety (unchanged policy)

- **Policy:** about 300 mA preferred, 500 mA maximum, or the cell maker's
  lower limit ([PRODUCT_REQUIREMENTS.md](PRODUCT_REQUIREMENTS.md#battery-charging-policy-permanent-hardware-requirement)).
- **Resistor:** 3.3 kΩ ±1 % is the preferred PROG resistor, conditional on
  confirming the charger's identity, its formula, the existing resistor and
  the actual current. Thermal current limiting is never counted on.
- **Equipment:** the checklist for polarity, charger identity, PROG
  resistor, D1, charging current, termination and the USB power path is in
  [HARDWARE.md](HARDWARE.md#equipment-checklist-phase-42a).
- Every measurement and any soldering waits for separate approval. **The
  LP803040 stays disconnected.**

## 6. Board-support plan

[PHASE42-BOARD-SUPPORT-PLAN.md](PHASE42-BOARD-SUPPORT-PLAN.md), now
V2-specific:

- **Architecture:** the module-facing API, loader, symbol table and LVGL
  9.5.0 pin are preserved. The exported `aos_board_*` and `axp2101_*` names
  stay as stubs, so the **build compatibility identifier does not change**
  and no module needs rebuilding.
- **Pins:** a safe GPIO initialisation table runs before any driver. PSRAM
  and flash pins are forbidden; GPIO45 and 46 are never outputs.
- **Display:** RM67162 over QSPI with Waveshare's verified init, using the
  `esp_lcd_sh8601` driver as the factory program does, with a 2-pixel
  rounder. 40 MHz first. TE never enabled, the panel never read.
- **Touch and IMU:** FT3168 on 0x38 with INT on GPIO41; QMI8658C on 0x6B
  with INT1 for light-sleep wake. Neither can wake the chip from deep sleep,
  because their pins are not RTC GPIOs.
- **microSD:** SDMMC 1-bit on 9/42/8, 20 MHz first. The firmware never
  formats a card.
- **Battery:**
  - the voltage comes from the ADC on GPIO1 with eFuse calibration and a
    per-board factor;
  - the percentage comes from the inherited state-of-charge model;
  - provisional low-voltage steps are 3.50, 3.40 and 3.35 V, ending in deep
    sleep with BOOT as the only wake source;
  - there is no charge control, because there is none in hardware.
- **Missing hardware:** audio, the PMU, RTC and I/O expander are disabled,
  not deleted.
- **Names:** PocketOS names for the project, mDNS, softAP (with a
  per-device password instead of the fixed one), BLE, USB strings and the
  NVS namespace, the last one before the first flash.
- **Bring-up:** a separate minimal image with a 10-step checklist. The
  display and microSD coexistence stress tests run for 30 minutes under
  load, while loading modules, with Wi-Fi on, at increasing speeds, through
  mount cycles and under heat.

## 7. Remaining hardware uncertainties

- the electrical wiring of the panel's TE and SDO on V2;
- that touch works with the card mounted (not yet confirmed);
- the charger's identity ("2KAX"), the PROG resistor's real value and the
  real charge current;
- D1's identity and rating, and the power path's behaviour under load;
- the battery connector's polarity, which is printed but not measured;
- the LP803040's datasheet;
- the deep-sleep current, and the RTC drift without a 32 kHz crystal.

## 8. What needs the owner next

1. Review this report, the updated [HARDWARE.md](HARDWARE.md) and the plan.
2. Optionally confirm touch on the factory UI's Touch tab with the card
   inserted.
3. Approve, separately and when ready:
   - the power-off meter checks;
   - the start of the board layer (4.2c, code only, no flashing);
   - later, the first flash of the bring-up image.
4. Approve committing the Phase 4.2a documents. They are not committed.
