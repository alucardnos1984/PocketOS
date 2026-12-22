# PocketOS

A standalone, pocket-sized operating system for the **Waveshare ESP32-S3-Touch-AMOLED-1.91-M**, focused on entertainment, gaming, practical utilities and wireless exploration.

> **Development status:** Work in progress. The ESP-IDF 6.1.1 migration has produced a successful firmware build in the local development branch. Dynamic module migration is underway. The target hardware port and physical-device validation are not complete. Do not flash the current firmware onto the target board.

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

The inherited watchface collection will be evaluated for conversion into applications, clock styles, widgets or screensavers. Redundant designs and smartphone notification mirroring, including iPhone-specific integration, are intended for removal.

These are product goals, not a list of verified PocketOS features.

## Architecture

The core firmware, essential services, drivers, recovery and OTA functionality reside in internal flash. The planned microSD application ecosystem stores optional applications, games, assets, media and saved data. PSRAM provides suitable runtime working memory. Dynamic module loading and firmware/module compatibility checks are core architectural objectives.

The project inherits an extensive application and watchface collection from AmoledOS. Compatibility with the new toolchain and target display is being evaluated.

## Development roadmap

- [x] Establish ESP-IDF 6.1.1 development environment.
- [x] Resolve framework compilation and linking blockers in the local migration branch.
- [ ] Complete dynamic module and ABI migration.
- [ ] Validate memory usage and firmware images.
- [ ] Port display, touch, sensors, storage and power management to the target board.
- [ ] Back up factory firmware and validate on physical hardware.
- [ ] Adapt the interface and inherited applications.
- [ ] Expand games, utilities, wireless tools and entertainment.
- [ ] Optimize battery life and integrate the enclosure.

The successful local build does not imply that the public main branch contains all migration changes or that the firmware is ready for installation.

## Development

The target framework is ESP-IDF 6.1.1, with C/C++ and LVGL. Migration work is being performed separately from the public main branch. Build and installation instructions for the new hardware will be published after validation.

## Security

See [SECURITY.md](SECURITY.md) for vulnerability reporting. Wireless tools are intended for legitimate diagnostics and authorized use.

## Credits and license

PocketOS is developed by Klimis Pepes as a fork of [AmoledOS](https://github.com/charliejgallo/ESP32S3_AmoledOS) by Charlie Gallo. The original project provides the firmware architecture, dynamic loader, applications and watchface foundation. Upstream documentation and historical screenshots describe the original hardware, not validated PocketOS functionality.

PocketOS is distributed under the [MIT License](LICENSE). Original copyright and third-party license notices remain applicable.
