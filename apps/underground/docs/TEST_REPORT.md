# Pocket Underground: test report

Results are kept apart by where they ran. **Nothing has run on the physical
board.**

## Host (WSL Ubuntu 24.04, gcc 13.3), 2026-12-24

`sh tests/run_tests.sh`: the core compiled alone (`-std=c99 -Wall -Wextra
-Wpedantic -Wshadow -Wdouble-promotion -Wformat=2 -Wcast-align
-Wstrict-prototypes -Werror`), then the tests with AddressSanitizer and UBSan.

**1,194 checks, 0 failed** (Phase 1 had 271; most of the new ones are the
band-versus-frame comparisons and the per-segment track checks).

| Area | What is checked |
| --- | --- |
| PCG32 | same seed and stream give the same sequence; the published first output for (42, 54); unbiased ranges; floats in [0, 1) |
| CRC-32, serialisation | the standard check value; chaining; little-endian layout; overflow and underflow flags; cut strings skipped cleanly |
| JSON | nested objects and arrays, escapes and `\u00e9`, numbers as int and float, defaults; errors with their line: trailing comma, unterminated, `01`, bad word, text after the document, too few tokens, nesting 100 deep; a byte order mark |
| Touch (race) | a hold brakes after 60 ms for its whole length; a double tap fires NOS once with ≤ 35 ms of braking; the second touch of a double tap never brakes even held 1.5 s; slow taps and long-then-short are not NOS; the pause button only pauses, also right after a tap; sliding off it cancels; a slide is a hold; cancel and mode switch release the brake |
| Touch (menu) | tap position; drags sum to the movement; a long press is not a tap; the event queue drops rather than overflows |
| Tilt | centre, full lock both ways, dead zone, half lock, pitch does not steer, calibration, shock and zero reads rejected, max steering and inversion, time-normalised smoothing (30 Hz = 120 Hz), sanitising nonsense settings |
| Saves | round trip; newest seq wins; damaged payload or header falls back to `.bak` and reports it; both damaged = corrupt; power cut while writing `.tmp`; cut between the renames (`.tmp` read as newest, then cleaned up); truncated `.tmp`; appended bytes; wrong kind; buffer too small; erase; no card |
| Profile | the starting career ($500, REP 0, Chronos D88 at 65 %); round trip; a newer schema and short data refused; a career without the Chronos refused; settings round trip |
| Game | title → new career (saved) → back → continue in a new session; new career over an existing one asks first; EXIT returns false and asks the platform to leave; input test pause/resume; a damaged save falls back to the backup, and with both damaged the title offers no Continue and asks before overwriting |
| Lifecycle | 50 open/close cycles alternating card/no card and orientation: platform allocations return to zero every time; every screen drawn at 536 × 240, 240 × 536, 160 × 128, 1280 × 720 and 64 × 48 under ASan |
| Fixed step | 100 frames of 20 ms = 120 ± 1 steps; a 5 s stall runs 5 steps and counts ~295 dropped |
| controls.json | a valid file is applied; a broken one is reported and ignored |
| Car | the five factory cars within their class (0–100, quarter mile, top speed, 100–0); the stock Chronos has no NOS; each upgrade quantity (torque, mass, drag, brakes and grip, boost, shift time, condition) moves the figures the right way; hostile mods are sanitised, never NaN; the gearbox climbs without hunting and never passes the limiter; braking to a stop, never backwards; NOS: never without a kit, a burst pulls harder over its 2.5 s, the bottle runs dry and then refuses; a bend pushes a car with a straight wheel to the outside, steering holds the line |
| Track | Harbor Loop's size, laps, props, checkpoints; the loop meets itself in height; no jump in height or curvature between segments; wrapping at both ends; the same description makes the same track; nonsense refused without leaking |
| Race | the countdown (two ticks, car held, then GO); a double tap without a kit is refused with its event; two laps on an autopilot: one lap event, six checkpoints, a best lap, no crash, then the car stops by itself after the line; a lamp post at 30 m/s is a crash that leaves < 15 m/s; a slow car ahead is hit and never passed through; the same inputs make the same race, traffic included; with a kit, NOS fires and burns |
| Renderer | for 70 s of racing with traffic, every 97th frame drawn whole and drawn as ten 24-row bands in separate buffers are byte-identical; the draw list never overflows; race memory under 1.5 MB (784 KB measured); other sizes and aspect ratios under ASan |
| Game race | title → TEST DRIVE → START by taps; countdown, driving, a hold; the pause button and back; quit gives back every byte; twenty races in and out with no growth; destroyed mid-race with nothing left |

