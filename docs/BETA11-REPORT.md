# PocketOS Beta 1.1 — development report

Branch `migration/esp-idf-6.1`, 2026-12-23. **Everything here is local:**

- Not pushed past the approved checkpoint (`afb73fdc`).
- Not merged into main. No tags or releases.
- Not flashed. Nothing was run on the board.
- Store, OTA and manual firmware upload stay disabled.

Every check below ran offline: the build, the unit tests, the symbol and
compatibility comparisons, and the desktop simulator. **No hardware test
is marked passed from a simulation.**

## Commits

| Commit | Stage | What |
|---|---|---|
| `d5e40cab` | 2 | Version `1.0.0-beta.1.1`, shown as "Beta 1.1" (docs/VERSIONING.md) |
| `e782e7f6` | 3 | USB: the pad is dropped at start-up only after an OTG mode (docs/RELIABILITY.md, R1/R2) |
| `abbf9e3b` | 4 | The audit of the inherited OS (docs/BETA11-OS-AUDIT.md) |
| `c75afbbe` | 5 | No smartphone integration; the chess clock translated |
| `8fecc97d` | 5 | English only |
| `44991467` | 7 | The power line: "USB Powered" in the status bar |
| `8b116292` | 12 | Every built-in screen fitted to the 240 × 536 panel |
| `7fb4f4d5` | 5 | The English texts say "device", not "watch" |
| `10ae5fc0` | 6 | The home screen of eight categories (docs/LAUNCHER.md) |
| `bc91ac69` | 8 | The Minimal lock screen (docs/LOCKSCREEN.md) |
| `b767e13e` | 9 | Settings → Personalization, wallpapers from the card (docs/PERSONALIZATION.md) |
| `3090e601` | 11 | The System Monitor, in place of Diagnostics (docs/SYSTEM-MONITOR.md) |
| `1a3f174d` | 14 | Simulator switch `AOS_SIM_NO_CARD` |
| (this report) | 16 | This report and its screenshots |

## Stages

