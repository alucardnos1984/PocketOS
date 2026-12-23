# PocketOS

A standalone, pocket-sized operating system for the **Waveshare ESP32-S3-Touch-AMOLED-1.91-M**, focused on entertainment, gaming, practical utilities and wireless exploration.

> **Development status — 23 December 2026:** PocketOS has successfully booted its complete development firmware on the Waveshare V2 board. Diagnostic display tests passed; basic touch and motion sensing work. Runtime USB connectivity, cold boot reliability, storage and module validation remain open. A narrow-screen menu fix is built locally and awaits approval and physical testing. No stable release exists. **Do not flash the firmware from main.**
>
> Active development: [migration/esp-idf-6.1](https://github.com/alucardnos1984/PocketOS/tree/migration/esp-idf-6.1).

## Target hardware

| Component | Target |
| --- | --- |
| Board revision | V2, verified using factory SDMMC operation |
| Processor | ESP32-S3 v0.2 |
| Display | 1.91-inch AMOLED touchscreen, 240 × 536 |
| Flash | 16 MB |
| PSRAM | 8 MB |
| Connectivity | Wi-Fi and Bluetooth Low Energy |
| Motion sensor | QMI8658 |
| Expandable storage | 32 GB card tested with factory firmware; 8 GB minimum |
| Battery | Planned 3.7 V, 1000 mAh LiPo; disconnected pending charger verification |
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

The project inherits an extensive application and watchface collection from AmoledOS. All 115 modules passed static checks at the Phase 3.5 checkpoint (74 apps, 40 watchfaces, one loader test). The V2 geometry changes the compatibility identifier; a full rebuild and layout adaptation remain pending. Native C/C++ is the development direction; C++ loadable-module SDK support is planned, not implemented.

## Development roadmap

- [x] Establish ESP-IDF 6.1.1 development environment.
- [x] Resolve framework compilation and linking blockers in the local migration branch.
- [x] Complete dynamic module migration and compatibility enforcement (Phase 3.5).
- [x] Verify physical hardware and two matching 16 MiB factory reads (stored locally; second physical backup waived).
- [x] Verify V2 SDMMC operation using factory firmware.
- [x] Implement and publish V2 board support and diagnostic firmware.
- [x] Complete first diagnostic flash and display validation.
- [x] Investigate touch communication and correct inherited coordinate mapping.
- [x] Boot complete PocketOS firmware with clean settings.
- [ ] Validate narrow-screen menu correction, runtime USB and cold boots.
- [ ] Complete touch, IMU, storage, sleep and full firmware acceptance tests.
- [ ] Rebuild and physically validate modules for the final target geometry.
- [ ] Implement native C++ module SDK support.
- [ ] Adapt the interface and inherited applications.
- [ ] Expand games, utilities, wireless tools and entertainment.
- [ ] Verify battery charging safety and integrate the enclosure.

### Latest validation

| Check | Result |
| --- | --- |
| Phase 3.5 modules | 115/115 static checks; 21/21 QEMU compatibility-reader cases |
| Full firmware (5a42dde7) | 4,384,880 bytes; 16.4% slot free |
| Host unit tests | 28/28 |
| Full-build emulator compatibility cases | 19/19 |
| Initial diagnostic runtime | 62 minutes; no reset or crash; 96-byte free-memory variation |
| Display | Colours, portrait orientation, boundaries and brightness passed |
| Touch | Basic input works; mapping corrected; idle I2C NACKs and edge accuracy remain open |
| Full firmware | First physical boot successful; acceptance incomplete |
| Local menu fix (c63450d3) | Builds; 28/28 tests; not pushed or flashed |
| Runtime USB / cold boot | Connectivity failure and reported freeze under investigation |

Battery policy: approximately 300 mA preferred, at most 500 mA or the lower cell rating. Charging hardware is unverified. Store, OTA and manual firmware upload remain disabled in development builds. No stable release exists.

See the [development documentation](https://github.com/alucardnos1984/PocketOS/tree/migration/esp-idf-6.1/docs) for the published checkpoints. The latest reported local menu fix is not part of the published migration branch. Physical results are development observations, not release certification. The inherited inventory comprises 20 built-in apps, 74 dynamic apps, 7 built-in faces, 40 dynamic faces and one test module; individual adaptation and runtime validation remain pending.

## Development

The target framework is ESP-IDF 6.1.1, with C/C++ and LVGL. Migration work is being performed separately from the public main branch. Build and installation instructions for the new hardware will be published after validation.

## Security

See [SECURITY.md](SECURITY.md) for vulnerability reporting. Wireless tools are intended for legitimate diagnostics and authorized use.

## Credits and license

PocketOS is developed by Klimis Pepes as a fork of [AmoledOS](https://github.com/charliejgallo/ESP32S3_AmoledOS) by Charlie Gallo. The original project provides the firmware architecture, dynamic loader, applications and watchface foundation. Upstream documentation and historical screenshots describe the original hardware, not validated PocketOS functionality.

PocketOS is distributed under the [MIT License](LICENSE). Original copyright and third-party license notices remain applicable.
