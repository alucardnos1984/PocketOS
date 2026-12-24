# Pocket Underground: changelog

## 0.1.0-dev (2026-12-24): Phases 0 and 1

- Phase 0 report: hardware capabilities, integration, architecture, memory
  budget, graphics strategy.
- Portable core: state machine, fixed-step loop, touch gestures, tilt filter,
  save container, JSON reader, PCG32, career and settings records.
- PocketOS backend as the card module `underground.so` (`aos.underground`).
- Desktop backend and unit tests (271 checks, ASan + UBSan).
