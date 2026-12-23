# PocketOS Beta 1.1 — development report

Branch `migration/esp-idf-6.1`, 2026-12-23. **Everything here is local:**

- Not pushed past the approved checkpoint (`afb73fdc`).
- Not merged into main. No tags or releases.
- Not flashed. Nothing was run on the board.
- Store, OTA and manual firmware upload stay disabled.

Every check below ran offline: the build, the unit tests, the symbol and
compatibility comparisons, and the desktop simulator. **No hardware test
is marked passed from a simulation.**

The report has two parts. **[Final cleanup](#final-cleanup-beta-11-continued)**
comes first: it is the current state, with decisions D-1 to D-24. The first
part, stages 1 to 16, follows from [Commits](#commits) and is kept as it was
written, except where it says so.

## Final cleanup (Beta 1.1, continued)

Still Beta 1.1, `1.0.0-beta.1.1`: the version did not change. The owner
approved decisions D-1 to D-22; this part of the work carried them out,
added the File Manager and the personalization packages, and made the card
modules English. Same rules as above: **local, not pushed, not flashed;**
simulator and QEMU only. Nothing was tested on the board.

### Commits

The 14 earlier Beta 1.1 commits (`d5e40cab` … `239201c7`) are unchanged.
Then, oldest first:

| Commit | Decision | What |
|---|---|---|
| `25256f5b` | D-1 | No speech engine on a board without audio output; `aos_hal_say*` stay and say speech is unavailable |
| `63a9a57f` | D-2 | No AAC decoder or internet radio without audio output; the source stays |
| `158cd313` | D-7 | The decoder benchmarks only in a developer build |
| `e59a007d` | D-6 | No USB host stack on a device-only port |
| `2f21268a` | D-9 | Music hidden without audio output |
| `ce8b5713` | D-5 | `face_avisos` removed |
| `d19da68f` | D-21 | Raise to wake off by default |
| `62fe39e9` | — | Calculator: a decimal point, not the Spanish decimal comma |
| `77c22d06` | D-3 | The six inherited faces become card modules |
| `9b5a132a` | D-4, D-10, D-20 | Rubber Duck and five utilities become card modules |
| `fd79777c` | D-8 | The card modules carry their own English |
| `b09b222b` | — | A long toast wraps instead of being cut off |
| `da2733f4` | Section 6 | No Language page and no language scan |
| `fcdb5787` | D-19 | Favourites and recent apps; `menu.txt`, folders and launcher styles removed |
| `326a7390` | — | A toast uses the screen's width |
| `056288ee` | D-11 | A native File Manager in the Files category |
| `0fc8429f` | D-11 | The File Manager guide and its simulator test card |
| `57cf4a97` | D-3 | The inherited faces fit the 240 × 536 screen |
| `e5238753` | D-11 | Fix: the length is checked when a listed name is copied |
| `fb20d4f7` | Section 5 | Versioned personalization packages on the card |
| `5f1926ea` | Section 6 | English for the card modules' remaining Spanish |
| `f4b0be5c` | D-3, D-5 | docs: FACES.md |
| `9150ac7c` | Section 6 | The portal asks the device nothing about languages (`/api/lang` removed) |
| `fb2f3bd4` | — | Simulator help: PocketOS, no language key |
| `cc96073e` | Section 6 | Four English labels shortened to fit |
| `5caa3d4a` | Section 13 | docs: changelog, status, roadmap, requirements, lock screen |
| `a6eba148` | Section 13 | docs: the audit's outcome table and the screenshots. **The final build is from this commit** |
| (this report) | Section 13 | This report |

### Decisions: status

| # | Decision | Status | Commit | Verified |
|---|---|---|---|---|
| D-1 | PicoTTS compiled out; stubs report "unavailable" | **done** | `25256f5b` | build; symbols and identifier unchanged |
| D-2 | AAC and the radio compiled out, source kept | **done** | `63a9a57f` | build; symbols, identifier |
| D-3 | Six inherited faces on the card, refitted; Minimal the only built-in | **done** | `77c22d06`, `57cf4a97` | six modules built, 0 warnings, same identifier; simulator, 0 layout problems |
| D-4 | Rubber Duck an optional Live module | **done** | `9b5a132a` | module built; simulator |
| D-5 | `face_avisos` removed | **done** | `ce8b5713` | nothing referenced it |
| D-6 | USB host compiled out; device, Serial/JTAG, download mode, HID, mass storage and the USB fix kept | **done** | `e59a007d` | build; the USB fix's code unchanged |
| D-7 | Benchmarks in developer builds only | **done** | `158cd313` | build |
| D-8 | Module translations out of the firmware; English only, the catalogue mechanism kept | **done** | `fd79777c`, `5f1926ea` | catalogue format check; every module string has English |
| D-9 | Music hidden without audio output | **done** | `2f21268a` | simulator |
| D-10 | Pomodoro, World Clock, Level, Converter, PC Remote on the card | **done** | `9b5a132a` | modules built; simulator |
| D-11 | A native File Manager | **done** | `056288ee`, `0fc8429f`, `e5238753` | simulator, every operation ([FILE-MANAGER.md](FILE-MANAGER.md)) |
| D-12 | Wallpapers not scaled; up to 240 × 536, centred | **kept** | `b767e13e` | simulator |
| D-13 | Always on and dimmed brightness in Personalization | **kept** | `b767e13e` | simulator |
| D-14 | The lock wallpaper hidden when dimmed | **kept**; packages' animations too | `b767e13e`, `fb20d4f7` | simulator |
| D-15 | First start switches the lock screen to Minimal once | **kept** | `bc91ac69` | simulator |
| D-16 | No design picker on a double tap or long press | **kept** | `bc91ac69` | simulator |
| D-17 | No extra unlock guard | **kept** | `bc91ac69` | simulator |
| D-18 | English calls PocketOS "the device" | **kept**, and extended to the module catalogues | `7fb4f4d5`, `5f1926ea` | catalogue review |
| D-19 | The old launcher code removed (not only hidden) | **done** | `fcdb5787` | build; −133.2 KB; symbols kept as stubs (D-23) |
| D-20 | "Pato goma" named Rubber Duck | **done** | `9b5a132a` | simulator |
| D-21 | Raise to wake off by default | **done** | `d19da68f` | simulator (pref default) |
| D-22 | System Monitor: no PMU rows without a PMU | **kept** | `3090e601` | simulator |
| D-23 | New: the removed launcher API stays as stubs with the same signatures | **done** | `fcdb5787` | symbols and identifier unchanged; no module in the repository calls them ([LAUNCHER.md](LAUNCHER.md)) |
| D-24 | New: make the simulator's LVGL use the C library's allocator, as the board does | **proposed, not done: needs approval** | — | a throwaway simulator decoded a full-screen PNG with it ([PACKAGES.md](PACKAGES.md)) |

### Size

The final build is from the clean tree at `a6eba148`, in a new folder,
`build/beta11-final-a6eba148`. (A first attempt, `build/beta11-final-5caa3d4a`,
came out as `5caa3d4a-dirty` because documentation was edited while it
configured. Its code is the same, but it is not for review.)

| Build | Image (`.bin`) | Of the 5 MB slot | Flash code | Flash data |
|---|---|---|---|---|
| Beta 3 (`be165bb0`) | 4,406,480 B | 84.0 % | 2,571,084 | 1,690,224 |
| Beta 1.1, first part (`1a3f174d`) | 4,258,880 B | 81.2 % | 2,575,672 | 1,538,032 |
| **Beta 1.1, final (`a6eba148`)** | **3,669,040 B** | **70.0 %** | 2,265,348 | 1,260,336 |
| Final vs Beta 3 | **−737,440 B (−16.7 %)** | | −305,736 | −429,888 |
| Final vs the first part | −589,840 B (−13.8 %) | | −310,324 | −277,696 |

The slot (`ota_0`) is 5,242,880 B; 1,573,840 B of it are free.

**Per decision.** Each is the change in the image that the decision's commit
made, from `esp_idf_size` on the link map:

| Decision | Change |
|---|---|
| D-1 PicoTTS | −163.3 KB |
| D-2 AAC and radio | −132.7 KB |
| D-8 module translations | −222.1 KB |
| D-19 old launcher | −133.2 KB |
| D-4 Rubber Duck | −35.1 KB |
| D-6 USB host | −30.5 KB |
| D-10 five utilities | −24.4 KB |
| D-3 six faces | −9.2 KB |
| D-7 benchmarks | −8.7 KB |
| English only (earlier stage) | about −167 KB |
| `/api/lang` and the portal's language code | −3.8 KB |
| File Manager (D-11) | +24.6 KB |
| Personalization packages | +19.7 KB |
| Settings, favourites, launcher and stubs | +6.0 KB |

The target was 0.6 MB less than Beta 3; the result is 720 KB (737,440 B) less.

**Where the rest is.** The largest parts left, for a later decision: the
fonts (554 KB, Montserrat 14 to 48 with Latin-1), the portal (480 KB, pages
and code), LVGL (461 KB), the Bluetooth controller and host (351 KB), Wi-Fi
(176 KB) and the H.264 decoder (63 KB, the Video app). Two candidates, **not
done**, each needing the owner: the Store page (24 KB of HTML, the Store is
disabled), and fonts cut to the glyphs English needs (card modules with
proper names and Spanish word lists still use accented letters).

### Memory

| | Beta 3 | Final | Change |
|---|---|---|---|
| Internal RAM, static (DIRAM) | 143,215 B (41.9 %) | 140,675 B (41.2 %) | −2,540 B |
| of it `.bss` | 14,712 B | 13,992 B | −720 B |
| IRAM | 16,384 B (100 %) | 16,384 B (100 %) | 0 |
| PSRAM, static (`.bss` + `.ext_ram_noinit`) | 410,432 B | 383,328 B | −27,104 B |

- **IRAM** is still full (16,384 of 16,384 B), unchanged.
- **At run time** (simulator, not the board): a package wallpaper or picture
  costs its decoded size (240 × 536 × 2 = 257,280 B, freed when it is no
  longer shown); a clock font up to 192 KB of file; an animation up to
  512 KB decoded, freed when the lock screen goes. The File Manager holds a
  listing of at most 256 names and one preview (up to 640 × 640 pixels). Nothing new runs when the
  screen is dimmed.
- **On the board, not measured:** free internal RAM and PSRAM after boot,
  with a package applied, and while the File Manager copies.

### Compatibility

- **Exported symbols:** 2,987, identical to Beta 3 (names compared one by
  one).
- **Identifier:** `PCOMPAT1-93f75a5a152a490b655eaddd94ddf5f4`, unchanged
  (`aos_compat.json` byte-identical).
- **Removed functions** a module could call stay as stubs with their
  signatures: `aos_hal_say*` (D-1) and the launcher's menu API (D-23).
  `aos_ui_request_language()` and `aos_i18n_scan()` stay exported.
- **Modules rebuilt** (only those whose source changed): the six faces of
  D-3, the six modules of D-4/D-10, and Truco, Flappy, Palabra and
  Monsterhop for Section 6. All built with 0 warnings, ABI 3, the same
  identifier. The other modules need no rebuild: their `.so` did not change,
  and a catalogue is a text file installed beside it.
- **Saved data:** app ids, preference names and save files are unchanged.
  Raise to wake's new default applies only where it was never set.

### Hashes

`build/beta11-final-a6eba148`, SHA-256:

| File | Offset | Size | SHA-256 |
|---|---|---|---|
| `pocketos.bin` | 0x20000 | 3,669,040 B | `2fb8193d882d0606781e7f9d2f87482e3bd60df60a3dbd3c168124ce24717e87` |
| `bootloader/bootloader.bin` | 0x0 | 21,232 B | `60c228b905b480b5c886577afc4604bbf4c4fb5ed84ef212350eea54d5feb92b` |
| `partition_table/partition-table.bin` | 0x8000 | 3,072 B | `3f9ba846c4c4ea0bbb4cd44f8c99c01e0fca25e07a8e7dec369413a9b74f4497` |
| `ota_data_initial.bin` | 0xF000 | 8,192 B | `7d2c7ac4888bfd75cd5f56e8d61f69595121183afc81556c876732fd3782c62f` |

The earlier images are kept as they were: the first part's
`build/beta11-dev-1a3f174d/pocketos.bin` (SHA-256 `35d0c6ca…3fc3399`, 4,258,880 B),
Beta 3 `build/phase42j-beta3-be165bb0`, Beta 2 `build/phase42j-beta2-088bd634`
and Beta 1 `build/phase42g-full-5a42dde7`.

### Tests

| Check | Where | Result |
|---|---|---|
| Firmware build, final, clean folder | build | OK; one warning, the deprecated `esp_sleep_get_wakeup_cause()` in `aos_hal_esp32.c`, inherited and present in Beta 3 too |
| `tools/check_flash.py` on the final build | build | every check passed; build `a6eba148`, not dirty |
| Unit tests (`tools/tests`) | host | 64 run, OK, 1 skipped (`test_version_display` needs a host C compiler) |
| Exported symbols vs Beta 3 | host | identical, 2,987 |
| Compatibility identifier vs Beta 3 | host | identical |
| Module identifier reader | **QEMU** (ESP32-S3) | **19/19**: Truco, Palabra and face_hello accepted; a legacy module, another firmware's identifier and twelve malformed files refused |
| Module builds (16 rebuilt) | build | all OK, 0 warnings |
| Module catalogues (112 files) | host | every line parses; no duplicate keys; conversions match |
| Module English coverage | host | every `_()`/`N_()` string of 125 modules has English or is already English or a proper name |
| Portal scripts | host (node) | `aos.js` and the edited pages parse; every page has an English dictionary covering its keys |
| File Manager, packages, faces, launcher, English modules | **simulator** | see the sections below and the screenshots |
| Layout audit of the translated modules | **simulator** | 3 labels that the English pushed out were shortened; the other overflows are the modules' 368 px layouts and are the same in Spanish |

**Not run, or not possible here:**

- Anything on the board: nothing was flashed.
- The portal in a browser: headless Edge gives no output on this machine,
  so the pages were checked by parsing, not rendered.
- Removing the card during a File Manager job: the simulator cannot.
- A full-screen PNG wallpaper in the simulator: it needs D-24.

**Failed:** none.

### Simulator results

- **File Manager:** browsing the card and internal storage; text and
  picture viewers; a new folder through the keyboard; copy, move, rename
  and delete of files and folders; pasting a folder into itself refused;
  system folders read only; a module installed with its catalogue; a broken
  module refused; an oversized and an undecodable picture refused with the
  reason.
- **Packages:** the list with every refusal reason; previews; a wallpaper on
  the lock screen; a theme applying wallpaper, font, colour, 12-hour clock
  and animation; no card, a bad font and a missing animation all fall back,
  and are logged; dimmed hides the wallpaper and the animation.
- **Faces:** the six inherited faces from the card at 240 × 536, no layout
  problems.
- **English:** ten modules and five faces opened with their catalogues;
  each catalogue loads (for example Truco 28 strings, Lumbre 241).

### Screenshots (simulator)

New contact sheets in `docs/img/beta11/`:

| File | Shows |
|---|---|
| `file-manager.png` | the card, a folder, a file's actions, a system folder |
| `file-manager-pictures.png` | pictures: a preview, full screen, too many pixels, not a picture |
| `packages.png` | the package list with refusals, a wallpaper, a theme, a font |
| `packages-apply.png` | applying a wallpaper and a theme |
| `packages-lockscreen.png` | the lock screen with a package wallpaper, the animation, the theme's colour, and back to Minimal |
| `faces-on-card.png` | the six inherited faces from the card |
| `launcher-favourites.png` | favourites and recent apps |
| `modules-english-1.png`, `modules-english-2.png` | ten card modules in English |
| `faces-english.png` | five card faces in English |

![File Manager](img/beta11/file-manager.png)
![Packages](img/beta11/packages.png)
![A package on the lock screen](img/beta11/packages-lockscreen.png)
![The inherited faces from the card](img/beta11/faces-on-card.png)
![Card modules in English](img/beta11/modules-english-1.png)

### Deviations from the brief

- **Truco** keeps the names of its calls (envido, truco, retruco, vale
  cuatro). Everything else on its screen is English. The upstream author
  left it Spanish on purpose; "no Spanish" overrode that, short of renaming
  the game's plays.
- **Proper names stay:** Golf's courses, holes and golfers, and the
  creatures' names. Palabra's and Crucigrama's Spanish word lists stay as
  game content the player can choose.
- **The `_()` keys stay Spanish** in the source. They are not shown when an
  English entry exists, and every one now has one.
- **D-24** (simulator allocator) is proposed, not done.

### Limitations

- `pocketos/categories.txt` is read at start-up only.
- The Converter computes in single precision.
- Module checks in the simulator are simulated: the simulator compiles the
  card apps in, it does not load `.so` files.
- Third-party apps cannot register as file handlers in the File Manager.
- The File Manager does not remove faces; Settings does.
- Card removal during a job is untested.
- Package animation frames are opaque rectangles.
- Many card modules are still laid out for a 368 px screen and overflow the
  240 px panel; the same in Spanish and English. They wait for the module
  rebuild after the board's geometry is validated.

### Physical validation still needed

Everything in [Still needs the board](#still-needs-the-board) above, and:

1. Boot with no card, then with a card, on the board; nothing on the card is
   needed to boot.
2. The File Manager on a real card: copy speed, a nearly full card, removing
   the card during a job, installing a module and opening it.
3. Packages on the board: decode time and PSRAM for a full-screen PNG and
   JPEG wallpaper, a font, an animation; the animation's cost in power.
4. The six faces from the card on the real panel.
5. Raise to wake, now off by default: that turning it on still works.
6. USB: device mode, Serial/JTAG, download mode, HID and mass storage after
   D-6 (the host stack is gone).
7. `/api/say` answering 501 and Music hidden.
8. The portal pages in a browser against the board.
9. Free RAM and PSRAM after boot and under load.

---

# First part: stages 1 to 16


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

### From the audit

D-1 to D-11 were open when this part was written. The owner approved them;
their status is in [Decisions: status](#decisions-status).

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

Written after the final cleanup; step 3 of the first part's list is done.

1. Review this branch, and decide D-24 and the two further size candidates
   (the Store page, the font glyphs).
2. With approval, push the branch (not main), and flash a test build to work
   through "Still needs the board" and "Physical validation still needed",
   starting with USB R1 and a boot without a card.
3. After the board's geometry is validated, rebuild the card modules for
   240 px (their 368 px layouts overflow).
4. At an approved sync, merge main's documentation commits (`803da448`,
   `f9ba7966`, `4ea47e4e`, `ad1ee67e`).
