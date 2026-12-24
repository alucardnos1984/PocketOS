# Pocket Underground: development status

Last updated 2026-12-24.

| Phase | State | Notes |
| --- | --- | --- |
| 0. Repository and hardware investigation | **done** | [PHASE0_REPORT.md](PHASE0_REPORT.md) |
| 1. Portable game foundation | **done in software; board test pending** | see below |
| 2. Basic racing engine | next | |
| 3–13 | not started | |

## Phase 1: what exists

- The portable core (C99, float only, no OS headers): state machine with a
  fixed 60 Hz step, a touch gesture machine (brake hold / double-tap NOS /
  pause button / menu taps and drags), a tilt filter (calibration, dead zone,
  sensitivity, max steering, smoothing, shock rejection, axis mapping), a save
  container with CRC and `.tmp`/`.dat`/`.bak` rotation, a JSON reader for the
  card's data files, a seeded PCG32, counted memory, the starting career
  record (Chronos D88, $500, REP 0, 65 %) and the settings record.
- Screens with development artwork: title, new-career confirmation, the
  career's first screen, controls (sensitivity, dead zone, smoothing, invert,
  calibrate, developer overlay), and an input test scene (a placeholder road,
  steering bar, brake lights, NOS counter, pause menu).
- The PocketOS backend as a card module: `underground.so`, 41,156 B, ABI 3,
  56 imports all in the firmware's table, compatibility identifier
  `PCOMPAT1-93f75a5a…` (the current one), 0 warnings.
- The desktop backend and 271 unit checks under AddressSanitizer and UBSan.

## Phase 1 acceptance

| Criterion | Status |
| --- | --- |
| Core compiles independently of hardware drivers | **met**: compiled alone with `-std=c99 -Wpedantic -Werror` |
| Launches and exits cleanly | **met on the host** (EXIT and back paths); simulator and board: see TEST_REPORT.md |
| Repeated launches do not leak | **met on the host**: 50 open/close cycles, platform allocation count back to 0; board: pending |
| Deterministic RNG, unit testing | **met** |

## Waiting on the owner

- Orientation decision (landscape recommended).
- How to checkpoint these files in git (another session's staged work is in
  the index).
- Approval for the board steps: copying the module and the card package,
  then launch/exit, IMU axes and frame-time measurements.
