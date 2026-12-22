# Product requirements

What PocketOS is meant to be, as approved by the owner (Klimis Pepes) at the
Phase 3.5 checkpoint on 2026-12-22. These are requirements and goals, not a
list of features that work today: what is implemented and verified is in
[PROJECT_STATUS.md](PROJECT_STATUS.md), and the order of the work is in
[ROADMAP.md](ROADMAP.md).

PocketOS is an independently developed fork of
[AmoledOS](https://github.com/charliejgallo/ESP32S3_AmoledOS), originally
created by Charlie Gallo. The inherited code and its documentation describe a
smartwatch; the requirements below replace that direction for PocketOS.

## The device

A **standalone handheld entertainment and utility device**. It is not a
smartwatch and not a phone accessory: nothing it does may need a phone.

| Component | Target |
| --- | --- |
| Board | Waveshare ESP32-S3-Touch-AMOLED-1.91-M |
| Processor | ESP32-S3 |
| Display | 1.91-inch AMOLED touchscreen, 240 × 536 |
| Flash | 16 MB |
| PSRAM | 8 MB |
| Connectivity | Wi-Fi and Bluetooth Low Energy |
| Motion sensor | QMI8658 |
| Storage | microSD, 8 GB minimum |
| Battery | 3.7 V, 1000 mAh LiPo |
| Enclosure | custom 3D-printed case |

**No additional electronic modules are planned.** Features must work with the
board as sold, the card and the battery. The board's published specification
lists no speaker or microphone. Audio features stay unconfirmed until the
hardware is inspected (see [PROJECT_STATUS.md](PROJECT_STATUS.md)).

## Priorities

In order:

1. **Gaming and entertainment**: native games, puzzles and arcade games,
   virtual companions and interactive visual effects.
2. **Retro emulation**, subject to performance and compatibility testing on
   the target.
3. **A Zuma-inspired marble shooter**: an original game in that genre, with
   its own art, levels and name, not a recreation of an existing title.
4. **Wi-Fi and BLE discovery and authorized diagnostics**: scanning, signal
   and channel information, and network diagnostics for networks and devices
   the user is entitled to examine.
5. **Clock, calendar, alarms, timers and everyday utilities.**
6. **Battery percentage, voltage, power management and system monitoring.**
7. **An app-oriented home screen**, with themes, wallpapers and optional
   screensavers.

### Excluded

- **Plants vs Zombies** and **Angry Birds** are excluded from the planned
  game selection.
- **No iPhone notifications and no smartphone notification mirroring.** The
  inherited ANCS and AMS features (notifications, call handling, phone music
  control) are outside the product direction.

## Storage and boot

| Where | What |
| --- | --- |
| Internal flash (16 MB) | core firmware, drivers, LVGL, essential services, the module loader, recovery, firmware update |
| microSD (≥ 8 GB) | optional native apps, games, emulators, ROMs, assets, media, themes and saved data |

- **The device boots, and its essential functions work, without a card.**
  Essential functions include the home screen, the clock, settings, battery
  status and recovery.
- Optional apps and games are dynamic modules on the card, loaded by the
  firmware's loader and checked against its build compatibility identifier
  ([MODULE-ABI.md](MODULE-ABI.md)). They are not linked into the firmware.

## Watchfaces

The inherited watchface collection (40 modules) is to be reviewed one by one:

- Useful designs become **apps, clock styles, home-screen widgets or
  screensavers**.
- Redundant designs are **removed, after the owner approves** each removal.

The candidate list is in [APP_INVENTORY.md](APP_INVENTORY.md).
**Neither the redesign nor any removal has started**: they wait for the
hardware port and for owner review.

## Programming languages (permanent policy)

| Area | Language |
| --- | --- |
| Core firmware, drivers and system services | **C** |
| Native apps, utilities and games | **C and C++**; C++ preferred for complex games and application logic |
| Native framework | **ESP-IDF** |
| User interfaces | **LVGL** |
| Host-side development, build automation, testing and analysis | **Python** |
| Optional on-device scripting | **Lua** (present today as the `lua` app) and **MicroPython** (not present) may remain optional |
| Web management interface | **HTML, CSS and JavaScript** |

- **Official apps must not depend on a Python or Lua runtime** unless the
  owner explicitly approves an exception.
- Choices are judged on **performance, memory efficiency, battery endurance,
  maintainability and memory safety**, in that spirit: no heavier runtime than
  a feature needs, and bounded, checked handling of untrusted input (files on
  the card, network data).
- **Native C++ modules must respect the module loader**: its ABI, the
  relocation types it applies, the runtime facilities the firmware exports,
  and the memory regions code and data may live in (no hardware atomics on
  PSRAM, for example).

  **The loader and module build do not support C++ modules yet.** The work
  needed is listed in [MODULE-ABI.md](MODULE-ABI.md#c-modules). Until it is
  done, every module is written in C.

## Security and distribution

- Firmware is not installed over the air or through the web portal in
  current builds. Every firmware installation path is off until a firmware
  authenticity design exists. See [DISTRIBUTION.md](DISTRIBUTION.md).
- PocketOS never fetches, installs or advertises upstream AmoledOS firmware
  or catalogues as its own.
- Wireless tools are for legitimate diagnostics and authorized use
  ([SECURITY.md](../SECURITY.md)).
