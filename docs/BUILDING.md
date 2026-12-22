# Building

Two things build from this repository: the **firmware** for the board, and a
**desktop simulator** that runs the same UI code with SDL2. Neither needs the
other.

## Requirements

| For | Install |
| --- | --- |
| Firmware | ESP-IDF **v6.1.1** (GCC 15.2), in a checkout path **without spaces** (see [PROJECT_STATUS.md](PROJECT_STATUS.md)) |
| Simulator | `brew install sdl2 cmake` |
| Fonts | `brew install node && npm install -g lv_font_conv` (only to regenerate) |

### Languages

PocketOS has a permanent language policy, set out in
[PRODUCT_REQUIREMENTS.md](PRODUCT_REQUIREMENTS.md#programming-languages-permanent-policy).
What it means for building:

| What | Language | Built by |
| --- | --- | --- |
| Firmware: core, drivers, system services | C, on ESP-IDF, LVGL for the interface | `idf.py build` / `tools/build_firmware.ps1` |
| Native apps, utilities, games (`apps/`, `faces/`) | C today; C++ (preferred for complex games) once the module contract supports it ([MODULE-ABI.md](MODULE-ABI.md#c-modules)) | `idf.py so` / `tools/build_apps.*` |
| Host tools: build automation, code generation, checks, tests | Python, run with the ESP-IDF Python environment | the scripts in `tools/` |
| Web management interface (`components/aos_web/*.html`, `.css`, `.js`) | HTML, CSS, JavaScript | embedded in the firmware at build time |
| Optional on-device scripting | Lua (the `lua` app); MicroPython is allowed but not present | a module like any other |

Official apps must not need a Python or Lua runtime on the device unless the
owner approves an exception. `project_so()` compiles only `*.c` today, so a
`.cpp` file in a module is silently left out: do not add one until C++
support lands.

## Firmware

```bash
source ~/esp/esp-idf/export.sh
idf.py set-target esp32s3
idf.py build
```

On Windows, `tools/build_firmware.ps1` does the same for one PowerShell
process, activating the ESP-IDF you name instead of relying on a global one:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build_firmware.ps1 `
    -IdfPath <esp-idf> -ToolsPath <IDF_TOOLS_PATH> -PythonEnvPath <python venv>
```

**The symbol table needs two passes.** Dynamic apps resolve LVGL, the HAL and
libc against a table generated from the build's own static libraries, so the
libraries have to exist before the table can be written:

```bash
idf.py build                    # first pass, so the .a files exist
python3 tools/gen_symbols.py    # writes components/aos_dynapp/aos_symbols.c
idf.py build                    # second pass, now with the table
```

The firmware's configure step also prints its **build compatibility
identifier** (`PocketOS build compatibility identifier: PCOMPAT1-…`) and writes
it to `build/aos_compat.json`. Every module must be built against it
([MODULE-ABI.md](MODULE-ABI.md)). After `gen_symbols.py` changes the table, the
second pass reconfigures and the identifier changes with it.

Flash and monitor. **Check the build first:** `tools/check_flash.py` confirms
that the image is PocketOS for this tree's board (the Waveshare 1.91-M V2), not
an AmoledOS image, and that every file goes to the offset the partition table
gives it. It writes nothing.

```bash
python tools/check_flash.py build build --project pocketos
idf.py -p <port> flash monitor
```

On the 1.91-M nothing is flashed without the owner's approval for that step.
The first flash is the bring-up image, not this firmware:
[PHASE42C-FIRST-FLASH.md](PHASE42C-FIRST-FLASH.md).

The firmware (`build/pocketos.bin`) is about 4.38 MB in a 5 MB partition
(ESP-IDF 6.1.1, about 16 % left).

**The build carries the RAM audit's levers, on by default.** `sdkconfig.defaults`
holds the configuration measured in [RAM-AUDIT.md](RAM-AUDIT.md) — the apps'
code in PSRAM through the MMU, a 16 K DMA reserve, the SPI/I2C interrupt
handlers in flash, IPv6 off, the stacks that had run out of margin — and four
CMake switches move LVGL's objects, our components' `.bss` and the tone task's
stack to PSRAM. Each one is a variable of the CMake cache, so a `-D` sticks
until it is set again:

```bash
idf.py -DAOS_AUDIT_LVGL_PSRAM=0 build     # LVGL's objects back in internal RAM
idf.py -DAOS_AUDIT_LVGL_STACK16=0 build   # the LVGL task stack 20 K again
idf.py -DAOS_AUDIT_PSRAM_STACKS=0 build   # the tone task's stack internal
idf.py -DAOS_AUDIT_PSRAM_BSS=0 build      # our .bss back in internal RAM
```

One more, test-only and OFF by default: `-DAOS_TEST_UNLOCKED_BRIGHTNESS=1`
builds the brightness write without the LVGL lock, the way it was before
2026-09-15, so that `/api/mem?spin=N` reproduces the SPI bus race of
[POWER.md](POWER.md) 5.9 on the A side of an A/B. Never for a release, and
build with `=0` afterwards - it sticks like the others.

`sdkconfig.defaults` is only read when `sdkconfig` does not exist. After
pulling a change to it, delete `sdkconfig` before building: a stale one builds
the old configuration without a word. (`idf.py fullclean` does not remove it.)

## Patches to ESP-IDF

The ESP-IDF installation is never modified. `tools/idf-patches/idf_patches.cmake`,
included by the top-level `CMakeLists.txt` after `project()`, builds a patched
copy of the affected file in the build directory and swaps it into the
component's library in place of the original. Today there is one:

**0001 `spi_bus_lock.c`** (`esp_hw_support`). In `bg_exit_core()` the SPI
interrupt reads the volatile `lock->acquiring_dev` several times, and after a
reschedule it resumes whatever the field holds instead of the device the
scheduler chose. Another core can clear the field between the reads, and then
`resume_dev_in_isr(NULL)` crashes (LoadProhibited at 0x0;
[espressif/esp-idf#18527](https://github.com/espressif/esp-idf/issues/18527)).
Upstream fixed it on master in commit `a16c0037`, which is not in v6.1.1. The
patch is exactly that commit.

`tools/idf-patches/spi_bus_lock.py` does the work, and any failure stops the
configure step with the reason:

1. It refuses any ESP-IDF but 6.1.1. For another version, check whether
   `a16c0037` is in it: if it is, remove the include; if not, port the patch.
2. It refuses an installed `spi_bus_lock.c` whose SHA-256 is not the pristine
   v6.1.1 file (`fc0d43dc…`), for instance one patched by the old `apply.sh`.
   Restore such a file with `git checkout -- components/esp_hw_support/spi_bus_lock.c`
   in the ESP-IDF tree.
3. It applies three hunks, each of which must match exactly once.
4. It requires the result to be upstream's fixed file byte for byte
   (`f440987d…`), plus a two-line header (`39d66307…`).
5. It writes `build/idf_patches/spi_bus_lock.c` only when the content
   changes, so it is idempotent.

The copy keeps the name `spi_bus_lock.c`, so the archive member and any linker
fragment still match. Its placement depends on attributes and the
configuration, as before: with this `sdkconfig` the bus-lock interrupt
functions are in flash, before and after. `tools/idf-patches/apply.sh` no
longer patches anything and only reports whether the tree is pristine.
`0001-….patch` is the same change as a diff, for reading.

The firmware also keeps every user of the panel's SPI on one core, so it does
not crash without the patch; the patch closes the bug in the driver as well.

## Simulator

Reproduces the 368x448 display with the mouse acting as a finger.

```bash
cd sim
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j8
./build/amoledos_sim
```

It compiles the real `aos_ui`, `aos_apps` and all 40 dynamic apps (with
`AOS_SIM_BUILTIN`, so `AOS_APP_ENTRY` self-registers them instead of exporting
the `.so` symbol).

### Keyboard

**Case matters**: `w` opens the watchface picker, `W` toggles WiFi.

| Key | Effect |
| --- | --- |
| `ESC` / backspace / left arrow | back |
| `h` / Home | go to the clock |
| `m` / up arrow | open the menu |
| `l` / `g` / `p` | menu as list / grid / honeycomb |
| `1`..`9` | open app N from the menu |
| space | the board's BOOT button (press and release) |
| `i` | simulated posture (flat / on edge / face down / in hand) |
| `w` | watchface picker |
| `t` | rotate through the installed languages |
| `a` | enter and leave dimmed mode |
| `n` | a notification arrives from the simulated phone |
| `N` | the flood of those already pending on connecting |
| `r` | five messages in a row from the same person (a burst) |
| `b` / `B` | toggle Bluetooth / start pairing |
| `W` | toggle WiFi |

### Jumping straight to a screen

```bash
AOS_SIM_VIEW=launcher  ./build/amoledos_sim     # also grid or honeycomb
AOS_SIM_VIEW=aos.timer ./build/amoledos_sim     # any app id
AOS_SIM_FACE=face.agua ./build/amoledos_sim     # starts on that watchface
```

The watchfaces of `faces/` ([FACES.md](FACES.md)) are compiled in as well,
after the firmware's seven.

Some screens hang off `lv_layer_top` and cannot be reached reproducibly with a
key script, so they have switches of their own:

| Variable | Opens |
| --- | --- |
| `AOS_SIM_AP=1` / `=2` | the setup access point up / its password-and-QR screen |
| `AOS_SIM_BT=1` / `=2` / `=3` | Settings' pairing screen / category filter / the pairing overlay |
| `AOS_SIM_VIEW=icontest` | the icon bench of [ICONS.md](ICONS.md): one icon from its built-in AIC table (left) and through the production path (right) at 66, 74 and 82 px, the two object trees compared on stdout; `AOS_SIM_ICON=<n>` picks the icon. `tools/icon_bench.sh --golden` runs it for every icon against the pixels the old switch drew |
| `AOS_SIM_ICONDUMP=<file>` | every built-in icon's object tree at the three sizes, the input of `tools/aic_gen.py`, which writes `aos_icon_tables.c` |

### Scripted navigation

For reproducing a sequence hands-free — useful for verifying a change and for
taking screenshots always in the same state:

```bash
AOS_SIM_KEYS="swipe:up,2,swipe:right,esc" ./build/amoledos_sim
```

| Token | What it does |
| --- | --- |
| `esc`, `home`, `up`, `left`, `back` | a control key |
| a single character (`2`, `m`, `p`) | a printable key |
| `swipe:up\|down\|left\|right` | a finger swipe |
| `tap` or `tap:<x>x<y>` | a touch (e.g. `tap:328x392`) |
| `hold:<x>x<y>:<ms>` | press and hold |
| `tilt:<x>,<y>` | tilt the board (both between -0.5 and 0.5) |
| `ms:<n>` | spacing before the following steps |

Swipes and taps go in through a virtual pointer input device, that is, by the
same path as a real finger on the board.

### Layout checking

```bash
AOS_SIM_LAYOUT=1 ./build/amoledos_sim     # every text's transformed box
AOS_SIM_AUDIT=<label> ./build/amoledos_sim  # only the problems, one per line
./tools/audit_layout.sh es en de          # every app, every language
```

The audit reports four things: text clipped inside its own box, text off the
368x448 screen, text overflowing its container, and **clickable objects out
of the touch's reach** (fewer than 20 px between y = 24 and y = 410, the
landing rows of `aos_ui_touch_map`, unless the object contains one of those
rows) — the last one being invisible in the simulator, where the mouse
reaches everywhere.

A control that sits low but still leaves a usable strip is listed separately,
as `LOWEDGE`, and does **not** count as a problem. Several of them are in
everyday use on the board: with the touch calibrated, 40% of a button is plenty
of target. The list is there so that if something does feel unresponsive you
know where to look — and the first suspect is the calibration, not the layout.

> **`audit_layout.sh` is a sweep, not a spot check.** It opens 47 screens per
> language, one process each, and takes minutes; it is for adding a language,
> touching the theme or a shared widget, and for release checks. To look at one
> screen, open that screen — same check, same output, one second:
>
> ```bash
> cd sim
> AOS_SIM_AUDIT=es/aos.settings AOS_SIM_VIEW=aos.settings ./build/amoledos_sim
> ```
>
> `AOS_SIM_KEYS` gets you to a screen that needs navigating to, and
> `AOS_SIM_AUDIT_MS` waits longer if it takes a while to assemble.

`AOS_SIM_POS=x,y` pins the window at a known place; the simulator prints the
exact `screencapture -R` command to crop it.

`AOS_SIM_SHOT=<file.ppm>` dumps the active screen (via `lv_snapshot`, so it
is LVGL's own pixels and not a window grab) after `AOS_SIM_SHOT_MS`
(default 1500) and exits. `tools/ppm2png.py` turns it into a PNG and
`tools/aic.py halves` diffs its two halves, which is how the icon bench is
judged:

```bash
AOS_SIM_VIEW=icontest AOS_SIM_SHOT=/tmp/icons.ppm ./build/amoledos_sim
python3 ../tools/aic.py halves /tmp/icons.ppm       # 0 differing pixel(s)
```

## Dynamic apps

```bash
cd apps/flappy
idf.py set-target esp32s3        # first time only
idf.py so                        # produces build/flappy.so
cp build/flappy.so /Volumes/<sd>/apps/
```

In practice, use the script — it does three things that are easy to forget:

```bash
./tools/build_apps.sh            # all of them
./tools/build_apps.sh gemas      # just one
```

On Windows:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build_apps.ps1 `
    -IdfPath <esp-idf> -ToolsPath <IDF_TOOLS_PATH> -PythonEnvPath <venv> [-Modules gemas] [-IncludeTests]
```

It builds every module even when one fails, adds the loader tests of
`tools/so_tests` with `-IncludeTests`, and writes a compatibility matrix to
`build/module-report` (`modules.json`, `.csv`, `.md`). Both scripts need the
firmware built first and share the same helpers, so they check the same
things.
1. It deletes `build/so_objs` first. `project_so()` declares its objects with
   `DEPENDS` on the `.c` alone, so a change in `aos_app.h` does *not* trigger a
   rebuild: `idf.py so` relinks a stale object and announces "Build Shared
   Object" as if nothing were wrong.
2. It checks the ABI number baked into the `.so` against the firmware's.
3. It checks that every undefined symbol is in the firmware's table — otherwise
   the app fails only when it is loaded on the board.

(2) and (3), and the relocation types, the C library, embedded local paths,
the build compatibility identifier and the absence of hardware atomics, are
checked by `tools/check_module.py`; [MODULE-ABI.md](MODULE-ABI.md) lists them
all. Each module's own `build/aos_compat.json` holds the inputs of its
identifier; `python tools/compat_id.py diff apps/x/build/aos_compat.json
build/aos_compat.json` says what differs when a module and the firmware
disagree.

It also derives each app's LVGL and C library configuration from the
firmware's (`tools/module_sync.py`). That is not tidiness: `lv_global_t` has
fields under `#if` guards, so a mismatched config makes every inline LVGL
function the app compiles write into the wrong field — silent corruption that
neither heap poisoning nor a stack watchpoint detects. The C library is the
same story with `struct _reent` and `FILE`: ESP-IDF 6 defaults new projects to
Picolibc while the firmware uses Newlib.

The `.so` compiles with `AOS_MODULE_CODEGEN_FLAGS` (`-fPIC -Os
-ffunction-sections -fdata-sections -mdisable-hardware-atomics`), defined in
`components/elf_loader/aos_module_contract.cmake` and part of the identifier.
The loader that `project_so()` comes from is the repository's
`components/elf_loader`: every module manifest pins it with `override_path`,
and `apps/common.cmake` puts it first on the module path. An app's own
`sdkconfig` optimisation level does not reach these flags.
Its `.text` runs from PSRAM through the MMU since the RAM audit, so an app is
no longer refused for its size; `-Os` stays because the code is fetched
through a 16 KB instruction cache and a small `.text` misses it less.

Uploading over WiFi, without taking the card out:

```bash
./tools/install_apps.sh 192.168.1.116          # all of them
./tools/install_apps.sh 192.168.1.116 gemas    # just one
```

The firmware loads the `.so` files once at startup, so the script restarts the
board when it finishes.

## Updating the firmware over WiFi

> **PocketOS:** off by default. The firmware refuses `/api/ota` (HTTP 403)
> unless it was built with `CONFIG_POCKETOS_WEB_FW_UPLOAD_ENABLE`, and the
> watch's own update needs `CONFIG_POCKETOS_OTA_ENABLE`: an image is checked
> for integrity, not authenticity ([DISTRIBUTION.md](DISTRIBUTION.md)). For a
> development board, enable the upload in your own `sdkconfig` only, or flash
> over the cable. What follows is how it works when enabled.

Since v0.1.2 the firmware goes over the network too, so the cable is only
needed the first time:

```bash
idf.py build
./tools/install_fw.sh pocketos.local       # or <name>.local, the name set in the portal's Settings
```

It checks the image with `tools/check_flash.py` and POSTs `build/pocketos.bin`
— the app alone, **not** the merged image — to
`/api/ota`, which writes it into whichever of the two 5 MB slots is idle and
points the bootloader at it. The same file can be dropped on the portal's front
page, under *Firmware*.

From v0.18.0 a watch on a published release does not need either: **Settings →
Update** (or `/api/update`) fetches the latest release's image from GitHub and
installs it from the watch itself, with the same trial boot. See
[UPDATE.md](UPDATE.md).

**It does not touch NVS.** The wifi, the language, the watchface and the apps'
data survive, which is the whole difference against writing the full flash set
over USB.

> **The image boots on trial.** With `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` an
> image that has just been installed has to confirm itself: `main.c` does that
> at 30 seconds of uptime, and if it never gets there —a panic in
> `aos_hal_init()`, a watchdog while the `.so` files load, a screen that never
> draws— the next restart goes back to the previous image by itself. That is
> why a bad build over the air does not need the cable to recover.
>
> The confirmation deliberately does **not** wait for the network: an image is
> not broken because the router is down.

> **Each sector is erased as its data arrives** (since 2026-10-14). The image
> used to be erased whole before the upload: for those seconds the flash
> driver kept a core busy, the task watchdog fired and the panic handler hung
> writing the core dump, so the hardware watchdog reset the chip mid-upload
> (boot reason "watchdog", no dump). An upload takes ~45 s now.

The one thing it will not do is change the partition table or the bootloader.
Those are still USB, and so is the first install on a fresh board.

> **Light sleep and the USB console.** On battery, with the screen off, the
> chip light-sleeps, and the USB-Serial-JTAG peripheral does not survive that:
> the console goes quiet and, after a while, the device disappears from the
> host until it is replugged. That is why light sleep is only armed when the
> PMU reports no USB — plug the cable in and the console is back within five
> seconds, no reboot needed. If the port is gone anyway, replug once, or use
> the OTA route above, which does not care.

## When it crashes: the core dump

A panic leaves a core dump in the `coredump` partition (512 KB), kept through
any number of restarts until it is erased. The portal's *Log* page says when
there is one and which firmware made it; on the Mac:

```bash
./tools/coredump.sh 192.168.1.107            # ERASE=1 to forget it afterwards
```

It reads from the dump the sha of the ELF that made it (16 characters,
`CONFIG_APP_RETRIEVE_LEN_ELF_SHA=16`) and decodes it **only against that
ELF**: read against another build, an old dump looks like a new bug pointing
at the wrong lines. The ELFs are kept in `build/elf/<sha>.elf`, the last 10:
`install_fw.sh` keeps the one of every firmware it installs
(`tools/elf_keep.sh`). A firmware installed from a release has its ELF in that
release (`pocketos.elf.xz`; upstream AmoledOS releases used `amoledos.elf.xz`), which the script fetches with
`gh`. With no ELF of that sha anywhere it stops and says so. `POST
/api/coredump/test` panics on purpose, to try the whole path.

The dump is the `/api/coredump` download with a 24-byte header before the ELF;
by hand: strip up to `\x7fELF` and `esp-coredump info_corefile --core <file>
--core-format elf <the ELF>`.

## Other tools

| Tool | What it does |
| --- | --- |
| `tools/install_fw.sh` | pushes the firmware over WiFi (`/api/ota`), keeping NVS, and keeps its ELF |
| `tools/coredump.sh [host]` | the last panic, decoded against the ELF of the firmware that made it |
| `tools/elf_keep.sh [elf]` | keeps an ELF as `build/elf/<sha>.elf`, for `coredump.sh` |
| `tools/gen_symbols.py` | generates the symbol table the apps resolve against |
| `tools/gen_fonts.py` | regenerates Montserrat with the Latin-1 supplement |
| `tools/gen_lang.py` | extracts, checks and embeds the translation catalogues |
| `tools/install_lang.sh <ip> <code>` | uploads a language pack over WiFi |
| `tools/captura.py <ip> [out.png]` | takes a screenshot of the board over HTTP |
| `tools/battery_night.py <ip>` | records a night on battery over WiFi; `--report` the morning after |
| `tools/ppm2png.py` | converts the games' PPM dumps to PNG |
| `tools/portal_dev_server.py` | serves the web portal against a local folder |

`tools/captura.py` wakes the screen first by default. Without that you nearly
always photograph the always-on face, because the watch dims after a minute;
`--sin-despertar` takes it exactly as it is.
