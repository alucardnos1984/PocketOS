# Pocket Underground: changelog

## 0.3.0-dev (2026-12-24): Phase 3 in part, the final ESP32 checkpoint

- Art tools and masters for the five cars, traffic, the three Harbor Loop
  zones, effects and the interface; `tools/pack_assets.py` and the PUA1 packs.
- `pu_pack`, `pu_carart`; `pu_art` loads the packs with the painted art as
  fallback; the renderer's textures, lights, reflections, particles, flames,
  speed lines, rain and three quality levels.
- The game's font, `pu_ui` and the new HUD; LOOK and WEATHER in the test drive.
- Fix: layer overlays read their colour bytewise (a misaligned 16-bit load
  that would fault on the ESP32-S3).
- 1,196 unit checks. ESP32 development stops here; see DEVELOPMENT_STATUS.md.

## 0.2.0-dev (2026-12-24): Phase 2, the racing engine

- Vehicle model (`pu_car`): factory specs for the five cars, a modifier
  struct for every planned upgrade, effective-spec building with condition,
  the physics step, automatic gearbox, boost, NOS, and measured figures.
- Tracks (`pu_track`): sections with eased bends and hills built into 5 m
  segments with zone props; Harbor Loop, the 4.1 km development circuit.
- Races (`pu_race`): countdown, laps, checkpoints, finish, traffic,
  collisions with props, barriers, traffic and the world's edge.
- Renderer (`pu_render`): projection pass and band renderer, after Turbo;
  temporary procedural art (`pu_art`); the racing HUD (`pu_hud`).
- TEST DRIVE on the title: car, NOS kit, traffic and condition, with
  figures; race, pause, restart, results.
- PocketOS backend: the game runs in a worker on core 0; frames are drawn in
  24-row bands rotated straight into three portrait frames; touch and IMU
  handed over through a ring and a sequence-numbered sample.
- 1,194 unit checks.

## 0.1.0-dev (2026-12-24): Phases 0 and 1

- Phase 0 report: hardware capabilities, integration, architecture, memory
  budget, graphics strategy.
- Portable core: state machine, fixed-step loop, touch gestures, tilt filter,
  save container, JSON reader, PCG32, career and settings records.
- PocketOS backend as the card module `underground.so` (`aos.underground`).
- Desktop backend and unit tests (271 checks, ASan + UBSan).
