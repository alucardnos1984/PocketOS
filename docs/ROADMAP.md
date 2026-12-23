# PocketOS roadmap

The order of the work ahead, as of the Phase 3.5 checkpoint (2026-12-22).
What PocketOS should become is in
[PRODUCT_REQUIREMENTS.md](PRODUCT_REQUIREMENTS.md). What is done and verified
is in [PROJECT_STATUS.md](PROJECT_STATUS.md). Nothing below has a date. Each
step that touches the physical board needs the owner's explicit approval
first.

## Done

| Phase | Result |
| --- | --- |
| 1–2 | Firmware builds with ESP-IDF 6.1.1, GCC 15.2 and Mbed TLS 4 / PSA |
| 3 | Module ABI investigated; module build migrated; 113/115 modules pass static validation |
| 3.5 | Build compatibility identifier enforced before loading; no hardware atomics on PSRAM; inherited defects fixed; modules pinned to the patched loader; Store, OTA and portal firmware upload off and repointed away from upstream; SPI bus-lock fix; app inventory. 115/115 modules, 21/21 QEMU, 11/11 unit tests. Approved and committed to `migration/esp-idf-6.1` |

All of it is static and emulator validation. **Nothing has run on the target
board.**

Since then: the hardware port reached the full firmware on the board
(Beta 1 and Beta 2, [PROJECT_STATUS.md](PROJECT_STATUS.md)), and **Beta 1.1**
(built offline, not flashed) reshaped the inherited OS into PocketOS: a
category launcher, the Minimal lock screen, personalization packages on the
card, a File Manager, English only, and a firmware 0.7 MB smaller
([BETA11-REPORT.md](BETA11-REPORT.md)). Its next step is a test flash, with
the owner's approval, to work through what only the board can show.

## Phase 4: hardware port

### Phase 4.1 (done, approved 2026-12-22)

Done on the board, read-only, with USB only and no battery or card:

- **Identification:** ESP32-S3 revision v0.2, 8 MB embedded PSRAM, 16 MB XMC
  flash. Secure boot and flash encryption are off, and the eFuses are
  unprotected.
- **Backup:** the full 16 MB flash was read twice, the reads are
  byte-identical, and the live chip was verified against them. The backup is
  kept outside the repository.
- **Factory firmware:** identical to the image Waveshare publishes.

Done from documents and the owner's inspection of the PCB:

- the board mapping and the comparison with AmoledOS, with every finding
  marked by its evidence ([HARDWARE.md](HARDWARE.md));
