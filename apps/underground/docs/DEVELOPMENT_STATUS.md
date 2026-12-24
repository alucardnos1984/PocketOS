# Pocket Underground: development status

Last updated 2026-12-24.

| Phase | State | Notes |
| --- | --- | --- |
| 0. Repository and hardware investigation | **done** | [PHASE0_REPORT.md](PHASE0_REPORT.md) |
| 1. Portable game foundation | **done in software; board test pending** | |
| 2. Basic racing engine | **done in software; board test pending** | see below |
| 3. Initial graphics package | **partly done (about two thirds); stopped at a checkpoint** | see "Final ESP32 checkpoint" below |
| 4–13 | not started | |

**ESP32 development of Pocket Underground stopped on 2026-12-24.** The
project continues as Pocket Racing Underground for Android and Windows
(github.com/alucardnos1984/Pocket-Racing-Underground), which takes over this
portable core, its assets and its tools. This folder is kept unchanged as the
ESP32 version's record; no further ESP32 features are planned.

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

## Final ESP32 checkpoint (2026-12-24)

Phase 3 stopped at the nearest safe point: everything below builds, and the
host tests pass; nothing was tried on the board.

**Done in Phase 3**

- Art tools (`tools/art`, Python standard library only): a software 3D
  renderer for the five cars and three traffic models (five race views each,
  plus a side view for the garage and a front three-quarter view for the
  dealership), with layers for spoilers, body kits, rims, damage, lamps and
  underglow, and the paint kept apart as a shade per pixel. The downtown,
  harbor and highway props, skylines, sky and road textures; the NOS and turbo
  flames, glow, smoke and streak masks; the title, Grandpa's garage, the
  dealership and loading backgrounds, the logo and 16 component icons.
  Masters at twice the game's size in `assets_src/`.
- `tools/pack_assets.py`: the PUA1 packs (nine, 11.7 MB) and a manifest in
  `card/games/pocket_underground/assets/`, every entry with its CRC-32.
- Runtime: `pu_pack` (reads and checks packs), `pu_carart` (composes a car
  from its layers and any paint), `pu_art` (loads the packs when a race loads,
  falls back to the built-in painted art for anything missing or damaged).
- Renderer: textured road and ground with mip levels and zone fog, zone
  blending, lamp and sign glows, light pools and wet-road reflections, the car
  drawn 1:1 with underglow and lamps, smoke, sparks, NOS and turbo flames,
  speed lines, rain; LOW / MEDIUM / HIGH graphics quality in Controls.
- The game's font (10x14, outlined, nothing smaller than 14 px), the
  interface look (`pu_ui`: panels, meters, rank badges, rows) and the new HUD.
- Test drive: LOOK (stock, street, tuner, widebody, damaged) and WEATHER.

**Not done when it stopped**

- The menu screens with the packed backgrounds (title, garage, dealership,
  loading): the art is packed, the screens still use the development style.
- The improved PocketOS launcher icon.
- Pack corruption tests (truncated, bad CRC, missing) and a test of the
  painted fallback with no card; the simulator screenshots of the new art.
- Phase 3's visual review in the simulator; the review so far was of host
  screenshots (`tests/run_tests.sh --shots`).
- All board tests (K2, K3, K10, K11 and the Phase 1–3 board checks).

**Verified at the checkpoint**

- Host tests: 1,196 checks, 0 failed (`sh tests/run_tests.sh`, WSL, gcc).
- ESP-IDF 6.1.1 module build: `underground.so` 108,868 B, ABI 3, 70 symbols,
  no warnings (`tools/build_apps.ps1 -Modules underground`). Not loaded on the
  board.
- Race memory on the host: 2,057 KB with the packed art.
