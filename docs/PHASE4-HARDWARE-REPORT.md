# Phase 4.1: hardware identification and factory backup

Phase 4.1 of the port of PocketOS to the **Waveshare
ESP32-S3-Touch-AMOLED-1.91-M** (SKU 28871). Branch `migration/esp-idf-6.1`,
starting from the approved checkpoint `7baee202`. Date: 2026-12-22.

> **Update (Phase 4.2a, 2026-12-22):** the board version is resolved as
> **V2** (SDMMC microSD on GPIO9/42/8), and the factory console was found on
> USB. See [PHASE42A-VERIFICATION-REPORT.md](PHASE42A-VERIFICATION-REPORT.md).
> This report keeps the Phase 4.1 record as it was approved.
>
> **Update (Phase 4.2c, 2026-12-22):** the first PocketOS code booted on the
> board: the bring-up image. The owner accepted the display, QIO flash,
> memory stability and heat; touch and the IMU are partial. See
> [PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md#13-first-flash-and-diagnostic-results-2026-12-22)
> and its touch investigation
> ([section 14](PHASE42C-FIRST-FLASH.md#14-touch-investigation-2026-12-22)).
>
> **Update (Phase 4.2d, 2026-12-22):** touchscreen validation on the revised
> diagnostic image: the idle read failure is a NACK unaffected by the I2C
> clock or the init registers; the existing driver is kept. See
> [section 15](PHASE42C-FIRST-FLASH.md#15-touchscreen-validation-phase-42d-2026-12-22).

**Approved by the owner on 2026-12-22.** The physical identification and the
verified factory backup are accepted. The owner keeps a second copy of the
backup on another physical device.

**What was not done:**

- Nothing was flashed, erased or burned.
- No eFuse or security setting was changed. The eFuses were only **read**.
- No firmware was installed. The board ran its own factory firmware
  throughout.
- The battery and microSD card stayed disconnected. No soldering and no
  electrical measurement were done.
- The ESP-IDF installation is unchanged. These documents were committed
  only after the owner's approval, without any factory image or device
  identifier.

## Results in brief

Evidence marks are those of [HARDWARE.md](HARDWARE.md#how-findings-are-marked).

| Item | Result | Evidence |
| --- | --- | --- |
| Board connected | yes: USB-C only, one CDC COM port, VID 0x303A / PID 0x1001 (native USB-Serial-JTAG) | **[board]** |
| Chip | ESP32-S3 (QFN56) **revision v0.2**, 240 MHz dual core, 40 MHz crystal | **[board]** |
| PSRAM | **8 MB** embedded, AP, 3.3 V | **[board]** (eFuse) |
| Flash | **16 MB XMC XM25QH128-family** (JEDEC 0x20 / 0x4018); the schematic says W25Q128 | **[board]** + **[owner]** marking |
| Security | secure boot **off**, flash encryption **off**, no keys, nothing protected, download mode and USB-JTAG **on** | **[board]** |
| Factory backup | **two 16,777,216-byte reads, byte-identical**, SHA-256 `ac6ad979…5e05cf`; the live flash verified against them | **[board]** |
| Factory firmware | Waveshare's factory demo (ESP-IDF 5.1.4, 2024-11-11), identical to the image Waveshare publishes, apart from per-board NVS | **[board]** + **[examples]** |
| Recovery | **ready**: procedure written with real values; restore proposed, not executed ([RECOVERY.md](RECOVERY.md)) | — |
| Board version (V1/V2) | not identified in Phase 4.1 (no marking). **Resolved in Phase 4.2a: V2** ([PHASE42A-VERIFICATION-REPORT.md](PHASE42A-VERIFICATION-REPORT.md)) | **[owner]** + **[examples]**, then **[board]** |
| Battery polarity | "+" left, "−" right (rear view, USB-C up), as printed; **not measured** | **[owner]** |
| Charger | a 4054-family linear charger, about **1 A** programmed per the schematic; IC marked "2KAX", **identity unconfirmed**; firmware cannot control it | **[schematic]** + **[owner]** |
| Battery charging policy | **recorded as a permanent requirement**: 300 mA preferred, 500 mA ceiling ([PRODUCT_REQUIREMENTS.md](PRODUCT_REQUIREMENTS.md#battery-charging-policy-permanent-hardware-requirement)); the board as built does not meet it | — |
| Display and microSD | coexist on V2 (separate SDMMC peripheral, factory demo uses both); share the panel clock on V1 | **[examples]** + **[schematic]** |
| IRAM "100 %" | a fixed 16 KB slice, full by design; internal code continues into the shared DIRAM; modules use none | static |
| C++ module SDK | plan written ([CPP_MODULE_SDK.md](CPP_MODULE_SDK.md)), not implemented | — |

## 1. Hardware identification

All board commands were read-only: esptool 5.7.0 `chip-id`, `flash-id`,
`get-security-info`, `read-flash` and `verify-flash`, plus espefuse 5.7.0
`summary`. Device identifiers (MAC, unique ID) are kept in the private backup
folder only.

| Item | Physically verified | From documents | Remaining uncertainty |
| --- | --- | --- | --- |
| Model | PCB "ESP32-S3-AMOLED-1.91", Waveshare; sticker "ESP32-S3 Touch-1.91"; both headers soldered **[owner]** | SKU 28871 = touch, pre-soldered headers | — |
| Board version | no V1/V2 marking **[owner]**; the factory firmware is built for V2 **[board]** + **[examples]** | the schematic is V1 (SPI SD) | resolved in Phase 4.2a: **V2** |
| SoC | ESP32-S3 (QFN56), package version 0 | ESP32-S3R8 | — |
| Chip revision | **v0.2** (wafer 0.2); eFuse block 1.4, ADC calibration V1 | not documented | — |
| PSRAM | 8 MB, AP, 3.3 V, embedded (eFuse `PSRAM_CAP`, `PSRAM_VENDOR`) | octal (R8 part) | the octal mode itself is datasheet-derived |
| Flash | JEDEC 0x20 / 0x4018, 16 MB detected; eFuse type quad; marking "XMC 25QH128" **[owner]** | W25Q128 | the exact XMC variant (A, C or D); all are 128 Mbit quad parts |
| Flash voltage | VDD_SPI forced to 3.3 V by eFuse | 3.3 V part | — |
| USB / serial | native USB-Serial-JTAG (CDC COM port); auto-reset into download mode works | no bridge chip | the factory console is UART0, mirrored to USB (found in Phase 4.2a) |
| Secure boot | disabled; keys empty; no revocations | — | — |
| Flash encryption | disabled (`SPI_BOOT_CRYPT_CNT` = 0) | — | — |
| Other eFuse protections | none: `RD_DIS`/`WR_DIS` 0, download mode unrestricted, JTAG enabled | — | — |
| Display | — | RM67162, 240 × 536, QSPI 6/47/18/7/48/5, RST 17 | panel ID read in Phase 4.2 |
| Touch | — | FT3168, I2C 0x38 on 40/39, INT 41 | I2C scan in Phase 4.2 |
| IMU | — | QMI8658C, I2C 0x6B, INT 45/46 | I2C scan in Phase 4.2 |
| Battery monitoring | — | GPIO1 ADC through 100 kΩ / 100 kΩ | calibration on the board |
| Charging | 5-pin IC marked "2KAX" near the connector **[owner]** | PL4054 (4054 family), PROG 1 kΩ | **IC identity, R1 value and real current unmeasured** |
| Power path | 3-pin part marked "M07P" **[owner]** | D1 1N4148 (USB → VSYS), Q1 APM2307 (battery → VSYS) | which part is "M07P"; D1's real rating |
| microSD | — | V2: SDMMC 9/42/8; V1: SPI 47/42/8/9 | depends on the version |
| Audio | — | none | — |
| Buttons, GPIOs | — | BOOT and RESET; free header GPIOs 2, 3, 4, 10–16, 21, 38 | header order from the silkscreen; the factory firmware toggles GPIO4 and GPIO13 |

### The factory firmware

- **Partition table:** `nvs` 0x9000 (24 KB), `phy_init` 0xF000 (4 KB),
  `factory` app 0x10000 (6 MB).
- **Bootloader:** DIO, 80 MHz, 16 MB header; validation hash valid.
- **App:** `example_qspi_with_ram` v1, built Nov 11 2024 with ESP-IDF
  v5.1.4; validation hash valid.
- **Used flash:** up to 0x2CCF70. Everything above is erased.
- **Matches Waveshare's published image.** It is identical byte for byte to
  `04_Firmware/ESP32-S3-AMOLED-1.91-Factory.bin` in Waveshare's repository
  (commit `e134d305`) in the bootloader, partition table, phy_init and
  application.
- **NVS** holds only Waveshare's public demo Wi-Fi station settings and this
  chip's RF calibration. There are no owner credentials in it.
- **The factory program's source** (`02_Example/ESP-IDF/07_FactoryProgram`):
  - SD in SDMMC 1-bit on 9/42/8 (V2), mounted at boot alongside the display;
  - IMU and battery-ADC readouts on screen;
  - a GPIO test that toggles GPIO4 and GPIO13 every 1.5 s.

## 2. Factory backup verification

| Check | Result |
| --- | --- |
| Read 1 (`factory_flash_original.bin`) | 16,777,216 bytes, 162.6 s |
| Read 2 (`factory_flash_verification.bin`), separate session after a hard reset | 16,777,216 bytes, 163.8 s |
| Size equals the detected flash | yes (16 MB) |
| SHA-256 | both `ac6ad979fe3745d106b67fa0bf64634df589bed2519bcc52460bb3b1175e05cf`; `Get-FileHash`, `certutil` and `sha256sum -c` agree |
| Byte-for-byte | `fc.exe /b`: no differences |
| Against the live chip | `verify-flash 0x0`: digest matched |
| Partition table offline | decodes cleanly with `gen_esp32part.py` |
| Image headers offline | bootloader and app hashes valid |
| Recoverable | yes: plaintext (no encryption), no secure boot, unrestricted download mode |

The backup folder is outside the repository; its path is in the internal
notes. It holds:

- both images;
- `SHA256SUMS.txt`, `hardware_identification.txt` and `backup_report.md`;
- every command's console output.

All of it is read-only. **Owner action:** copy the folder to a second medium.

## 3. Recovery readiness

**Ready.** [RECOVERY.md](RECOVERY.md) has:

- the tools and versions (esptool and espefuse 5.7.0);
- the verified bootloader entry, automatic over USB-Serial-JTAG, with
  BOOT + RESET as a fallback;
- the backup procedure as executed and its recorded results;
- the proposed restore (`write-flash` with `keep` flash settings, then
  `verify-flash`), **not executed**;
- the post-restore checks and the limits.

Waveshare's published factory image is a second source. It restores the
factory firmware, but not this board's NVS.

## 4. Peripheral mapping and battery

The board map is in [HARDWARE.md](HARDWARE.md), with every finding marked as
verified on the board, seen by the owner, from the schematic or examples, or
unverified.

**A correction from the earlier draft.** The draft had the SD versions
swapped. Waveshare's code defines **V2 = SDMMC 1-bit (CLK 9, CMD 42, D0 8)**,
the default in its examples and factory program, and **V1 = SPI (CLK 47,
MOSI 42, MISO 8, CS 9)**. The published schematic shows V1.

### Display and microSD coexistence

- **On V2,** the card has its own SDMMC peripheral, so there is no bus
  sharing with the display's SPI2. Waveshare's factory demo runs both.
  - **Open:** whether the panel's TE and SDO are still wired to GPIO9 and
    GPIO8 on V2. They are on the V1 schematic.
  - If they are, a panel output would face the SD clock or data line.
    PocketOS must keep TE off and never read from the panel.
  - D0's pull-up must be checked.
- **On V1,** the card's clock is the panel's QSPI clock (GPIO47), on a
  different SPI host, with different data lines.
  - One GPIO cannot carry two peripherals' outputs at once. Coexistence then
    needs run-time pin hand-over under one lock, or bit-banging.
  - The card's CS is the panel's TE output.
  - This is a real design and stress-test task.
- **Recommendation:** identify the version before writing any SD driver, and
  implement only that version's path.
  - The least invasive test needs owner approval: an expendable, empty card
    inserted while the factory firmware runs. That firmware formats a card
    it cannot mount.
  - If the demo shows the card's capacity, the board is V2.

### Battery charging

Investigated in detail in [HARDWARE.md](HARDWARE.md#battery-charging). In
short:

- **Charger:** "PL4054" in the schematic, with the 4054-family SOT-23-5
  pinout. No manufacturer datasheet exists under that name, and the board's
  IC marking "2KAX" is unidentified. It is treated as an unconfirmed
  4054-family part.
- **Programming resistor:** 1 kΩ in the schematic; not readable in the
  photographs.
- **Formula:** I = 1000 V / R_PROG (LTC4054 family; to be verified on this
  part). With 1 kΩ that is **about 1 A, which exceeds the policy**. Thermal
  regulation in the small package probably folds it back, but not to a
  controlled value.
- **For the policy:**

  | Target | Resistor | Nominal | Worst case (±1 % R, ±10 % IC) |
  | --- | --- | ---: | ---: |
  | preferred | **3.3 kΩ** | 303 mA | 270–337 mA |
  | ceiling | **2.4 kΩ**, the lowest that stays at or below 500 mA | 417 mA | up to 463 mA |

  2.0 kΩ and 2.2 kΩ can exceed 500 mA at tolerance.
- **Firmware cannot control charging.** There is no enable or thermistor pin,
  PROG is not connected to the ESP32, and CHRG drives an LED only. A
  **hardware change** (R1) is necessary to meet the policy. Cell temperature
  monitoring is not feasible as built.
- **Power path:**
  - With USB present, Q1 (P-MOSFET) disconnects the cell from the load, and
    the system runs from USB through D1. This basic load sharing lets
    charge termination (C/10) work while the device runs.
  - The caveat is D1, a 1N4148 in the schematic, which is a small-signal
    diode. At high system current it can sag VSYS below the cell voltage,
    and the cell then shares the load and may never terminate.
  - Its real part is unconfirmed.
- **Polarity:** printed "+" left and "−" right (rear view, USB-C up),
  **not yet measured**.
- **Protection:** the cell must have its own protection circuit. The board
  has none beyond the charger's 4.2 V regulation.
- **Measurements:** safe procedures, with the equipment needed, are in
  [HARDWARE.md](HARDWARE.md#safe-measurement-procedures-proposed-not-authorized-yet).
  - Polarity and R1 are checked with a meter, with the power off.
  - The as-built current is measured into an electronic load in CV mode, or
    a large protected cell, so the LP803040 is never charged at 1 A.
  - None is authorized yet.

**Battery verdict: do not connect.** First:

1. get the cell's datasheet;
2. confirm the polarity with a meter;
3. bring the charge current within the policy (an approved R1 change) and
   measure it.

## 5. Differences from AmoledOS

The full table is in
[HARDWARE.md](HARDWARE.md#comparison-with-the-inherited-amoledos-board).

| | Result |
| --- | --- |
| **Same** | ESP32-S3 with 8 MB PSRAM and 16 MB flash (now verified on the board), native USB, QMI8658 (different wiring) |
| **Different** | display controller, resolution, aspect and pins; touch pins; the microSD bus and pins; battery measurement; the flash vendor (XMC) |
| **Missing** | AXP2101 PMU (charge state, power key, power off, rails), PCF85063A RTC, TCA9554 expander, ES8311 audio with speaker and microphone |

**Wrong inherited assumptions**, which are why the current firmware must not be
flashed here, even as a test:

- The 1.8" BSP drives panel pins with the wrong roles.
- `bsp_audio_init()` at boot makes GPIO45 and GPIO46 outputs, which on this
  board are the IMU's interrupt outputs. It also uses GPIO8 and GPIO9, the
  card's lines (and the panel's, on V1).
- SDMMC on GPIO1–3 drives into the battery divider.
- The board-revision probe would report "v1" of the 1.8" board.

## 6. IRAM investigation

From the current build: `build/amoledos.map`, the generated
`build/esp-idf/esp_system/ld/memory.ld`, `sdkconfig`, and `esp_idf_size` run
on the map.

### What "IRAM 100 %" is

| Region (linker) | Address range | Size | Use in this build |
| --- | --- | --- | --- |
| Instruction cache | 0x40370000–0x40374000 | 16 KB | `CONFIG_ESP32S3_INSTRUCTION_CACHE_16KB` |
| **"IRAM"** in `idf.py size` | 0x40374000–0x40378000 | **16,384 B** | the rest of SRAM0: instruction bus only. `.iram0.text` 15,356 + `.iram0.vectors` 1,028 = **100 %** |
| "DIRAM" in `idf.py size` (SRAM1) | 0x3FC88000–0x3FCDB700 data alias, 0x40378000–0x403CB700 instruction alias | 341,760 B | `.iram0.text` overflow 89,427; `.dram0.data` 39,572; `.dram0.bss` 14,696; **used 143,695 (42.05 %), 198,065 left** |

- The linker region `iram0_0_seg` starts at 0x40374000 and runs to
  0x403CB700, 358,144 B in all. It covers both the IRAM-only 16 KB and the
  instruction alias of SRAM1.
- `esp_idf_size` reports the IRAM-only 16 KB slice separately. The slice
  fills first, and the rest of the internal code continues into SRAM1, so
  the slice shows "100 %" in every build of this firmware. That includes
  AmoledOS builds ([RAM-AUDIT.md](RAM-AUDIT.md) has it at 100 % in v0.3.3).
- **It is not a limit that has been reached.** The real constraint is the
  shared SRAM1 pool:
  - internal code takes 89 KB of it;
  - static data takes 54 KB;
  - the remaining 198 KB at link time becomes the internal heap at boot,
    shared by data, DMA buffers and any executable allocation.
- Total code in internal RAM: 105,811 B (15,356 + 1,028 + 89,427).

### Largest consumers of internal code

Per library, IRAM-only slice plus SRAM1 code:

| Library | Bytes | Why it is in internal RAM |
| --- | ---: | --- |
| `libtinyh264.a` (esp_h264 decoder) | 17,831 | `CONFIG_ESP_H264_DECODER_IRAM=y`; `managed_components/espressif__esp_h264/linker.lf` places the decoder's hot paths `noflash` for video speed |
| `libesp_hw_support.a` | 13,381 | clock, sleep and interrupt code that must run while the flash cache is off |
| `libspi_flash.a` | 11,425 | `CONFIG_SPI_FLASH_PLACE_FUNCTIONS_IN_IRAM`: flash writes run with the cache off |
| `libesp_new_jpeg.a` | 6,313 | the JPEG decoder's placement |
| `libfreertos.a` | 6,092 | scheduler and ISR paths |
| `libheap.a` | 5,821 | allocator, callable from ISRs |
| `libphy.a` | 5,122 | Wi-Fi/BT PHY |
| `libesp_hal_mspi.a` | 5,085 | flash/PSRAM controller code with the cache off |
| `libesp_system.a` | 3,982 | panic, startup, vectors |
| `libesp_driver_i2c.a` | 2,861 | I2C ISR |

All of it is either required while the flash cache is disabled (flash, PSRAM,
interrupts, sleep) or a deliberate performance choice (H.264, JPEG). None of
it was moved, as instructed.

### Executable memory for dynamically loaded modules

- Module code does **not** use IRAM.
  - With `CONFIG_ELF_LOADER_TEXT_PSRAM_MMU=y`, the loader allocates each
    module's `.text` in PSRAM and maps it into free 64 KB pages of the
    instruction bus (`components/elf_loader/src/soc/esp_elf_esp32s3.c`,
    `esp_mmu_map`).
  - Module data, read-only data and BSS go to PSRAM as well.
- The limits for module code are therefore:
  - the free PSRAM, out of 8 MB;
  - the free instruction-bus MMU pages, shared with the firmware's own
    2.6 MB of flash `.text`;
  - the 16 KB instruction cache, which all PSRAM and flash code shares.
- The number of free pages has not been measured. The loader logs the pages
  each module takes (`mmu_num`), so Phase 4.2 can record it.

### Limits for the hardware port and for C++

- **The port** removes the AXP2101, PCF85063, TCA9554 and ES8311 drivers.
  It adds the RM67162 panel I/O, the SD driver (SDMMC on V2, SPI on V1) and
  an ADC reading. The new code is small; most of it runs from flash, and what must be in
  internal RAM shares the same SRAM1 pool. The net effect has to be measured
  after the port, not estimated here.
- **Display DMA.** Panel transfers need DMA-capable buffers. Internal RAM is
  the scarce resource: `CONFIG_SPIRAM_MALLOC_RESERVE_INTERNAL=16384` keeps
  16 KB for DMA and internal-only requests. The new panel's buffer strategy
  must be sized against the run-time free internal heap measured on the
  board.
- **C++ modules** add no IRAM. Their cost is PSRAM and instruction-cache
  pressure ([CPP_MODULE_SDK.md](CPP_MODULE_SDK.md), section 11).

### Recommendations

1. Stop treating "IRAM 100 %" as a problem metric. Track instead:
   - DIRAM used at link time;
   - on the board, the free internal heap, its largest free block and the
     free DMA-capable heap, logged at boot and after loading the heaviest
     modules.
2. Measure those on the 1.91-M in Phase 4.2, before tuning anything.
3. Whether the H.264 decoder keeps its 17.8 KB of internal RAM is a product
   decision about video playback, not an optimisation to make in passing.
4. Keep the cache-off code (flash, PSRAM, interrupts, sleep) where it is.

## 7. C++ SDK implementation plan

The full plan is [CPP_MODULE_SDK.md](CPP_MODULE_SDK.md). In short:

- **Baseline:** C++ without exceptions or RTTI.
- **Build:** `.cpp` sources compiled with the module flags plus a new
  `AOS_MODULE_CXX_FLAGS`, and `extern "C"` entry points.
- **Runtime:** a small exported C++ runtime: `operator new` and `delete`,
  which the firmware already links but does not export, `__cxa_pure_virtual`
  and `__cxa_guard_*`.
- **Static constructors** are refused at first, then supported by loading
  and running `.init_array` and `.fini_array`.
  - Today's loader copies sections by name. It would silently drop
    `.init_array`, so the refusal must come first.
- **Identifier:** one contract change, with a new identifier and a full
  module rebuild.
- **Tests:** a test module `cxx_basic`, and hardware acceptance tests.

## 8. Remaining risks and uncertainties

| Risk | Note |
| --- | --- |
| Board version unknown | **resolved in Phase 4.2a: V2** (SDMMC on 9/42/8) |
| V2 wiring of panel TE/SDO unknown | if still on GPIO9/8, a panel output faces the SD clock and data; keep TE off and no panel reads |
| Charge current about 1 A as built (unmeasured) | exceeds the 500 mA policy ceiling; needs an approved R1 change and a measurement before any cell is connected |
| Charger identity unconfirmed | "PL4054" has no datasheet; the "2KAX" IC is unidentified; the 1000 V / R formula is assumed from the family |
| D1 rating | a 1N4148 (schematic) may be undersized for the system current from USB; VSYS sag can defeat charge termination; measure in Phase 4.2 |
| Battery polarity | printed on the board, not yet measured; MX1.25 leads vary |
| No cell temperature sensing | not feasible as built; relies on low current, the cell's protection and the enclosure design |
| No PMU or power switch | the board cannot switch itself off; deep-sleep draw unknown; the firmware must cut off at low voltage |
| No audio | 17 apps and 4 watchfaces import the speaker, 6 modules the microphone, and 53 apps the beeper |
| Inherited firmware unsafe on this board | GPIO45/46 and 8/9 contention; it must not be flashed here |
| Header GPIO4/13 | toggled by the factory firmware; nothing may be connected to them while it runs |
| Single copy of the backup | until the owner copies the backup folder to a second medium |
| Everything from Phase 3.5 | no hardware validation; no firmware authenticity; atomics untested under load ([PROJECT_STATUS.md](PROJECT_STATUS.md)) |

## 9. Recommended Phase 4.2 work

Detailed in [PHASE42-BOARD-SUPPORT-PLAN.md](PHASE42-BOARD-SUPPORT-PLAN.md) (Phase 4.2a).
Each step that touches the board needs its own approval.

1. **Close the open hardware questions, without flashing:**
   - Identify the board version. **Done in Phase 4.2a: V2.**
   - Run the meter checks with the power off: polarity, the charger pinout,
     R1's value, D1's identity.
   - Get the LP803040's datasheet.
   - Copy the backup folder to a second medium.
2. **Owner decisions:**
   - portrait or landscape;
   - a battery-lead switch or a `3V3_EN` switch for the enclosure;
   - approval of the R1 change (3.3 kΩ preferred, 2.4 kΩ at most) and of
     who solders it;
   - the measurement set-up: an electronic load in CV mode, or a larger
     protected cell.
3. **A PocketOS board layer for the 1.91-M** that replaces the 1.8" BSP
   dependency:
   - RM67162 panel with TE off and no panel reads;
   - FT3168 touch;
   - QMI8658 with INT1 for wake-up and INT2 unused or open-drain;
   - battery ADC on GPIO1 with eFuse calibration and a low-voltage
     shutdown;
   - the SD driver for the identified version only;
   - no audio, PMU or RTC, degraded quietly.

   It must build statically and pass the module matrix. The identifier
   changes only if the exported symbols change.
4. **A minimal bring-up image,** after explicit approval to flash. The
   factory backup is verified, and restoring it is documented.
   - Check the display, touch, I2C scan (0x38, 0x6B), battery ADC and
     boot without a card.
   - Mount the card with the display running, with a long read/write
     stress test.
   - Log the free internal heap and DMA heap.
5. **Then the full firmware on the board:**
   - module loading through the identifier gate;
   - DOOM, Game Boy and NES under load, for the atomics change;
   - the SPI bus-lock fix, if V1 shares the bus;
   - internal-heap measurements (section 6).
6. **Battery, only after steps 1–2 and the approved resistor change:**
   - the measurement procedure C in HARDWARE.md;
   - then one supervised full charge of the LP803040, with temperature
     logging, outside the enclosure first and then inside it.
7. **C++ SDK** ([CPP_MODULE_SDK.md](CPP_MODULE_SDK.md)): after the board can
   load modules, or in parallel as a static-only change, landed as one
   contract change.
