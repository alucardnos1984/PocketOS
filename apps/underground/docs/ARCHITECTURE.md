# Pocket Underground: architecture

## Layers

```text
+--------------------------------------------------------------+
| Game core (portable C99, float only)                         |
|   pu_game    states, fixed 60 Hz step, screens, autosave     |
|   pu_input   touch gesture machine, tilt filter              |
|   pu_save    save container      pu_profile  career, settings|
|   pu_json    data files          pu_util     mem, rng, crc   |
|   pu_gfx     surface, bands, images, developer font          |
|   pu_car     specs, upgrade modifiers, physics, figures      |
|   pu_track   sections -> segments, props, Harbor Loop        |
|   pu_race    rules, laps, traffic, collisions                |
|   pu_render  projection pass, band renderer                  |
|   pu_art     sprites (Phase 2: painted by code)              |
|   pu_hud     the racing HUD                                  |
|   (later)    rivals, missions, tuning, damage, story...      |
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
- Or the same frame in parts, for a backend that draws in bands:
  `pu_game_begin(w, h)` (steps, prepares the race view), `pu_game_draw(band)`
  any number of times (changes nothing), `pu_game_end()` (statistics).
  A band is a `pu_surface_t` made with `pu_surface_band()`: drawing uses frame
  coordinates and touches only the band's rows.
- `pu_game_touch_at(kind, x, y, t)` carries the time of the touch, for a
  backend that hands touches over from another thread.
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

## Vehicles

`pu_car.c`. Three layers, so every upgrade is data:

1. `pu_car_spec_t`, the factory car: mass and its distribution, centre of
   gravity, drivetrain, a torque curve at 1,000 rpm steps, idle and redline,
   gears and final drive, shift time, driveline efficiency, tyre radius and
   grip (dry, wet), drag and downforce areas, rolling resistance, brakes,
   wheelbase, steering lock, stability, size, boost (pressure, lag, onset),
   NOS (power, capacity), reliability, damage resistance, tuning potential.
2. `pu_mods_t`, the sum of the installed parts: a multiplier per torque
   point, additions and multipliers for each quantity above, a drivetrain
   override. `pu_mods_identity()` is stock.
3. `pu_car_build(spec, mods, condition)`: the effective spec, sanitised (a
   hostile mod cannot make a NaN or a zero ratio). Condition 0..1 scales
   power (to 82 %) and grip (to 92 %).

`pu_car_step()` (60 Hz, SI units): NOS request; the gearbox; engine rpm from
the wheels (a slipping clutch from rest); boost following its target with
the turbo's lag; drive force through the gears; traction from the driven
axle's load with transfer and downforce, shared with cornering (friction
circle), excess as wheelspin; drag, rolling resistance (×5 off the road),
slope, brakes capped by grip, engine braking. Laterally, relative to the
road: the steering asks for a lateral acceleration (capped by the steering
geometry at low speed and by the tyres above it, the excess reported as
slip); a rear-driven car spinning its wheels in a turn gains yaw (power
oversteer, the drift state); the road's curvature turns under the car; with
the wheel centred the car straightens at its stability rate.
`pu_car_measure()` runs the same step for the figures.

## Tracks and races

`pu_track.c`: sections (ease-in, hold, ease-out segments; curvature; rise;
zone) are built into 5 m segments once at load. Curvature is physical
(1/m) and shared by the physics and the renderer. Props are placed by each
zone's rules with a seed, counted then filled, and kept per segment.

`pu_race.c`: countdown, laps and checkpoints on an unwrapped distance,
finish and coast-down, traffic (lanes, speeds, keeping a gap, lane changes,
respawning ahead in the haze), collisions. It knows nothing of drawing or
touch: a `pu_race_input_t` per step in, `PU_RACE_EV_*` bits out.

## The race on screen

`pu_render.c`, after Turbo:

1. `pu_render_prepare()`, once a frame: projects up to 160 segments
   (800 m) ahead of a camera 6.5 m behind the car; bends by accumulating
   offsets (`dx += curvature · L²`); hills by drawing only the rows above the
   highest row drawn so far; segments cut at the near plane. The result is
   a table with one entry per screen row (segment, road centre and half
   width, zone, parity, fog step) and a draw list, far to near, of sprites
   and barrier walls, each with the row below which a nearer crest hides it.
   Traffic is bucketed into its segment and drawn before that segment's
   props.
2. `pu_render_band()`, any number of times: background rows (a wrapping
   sky and a keyed skyline, both turning with the road), road rows (ground,
   rumble strips, road, edge and lane lines, the checkered start), the draw
   list, the player's car and its effects (brake lights, NOS flames, smoke,
   sparks). It reads the tables and changes nothing.

Colours are precomputed per zone, parity and fog step. Sprites are images
with a size in metres and a ground anchor; the blitter scales them
nearest-neighbour with a colour key and optional fog.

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
- Threads: a worker on core 0 at priority 3 owns the game. It takes a free
  frame of three, takes the input LVGL handed over, runs `pu_game_begin`,
  draws 24-row bands (536 × 24 × 2 = 25.7 KB in internal RAM) and rotates
  each straight into the frame (USB-C left: panel `(x, y)` shows logical
  `(535 − y, x)`), byte-swapped for the panel, then marks the frame ready.
  Once a second it gives one tick to the idle task.
- LVGL's task: a 16 ms timer reads the IMU (at most every 15 ms) and pushes
  the newest ready frame with `aos_hal_display_blit()`; older ready frames
  are dropped; the frame on the panel stays untouched until the next one
  replaces it. Without blit (the simulator) the frame is byte-swapped into an
  LVGL canvas.
- Hand-over: touches go through a 64-entry ring with their time (moves are
  dropped first if it fills); the IMU sample through a sequence number (odd
  while written); back and hide as counters and flags. `ug_back` answers
  from the state the worker published. LVGL never touches the game; the
  worker never touches LVGL or the SPI.
- Memory: three frames (3 × 257 KB) in PSRAM, the band in internal RAM, a
  race ~810 KB (track, art, tables), the game's own blocks ~6 KB.
- Exiting: the core asks; the next timer tick calls `aos_ui_back()` and
  touches nothing after it (the app is destroyed inside that call).
