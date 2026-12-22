# Hardware

PocketOS targets the **Waveshare ESP32-S3-Touch-AMOLED-1.91-M** (SKU 28871:
the touch version with pre-soldered pin headers). This page maps that board.
It compares the map with the board AmoledOS was written for, the Waveshare
ESP32-S3-Touch-AMOLED-1.8, whose description is kept below as the
[inherited board](#inherited-board-waveshare-esp32-s3-touch-amoled-18-historical).

**Status (Phase 4.1, 2026-12-22).** The owner's board was connected by USB
only, with no battery or microSD card, and identified with read-only
commands:

- The chip, PSRAM, flash and security state are **verified on the board**.
- The full 16 MB flash is backed up and verified ([RECOVERY.md](RECOVERY.md)).
- The owner inspected the PCB markings from photographs.
- Nothing has been flashed, erased or burned.
- **Phase 4.2a (2026-12-22):** the factory firmware's microSD test passed.
  - Its USB console shows SDMMC 1-bit on GPIO9/42/8, which agrees with
    Waveshare's V2 code. **V2 is the working hardware configuration**
    (see [microSD](#microsd)).
  - The same run verified on the board: the octal PSRAM, QIO flash access,
    the IMU at 0x6B, and the display and card working together.
- Still from documents only: the panel controller's identity, the touch
  controller's address, and all of the power and charging circuit. The
  electrical wiring of the panel's TE and SDO pins on V2 is also still
  unknown.
- **Phase 4.2b (2026-12-22):** the board layer below is implemented in
  `components/aos_board` and builds offline. It has **not** run on the
  board. Its final GPIO ownership table, and what is still unconfirmed, are
  in [PHASE42B-IMPLEMENTATION-REPORT.md](PHASE42B-IMPLEMENTATION-REPORT.md#3-gpio-ownership).

## How findings are marked

| Mark | Meaning |
| --- | --- |
| **[board]** | read from the physical board with read-only tools (esptool, espefuse, the flash image) |
| **[owner]** | seen by the owner on the PCB (markings, silkscreen), not yet measured |
| **[schematic]** | from Waveshare's published schematic, which shows one board version |
| **[examples]** | from Waveshare's example code or factory program source |
| **[unverified]** | an inference or a datasheet-family assumption; must be checked |

## Sources

| Source | What it gave | Where |
| --- | --- | --- |
| Schematic | every net below unless marked otherwise | <https://files.waveshare.com/wiki/ESP32-S3-AMOLED-1.91/ESP32-S3-AMOLED-1.91.pdf> (one page; downloaded 2026-12-22, 122,794 bytes) |
| Documentation | SKU table, specifications, QSPI pin table | <https://docs.waveshare.com/ESP32-S3-AMOLED-1.91>, <https://docs.waveshare.com/ESP32-S3-AMOLED-1.91/Resources-And-Documents> |
| Example code and factory program | pins as used in practice, I2C addresses, panel init, SD board versions, the factory image | <https://github.com/waveshareteam/ESP32-S3-AMOLED-1.91> (commit `e134d305`, 2026-11-17): `02_Example/ESP-IDF/*` (including `07_FactoryProgram`), `02_Example/Arduino/04_SD_Card/sd_card_bsp.cpp`, `04_Firmware/ESP32-S3-AMOLED-1.91-Factory.bin`; the "Arduino Playablity" examples' `pins_config.h` (<https://files.waveshare.com/wiki/ESP32-S3-AMOLED-1.91/ESP32-S3-AMOLED-1.91-Arduino_Playablity.zip>) |
| Datasheets | display controller, IMU, SoC, 4054-family charger | RM67162 <https://files.waveshare.com/wiki/common/RM67162.pdf>; QMI8658 <https://files.waveshare.com/wiki/common/QMI8658C_datasheet_rev_0.9.pdf>; ESP32-S3 <https://documentation.espressif.com/esp32-s3_datasheet_en.pdf>; LTC4054 (the family's reference part) <https://www.analog.com/media/en/technical-documentation/data-sheets/405442xf.pdf> |
| The board itself | chip, PSRAM, flash, eFuses, factory image | esptool / espefuse 5.7.0, read-only; records kept privately outside the repository |

## The board at a glance

| Block | Part | Interface | Evidence and notes |
| --- | --- | --- | --- |
| PCB | "ESP32-S3-AMOLED-1.91", Waveshare; sticker "ESP32-S3 Touch-1.91"; both headers soldered | — | **[owner]**; no version marking |
| SoC | ESP32-S3 (QFN56), **revision v0.2**, dual core 240 MHz, 40 MHz crystal | — | **[board]**; the schematic names the ESP32-S3R8; no 32.768 kHz crystal **[schematic]** |
| PSRAM | **8 MB**, embedded, AP Memory generation 3, 3 V | **octal**, 80 MHz | **[board]**: eFuse 8 MB / AP_3v3, and the factory firmware's boot log (`octal_psram: vendor id 0x0d (AP)`, `64 Mbit`, `Speed: 80MHz`, memory test OK) |
| Flash | **XMC XM25QH128-family, 16 MB** (JEDEC 0x20 / 0x4018) | quad SPI; eFuse FLASH_TYPE quad; 3.3 V | **[board]** + marking "XMC 25QH128" **[owner]**. The schematic shows a W25Q128: a second-source part |
| Security | secure boot **off**, flash encryption **off**, no keys, no protected eFuses, download mode and USB-JTAG **on** | — | **[board]** (`get-security-info`, `espefuse summary`) |
| VDD_SPI | **3.3 V forced by eFuse** | — | **[board]**: GPIO45's strapping does not select the flash voltage on this board |
| Display | 1.91" AMOLED, **240 × 536** native (portrait), controller **RM67162** | QSPI | **[schematic]** **[examples]**; panel supply from a TPS65137 (U4), enabled by the panel itself (`OL_EN`); brightness is a panel command, no backlight |
| Touch | **FT3168** on the panel's FPC | I2C, address 0x38 | **[schematic]** **[examples]**; 5 points per the documentation |
| IMU | **QMI8658C** (U5) | I2C, address **0x6B** | **[board]**: `WhoAmI` 0x05 read at 0x6B by the factory firmware (revision 0x7C); two interrupt lines to the ESP32 **[schematic]** |
| microSD | TF socket (TF1) | **SDMMC 1-bit**: CLK 9, CMD 42, D0 8 (V2) | **[board]**: a 32 GB card mounted by the factory firmware with the display running; see [microSD](#microsd) |
| USB | USB-C straight to the ESP32-S3's **native USB** (GPIO19/20) | USB-Serial-JTAG | **[board]**: enumerates as VID 0x303A / PID 0x1001 ("USB JTAG/serial debug unit" + a CDC COM port); no bridge chip; device only (5.1 kΩ CC pull-downs) **[schematic]** |
| Power | 5 V → diode D1 → VSYS → LDO U1 → 3.3 V; battery → P-MOSFET Q1 (APM2307) → VSYS | — | **[schematic]**; no PMU, no power switch, no power key |
| Charger | **PL4054** in the schematic (a 4054-family linear charger); PROG resistor R1 **1 kΩ** in the schematic | none to the MCU | **[schematic]**; the 5-pin IC by the connector is marked "2KAX" **[owner]**, identity **unconfirmed**; see [Battery charging](#battery-charging) |
| Battery sense | 100 kΩ / 100 kΩ divider → **GPIO1** (ADC1 channel 0) | ADC | **[schematic]**; the factory program reads ADC1_CH0 at 12 dB **[examples]** |
| Battery connector | BAT1, 2-pin (MX1.25 per the product page) | — | **"+" on the left, "−" on the right**, seen from the rear with USB-C facing up **[owner]**; to be confirmed with a meter before any connection |
| RTC | none external | — | **[schematic]**; only the ESP32-S3's internal RTC |
| Audio | **none** | — | **[schematic]**: no codec, speaker, microphone, buzzer or I2S device |
| Buttons | BOOT (GPIO0), RESET (EN) | — | **[schematic]** |
| Expansion | two 20-pin headers (Pico-style); they also carry VBUS, VSYS and `3V3_EN` | — | **[schematic]**; the pin order must be read from the silkscreen before wiring |
| Antenna | on-board; IPEX footprint selected by 0 Ω resistors | — | **[schematic]** |

## Pin map

From the schematic and examples unless marked. "V1" and "V2" are Waveshare's
board versions; the schematic shows V1, and this board is V2 (see [microSD](#microsd)).

| GPIO | Function on this board | Shared with | Source |
| --- | --- | --- | --- |
| 0 | BOOT button (strapping) | header | schematic |
| 1 | `BAT_ADC` (battery ÷ 2) | header | schematic; ADC example and factory program (`ADC_CHANNEL_0`, 12 dB) |
| 2, 3 | free (header). GPIO3 is a strapping pin (JTAG source) | — | schematic |
| 4, 13 | free (header). **Waveshare's factory firmware toggles both as outputs every 1.5 s** (its GPIO test) | — | schematic; factory program `user_bsp.c` |
| 5 | AMOLED QSPI D3 (`DB1`) | — | schematic, docs, LVGL example |
| 6 | AMOLED QSPI CS | — | schematic, docs, LVGL example |
| 7 | AMOLED QSPI D1 (`DCX_RS`) | — | schematic, docs, LVGL example |
| 8 | **SD `D0` (SDMMC, V2)**; was SD `MISO` on V1 | AMOLED `SDO` on V1; on V2 not driving in normal use (functional evidence), wiring unknown | **[board]** SD test; schematic (V1), factory program |
| 9 | **SD `CLK` (SDMMC, V2)**; was SD `CS` on V1 | AMOLED `TE` on V1; on V2 not holding the line (functional evidence), wiring unknown | **[board]** SD test; schematic (V1), factory program |
| 10–12, 14–16 | free (header) | — | schematic |
| 17 | AMOLED reset **and** touch reset (through R13, 0 Ω) | header | schematic; LVGL example `LCD_RST 17` |
| 18 | AMOLED QSPI D0 (`RD_SDI`) | — | schematic, docs, LVGL example |
| 19, 20 | USB D− / D+ | header | schematic; **[board]** native USB works |
| 21 | free (header) | — | schematic |
| 26 | **not usable**: the in-package PSRAM's chip select on the S3R8, although the schematic routes it to the header | header | ESP32-S3 datasheet |
| 33–37 | **not usable**: the octal PSRAM's data and strobe lines on the S3R8, although the schematic routes them to the header | header | ESP32-S3 datasheet; eFuse `PIN_POWER_SELECTION` = VDD_SPI **[board]** |
| 38 | free (header) | — | schematic |
| 39 | I2C SCL: touch and IMU | header | schematic; examples (`SCL 39`) |
| 40 | I2C SDA: touch and IMU | header | schematic; examples (`SDA 40`) |
| 41 | touch interrupt (`TP_INT`) | — | schematic; `pins_config.h` (`TP_INT 41`) |
| 42 | **SD `CMD` (SDMMC, V2)**; was SD `MOSI` on V1; 10 kΩ pull-up (R14) | — | **[board]** SD test; schematic, factory program |
| 43, 44 | UART0 TX / RX (the primary console of the factory firmware) | header | schematic; the factory firmware **also** mirrors its console to USB-Serial-JTAG **[board]** |
| 45 | IMU `INT1`. Strapping pin for VDD_SPI, but **ignored here**: VDD_SPI is forced to 3.3 V by eFuse | — | schematic; **[board]** eFuse |
| 46 | IMU `INT2` (**strapping pin**: must not be high while BOOT is held for download mode; also ROM log control) | — | schematic; download mode worked on the board **[board]** |
| 47 | AMOLED QSPI clock (`WRX_SCL`). It was also the SD `CLK` on V1, which does not apply to this board | — | schematic, docs, LVGL example, SD example |
| 48 | AMOLED QSPI D2 (`DB0`) | — | schematic, docs, LVGL example |

The flash uses the dedicated SPI pins (GPIO27–32), which are not available.
No external wiring is planned. The exact header order must be read from the
silkscreen before anything is wired to it. While the factory firmware runs,
nothing may be connected to GPIO4 or GPIO13.

## Display

- **RM67162**, 240 × 536 native (portrait). Waveshare's examples rotate it to
  landscape (536 × 240, `MADCTL 0xF0`) and use RGB565 (`COLMOD 0x55`).
  Brightness is command `0x51`, as on the inherited panel.
- QSPI on SPI2: CS 6, clock 47, D0 18, D1 7, D2 48, D3 5, reset 17. The
  "Playablity" examples clock it at 75 MHz, and the factory program uses
  Espressif's SH8601 driver component with an RM67162 init table.
- On the schematic (V1) the panel's tearing-effect output (`TE`) goes to
  GPIO9, and its `SDO` to GPIO8. Waveshare's init leaves TE off (`0x35`
  commented out), and nothing reads the panel back. **PocketOS must not turn
  TE on or read from the panel** until the V2 wiring of those two pins is
  known (see [microSD](#microsd)).
- AMOLED supplies (ELVDD/ELVSS) come from a TPS65137 enabled by the panel
  (`OL_EN`), not by a GPIO.

**Adaptation needed:**

- A panel driver for the RM67162 (the inherited code drives a CO5300 or an
  SH8601 through the 1.8" BSP).
- 240 × 536 instead of 368 × 448: a different aspect ratio and 21 % fewer
  pixels. Every layout needs work ([APP_INVENTORY.md](APP_INVENTORY.md)).
- A choice between portrait and landscape for the handheld. That is a product
  decision.
- Measure on the board whether the whole panel is touchable. The 1.8" panel
  is not; see below.

## Touch

- FT3168 on I2C (SDA 40, SCL 39), address **0x38**, interrupt GPIO41, reset
  shared with the panel's (GPIO17).
- The inherited `aos_board.c` identifies its board revision by probing 0x15
  and 0x38. On this board it would find 0x38 and wrongly conclude "v1,
  SH8601 + FT3168". Its revision detection must not be used here.
- Because the touch reset is the panel reset, resetting one resets both.
- **On the board (Phase 4.2c, 2026-12-22):**
  - The touch covers the whole panel: x 0–239 and y 0–535, from registers
    0x03–0x06, in the panel's own portrait orientation.
  - While idle, the controller fails a read of register 0x02 about every
    3.43 s. By ESP-IDF's code this is a NACK. It never happens while a
    finger is on the glass.
  - No missed press is confirmed: the seven inputs recorded so far were
    all detected. (An earlier note that short taps go unreported came
    from miscounted tests and is withdrawn.)
  - Waveshare's factory code writes only 0x00 = 0 at init. The
    `esp_lcd_touch_ft5x06` driver also writes nine FT5x06 tuning registers
    (0x80–0x89). Whether the FT3168 gives those registers the same
    meanings is undocumented.
  - **Phase 4.2d:**
    - The failure is `ESP_ERR_INVALID_RESPONSE` (0x108), observed.
    - It is the same at 300 and 400 kHz and with either init.
    - Its timing follows the host's polling.
    - A single retry succeeds.
  - **Registers** (read-only):
    - 0x80–0x89 = 3C 3C 10 3C 0A 14 01 02 0C 28;
    - 0xA4 = 01 (trigger mode);
    - 0x86 = 01 (on the FT5x06 family: monitor mode when idle).
  - **INT (GPIO41):** it pulses about twice per 30 ms report during
    contact and stays high when idle.
  - **Reset:** whether GPIO17 resets the touch controller is not
    established.
  - **Corners:** the crosses 1 mm from the edge of the glass are
    detected unreliably (0 to 5 of 5 per run).
  - Details:
    [PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md#14-touch-investigation-2026-12-22)
    and [section 15](PHASE42C-FIRST-FLASH.md#15-touchscreen-validation-phase-42d-2026-12-22).

## IMU

- QMI8658C on the same I2C bus, at address **0x6B**, verified on the board.
  `INT1` goes to GPIO45 and `INT2` to GPIO46.
  - The factory firmware read `WhoAmI` = 0x05 and revision 0x7C there.
  - Its log line `slave=0x6a` is misleading: Waveshare's driver labels the
    first candidate address, but every transfer goes to 0x6b.
- The factory firmware **enables both IMU interrupt outputs**
  (`Ctrl1` = 0x78). ROM download mode was still entered reliably every time
  with it running **[board]**. That is evidence that the IMU does not hold
  GPIO46 high at reset, although it does not prove it.
- **GPIO45:** its strapping function (flash voltage) is overridden on this
  board. The eFuses force VDD_SPI to 3.3 V **[board]**, so the IMU cannot
  change the flash voltage at reset.
- **GPIO46:** still matters for entering download mode (BOOT held). The IMU
  should keep `INT2` inactive or high-impedance after reset (its power-on
  default). PocketOS should use `INT1` for wake-up and leave `INT2` unused or
  configured open-drain, active-low only, after boot.
- The inherited firmware routes the IMU interrupt through an I/O expander.
  Here it is direct, so wake-on-motion may become possible. That is untested.

## microSD

### Two board versions

Waveshare's SD example (`sd_card_bsp.cpp`) and its factory program select the
wiring with `#define VersionControl_V2`:

| Version | Bus | CLK | CMD / MOSI | D0 / MISO | CS | Where it is documented |
| --- | --- | --- | --- | --- | --- | --- |
| **V2** (`VersionControl_V2` defined: the default in both sources) | **SDMMC, 1-bit** | **9** | 42 | 8 | — | example and factory program code only; **no V2 schematic is published** |
| **V1** (the `#else` branch) | **SPI** (`SPI3_HOST`) | **47** (the panel clock) | 42 | 8 | 9 | the code's `#else` branch **and the published schematic**, whose TF socket nets are `SD_CS`, `SD_MOSI`, `SD_MISO` |

An earlier draft of this page had V1 and V2 swapped. The table above follows
the code, and the published schematic matches V1.

### This board's version: V2 (working configuration)

**Evidence:**

1. **No marking.** The PCB has no V1/V2/V1.0/V2.0 marking **[owner]**.
2. **Factory firmware.** It is Waveshare's published factory image for this
   board, byte-identical **[board]**, and it is built with
   `VersionControl_V2`: SDMMC 1-bit on CLK 9, CMD 42, D0 8 **[examples]**.
3. **The card test (Phase 4.2a, 2026-12-22).**
   - **Set-up:** the owner inserted a nominally 32 GB card, expendable and
     empty, with USB unplugged, then booted the unmodified factory firmware.
   - **On the screen [owner]:**
     - the "Argument" tab showed Flash 16M, PSRAM 8M, **SD_Card 29.72 G**,
       temperature 30.15 °C, ADC_Voltage 3.91 V, QMI8658C readings, display
       33 FPS, CPU 7 %;
     - the display kept working with the card mounted.
   - **Touch:** it was **not specifically re-checked** in the report. The
     factory UI's touch tab is the place to confirm it.
4. **USB console of the same firmware [board].** I captured it with a
   read-only listener after an esptool hard reset, with no flash write:

   ```
   gpio: GPIO[9]|  ... Pullup: 1 ...
   gpio: GPIO[42]| ... Pullup: 1 ...
   gpio: GPIO[8]|  ... Pullup: 1 ...
   Name: SE32G
   Type: SDHC/SDXC
   Speed: 20.00 MHz (limit: 20.00 MHz)
   Size: 30436MB
   CSD: ver=2, sector_size=512, capacity=62333952 read_bl_len=9
   SSR: bus_width=1
   ```

   - This is the SDMMC host, 1-bit, on exactly the V2 pins of the factory
     code, running at 20 MHz.
   - 62,333,952 sectors of 512 B is 31.9 GB, or 29.72 GiB, which matches
     the screen.
   - The flash was verified unchanged against the factory backup after the
     test (`verify-flash`: digest matched).

**Conclusion.**

- The console and the factory code agree, so **V2 SDMMC 1-bit on
  GPIO9/42/8 is PocketOS's working hardware configuration.**
- The V1 SPI path (sharing GPIO47) is not pursued.
- What is **not** proven is the electrical wiring of the panel's `TE` and
  `SDO` pins on V2 (below).

**The card on hand:** nominally 32 GB (SDHC/SDXC, 29.72 GiB usable as
reported). That exceeds the PocketOS minimum of 8 GB.

**Not to be misread:** the 3.91 V "ADC_Voltage" was measured with **no
battery connected**. It is the divider on GPIO1 reading the charger's output
node, which is open, with nothing but its capacitor. A 4054-family charger
with no cell typically cycles or floats near its regulation voltage, but that
explanation is unverified. **It is not a battery voltage.**

### Display and microSD coexistence

The display and the card must work together. The constraints differ by
version:

**V2 (SDMMC on 9/42/8):**

- The card has its own peripheral (SDMMC), separate from the display's SPI2.
  There is no bus sharing and no lock between them, and both can run at
  once. The factory program does exactly that.
- **Open question:** whether the panel's `TE` and `SDO` pins are still wired
  to GPIO9 and GPIO8 on V2. The published schematic is V1 only, and
  Waveshare's Arduino examples, dated 2024-11-01, still define
  `TFT_TE 9` and `TFT_SDO 8` (`pins_config.h`). Those may simply be copied
  from V1.
  - **TE.** The RM67162 datasheets say the TE pin is **held low** while
    tearing-effect output is off, the panel's default
    ([Rev 0.5](https://orientdisplay.com/wp-content/uploads/2022/08/RM67162.pdf),
    [Rev 0.0](https://ifan-display.com/wp-content/uploads/2023/08/RM67162-DataSheet_V0.0_20160516.pdf)).
    - If TE were still wired to GPIO9 on V2, the panel would pin the SD
      clock low and the card could not mount. A working mount is therefore
      functional evidence that GPIO9 is free of TE.
    - The same fact makes V1's design awkward: there the card's chip select
      is TE, held low.
  - **SDO.** The panel's SDO drives only during a panel read, so it is
    probably high-impedance otherwise (unverified). PocketOS must never read
    from the panel while a card is in use.
  - **Functional evidence (2026-12-22) [board]:** the card ran at 20 MHz,
    with CLK on GPIO9 and D0 on GPIO8, while the panel was running
    (33 FPS).
    - A panel TE output holding GPIO9 low would have prevented the mount.
    - A panel SDO driving GPIO8 would have corrupted the card's data.
    - So TE is most likely **not** connected to GPIO9 on V2, and the
      panel's SDO is not driving GPIO8 in normal operation, whether or not
      it is wired there.
  - **Still unresolved electrically:** whether those panel pins are wired to
    GPIO9 and GPIO8 at all, perhaps through a series resistor. The
    definitive answer is a continuity check (power off) between the panel
    FPC's TE and SDO contacts and the TF socket's CLK and DAT0 contacts, or
    a V2 schematic from Waveshare.
  - Until then PocketOS keeps the rule: **TE never enabled, the panel never
    read.**
- SDMMC 1-bit needs pull-ups on CMD and D0. R14 (10 kΩ) on GPIO42 is in the
  schematic. A pull-up on GPIO8 is not visible there, so the internal pull-up
  may be needed. Check on the board.
- Speed: 1-bit at up to 40 MHz (about 4–5 MB/s in practice), which is enough
  for the module store and media.

**V1 (SPI, CLK shared on GPIO47). Kept for reference; not this board:**

- The card's clock is the panel's QSPI clock (GPIO47), but its MOSI (42) and
  MISO (8) are not the panel's data lines. One GPIO can be driven by only one
  peripheral output at a time through the GPIO matrix.
- The options are:
  1. Re-route GPIO47 between SPI2 (display) and SPI3 (card) at run time,
     under one lock shared by both drivers, with the panel's CS high and the
     card's CS high at every hand-over.
  2. Put both on SPI2 and switch the MOSI/MISO routing per transaction. This
     is not supported by ESP-IDF's bus driver as is.
  3. Bit-bang the card. This is slow.
- In every case display DMA flushes block card I/O and the reverse, and the
  card's chip select (GPIO9) is also the panel's TE output. **TE must stay
  off.**
- This is a real design and stress-test task. It makes the SPI bus-lock fix
  (`tools/idf-patches`) directly relevant.

**Both versions:**

- The card-detect contacts are not routed to the ESP32, so there is no card
  detection: the firmware probes.
- The inherited firmware's SDMMC on GPIO1–3 does not exist on this board.
- No driver is written or flashed in Phase 4.1. The recommended order is to
  identify the version first, then implement only that version's path; see
  [PHASE4-HARDWARE-REPORT.md](PHASE4-HARDWARE-REPORT.md#9-recommended-phase-42-work).

## Power, charging and battery

```
USB-C VBUS (5 V) ──D1 (1N4148 in the schematic)──┬── VSYS ── LDO U1 (EN = 3V3_EN, 10 kΩ pull-up) ── 3.3 V
                                                 │
battery + ──Q1 APM2307 P-MOSFET──────────────────┘   (gate pulled to VBUS: off while USB is present)
     │
     ├── charger U "PL1" (PL4054 in the schematic), fed from VBUS; PROG = R1 (1 kΩ in the schematic)
     │       CHRG ── 470 Ω ── charge LED ── no line to the ESP32
     └── 100 kΩ / 100 kΩ ── GPIO1 (BAT_ADC)
```

All of this is **[schematic]** unless marked. None of it has been measured.

- **No PMU.** There is nothing to read charge state, battery current,
  temperature or power-key events from. The whole inherited AXP2101 layer has
  no counterpart here.
- **No power switch.** With a battery connected the board stays powered,
  apart from deep sleep. Two options exist, both owner decisions:
  - The header's `3V3_EN` turns the LDO off when pulled to GND. A switch
    there needs no board modification, but the divider (about 21 µA), the
    LDO's shutdown current and the charger still load the battery.
  - A switch in the battery lead isolates the cell completely.
- **Battery percentage** can only be estimated from voltage: GPIO1 reads the
  battery through a ÷2 divider. With USB connected it reads the charger's
  output instead.
- **Low-battery cut-off.** On battery, VSYS ≈ battery voltage, and the 3.3 V
  LDO (part number not given) drops out as the cell discharges. The firmware
  must stop at a safe voltage itself, and the cell's own protection circuit
  is the last line.

### Battery charging

The approved PocketOS charging policy is in
[PRODUCT_REQUIREMENTS.md](PRODUCT_REQUIREMENTS.md#battery-charging-policy-permanent-hardware-requirement):
preferred **300 mA (0.3C)**, design ceiling **500 mA (0.5C)**, never above the
cell maker's limit. This section says what the board does and what it takes to
meet that policy.

**Charger identity: unconfirmed.**

- The schematic names a **PL4054**. Its connections match the common
  4054-family SOT-23-5 pinout: 1 CHRG, 2 GND, 3 BAT, 4 VCC, 5 PROG.
- No manufacturer datasheet for a "PL4054" could be found. The name only
  appears in seller listings next to LTC4054, TP4054 and LP4054 clones.
- The 5-pin IC by the connector is marked **"2KAX" [owner]**. That code is in
  no marking database searched. It may be the charger, or the 3.3 V LDO,
  which is also a 5-pin part.
- **Next step:** identify it by its pinout with a meter (power off). Pin 4
  connects to VBUS, and pin 3 to the battery "+" contact.

**Programming resistor: unknown on the board.**

- The schematic gives R1 = 1 kΩ on PROG.
- The photographs do not show its value **[owner]**.
- With the board unpowered and no battery, its value can be measured in
  circuit with an ohmmeter. The charger's PROG pin may skew the reading
  slightly.

**Charge-current formula (4054 family) [unverified for this part].**

- In constant-current mode, PROG regulates to 1 V and the charge current is
  1000 × the PROG pin current:
  - **I_CHG = 1000 V / R_PROG**;
  - equivalently I = (V_PROG / R_PROG) × 1000.
- This holds for the LTC4054 (the family's reference part) and for its
  clones. Some clones are rated for only 500–800 mA maximum, below what
  1 kΩ asks for.
- With R1 = 1 kΩ the charger is programmed for **about 1 A (1C for a
  1000 mAh cell)**.
- Its thermal regulation will probably hold it lower in practice:
  - a SOT-23-5 package dissipating (5 V − 3.7 V) × 1 A ≈ 1.3 W would reach
    its regulation temperature (typically about 120 °C);
  - the current would then fold back to something like 300–500 mA, varying
    with temperature and cell voltage.
- That fold-back is not a design limit to rely on. **As built, the board can
  exceed the PocketOS 500 mA ceiling**, so the cell must not be connected
  until the current is measured or changed.

**Resistor values for the policy.**

These assume the formula above holds for this part; confirm it by a
measurement first. They allow ±1 % for the resistor and ±10 % for a clone
charger's current accuracy (the LTC4054 itself is specified at about ±5–7 %).

| Target | R_PROG | Nominal | Range (±1 % R, ±10 % IC) | Termination (C/10) | Fit |
| --- | ---: | ---: | ---: | ---: | --- |
| preferred 300 mA | **3.3 kΩ** (E24) or 3.32 kΩ (E96) | 303 mA / 301 mA | ≈ 270–337 mA | ≈ 30 mA | **recommended** |
| conservative | 3.6 kΩ | 278 mA | ≈ 248–309 mA | ≈ 28 mA | if the cell's standard charge is below 0.3C |
| design ceiling 500 mA | **2.4 kΩ** | 417 mA | ≈ 375–463 mA | ≈ 42 mA | highest value that stays **≤ 500 mA worst case** |
| — | 2.2 kΩ | 455 mA | ≈ 409–505 mA | ≈ 45 mA | worst case slightly over 500 mA: not recommended |
| — | 2.0 kΩ | 500 mA | ≈ 450–556 mA | 50 mA | exceeds the ceiling at tolerance: **not allowed** |
| as built | 1 kΩ (schematic) | 1000 mA | thermally limited | 100 mA | **exceeds the policy** |

The resistor must be a 1 % thick-film part in the same footprint as R1 (size
unknown: 0402 or 0603). A higher R_PROG also lowers the charger's dissipation:

| Current | Dissipation in the charger |
| --- | --- |
| 300 mA | about 0.3–0.45 W in normal CC charging (cell 3.5–4.0 V); up to about 0.6 W at a cell voltage near 3.0 V |
| 500 mA | about 0.5–1.0 W, so thermal regulation would often be active |

**Firmware cannot control charging.**

- PROG is not connected to the ESP32, and the 4054 SOT-23-5 package has no
  enable or temperature pin.
- CHRG drives only the LED, through 470 Ω. The firmware cannot read the
  charge state unless that line is wired to a free GPIO, which is a hardware
  modification.
- So the firmware cannot set, reduce or stop the charge current. Meeting the
  policy is a **hardware change**: replacing R1, or a different charger.
- The firmware can only:
  - read the battery voltage on GPIO1, and see whether VBUS is present
    indirectly, from that voltage;
  - read its own die temperature;
  - warn and power down.

**Termination while the device runs.**

- With USB present, Q1's gate is pulled to VBUS and Q1 is off. The system
  then runs from USB through D1, and the charger's current goes only into the
  cell. This is a basic **load-sharing power path**, so C/10 termination and
  automatic recharge (about 4.05 V in the 4054 family) work while the device
  runs.
- **Caveat 1: D1.**
  - A 1N4148 is a small-signal diode, typically rated for only 150–300 mA
    continuous, depending on maker and package, with about 1 V drop near
    its limit.
  - If the system draws more (display at full brightness plus Wi-Fi), VSYS
    sags. D1 is stressed, and once VSYS falls below the cell voltage, Q1's
    body diode conducts.
  - The cell then supplies part of the load while charging. Termination may
    never be reached: the charger holds the cell at 4.2 V, its CV limit.
    That is not an overcharge, but not ideal for a LiPo.
- **Caveat 2: the three-pin part.** It is marked "M07P" **[owner]**. It is
  more likely Q1 (a SOT-23 MOSFET; "2307" fits) than D1, because a 1N4148 is
  normally a two-terminal package. Its identity is unconfirmed, and so are
  D1's real part and rating.
- Both are Phase 4.2 measurements: the system current from USB, and the
  VSYS and D1 voltage drop.

**Temperature.**

- The charger has no thermistor input. It only limits its own die
  temperature.
- The board cannot measure the cell's temperature. That would need a cell
  with an NTC lead plus a free ADC pin (GPIO2 or GPIO3).
- Even then the firmware could only warn, not stop charging, without a
  further hardware change.
- The ESP32's internal sensor reads the chip, which is a rough indicator of
  enclosure heat only.
- So battery temperature monitoring is **not technically feasible on this
  board as built**. The protection rests on the conservative charge current,
  the cell's protection circuit, and the enclosure's thermal design.

### Connecting the planned battery (3.7 V, 1000 mAh, LP803040)

**Do not connect it.** Connection is not authorized, and these must be
confirmed first:

1. **The cell's datasheet** from its seller or maker:
   - standard and maximum charge current;
   - charge voltage (4.2 V expected);
   - charge temperature range (typically 0–45 °C);
   - the protection circuit's thresholds.
2. **Protection.** The cell must carry its own protection circuit:
   overcharge (about 4.25–4.3 V), over-discharge (about 2.5–3.0 V),
   overcurrent and short circuit. The board has none for the battery beyond
   the charger's 4.2 V regulation.
3. **Polarity.**
   - The board is marked "+" left and "−" right, seen from the rear with
     USB-C up **[owner]**.
   - MX1.25 battery leads are not wired to one standard.
   - Before connecting, confirm the pad roles with a meter (below), and check
     that the cell's plug puts red/+ on the board's "+".
4. **Charge current.**
   - As built it may be about 1 A, which exceeds the policy. R1 must be
     changed to 3.3 kΩ (preferred) or at most 2.4 kΩ, or the current
     measured and found within the policy. Changing R1 is **soldering, which
     is not authorized** yet.
   - The current must also stay at or below the cell's own limit.
5. **Voltage.** A single 3.7 V nominal / 4.2 V full LiPo cell matches the
   4054 family's 4.2 V regulation. A 4.35 V high-voltage cell would simply be
   undercharged. Any other chemistry is excluded.

### Equipment checklist (Phase 4.2a)

Approved policy reminder: about 300 mA preferred, 500 mA maximum (or the
cell maker's lower limit). **Thermal current limiting is never counted on as
a regulator.** Every measurement and any soldering waits for separate owner
approval. The battery stays disconnected throughout.

**Common to every check:**

- [ ] Digital multimeter (DMM) with continuity, resistance, DC voltage, and
      a **fused** DC current range of at least 1 A (a 10 A range is better).
      A true-RMS meter is not needed.
- [ ] Fine-tip probes (about 0.5 mm), or SMD test tweezers for 0402/0603
      parts.
- [ ] A magnifier or USB microscope, about 10–20×, to read SOT-23 and
      resistor markings.
- [ ] An ESD mat or wrist strap. A non-flammable work surface.
- [ ] A good photo of the board's rear side, with the parts labelled, for
      the record.

**What each check needs:**

| Check | Extra equipment | Board state | What is measured or read | Pass |
| --- | --- | --- | --- | --- |
| **Battery connector polarity** | — | unpowered: no USB, no battery | continuity "−" pad ↔ GND (USB-C shell or a header GND pin); "+" pad ↔ GND must not beep; "+" pad ↔ charger pin 3 | "−" is GND; "+" is the charger's BAT; matches the silkscreen |
| **The cell's lead** (before it ever mates) | an MX1.25 plug of the right pitch, if the cell's plug differs | the cell alone, nothing connected | DC voltage across the cell's plug, red probe on the pin that would meet the board's "+" | reads +3.0 to +4.2 V (not negative) |
| **Charger IC identity** | magnifier | unpowered | the marking; continuity pin 4 ↔ VBUS (the USB-C VBUS pin or header VBUS), pin 3 ↔ battery "+", pin 2 ↔ GND, pin 5 ↔ one end of a resistor whose other end is GND | the 4054 pinout confirmed; the marking recorded |
| **Existing PROG resistor** | — | unpowered | resistance between charger pin 5 and GND (in circuit) | about 1 kΩ expected; anything else changes the calculation |
| **D1 identity and rating** | magnifier | unpowered | the marking and package; with the DMM in diode mode, the forward drop from USB-C VBUS to VSYS (header) | marking identified, so the datasheet's continuous current is known; forward drop about 0.6–0.7 V (silicon) or 0.2–0.4 V (Schottky); in circuit this is indicative only, since parallel paths skew it |
| **Charging current (as built)** | a **DC electronic load with CV mode** (set to 3.7 V, current limit 1.2 A), **or** a larger protected Li-ion cell (≥ 2000 mAh, charge rating ≥ 1 A); MX1.25 pigtails; an IR or thermocouple thermometer | USB powered, factory firmware running; **not the LP803040** | DC current in series with "+", at once and after 1, 5 and 10 minutes; the charger IC's temperature; optionally V_PROG | within 10 % of 1000 V / R_PROG once the formula is confirmed; stop above 60 °C on the IC |
| **Charge termination** | as above, plus a bench supply or a partly charged protected cell | USB powered | current falls to about C/10, LED goes off; cell voltage rests at 4.15–4.20 V; no restart until about 4.05 V | terminates and does not float |
| **USB power-path behavior** | a USB-C inline power meter (V/A), DMM | USB powered, CV load or protected cell attached | VSYS and the battery-side voltage with the display at low and at full brightness (Wi-Fi on); D1's drop; whether any current flows **out of** the battery terminal while USB is present | VSYS stays above the cell voltage; no current out of the battery with USB present |
| **After an approved R1 change** | the above; a 3.3 kΩ ±1 % resistor in R1's footprint (0402 or 0603, to be read) | first the CV load, then once the LP803040 partly discharged, supervised | current and termination as above | 270–340 mA; terminates; cell at most about 40 °C |

**Safety equipment for any check with a cell:** a LiPo-safe bag or metal
tray, eye protection, and a fused lead or a current-limited source. Never
leave a charging cell unattended.

### Safe measurement procedures (proposed; not authorized yet)

**Equipment:**

- a digital multimeter with continuity and resistance ranges, and a fused DC
  current range of at least 1 A (10 A range preferred);
- fine probes or test clips;
- an MX1.25 male/female pigtail pair, so the meter can be put in series
  without cutting the cell's leads;
- optionally a USB-C inline power meter;
- for the current measurement:
  - a DC electronic load with a constant-voltage (CV) mode, which stands in
    for a battery without any lithium cell at risk, **or** a larger protected
    cell (at least 2000 mAh) whose datasheet allows at least 1 A of charge;
  - a thermometer (IR or thermocouple);
  - a non-flammable surface and a LiPo-safe bag or metal tray.

**A. Polarity and pad roles** (power off: no USB, no battery):

1. Continuity from the connector's "−" pad to GND: the USB-C shell, or a
   header GND pin. It must beep.
2. Continuity from the "+" pad to GND: it must not beep.
3. Continuity from the "+" pad to the charger's BAT pin (pin 3 of the 5-pin
   IC) confirms the charger's identity and pinout too.
4. Resistance of R1 in circuit (about 1 kΩ expected).
5. Then, with the cell alone and nothing else connected, measure the cell's
   voltage at its plug. That shows which pin is "+", and the voltage should
   be about 3.6–4.2 V.

**B. The as-built charge current**, without exposing the LP803040 to 1 A:

1. Use the electronic load in CV mode at 3.7 V (or the larger protected
   cell, partly discharged, at about 3.6–3.8 V). Connect it to the battery
   connector through the meter on its current range, in series with "+".
2. Plug in USB.
   - Read the current at once, then after 1, 5 and 10 minutes as the
     charger warms up. Record the charger's surface temperature.
   - Stop if anything smells, smokes or passes 60 °C on the IC.
3. Optionally measure V_PROG (PROG to GND) with a high-impedance meter. The
   current should be about (V_PROG / R1) × 1000.
4. This verifies the formula for this part, and so the replacement resistor
   value.
5. Never leave a charging cell unattended.

**C. After any resistor change** (a later, separately approved step):

- Repeat B with the electronic load, then once with the LP803040 itself,
  partly discharged, on the safe surface.
- Accept only if the current is within the policy, 270–340 mA for 3.3 kΩ.
- Check that the charger terminates: the current falls to about C/10, the
  LED goes off, and the cell reads 4.15–4.20 V after it rests.
- Check that the cell stays below about 40 °C.

### Enclosure thermal design (requirements for the 3D-printed case)

- Keep the cell away from the charger IC, D1, the LDO and the ESP32. Do not
  press the cell against the PCB; use a separator, such as a foam pad or an
  air gap.
- Leave room for swelling: about 10 % of the cell's 8 mm thickness, so at
  least 1 mm. Never clamp the pouch. No sharp edges or screws near it.
- Strain-relieve the battery leads, and insulate the connector so no metal
  part can short its pads.
- Use a material that tolerates warm electronics: PETG or ASA rather than
  PLA, which softens near 55–60 °C. Provide some venting near the charger.
- Measure the temperatures inside the closed case during a full charge
  before declaring the enclosure safe. The cell must stay within its charge
  temperature range, typically at most 45 °C.

## Audio, buttons, USB and other features

- **Audio: none.** The modules that import the speaker, beeper or microphone
  ([APP_INVENTORY.md](APP_INVENTORY.md)) must degrade quietly or be
  reconsidered.
- **Input:** the touchscreen, the IMU and the BOOT button (GPIO0) after boot.
  There are no game buttons. Adding them would be an extra component, which
  the owner has excluded for now.
- **USB:** device only. The board cannot supply VBUS, so the inherited USB
  host features (a pendrive, a keyboard, a webcam; [USB.md](USB.md)) cannot
  work without an external powered hub or adapter.
- **Clock:** with no RTC chip and no 32 kHz crystal, time survives deep sleep
  but not power loss. Its drift without Wi-Fi must be measured.

## Comparison with the inherited AmoledOS board

| Function | Inherited (1.8", from its BSP) | This board (1.91-M) | Result |
| --- | --- | --- | --- |
| SoC, PSRAM, flash | ESP32-S3R8, 8 MB octal, 16 MB | ESP32-S3 v0.2, 8 MB embedded AP PSRAM, 16 MB XMC flash **[board]** | **matches** in capacity; the firmware's `CONFIG_SPIRAM_MODE_OCT` and 16 MB settings fit |
| Display | CO5300 or SH8601, 368 × 448, QSPI CS 12, CLK 11, D0–D3 4/5/6/7 | RM67162, 240 × 536, QSPI CS 6, CLK 47, D0–D3 18/7/48/5, RST 17 | **different**: new driver, pins, resolution and aspect |
| Display reset | on the I/O expander | GPIO17, shared with touch | different |
| Touch | CST816 (0x15) or FT3168 (0x38); I2C 15/14; INT 21 | FT3168 (0x38); I2C 40/39; INT 41 | different pins; the revision probe misidentifies |
| IMU | QMI8658, I2C 15/14, interrupt via the expander | QMI8658C, I2C 40/39, INT1 45, INT2 46 | same part, different wiring |
| I/O expander | TCA9554 at 0x20 | none | **missing** |
| PMU | AXP2101: rails, charge state, power key, power off | none; a 4054-family charger plus an ADC divider | **missing**; battery monitoring degrades to voltage only; charge current is fixed in hardware |
| RTC | PCF85063A with its own cell | none | **missing** |
| Audio | ES8311, speaker, microphone, I2S 16/9/45/8/10, PA 46 | none | **missing** |
| microSD | SDMMC 1-bit, CLK 2, CMD 1, D0 3 | SDMMC 1-bit on 9/42/8 (V2, verified with a card) | **different pins**, same bus type |
| Battery measurement | AXP2101 gauge | GPIO1 ÷2 divider | different |
| Buttons | PWR key on the PMU, BOOT | BOOT only | power key missing |
| USB | native USB-C | native USB-C, device only | same interface |

### Inherited assumptions that are wrong here

What the current firmware would do on this board. This is why it **must not be
flashed onto it, even as a test**:

- **Display pins.** Its 1.8" BSP drives the display on GPIO4, 5, 6, 7, 11
  and 12. On this board GPIO5, 6 and 7 are the panel's D3, CS and D1, so the
  panel would be driven with the wrong roles.
- **Audio.** `bsp_audio_init()` runs at boot and sets up I2S.
  - It makes **GPIO45 and GPIO46** outputs (word select and amplifier
    enable). Here those are the IMU's interrupt outputs, so two outputs could
    drive the same line.
  - It also uses GPIO8 and GPIO9, the card's data and clock lines.
- **SD card.** SDMMC on GPIO1–3 would drive the card's command line into the
  battery divider on GPIO1.
- **Missing chips.** It probes for a TCA9554, AXP2101, PCF85063A and ES8311
  that are not there. `aos_board.c` falls back, but the battery, power-off,
  power-key and RTC paths stop working.
- **Revision detection.** Detection by touch address would report "v1" of
  the 1.8" board, which is meaningless here.

### Adaptation requirements (Phase 4.2 and later)

Items 1–7 are implemented in Phase 4.2b
([PHASE42B-IMPLEMENTATION-REPORT.md](PHASE42B-IMPLEMENTATION-REPORT.md)).
The board-layer code for items 2–4 and the battery ADC has run on the
board in the bring-up image (Phase 4.2c, 2026-12-22,
[PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md#13-first-flash-and-diagnostic-results-2026-12-22)). It confirmed:
- the panel orientation: red top-left with USB-C at the bottom, MADCTL
  0x00, RGB order;
- the touch range: 0–239 by 0–535, no axis swap;
- the I2C addresses 0x38 and 0x6B;
- QIO flash.

The card (item 5) is not yet tested on the board.
One limit found on the way: no line tells the ESP32 whether a battery is
connected, so the firmware is told by `CONFIG_AOS_BOARD_BATTERY_FITTED`
(default no).

1. A PocketOS board layer for the 1.91-M instead of the
   `waveshare/esp32_s3_touch_amoled_1_8` BSP. The dependency is used in
   `aos_board.c` and `aos_hal_esp32.c` (display, touch, I2C, SD, audio,
   brightness).
2. RM67162 panel bring-up at 240 × 536, with TE left off and no panel reads.
3. FT3168 touch on 40/39 with INT 41; the touch reset is shared with the
   panel.
4. QMI8658 on 40/39 with INT on 45/46; INT2 unused or open-drain.
5. microSD over SDMMC 1-bit on 9/42/8 (V2, verified), with internal
   pull-ups and no formatting by the firmware.
6. Battery:
   - ADC on GPIO1 with eFuse calibration;
   - a voltage-to-percentage curve;
   - a firmware low-voltage shutdown;
   - no charging control, since there is none in hardware.
7. No PMU, RTC or audio: hide or degrade those features, without removing
   them from the codebase until the owner decides.

---

# Inherited board: Waveshare ESP32-S3-Touch-AMOLED-1.8 (historical)

Kept from AmoledOS for reference. Everything in this part describes the 1.8" board the inherited code was written and measured on, not the PocketOS target. Other documents link here for those facts.

AmoledOS targets one board: the **Waveshare ESP32-S3-Touch-AMOLED-1.8**.

| Block | Detail |
| --- | --- |
| MCU | ESP32-S3R8, dual LX7 at 240 MHz, 512 KB SRAM, **8 MB octal PSRAM**, 16 MB flash |
| Display | 1.8" AMOLED, **368 x 448**, QSPI |
| Controller | **v1**: SH8601 + FT3168 touch · **v2**: CO5300 + CST816 touch |
| Brightness | panel command `0x51` — real AMOLED dimming, there is no backlight PWM |
| PMU | AXP2101 (battery, charging, power off) |
| RTC | PCF85063A with its own cell |
| IMU | QMI8658, 6 axes |
| Audio | ES8311 codec + speaker + microphone |
| Storage | microSD over SDMMC, 1-bit |
| Radio | WiFi 2.4 GHz + BLE 5 |

Pins, from the official BSP:

| Block | Pins |
| --- | --- |
| QSPI AMOLED | CS 12, PCLK 11, D0–D3 4/5/6/7 |
| I2C | SDA 15, SCL 14 @ 400 kHz |
| Touch INT | 21 |
| I2S ES8311 | MCLK 16, BCLK 9, WS 45, DOUT 8, DIN 10, PA_EN 46 |
| microSD | CLK 2, CMD 1, D0 3 |
| TCA9554 @ 0x20 | bit0 LCD_RST, bit1 PWR_EN, bit2 TOUCH_RST, bit7 SD_CS |

## One binary, both revisions

The firmware **detects the board revision at run time** by probing the touch
controller's I2C address: `0x15` = CST816 → v2, `0x38` = FT3168 → v1. The same
binary runs on both. This is done by the official BSP; `components/aos_board/`
only reads the result.

**Built on the v2, confirmed on a v1.** Every watch this project was built and
measured on is a v2 (CO5300, and a CST820 behind the address the BSP calls
CST816, see below). On a v1 the firmware takes the other branch everywhere
it matters: the touch goes through the stock FT3168 driver instead of the
CST820 task (`touch_task_start()` only starts when the chip answered at
`0x15`), the second finger comes from that driver's own point list, and
the CST820's auto-sleep register is never written. That design has now run:
[Lcutus1122](https://github.com/Lcutus1122) flashed v0.22.0 on a v1 ([issue #6](https://github.com/charliejgallo/ESP32S3_AmoledOS/issues/6), 2026-12-19) and the
SH8601 came up clean, the FT3168 touched and calibrated, and the languages
switched; thank you! Not reported yet: two fingers, which the gesture filters
(docs/GESTURES.md) were tuned for on the CST820's faults, not on the
FT3168's. If you have a v1 and
something misbehaves, please
[open an issue](https://github.com/charliejgallo/ESP32S3_AmoledOS/issues)
with what you see and the portal's `/api/log`.

## Flash contents left by the factory firmware

Measured on 2026-12-22 from the verified factory backup and a read-only
read of the board ([PHASE42G-FULL-FIRMWARE-FLASH.md](PHASE42G-FULL-FIRMWARE-FLASH.md#4-the-factory-settings-partition-nvs-at-0x9000)).

- **Factory partition table:** NVS 0x9000 (24 KB), `phy_init` 0xF000,
  factory app 0x10000 (6 MB). NVS sits at the same offset and size as
  PocketOS's.
- **NVS on the board:** still the factory's.
  - Format version 2, valid CRCs.
  - Namespaces: `nvs.net80211` (the demo's Wi-Fi station settings),
    `phy` (radio calibration and its MAC), `misc` (empty).
  - No `pocketos` namespace.
- **Blank (0xFF) in the factory image:** the areas PocketOS uses for
  `ota_1`, `storage` and `coredump`.
- **PocketOS's `phy_init` at 0x11000** holds factory app bytes. They are
  unused, because PocketOS does not read PHY data from that partition.

## Measured quirks

These are things the datasheets do not say and that cost real debugging time.
Each one is written up at length next to the code that deals with it.

### The touch panel does not reach the bottom

**The digitiser reports nothing below y = 395**, although the panel draws down
to y = 447. The last ~53 pixels are visible and untouchable. Anything clickable
down there is dead, with no error and no warning.

It was measured by printing every touch: with a finger running along the whole
bottom bar, X moved from 23 to 325 while Y read 395 on 13 of 22 touches and
never went past it. Seventy-eight touches across four apps later, the maximum
was still 395.

Calibration does not fix it — the correction is `y = a*raw + b` over a raw
value the chip clamps, so the ceiling moves with `a` but does not go away. Nor
is our software clipping it. The limit belongs to the chip.

It went unnoticed for months because the five calibration points sit at y = 55
and y = 393, so the procedure never measures below 393.

**The rule:** no clickable object may end below `AOS_TOUCH_Y_MAX` (390). What
*should* go there is read-only text — a score, a status line — which is free and
frees up live pixels higher up. Several apps do exactly that.

See `AOS_TOUCH_Y_MAX` in [`components/aos_hal/include/aos_hal.h`](../components/aos_hal/include/aos_hal.h).

**The top has the same limit.** Measured on 2026-09-11 with the Pixel Art
app: six taps on a bar of buttons at y = 8..48 all arrived as y = 55, whatever
the finger did, so the digitiser clamps there too. The usable touch window is
**55..395** — 340 of the 448 rows. Anything that has to be touched goes at
y >= `AOS_TOUCH_Y_MIN` (56); the first rows, like the last, are for text.
The bars that older apps had at y = 8 moved below in v0.3.2 and came back in
v0.3.3, when the raw view showed where the limit really was (next section);
the layout audit (`tools/audit_layout.sh`) measures reach against the landing
rows of that section.

**Where the limit really lived, audited on the board (2026-09-11).** The
whole path was read first: `esp_lcd_touch_cst816s` passes the 12-bit X/Y
through, `esp_lcd_touch` has every mirror/swap flag off, the LVGL port
multiplies by 1, the calibration wrapper clamps only to 0..447, LVGL's
rotation is 0, and the 16 px X gap the BSP applies for the CO5300 is an
offset in the panel's memory addressing that the touch never needed
compensating for. Then the raw view (**Ajustes → TÁCTIL → Ver crudo**: the
raw point, the fit's dot, a ruler, the extremes logged on close) showed the
chip reporting 1..447 and 1..367 — reached with the finger *against the
bezel*, not before: dragging to the bottom edge read 441, only a tap at the
rim read 447. The digitiser already stretches its coordinates so that the
rim reads the last pixel. The five-cross calibration measures exactly that
stretch and inverts it (a = 0.81, b = 29 on this unit, on two occasions),
so between the crosses a touch lands where the fingertip is, and the rim
lands at y = 30 and y = 390. **The dead bands were the calibration's, not
the chip's.** `aos_ui_touch_map()` now keeps the fit between two anchor
rows (60..350) and ramps from there to the bezel, landing on
`AOS_TOUCH_LAND_TOP` (24) and `AOS_TOUCH_LAND_BOTTOM` (410), 16 and 352 in
X: rows 24..410 are reachable, continuously, and a control that contains
the landing row is reachable from the very rim. The two constants above
remain the region where precision is the fit's own.

### The v2's touch chip falls asleep

The v2 carries a **CST820** (ID `0xB7`), not the CST816S the BSP claims. It
sleeps on its own: touching it wakes it, it latches the gesture and the
coordinates, and it goes back to sleep before the driver manages to read the
finger-count register. The chip answers over I2C, reports correct coordinates,
and the screen still looks dead.

Writing any non-zero value to register `0xFE` disables auto-sleep. It also puts
itself back to sleep after its own internal reset, so the firmware rewrites that
register every 5 seconds.

The same chip also **detects swipes itself** and stops sending intermediate
coordinates during a fast one, so LVGL never gathers the 50 px it needs to
declare a gesture. Apps with horizontal pages have to ask
`aos_ui_take_gesture()` as well as listening for `LV_EVENT_GESTURE`.

### The AXP2101 does not measure battery current

It gives voltage, VBUS, VSYS, die temperature, the TS pin and the fuel gauge's
percentage. Current is reported as `NAN` rather than an invented number. The
percentage is a voltage-model gauge, not a coulomb counter, so drain rates and
hours-left are arithmetic on it over time (see [POWER.md](POWER.md)).

### The PMU's interrupt line does not reach the ESP32

From the schematic: `AXP_IRQ` goes to **EXIO5** of the TCA9554 expander, and
the expander's own `INT` pin is only pulled up. So PMU interrupts (power key,
USB in/out, charge done, low battery) are **polled** through the expander over
I2C, every 200 ms in the housekeeping task. The power key's level is also
readable, on **EXIO4** (`SYS_OUT`, high while pressed, through a BSS138).

`PWROK` from the PMU drives `CHIP_PU`: when the PMU cuts the rails, the ESP32
is reset by hardware, which is why a PMU power-off is clean by construction.

### The TS pin has a real NTC on it

`RP2`, a 10K thermistor, sits between TS and ground next to the PMU. Waveshare's
own example disables TS measurement "to avoid abnormal charging" on boards
without one; this board has it, so the firmware leaves it on: the charger keeps
its temperature guard and the firmware gets a board temperature. It is the
PCB's temperature, not the cell's — the battery pack is two wires.

### Which rail feeds what (measured)

Measured on 2026-09-09 by switching each regulator off, rebooting, and
checking the panel's tearing-effect line (GPIO13, 60 Hz only while the driver
IC runs), the accelerometer, the microphone's RMS and the speaker by ear:

| Rail                              | Feeds                                  |
|-----------------------------------|----------------------------------------|
| DCDC1 3.3 V                       | everything: ESP32-S3, IMU, RTC, touch, codec, expander |
| ALDO1 3.3 V, ALDO2 3.3 V, ALDO3 3.0 V, ALDO4 1.8 V, BLDO2 2.8 V | the AMOLED. TE stops with any one of them off |
| DCDC2 0.9 V, DCDC3 1.2 V, DCDC4 1.8 V, BLDO1 1.2 V, CPUSLDO 1.2 V, DLDO1, DLDO2 | **nothing**. The firmware switches them off at boot |
| DCDC5                             | not fitted, off from the factory       |

Two things to know before repeating the experiment. The PMU **keeps the rail
states across an ESP32 reset**: a reboot does not restore anything, only the
firmware's own programme does. And **cutting a panel rail while the panel
runs leaves it dead until the next init**: the screen stays black even after
the rail is back, and the touch keeps reading. Always reboot between a
switch and a judgement. `/api/pmu?rail=NAME&on=0|1` and `/api/pmu?probe=1`
exist for exactly this.

### The panel's reset line is on the expander, and it matters

`LCD_RESET` is EXIO0 of the TCA9554. The BSP leaves it alone and resets the
panel with the software command (0x01) over QSPI. A panel whose interface-mode
register has been corrupted — which is what happens when the QSPI lines float
during light sleep — no longer decodes that command, and neither an ESP32
reset nor switching its five rails off and on recovers it, because its logic
is on DCDC1. The firmware pulls EXIO0 low for 20 ms before every display
init; `/api/pmu?panelreset=1` does it on demand.

### The QMI8658 is a C, and its interrupt goes to the expander

The part is a **QMI8658C** (schematic, U5). Its datasheet lists Wake on
Motion and no other motion engine: no hardware pedometer, no tap detection.
INT1 is wired to the TCA9554's P6 (EXIO6) and INT2 to nothing, and the
expander's own interrupt line does not reach the ESP32 (see the PMU above),
so no IMU event can wake the chip. Steps are counted in software from the
polled accelerometer: [STEPS.md](STEPS.md).

### The touch controller's reset is EXIO2, and asleep it still pulls INT

`TP_RESET` is EXIO2 of the TCA9554 (the BSP leaves it alone). The CST820 in its
own auto-sleep does not answer on I2C, but a touch still pulls INT low: that is
what wakes the watch from light sleep and from deep sleep (GPIO21, measured
2026-09-25). A controller left asleep must be reset before anything probes it,
which is why `aos_board_init()` pulses EXIO2 first. See
[POWER.md](POWER.md) 9.4 and 9.6.

### The panel's memory is wider than the image

The CO5300 drives more columns than the 368 LVGL draws; the v2's image sits 16
columns in, and the glass shows a few columns past the right edge. Nothing
writes those. They look black only while the panel keeps power; after its
rails are cut they show whatever the memory woke up with (a green bar, seen
2026-09-25). The firmware clears 466 columns at every start.

### The QMI8658 does not survive accel-only mode

Writing CTRL7 with only the accelerometer enabled (to save the gyro's ~1 mA)
makes the accelerometer itself read 0x7FFF/0x8000 on every axis, and it only
recovers with the gyro enabled again. With the Waveshare driver's init, both
sensors stay on.

### Accelerometer axes

Measured on the board on 2026-08-28, and **not** what the code originally
assumed:

```
ax  is the screen's VERTICAL axis, and the BOTTOM edge is +ax
ay  is the HORIZONTAL one, and the RIGHT of the screen is -ay
az  the normal, and face UP is -az
```

Every app driven by tilting carries a stored axis-mapping setting so a wrong
sign can be fixed without recompiling.

### The QSPI clock runs at 40 MHz, not 80

At 80 MHz the image comes out with garbage: isolated dark pixels along the path
of whatever is moving, which stay put because LVGL considers that area drawn.
It went unnoticed while every app had a black background — a corrupt pixel on
black is indistinguishable from a pixel that is off — and appeared at once on
Truco's green baize.

Pushing a full screen goes from 8 to 16.5 ms, which the frame budget showed was
not the bottleneck anyway.

### The BSP registers the QSPI panel as if it were RGB

`bsp_display_lcd_init()` registers the display with `lvgl_port_add_disp_rgb()`,
and for that type LVGL's port calls `lv_disp_flush_ready()` immediately after
`esp_lcd_panel_draw_bitmap()`. On a real RGB panel that is correct. On this QSPI
panel `draw_bitmap` only *queues* a DMA transfer, so LVGL starts rendering the
next chunk on top of the one still being sent.

The BSP also **ignores the configuration it is given**, building its own from
Kconfig values. AmoledOS therefore brings the display up itself, in
`display_start()` in [`aos_hal_esp32.c`](../components/aos_hal/aos_hal_esp32.c).

### Internal RAM is the scarce resource

There are 8 MB of PSRAM and about 390 KB of internal heap, and the WiFi and
Bluetooth drivers, the task stacks and the firmware's own tables take most of
it: v0.3.3 idled with 30 KB free in the executable heap and 22 KB in its
largest block. Running short of *internal* RAM does not raise an error: it puts
garbage on the screen, because the display flush's DMA buffer allocation fails
and that strip is never drawn.

Three consequences that shape the whole system:

* Large static buffers go to PSRAM (`AOS_BSS_PSRAM`, or plain `malloc()` with
  `CONFIG_SPIRAM_USE_MALLOC`). Since the RAM audit so does the `.bss` of every
  AmoledOS component (`main/aos_psram.lf`) and every LVGL object, style and
  layer (`aos_lvmem.c` wraps `lv_malloc_core`): the launcher alone used to
  scatter 48 KB of small blocks through the executable heap.
* The code of dynamic apps runs **from PSRAM, through the MMU**. The loader
  takes a 64 KB-aligned PSRAM block and maps it onto the instruction bus with
  `esp_mmu_map()`, so it is fetched through the 16 KB instruction cache like
  the firmware's own code from flash; the games measured the same frame rate
  as from internal RAM. Until v0.3.3 the code came out of a 48 KB contiguous
  reservation taken at startup, which is why turning WiFi or Bluetooth on
  used to be an *app* switch too.
* A task that can start a flash operation — anything that reads NVS: the HTTP
  client, the player, the microphone — keeps its stack in internal RAM. The
  flash driver asserts otherwise, and the watch resets.

The whole measurement, lever by lever, is in [RAM-AUDIT.md](RAM-AUDIT.md).
With all of it the executable heap idles with 140 KB free and 131 KB in one
block.