Two defects were found by these tests and fixed: a slide that turned a touch
into a hold before the brake delay did not brake until the finger moved
again; and saving over a damaged `.dat` used to rotate it into `.bak`,
destroying the good backup.

Phase 2 defects found by the tests and fixed: the finish line raised a
spurious checkpoint; a barrier's lit top edge was drawn at the top of every
band it crossed; tyre smoke above the car was drawn only in the bands that
held the car.

### Measured car figures (host, `pu_car_measure`, 100 % condition)

| Car | Peak power | Peak torque | 0–100 km/h | ¼ mile | Top speed | 100–0 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Chronos D88 | 98 kW | 198 Nm | 8.4 s | 16.4 s | 202 km/h | 41 m |
| Kairo EK-R | 140 kW | 160 Nm | 6.4 s | 14.8 s | 229 km/h | 37 m |
| Mizuno Roadster | 92 kW | 135 Nm | 7.5 s | 15.5 s | 201 km/h | 35 m |
| Shinobi S13 | 154 kW | 237 Nm | 6.2 s | 14.5 s | 241 km/h | 37 m |
| Tora GT-R | 225 kW | 380 Nm | 5.5 s | 13.8 s | 267 km/h | 34 m |

These are the simulation's own figures, used for balancing; they are not
claims about any real car. The autopilot's two laps of Harbor Loop in the
Chronos at 100 %: 232 s, best lap 112.6 s, top speed 185 km/h.

## Module build (Windows, ESP-IDF 6.1.1), 2026-12-24

`tools/build_apps.ps1 -Modules underground` against the current firmware
build: **ok**.

| Build | Size | Imports | Relocations | Warnings |
| --- | ---: | ---: | --- | ---: |
| Phase 1 | 41,156 B | 56 | JMP_SLOT/RELATIVE/RTLD | 0 |
| Phase 2 | 82,140 B | 68, none missing | JMP_SLOT=182 RELATIVE=387 RTLD=2 | 0 |

ABI 3, identifier `PCOMPAT1-93f75a5a152a490b655eaddd94ddf5f4` (the
firmware's).

## Simulator (WSL, SDL offscreen, a private copy of the export), 2026-12-24

The game compiled into the simulator with no warnings, opened with
`AOS_SIM_VIEW=aos.underground`:

- title, input test, controls and career screens drawn through the real
  backend (rotated onto the 240 × 536 screen, the canvas path, since the
  simulator has no blit);
- a scripted hold through LVGL's input device lit the brake;
- a scripted session (input test → pause button → Quit to title → Exit) left
  the app, and the launcher was rebuilt; no crash.

Phase 2, with the render worker (a pthread in the simulator):

- the test drive screen; the race after the countdown, rotated onto the
  portrait screen, through the worker, the band rotation and the canvas
  fallback (`frames go through LVGL`); a double tap and a hold in the race;
- race → pause button → Quit to title → Exit: `worker stopped`, the
  launcher rebuilt;
- `race: HARBOR LOOP, 818 segments, 1114 props, 829752 B` in the log.

The simulator reports a core dump when `timeout` kills it at the end of a
run. It does the same with the stock Clock and Turbo apps open, so it is the
simulator's shutdown, not the game; no run crashed before its timeout.

The simulator's memory figures are not the board's and are not reported.

## Board

Not run: the board has no microSD card yet. The checklist for when it does,
each step with the owner's approval:

1. install the module and the card package (back up the card's
   `pocketos/categories.txt` first; append, never replace);
2. launch and exit ten times, watching `opening | internal …, psram …` and
   `ready: … | internal …, psram …` for drift (F17 is proven by the first
   launch);
3. the IMU axis and sign: tilt right in Controls, read the bar;
4. TEST DRIVE with the developer overlay on: FPS, frame and work times, in
   each zone and with traffic; then with traffic off;
5. a race left running for ten minutes (watchdog, heat);
6. saves on the real card: new career, Continue after a power cycle.
