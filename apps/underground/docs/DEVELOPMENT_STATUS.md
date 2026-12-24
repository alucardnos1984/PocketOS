# Pocket Underground: development status

Last updated 2026-12-24.

| Phase | State | Notes |
| --- | --- | --- |
| 0. Repository and hardware investigation | **done** | [PHASE0_REPORT.md](PHASE0_REPORT.md) |
| 1. Portable game foundation | **done in software; board test pending** | |
| 2. Basic racing engine | **done in software; board test pending** | see below |
| 3. Initial graphics package | started: the art interface is in place, the pipeline is next | [ASSET_PIPELINE.md](ASSET_PIPELINE.md) |
| 4–13 | not started | |

The board has no microSD card yet; the owner will run the device tests later.
Until then everything is tested on the host and in the simulator, and no
result here comes from the board.

## Phase 2: what exists

From the title, **TEST DRIVE** picks any of the five factory cars (with or
without a development NOS kit, with or without traffic, at 65 % or 100 %
condition), shows its measured figures, and races two laps of **Harbor
Loop**, the 4.1 km development circuit.

| Item asked for | Where | State |
| --- | --- | --- |
| Pseudo-3D road | `pu_render.c` | segment projection, a row table, band rendering; Turbo's technique |
| Curves and elevation | `pu_track.c`, `pu_render.c` | eased bends of 60–400 m radius; cosine hills and dips; crests hide what is behind them |
| Automatic acceleration | `pu_race.c` | full throttle while racing |
| Tilt steering | `pu_input.c` → `pu_race.c` | the Phase 1 filter; steering asks for a lateral acceleration, capped by the tyres |
| Touch-and-hold braking | `pu_input.c` → `pu_car.c` | the Phase 1 gesture machine; brake force capped by grip, with load transfer |
| Double-tap NOS | `pu_race.c`, `pu_car.c` | one 2.5 s burst per double tap; refused, with a message, without a kit or with an empty bottle |
| Basic vehicle physics | `pu_car.c` | torque curve, boost with lag, gearbox, traction and wheelspin, drag, rolling resistance, slope, brakes, downforce, the friction circle, power oversteer |
| Automatic gear shifting | `pu_car.c` | up near the limiter, down when the lower gear has room; shift time with no drive |
| Collision detection | `pu_race.c` | lamps, palms, signs and bend markers stop the car hard; barriers are walls you scrape along; traffic: rear-end, being rear-ended, side swipes; the edge of the world |
| Roadside scenery | `pu_track.c`, `pu_art.c` | three zones (downtown, harbor, highway) with their own props and road colours; start gantry; bend chevrons; a parallax night sky and skyline |
| Racing HUD | `pu_hud.c` | lap, lap time, best, total, lap progress with checkpoints, speed, gear, rev bar, NOS gauge, boost, countdown, messages, pause button |
| A complete test track | `pu_track.c` | Harbor Loop: 818 segments, 1,114 props, 3 checkpoints, 2 laps |

**The physics is built for every planned upgrade.** A car is a factory spec
plus `pu_mods_t`, the sum of whatever is installed: torque per rpm band,
redline, mass, weight distribution, drag, downforce, rolling resistance,
grip (dry and wet), brakes, shift time, final drive, gear spread, tyre size,
steering, stability, boost (pressure, lag, onset), NOS (power, capacity),
reliability and drivetrain. Parts in Phase 6 only fill that struct;
`pu_car_build()` turns it into the effective spec, and the same
`pu_car_step()` drives the race and `pu_car_measure()` (0–100, 0–200,
quarter mile, top speed, 100–0, lateral grip), so a part's preview cannot
disagree with the road. The tests move each quantity and check the figures
move the right way.

**The five cars** follow the inspirations in the owner's specification, with
fictional names and numbers chosen for their class (GAME_DESIGN.md has the
measured figures).

**Temporary art.** Everything in the race is painted by code at load time
(`pu_art.c`), as the owner allowed for Phase 2. It is replaced in Phase 3;
the sprite structure (image + size in metres + ground anchor) and the
renderer stay.

## Phase 2 acceptance

| Criterion | Status |
| --- | --- |
| The race is drivable and complete | **met on the host and in the simulator**: an autopilot drives two laps of Harbor Loop without crashing; the simulator runs the race through the real backend, pause and quit included |
| Physics supports every planned upgrade without a rewrite | **met in design and tests**: every Phase 6 quantity is a field of `pu_mods_t`; each tested |
| Stable 30 fps minimum, 60 preferred | **not measured**: needs the board (K3). The pipeline is Turbo's (worker on core 0, three frames, bands in internal RAM); pushes are capped at 60 a second |
| A frame drawn in bands is identical to the whole frame | **met**: compared every 97th frame over 70 s of racing |
| No leaks | **met on the host**: twenty races in and out, a game destroyed mid-race; allocation counts back to zero |

## Next

1. Phase 3: the asset pipeline (`tools/pack_assets.py`, the runtime image
   format and its loader), then the art itself: the cars from behind in
   three frames, the garage, downtown, harbor and highway sets, the road
   textures, the HUD and the font.
2. When the board has a card: the device checklist in TEST_REPORT.md.