| # | Stage | Status |
|---|---|---|
| 1 | Checkpoint push | done (the one approved push) |
| 2 | Versioning | done |
| 3 | Reliability | USB corrected in code, **unverified on the board**; PSRAM explained with a diagnostic plan; the cold-boot freeze not reproduced |
| 4 | OS audit | done: 53 KEEP, 14 CONVERT, 8 MOVE TO SD, 21 DISABLE, 3 REMOVE, 12 REVIEW (rows in the audit's tables) |
| 5 | Smartwatch features removed | phone integration compiled out; English only; "watch" → "device" (the BLE scanner's names for other people's devices stay) |
| 6 | Category launcher | done |
| 7 | "USB Powered" | done: no percentage without a battery; charging never inferred from the voltage |
| 8 | Minimal lock screen | done |
| 9 | Personalization | done, except fonts, themes and animations from the card (not implemented) |
| 10 | Minimal internal firmware | partly: English only made the image about 167 KB smaller than Beta 3. It boots without a card (simulator), and a card is never formatted. Decisions D-1…D-11 are **open**: they would save about 0.6 MB more |
| 11 | System Monitor | done |
| 12 | Layout fixes | done for every built-in screen |
| 13 | Boot logo | kept as in Beta 3 |
| 14 | Simulator validation | screenshots below; QEMU has no panel model, so the screens were checked in the simulator only |
| 15 | Method | one commit per stage, each built and tested; docs and changelog updated |
| 16 | This report | done |

## Size and memory

| Build | Image (`.bin`) | Flash code | Flash data | Internal RAM, static (DIRAM) |
|---|---|---|---|---|
| Beta 3 (`be165bb0`) | 4,406,480 B | 2,571,084 | 1,690,224 | 143,215 B (41.9 %) |
| Beta 1.1 (`1a3f174d`) | **4,258,880 B** | 2,575,672 | 1,538,032 | **142,607 B** (41.7 %) |
| Difference | **−147,600 B (−3.3 %)** | +4,588 | −152,192 | −608 B |

IRAM is full (16,384 of 16,384 B) in both builds, unchanged.

The image size after each stage:

| After | Image |
|---|---|
| English only | 4,239,264 B |
| Layout and wording | 4,240,768 B |
| Categories | 4,245,760 B |
| Lock screen | 4,247,008 B |
| Personalization | 4,254,640 B |
| System Monitor | 4,258,880 B |

**PSRAM at run time.** A wallpaper takes 257,280 B of PSRAM: 0 B with
none, 257 KB with one, 514 KB with two different ones. A PNG needs about
0.9 MB more while it is decoded, freed at once. Nothing else new holds
PSRAM.

## Compatibility

- **Exported symbols:** the same 2,987 names as Beta 3. New internal
  functions use the `aos_shell_` prefix, which `tools/gen_symbols.py`
  leaves out.
- **Compatibility identifier:** `PCOMPAT1-93f75a5a152a490b655eaddd94ddf5f4`,
  unchanged (`aos_compat.json` is byte-identical).
- **Module structures:** `aos_app_desc_t` and the other module ABI
  structures are unchanged. No module needs a rebuild.
- **Settings:** saved settings are kept. The one exception is the lock
  screen: the first start of Beta 1.1 switches it to Minimal once (pref
  `ls`).

## Tests

| Check | Result |
|---|---|
| `tools/check_flash.py` on the build | every check passed |
| Unit tests (`python -m unittest discover -s tools/tests`) | 63 run, OK, 1 skipped |
| New: `test_categories.py` | every app has one valid category row |
| New: `test_shell_english.py` | every translatable string in the shell files, the Personalization page and the System Monitor has English in the firmware's catalogue |
| Build warnings | none new |

## Screenshots (simulator)

Contact sheets in `docs/img/beta11/`:

| File | Shows |
|---|---|
| `home-navigation.png` | a category page, the category home, the lock screen |
| `lockscreen.png` | Minimal: USB powered, 64 %, 11 %, 12-hour, dimmed, after unlocking, an inherited design kept |
| `personalization.png` | Settings, Display, Personalization with and without a wallpaper, the wallpaper list |
| `wallpapers.png` | lock wallpaper with an amber clock, home wallpaper, dimmed (no wallpaper), a refused picture |
| `personalization-taps.png` | picking a picture, a refused pick, the lock screen updating, a clock colour |
| `system-monitor.png` | the System Monitor's sections |
| `no-card.png` | lock, home, Personalization and System Monitor without a card |

![Home and navigation](img/beta11/home-navigation.png)
![Lock screen](img/beta11/lockscreen.png)
![Wallpapers](img/beta11/wallpapers.png)
![System Monitor](img/beta11/system-monitor.png)

## Decisions

### Open: from the audit, for the owner's review

| # | Decision | Saves |
|---|---|---|
| D-1 | Compile out PicoTTS (speech) on the 1.91-M; keep stubs | ~160 KB |
| D-2 | Compile out the AAC decoder with the radio | ~114 KB |
| D-3 | The six inherited clock faces: move to the card, or remove | ~9 KB |
| D-4 | Rubber Duck: move to the card as a module, or remove | ~35 KB |
| D-5 | Remove `face_avisos` (iPhone notifications) from the card set | card only |
| D-6 | Compile out the USB host stack where the board has no host | ~45 KB |
| D-7 | Remove the JPEG and H.264 benchmarks from release builds | ~12 KB |
| D-8 | Ship card modules' translations with the modules | ~211 KB |
| D-9 | Hide Music on boards without audio | — |
| D-10 | Move Pomodoro, World clock, Level, Converter and PC remote to the card | ~25 KB |
| D-11 | A file manager for the Files category | new work |

### Taken in this work, reversible, for review

| # | Decision | Where |
|---|---|---|
| D-12 | Wallpapers are not scaled: up to 240 × 536, centred | docs/PERSONALIZATION.md |
| D-13 | Always on and the dimmed brightness moved from Display to Personalization | docs/PERSONALIZATION.md |
| D-14 | The lock wallpaper is hidden when dimmed (power) | docs/PERSONALIZATION.md |
| D-15 | The first start of Beta 1.1 switches the lock screen to Minimal once; later choices are kept | docs/LOCKSCREEN.md |
| D-16 | The design picker no longer opens on a double tap or long press on the lock screen | docs/LOCKSCREEN.md |
| D-17 | No extra unlock guard: the existing rule (the waking touch only wakes) is enough, and a guard would block a quick swipe after a BOOT wake | docs/LOCKSCREEN.md |
| D-18 | English texts call PocketOS "the device"; the BLE scanner's "Watch" and "Sports watch" (other devices) stay | CHANGELOG |
| D-19 | The launcher styles (list, grid, honeycomb) and `menu.txt` folders are no longer offered; the code stays | docs/LAUNCHER.md |
| D-20 | "Pato goma" (Rubber duck) keeps its name untranslated, as the module names it | — |
| D-21 | Raise to wake stays on by default; its thresholds were tuned for a wrist | docs/LOCKSCREEN.md |
| D-22 | The System Monitor leaves out a PMU's rows on boards without one, and shows "not available" for what cannot be read | docs/SYSTEM-MONITOR.md |

## USB and PSRAM findings

Full detail in docs/RELIABILITY.md.

- **USB (R1, R2).** The console went silent once PocketOS started because
  `aos_usb_init()` always dropped the USB pad for 100 ms. A Windows host
  did not register that as a detach, and kept a dead port. The pad is now
  dropped only when the previous run left the PHY in an OTG mode. That is
  known from the mux register, plus a marker in RTC memory for resets that
  clear the register. **Corrected in code; not verified on the board.**
- **PSRAM (R3).** Timing tuning fails on fast restarts. Explained from the
  ESP-IDF 6.1.1 sources; not changed. docs/RELIABILITY.md has a diagnostic
  plan, which needs the board and the owner's approval.
- **Cold-boot freeze (R4).** Seen once on beta.1; not reproduced.

## Still needs the board

None of these were tested. Each needs flashing, which this stage did not
do.

1. **USB:** the console stays alive after start (R1). An OTG mode (keyboard,
   disk) still re-enumerates after a restart (R2).
2. **Lock screen:**
   - wake by touch, BOOT and raise, and unlock by swipe;
   - the dimmed brightness;
   - the pixel shift on the panel;
   - the power draw when locked, dimmed and off.
3. **Wallpapers:**
   - JPEG and full-screen PNG files;
   - the time of the first decode;
   - PSRAM use;
   - removing and reinserting a physical card (no microSD tests were allowed).
4. **System Monitor:**
   - the flash size and firmware partition;
   - the chip's temperature;
   - no PMU rows on the 1.91-M.
5. **The category home and every resized screen** on the real panel
   (touch targets, legibility).
6. **PSRAM (R3) and the cold boot (R4)**, by the diagnostic plan.
7. **A full boot without a card** on the board.

## Next steps

1. Review this branch and decide D-1…D-22. D-1, D-2, D-6 and D-8 are most
   of the remaining flash savings.
2. With approval, flash a test build and work through "Still needs the
   board", starting with USB R1.
3. Then:
   - remove the unused grid and honeycomb launcher code (after D-19);
   - give the Files category a file manager (D-11);
   - add English to the card modules' catalogues where missing;
   - load fonts, themes and animations from the card (Personalization).
4. At an approved sync, merge main's documentation commits (`803da448`,
   `f9ba7966`, `4ea47e4e`, `ad1ee67e`).
