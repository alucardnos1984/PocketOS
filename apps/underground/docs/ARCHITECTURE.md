# Pocket Underground: architecture

## Layers

```text
+--------------------------------------------------------------+
| Game core (portable C99, float only)                         |
|   pu_game    states, fixed 60 Hz step, screens, autosave     |
|   pu_input   touch gesture machine, tilt filter              |
|   pu_save    save container      pu_profile  career, settings|
|   pu_json    data files          pu_util     mem, rng, crc   |
|   pu_gfx     surface, primitives, developer font             |
|   (Phase 2+) road, physics, AI, traffic, missions, tuning... |
+-------------------------- pu_platform.h ---------------------+
| Backends                                                     |
|   pu_pocketos.c   PocketOS card module (LVGL, aos_hal)       |
|   pu_host.c       desktop tests, screenshots                 |
|   (later)         Android NDK                                |
+--------------------------------------------------------------+
```

**Rule:** no file of the core includes anything but the C standard library
and the core's own headers. `tests/run_tests.sh` compiles the core alone, as
C99, with `-Wpedantic -Wdouble-promotion -Werror`, before the tests.

## The contract with a backend

- `pu_game_create(platform, cfg)` once; `pu_game_destroy` once. The core
  allocates only through `platform->alloc`, counted (`pu_mem_t`); a test opens
  and closes the game fifty times and checks the platform's count is zero.
- `pu_game_touch(kind, x, y)` and `pu_game_accel(ax, ay, az)` as input
  arrives, in logical coordinates and raw device-frame g.
- `pu_game_frame(surface)` whenever the backend can show a frame. The core
  steps its simulation at a **fixed 60 Hz** to the platform clock (at most 5
  steps per frame; beyond that it counts dropped steps instead of spiralling),
  then draws once. Returns false when the player chose to leave.
- `pu_game_back()` for the OS's back; `pu_game_suspend()` when hidden (pauses,
  saves).
- All of these from one thread at a time.

## Logical coordinates

The surface's size is the backend's choice (536 × 240 on PocketOS, anything on
Android). Layout code takes the size from the surface and a unit
`u = max(1, min(w, h) / 120)`; nothing is positioned in absolute pixels. The
tests draw every screen at 536 × 240, 240 × 536, 160 × 128, 1280 × 720 and
64 × 48 under AddressSanitizer.

## Input

Touch (`pu_input.c`), one finger:

| Mode | Gesture | Result |
| --- | --- | --- |
| race | hold | brake, from 60 ms after touch-down until release |
| race | two short touches, second within 280 ms of the first's release | NOS, at the second touch-down; that touch never brakes |
| race | a touch that starts on the pause button | pause on release inside it; never brake or NOS |
| menu | short touch, little movement | tap at its position |
| menu | movement beyond the slop | drags (scrolling) |

The worst braking a double tap can cause is the first touch's length minus the
brake delay (< 120 ms with the defaults). All timings are settings, sanitised
on load.

Tilt: `roll = atan2(lateral, sqrt(other1² + other2²))`, so pitching the device
does not steer. Calibration stores a centre; then the dead zone, the
sensitivity (degrees for full lock), the maximum steering and a
time-normalised smoothing (`k = 1 - s^(dt·60)`). Samples outside 0.4–2 g are
shocks and are ignored. Which raw axis is lateral, and its sign, come from the
backend's default, `config/controls.json`, and the player's Invert setting.

## Saves

`pu_save.c`: a 24-byte header (magic, schema, kind, seq, length, payload CRC,
header CRC) and a payload serialised field by field in little-endian, so a
save moves between platforms. Writing goes `.tmp` → read back and verify →
the old `.dat` becomes `.bak` (only if it is itself valid) → `.tmp` becomes
`.dat`. Reading takes the valid copy with the highest seq among the three. The
tests cut the power in the middle of the write and between the renames,
corrupt headers and payloads, truncate files and append bytes.

Schemas: career 1, settings 1. A newer game reads every older schema; an older
game refuses a newer one.

## PocketOS backend

- Card module `underground.so`, id `aos.underground`, flags `KEEP_AWAKE |
  FULLSCREEN | NO_SWIPE | LONG_DRAG | PERFORMANCE`.
- Storage: stdio under `<card>/games/pocket_underground`; without a card the
  game runs and says progress will not be saved.
- Frame: the core draws 536 × 240; `present_into()` rotates it onto the
  240 × 536 panel (USB-C left: panel `(x, y)` shows logical `(535 − y, x)`) in
  8-row tiles, byte-swapping for the panel; `aos_hal_display_blit()` pushes it
  from two alternating buffers. In the simulator, blit is unavailable and the
  same buffer feeds an LVGL canvas.
- Phase 1 renders in the LVGL timer (33 ms). Phase 2 moves rendering into a
  worker on core 0 at priority 3–5 with a three-frame ring, as Turbo does
  (APP-GUIDE.md 6.8), and draws bands straight into the panel's orientation.
- Exiting: the core asks; the next timer tick calls `aos_ui_back()` and
  touches nothing after it (the app is destroyed inside that call).
