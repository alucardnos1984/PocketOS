# Pocket Underground: test report

Results are kept apart by where they ran. **Nothing has run on the physical
board.**

## Host (WSL Ubuntu 24.04, gcc 13.3), 2026-12-24

`sh tests/run_tests.sh`: the core compiled alone (`-std=c99 -Wall -Wextra
-Wpedantic -Wshadow -Wdouble-promotion -Wformat=2 -Wcast-align
-Wstrict-prototypes -Werror`), then the tests with AddressSanitizer and UBSan.

**271 checks, 0 failed.**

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

Two defects were found by these tests and fixed: a slide that turned a touch
into a hold before the brake delay did not brake until the finger moved
again; and saving over a damaged `.dat` used to rotate it into `.bak`,
destroying the good backup.

## Module build (Windows, ESP-IDF 6.1.1), 2026-12-24

`tools/build_apps.ps1 -Modules underground` against the current firmware
build: **ok**. `underground.so` 41,156 B, ABI 3, 56 imported symbols all in
the firmware's table, relocations JMP_SLOT/RELATIVE/RTLD only, 0 warnings,
identifier `PCOMPAT1-93f75a5a152a490b655eaddd94ddf5f4` (the firmware's).

## Simulator (WSL, SDL offscreen, a private copy of the export), 2026-12-24

The game compiled into the simulator with no warnings, opened with
`AOS_SIM_VIEW=aos.underground`:

- title, input test, controls and career screens drawn through the real
  backend (rotated onto the 240 × 536 screen, the canvas path, since the
  simulator has no blit);
- a scripted hold through LVGL's input device lit the brake;
- a scripted session (input test → pause button → Quit to title → Exit) left
  the app, and the launcher was rebuilt; no crash.

The simulator's memory figures are not the board's and are not reported.

## Board

Not run. Needed, each with the owner's approval: install the module and the
card package; launch and exit ten times (watch the log's
`opening | internal …, psram …` line for drift); the IMU axis and sign; the
developer overlay's frame times.
