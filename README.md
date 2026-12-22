# PocketOS

A standalone, pocket-sized operating system for the **Waveshare ESP32-S3-Touch-AMOLED-1.91-M**, focused on entertainment, gaming, practical utilities and wireless exploration.

> **Development status:** Work in progress. The ESP-IDF 6.1.1 migration and module stabilization (Phase 3.5) are complete and reviewed on the [`migration/esp-idf-6.1`](https://github.com/alucardnos1984/PocketOS/tree/migration/esp-idf-6.1) branch. The firmware and all 115 modules build and pass static checks, and the firmware's module compatibility check passes in an emulator. The target hardware port has not started, and nothing has been validated on the physical board. Firmware installation over the network is disabled. Do not flash the current firmware onto the target board.

## Target hardware

| Component | Target |
| --- | --- |
| Processor | ESP32-S3 |
| Display | 1.91-inch AMOLED touchscreen, 240 × 536 |
| Flash | 16 MB |
| PSRAM | 8 MB |
| Connectivity | Wi-Fi and Bluetooth Low Energy |
| Motion sensor | QMI8658 |
| Expandable storage | microSD, 8 GB minimum planned |
| Battery | 3.7 V, 1000 mAh LiPo |
| Enclosure | Custom 3D-printed case |

## Product direction

PocketOS is designed as a standalone handheld, not a smartwatch or phone accessory.

- Native games, including a planned Zuma-inspired marble shooter, puzzles and arcade games.
- Retro emulation, subject to performance and compatibility testing.
- Clock, calendar, alarms, timers, calculator and everyday utilities.
- Wi-Fi and BLE discovery and authorized network diagnostics.
- Virtual companions, interactive visual effects and media tools.
- Battery percentage, voltage, power management and system diagnostics.
- Application-oriented home screen, themes, wallpapers and optional screensavers.

No additional electronic modules are planned. Plants vs Zombies and Angry Birds are not part of the planned game selection.

The inherited watchface collection will be evaluated for conversion into applications, clock styles, widgets or screensavers. Redundant designs and smartphone notification mirroring, including iPhone-specific integration, are intended for removal after owner review. No redesign or removal has started.

These are product goals, not a list of verified PocketOS features. The full requirements are in [docs/PRODUCT_REQUIREMENTS.md](docs/PRODUCT_REQUIREMENTS.md).

## Architecture

The core firmware, essential services, drivers, recovery and OTA functionality reside in internal flash. The planned microSD application ecosystem stores optional applications, games, assets, media and saved data. The device must boot and offer its essential functions without a card. PSRAM provides suitable runtime working memory. Applications are dynamic modules: the firmware refuses any module that does not carry its exact build compatibility identifier ([docs/MODULE-ABI.md](docs/MODULE-ABI.md)).

The project inherits an extensive application and watchface collection from AmoledOS. Compatibility with the new toolchain and target display is being evaluated.

## Development roadmap

- [x] Establish ESP-IDF 6.1.1 development environment.
- [x] Resolve framework compilation and linking blockers in the local migration branch.
- [x] Complete dynamic module and ABI migration (115/115 modules; build compatibility identifier).
- [x] Validate memory usage and firmware images (static and emulator validation).
- [x] Separate the Store and OTA from upstream AmoledOS, and disable every firmware installation path until firmware authenticity is designed.
- [ ] Port display, touch, sensors, storage and power management to the target board.
- [ ] Back up factory firmware and validate on physical hardware.
- [ ] Adapt the interface and inherited applications.
- [ ] Expand games, utilities, wireless tools and entertainment.
- [ ] Optimize battery life and integrate the enclosure.

The migration work is on the `migration/esp-idf-6.1` branch, not on `main`. A successful build does not mean the firmware is ready for installation. See [docs/ROADMAP.md](docs/ROADMAP.md) for the next steps.

## Development

The framework is ESP-IDF 6.1.1. The languages are a permanent project policy:

| Area | Language |
| --- | --- |
| Core firmware, drivers and system services | C |
| Native apps, utilities and games | C and C++; C++ preferred for complex games and application logic |
| User interfaces | LVGL |
| Host-side tools, build automation, testing and analysis | Python |
| Web management interface | HTML, CSS and JavaScript |
| Optional on-device scripting | Lua or MicroPython |

Official apps do not depend on Python or Lua runtimes unless explicitly approved. Native C++ modules must respect the module loader's ABI, relocations, exported runtime and memory regions. The loader does not support C++ modules yet ([docs/MODULE-ABI.md](docs/MODULE-ABI.md#c-modules)).

Build instructions for the migration branch are in [docs/BUILDING.md](docs/BUILDING.md). Installation instructions for the new hardware will be published after validation.

Project documents:

- [Project status](docs/PROJECT_STATUS.md)
- [Product requirements](docs/PRODUCT_REQUIREMENTS.md)
- [Roadmap](docs/ROADMAP.md)
- [Application inventory](docs/APP_INVENTORY.md)
- [Architecture](docs/ARCHITECTURE.md)
- [Module ABI](docs/MODULE-ABI.md)
- [Distribution and security of updates](docs/DISTRIBUTION.md)

## Security

See [SECURITY.md](SECURITY.md) for vulnerability reporting. Wireless tools are intended for legitimate diagnostics and authorized use.

## Credits and license

PocketOS is developed by Klimis Pepes as a fork of [AmoledOS](https://github.com/charliejgallo/ESP32S3_AmoledOS) by Charlie Gallo. The original project provides the firmware architecture, dynamic loader, applications and watchface foundation. Upstream documentation and historical screenshots describe the original hardware, not validated PocketOS functionality.

PocketOS is distributed under the [MIT License](LICENSE). Original copyright and third-party license notices remain applicable.