- the recovery procedure with the real values ([RECOVERY.md](RECOVERY.md));
- the battery charging investigation, and the approved charging policy as a
  permanent requirement
  ([PRODUCT_REQUIREMENTS.md](PRODUCT_REQUIREMENTS.md#battery-charging-policy-permanent-hardware-requirement));
- the IRAM investigation and the C++ SDK plan
  ([PHASE4-HARDWARE-REPORT.md](PHASE4-HARDWARE-REPORT.md),
  [CPP_MODULE_SDK.md](CPP_MODULE_SDK.md)).

Still open:

- the board version: **resolved in Phase 4.2a, V2**;
- the meter checks (polarity, charger pinout, PROG resistor, D1);
- the cell's datasheet;
- a second copy of the backup.

### Phase 4.2 (4.2a, 4.2b and the 4.2c first flash done)

The detailed plan is [PHASE42-BOARD-SUPPORT-PLAN.md](PHASE42-BOARD-SUPPORT-PLAN.md).
Each step that touches the board needs the owner's approval:

1. **Close the hardware questions without flashing:**
   - identify the board version. **Done: V2**, by the factory-firmware card
     test ([PHASE42A-VERIFICATION-REPORT.md](PHASE42A-VERIFICATION-REPORT.md));
   - run the meter checks with the power off;
   - get the battery's datasheet.
2. **Bring the charger within the policy:** an approved change of the PROG
   resistor (3.3 kΩ preferred, 2.4 kΩ at most), then a measured charge
   current. Firmware cannot control charging.
3. **Board support for the 1.91-M** (Phase 4.2b, **done: approved and
   committed 2026-12-22; compiled and statically verified, not yet run on
   the board**; [PHASE42B-IMPLEMENTATION-REPORT.md](PHASE42B-IMPLEMENTATION-REPORT.md)):
   a PocketOS board layer replacing the 1.8" BSP, with:
   - the RM67162 display at 240 × 536, TE off and no panel reads;
   - FT3168 touch;
   - QMI8658 (INT1 for wake-up, INT2 unused or open-drain);
   - the SD driver: SDMMC 1-bit on 9/42/8 (V2, verified);
   - battery voltage on GPIO1, a percentage curve and a low-voltage
     shutdown;
   - no PMU, RTC or audio;
   - a bring-up image (`tools/bringup`) for the first flash;
   - a new module identifier, so all 115 modules are rebuilt, once the
     orientation, the touch and the geometry are validated on the board;
   - the softAP only with a password from a true-random seed; the device
     link off; USB host mode hidden; every flashing path checked by
     `tools/check_flash.py`.
4. **The first flash** (Phase 4.2c): **done 2026-12-22**, with the owner's
   approval: **the first PocketOS boot on the board**, a milestone. The
   bring-up image was flashed and run.
   - The owner accepted the display, QIO, memory stability and heat.
   - Touch investigation:
     [PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md#14-touch-investigation-2026-12-22).
   - Phase 4.2d, touchscreen validation, **done 2026-12-22**: the
     revised diagnostic application ran, and the existing driver is
     recommended as it is
     ([section 15](PHASE42C-FIRST-FLASH.md#15-touchscreen-validation-phase-42d-2026-12-22)).
     The touch-map fix for 240 × 536 (`6d404f21`) awaits review. The
     interior-tap question and the remaining touch tests are left for
     the full firmware's raw view.
   - Pass: boot in QIO, I2C, the IMU chip, the display, and the touch
     mapping and range.
   - Open: the touch read errors and accuracy, the IMU axes, the corner
     radius, the card and deep sleep.
   - Results: [PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md#13-first-flash-and-diagnostic-results-2026-12-22).
   - The owner waived the second physical copy of the backup.
5. **The full firmware** (plan step 4.2g): **flashed 2026-12-22** with
   the owner's approval, designated **1.0.0-beta.1**
   ([VERSIONING.md](VERSIONING.md)): the first complete boot of the full
   firmware, a milestone ([PHASE42G-FULL-FIRMWARE-FLASH.md](PHASE42G-FULL-FIRMWARE-FLASH.md#11-flash-and-acceptance-so-far-2026-12-22-to-23-paused)).
   - Acceptance **paused by the owner on 2026-12-23**, not cancelled:
     F8 passed and F2 passed with layout defects; F1 (cold-boot freeze,
     double restart) and F12 (no USB console) failed; the rest are
     partial or not run, starting with F4, the raw touch coordinates
     before calibration.
   - **1.0.0-beta.2** flashed 2026-12-23 (`088bd634`): the 240 px layout
     fix, the boot logo and the version system. V1–V3 pass, the layout
     fits except the About PocketOS page, and five controlled restarts
     were all good. The logo was too brief to check
     ([PHASE42G-FULL-FIRMWARE-FLASH.md](PHASE42G-FULL-FIRMWARE-FLASH.md#12-100-beta2-on-the-board-2026-12-23)).
   - Built offline, not flashed: **1.0.0-beta.3** (`be165bb0`), which keeps
     the logo at least two seconds, so that L1–L3 can be checked
     ([BOOT-LOGO.md](BOOT-LOGO.md#timing)).
   - Open investigations: the USB console and the cold-boot freeze (a
     lead: the PSRAM timing tuning fails on most warm restarts).
   - The card stress tests (4.2f) and the remaining bring-up tests are
     deferred, not cancelled.
6. **First hardware validation:**
   - booting without a card;
   - mounting the card with the display running;
   - loading modules through the identifier gate;
   - DOOM, Game Boy and NES under load (the atomics change);
   - the SPI bus-lock fix, if the card shares the display's bus;
   - free internal and DMA heap.
7. **The battery:** only after steps 1–2, one supervised charge, outside the
   enclosure and then inside it, with temperature logging.

## Later phases (order to be confirmed)

- **Interface adaptation.**
  - The app-oriented home screen.
  - Layouts for 240 × 536 (every module is laid out for 368 × 448 today).
  - The built-in apps first, then the loadable apps the inventory marks
    *Rework* or *Scale*.
- **Watchface conversion.** Each watchface becomes an app, clock style, widget
  or screensaver, following [APP_INVENTORY.md](APP_INVENTORY.md). Redundant
  ones are removed only after the owner approves each removal. The phone
  integrations (ANCS notifications, AMS music control) are removed in the
  same way.
- **Battery and system monitoring.** A monitor app showing percentage,
  voltage, charge state, memory and storage; then power management and
  battery-life work with the enclosure.
- **New games.** The Zuma-inspired marble shooter is the first new game. It
  will be original, written in C++ once modules support it. Retro emulation
  will be tuned on the target. Plants vs Zombies and Angry Birds are not
  planned.
- **Native C++ modules.** Compile `.cpp` sources in `project_so()`, run
  static constructors in the loader or forbid them, and export the minimal
  C++ runtime. See [MODULE-ABI.md](MODULE-ABI.md#c-modules). This changes the
  build compatibility identifier, so every module is rebuilt.
- ~~**PocketOS names inside the firmware.**~~ Done in Phase 4.2b: the image
  is `pocketos.bin`, the mDNS name `pocketos.local`, and the USB, BLE and
  softAP names are PocketOS. The desktop simulator's binary is still
  `amoledos_sim`.
- **Firmware authenticity, before any install path is turned on.**
  - Design signed images and catalogues.
  - Decide about secure boot. That means eFuses, which are irreversible: it is
    the owner's decision and a separate approval.
  - Remove `aos_hal_ota_*` from the module symbol table.
  - See [DISTRIBUTION.md](DISTRIBUTION.md).
- **Outstanding verification.** Each of these is written but has not been
  run:
  - `tools/build_apps.sh` on macOS or Linux;
  - the desktop simulator;
  - `tools/update_harness.c`;
  - `tools/gen_store.py` end to end.
- **Distribution.** No PocketOS release or catalogue is published until the
  firmware is validated on the board and the authenticity design is in
  place.

---

# Historical upstream roadmap — AmoledOS

The roadmap below is inherited from AmoledOS and kept for reference. It
describes the upstream smartwatch project, not PocketOS plans. Much of it
(Android phone support, notification and call features) is outside the
PocketOS product direction.

## About this roadmap

Work that is planned and has no date. Each item says where things stand,
what is missing and what "done" means, cut into steps that each end in
something that can be checked, the way every other feature here was built.
When a step starts, it goes to the [CHANGELOG](../CHANGELOG.md) as it lands.

## Android phones

**Planned, not scheduled.** Today every phone feature needs an iPhone.

### Where it stands (v0.3.5)

Everything the watch takes from the phone travels over one BLE connection,
and all of it comes from services the iPhone publishes:

| | iPhone | How |
| --- | --- | --- |
| notifications, answering and rejecting calls | yes | ANCS |
| music: controls, title, artist, album | yes | AMS |
| the time, without WiFi | yes | Current Time Service |
| the phone's battery | yes | Battery Service |
| the phone's name | yes | Device Name (0x2A00) |

An Android phone gets none of it, for two reasons:

- **ANCS and AMS are Apple's.** Android publishes no standard equivalent of
  either, and the ESP32-S3 has no Bluetooth Classic, so AVRCP and HFP are
  out as well.
- **The watch does not even ask for what Android could give.** When the link
  is encrypted, `aos_ble.c` looks for ANCS first; the name, the time, the
  battery and AMS are chained after it. With no ANCS the chain stops at
  "the ANCS service did not show up", so a paired Android phone would not
  even be asked its name.

What is already in place for it:

- **The HAL never names ANCS or AMS.** `aos_hal_bt_*`, `aos_hal_notif_*` and
  `aos_hal_media_*` are phone-agnostic, and the notification policy (do not
  disturb, categories, calls always, bursts) lives in `aos_notif.c`, which
  takes whatever a provider pushes. An Android provider lives inside
  `aos_ble` and `aos_hal`: the UI, the internal apps and the `.so` ABI do
  not change.
- **"Controls only" already exists.** `aos_media_info_t.has_metadata = false`
  means commands without track information, and Control BT already has that
  screen.
- **Memory is no longer the constraint it was when BLE arrived.** Since
  v0.3.4 the apps' code runs from PSRAM, and the executable heap has 140 K
  free with 131 K in one block at idle ([RAM-AUDIT.md](RAM-AUDIT.md)). New
  services still get measured with `/api/mem` before and after.

### The shape of the work

With the iPhone the watch is a GATT **client**: it reads services the phone
publishes. Every Android path makes it a GATT **server** as well, with the
phone writing to services the watch publishes. BLE HID is the smallest
useful thing that forces building that side, and what comes after it adds
services to the same server.

### 1. Survey an Android phone

Before AMS was written, the iPhone's GATT tree was walked and read. Same
here: measured, not assumed.

- Pair a real Android phone. Pairing is numeric comparison with LE Secure
  Connections, and the watch drops a phone that asks for anything else.
- Let the discovery chain go on without ANCS: the name, the time and the
  battery do not depend on it. Useful on its own, whatever comes after.
- Walk the phone's tree with `AOS_BLE_DIAG_GATT` (already in `aos_ble.c`,
  off): does it publish Current Time? Battery? That varies by phone, and it
  is what this step answers.
- With a real scanner (nRF Connect, LightBlue). The iPhone's and the Mac's
  Bluetooth settings are filtered lists, and taking them for evidence
  already cost two rounds of debugging.

**Done when** what an Android phone offers is written down, and its name,
and its time and battery if it has them, show up on the watch.

### 2. Music controls over BLE HID

No app on the phone. This was the project's first plan for music, set aside
when AMS turned out to do everything on the iPhone.

- A GATT server in `aos_ble` with the HID service (0x1812) and one Consumer
  Control input report: play/pause 0xCD, next 0xB5, previous 0xB6, volume
  0xE9/0xEA. `aos_media_cmd_t` maps one to one. HID over GATT also expects a
  Battery and a Device Information service beside it; the watch's battery
  is the AXP2101's.
- The pieces exist. ESP-IDF 5.5 has a NimBLE HID device backend (`esp_hid`,
  `nimble_hidd.c`, `CONFIG_BT_NIMBLE_HID_SERVICE`), and
  `examples/bluetooth/esp_hid_device` has a consumer-control report map and
  a NimBLE build. The
  [DOMCOM Remote](https://github.com/charliejgallo/DOMCOM-TouchRemote)
  already sends media keys over BLE HID from an ESP32-C6.
- `aos_hal_media_*` sends a command to AMS when the phone has it and to HID
  otherwise. On HID `has_metadata` is false, and Control BT says there is no
  track information.
- The simulator's imaginary phone always has metadata (`hal_sim.c`); it
  needs a controls-only mode so that screen is designed and layout-audited
  on the Mac, like everything else.

Two decisions come first:

1. **HID always, or only for a phone that is not an iPhone?** The GATT table
   is fixed when the stack starts, so "only for Android" is a setting (or a
   detection plus a restart of the stack), not a per-connection switch. With
   HID always on, the iPhone also sees a HID device: harmless with AMS doing
   the work, but to be checked on the phone.
2. **The advertising packet already says HID.** It carries the 16-bit HID
   UUID (0x1812) with no service behind it, because that is what makes iOS
   list the watch in Settings -> Bluetooth; the name goes shortened there
   and whole in the scan response (`advertise()` in `aos_ble.c`). A real
   HID service makes that claim true, and has to be tried on the iPhone:
   once the GATT table has a HID service, iOS may treat the watch as a
   keyboard.

**Done when** an Android phone with no app installed controls its music from
Control BT, the screen says there is no track information, an iPhone still
gets AMS with the title and the artist, and turning Bluetooth off still gives
the memory back.

### 3. Notifications on Android

Android has no ANCS, so notifications need an app on the phone that reads
them and sends them over. Two ways, and choosing is the first task:

| | Gadgetbridge | An app of our own |
| --- | --- | --- |
| what it is | an open-source Android app, on F-Droid, that already drives many watches | an Android app written for AmoledOS |
| written on the phone side | nothing, once Gadgetbridge knows the watch | all of it: the notification listener, media, BLE, distribution |
| what comes with it | for InfiniTime (PineTime), per its docs: notifications, answering and declining calls, music control, time | whatever we write |
| protocol | InfiniTime's: the standard Current Time and Alert Notification services, plus its own for music, calls, weather and navigation | our own GATT service |
| cost | a device entry in Gadgetbridge (upstream or a fork), and living with its protocol | an Android project to keep alongside the firmware |

**Gadgetbridge first.** The watch side is GATT services on the server from
step 2, and nothing gets written for the phone. Passing for an InfiniTime so
that Gadgetbridge picks the watch up without a device entry might work, and
would be brittle: not the plan.

- The provider pushes into `aos_notif.c` like ANCS does, so the policy comes
  as it is. Categories and call actions need a mapping; what Gadgetbridge
  actually sends is the first thing to read.
- The track's title and artist on Android come with this step (InfiniTime's
  music service carries them), which is what HID alone cannot give.

**Done when** a notification from an Android phone reaches the full-screen
overlay under the same policy as an iPhone's, and a call can be answered and
declined from the watch.

### With every step: "phone", not "iPhone"

The texts that say iPhone (the portal's Bluetooth footer, the README) become
right for whichever phone is paired, in the three languages, with
`gen_lang.py` and `audit_layout.sh`. It goes with each step, not at the end.

### What has already cost something

- **One 2.4 GHz radio**, shared with WiFi (coexistence is on).
- **One phone at a time** (`CONFIG_BT_NIMBLE_MAX_CONNECTIONS=1`): going from
  an iPhone to an Android is Forget phone and pair again.
- **The controller's instances are not trimmed by eye.** With
  `BT_CTRL_BLE_MAX_ACT=2` the log said "advertising" and nothing reached the
  air. Nobody should trim it again to save 3 KB.
- **One GATT procedure at a time** on the client side: launching them from
  inside each other's callbacks lost two of ANCS's three characteristics.
- **Test with a scanner**, not with the phone's settings.

## USB host: a pendrive, a keyboard, a webcam on the watch

**Planned, not scheduled.** The code is in (`usb` modes, v0.3.6): host
mode enumerates whatever is plugged in, mounts a pendrive at `/usb` and the
portal's explorer reads it; `usb_host_hid` and `usb_host_uvc` are resolved
for a keyboard, a mouse, a gamepad and a webcam. What stops it is not
software: **the board has no 5 V to give a peripheral** — VBUS only goes
into the charger, there is no boost converter — so every rig that powers a
pendrive is a powered hub, a Y-adapter with a charger, or wires on the
solder pads. On a watch, that is the practicality gone. Measured with two
adapters in [USB.md](USB.md) section 4 and "Where host mode stands": one
passed nothing, the other negotiated USB-PD and put 16 V on the PMU's
5 V input.

It comes back when there is a rig worth carrying — a small board with a
boost converter on the pads, a dock — or a use that beats the
inconvenience. The functions themselves (H1-H6 in USB.md) are designed and
the first one is written.

### Not planned

- **A2DP, AVRCP, HFP**: Bluetooth Classic, which the ESP32-S3 does not have.
- **Location or health data**: neither phone exposes them over GATT; it
  would take a phone app for its own sake.

## After v0.5.0: the launcher and Settings

**Ideas, not scheduled.** Raised on 2026-09-22 while v0.5.0 (folders, the
new Settings) was being tested. Each builds on something that already
exists, which is why they are cheaper than they look.

### Control centre on the watchface

**Done in v0.5.1.** Swipe down on the watchface for Settings' six quick
tiles and the brightness, without opening Settings. The tiles are already a component in
`aos_app_settings.c` (`tile_new`, `tile_cb`, `tiles_paint`); what is missing
is the gesture on the face (today a swipe down there does nothing) and a
panel that slides over it like the notification overlay does. Done when the
six tiles and the slider work from the face and the face underneath is not
redrawn while the panel is up.

### Battery and Diagnostics in Settings

**Done in v0.5.1.** The Battery app folded into Settings, which gained bars
and graphs: the charge and the last 24 hours on the Battery page, memory,
the load per core and three temperatures with the last hour on Diagnostics.
Next steps that would build on it: the same numbers on the portal's home
page, and a battery complication for the faces from `aos_hal_batt_history()`.

### Reordering on the watch

> Superseded in PocketOS Beta 1.1: `menu.txt` and the folders are gone (D-19)
> and a long press on an app pins it as a favourite (docs/LAUNCHER.md).

Long-press an icon to enter an edit mode, drag it to a new place, drop it on
another app to make a folder, on a folder to put it inside. It writes the
same `menu.txt` the portal writes (`aos_menu.h`), so the two never disagree.
The hard part is the drag across a scrolling honeycomb and across pages
built a few cells at a time (docs/MENU.md); the grid is the place to start.

### Complications on the watchfaces

**A first step in v0.15.0**: faces can come from the card as modules
([FACES.md](FACES.md)), and Home is a face made of chosen readouts (four
entities of Home Assistant). What is still missing is the general form below:
slots in any face, filled per face from Settings.

Small readouts inside a face (steps, battery, next alarm, weather, the
phone's battery) that the user chooses per face, the way watchOS does. The
data exists (`aos_hal_steps_*`, `aos_hal_battery_read`, the alarm service,
the weather app's cache); the faces would need slots, and Settings > Display
a page to fill them.

### Installing apps from a catalogue in the portal

A page that lists the apps of the latest GitHub release with their icon and
size, and installs one with a button: the watch downloads the `.so` (and its
`.pak` parts, and its language packs) straight to the card. Today that is
unzipping `apps.zip` by hand and uploading through Files. `aos_http.c`
already does HTTPS; the release assets would need a small index file.

### Updating the firmware from GitHub

About this watch says "v0.5.1 is out" and installs it: the same OTA path as
the portal's upload, fed from the release's `amoledos.bin` instead of a file
chosen by hand, and on trial for 30 s like every OTA. It needs the same
release index as the catalogue above.

### Recent apps

The last three or four apps opened, first in the launcher or as an automatic
folder, so the apps used every day stay at hand without arranging anything.
A small ring in the preferences, and one more kind of cell for
`aos_menu_root()`.
