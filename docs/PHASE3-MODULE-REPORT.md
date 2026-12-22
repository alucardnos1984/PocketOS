# Phase 3 — module compatibility report

Every dynamic module in the repository, rebuilt for the ESP-IDF 6.1.1 firmware
and checked against it. Generated on 2026-12-21 from `build/module-report`
(written by `tools/build_apps.ps1 -IncludeTests`). The re-validation against
the final firmware uses `tools/check_module.py`. The contract being checked is
described in [MODULE-ABI.md](MODULE-ABI.md).

**All results here are static.** A module that passes has built, imports only
symbols the firmware exports, uses only relocations the loader handles, carries
the firmware's ABI number and C library, and embeds no local path. None of this
shows that it loads or runs on a board; nothing was flashed.

> **Superseded by Phase 3.5.** This report is the Phase 3 record and is kept
> as it was. The open items it lists were resolved in Phase 3.5, which was
> approved on 2026-12-22:
>
> - the two failing modules (chatarra, visor3d);
> - hardware atomics on PSRAM;
> - the loader version mismatch;
> - the Store and updater pointing at upstream.
>
> All 115 modules now pass against the final firmware, with the build
> compatibility identifier `PCOMPAT1-8abb21c3bac8a5c7805fae7f9f76947c`. See
> [PHASE35-STABILIZATION-REPORT.md](PHASE35-STABILIZATION-REPORT.md).

## Environment

| | |
| --- | --- |
| ESP-IDF | v6.1.1 |
| Compiler | GCC 15.2.0 (`esp-15.2.0_20251204`), Newlib 4.5.0 |
| Firmware | `amoledos.bin` 0x43EA80 B; the symbol table regenerated from it is identical to the committed one (2,978 symbols) |
| Module configuration | 286 `CONFIG_LV_*` and 16 `CONFIG_LIBC_*` options synced from the firmware (`tools/module_sync.py`); libc Newlib |
| Manifests | all 115 at `idf: ">=6.1.1,<6.2"`; LVGL `==9.5.0`, `espressif/elf_loader ^1.3.3` unchanged |

## Results in brief

* **115 modules attempted** (74 apps, 40 watchfaces, 1 loader test): **113 pass**, 2 fail.
* Both failures are pre-existing defects of the repository, not of the
  migration, and both modules pass every check once the defect is set aside
  (verified with temporary changes, then restored; see "Failures").
* No module imports a symbol the firmware does not export; no unsupported
  relocation type; no ABI mismatch; no embedded local path; every module
  configured with Newlib like the firmware.
* Three modules (DOOM, Game Boy, NES) use hardware atomic read-modify-write
  instructions on data the loader places in PSRAM; pre-existing, see
  "Hardware atomics".
* One compiler warning in module code (DOOM).

## Summary (generated)

Modules attempted: **115**. failed: 2, ok: 113.

| Kind | Attempted | ok | built, check failed | build failed |
| --- | ---: | ---: | ---: | ---: |
| Applications | 74 | 72 | 0 | 2 |
| Watchfaces | 40 | 40 | 0 | 0 |
| Loader tests | 1 | 1 | 0 | 0 |

Sizes: 1,708 B to 438,484 B, total 5,082,252 B.
Build time: 197 min in all, median 120 s a module.

## Applications (74)

| Module | Result | Size (B) | ABI | Imports | Missing | Relocations | Warnings | s32c1i | Local paths |
| --- | --- | ---: | --- | ---: | --- | --- | ---: | ---: | --- |
| afinador | ok | 18016 | 3 | 74 | none | GLOB_DAT=4 JMP_SLOT=75 RELATIVE=91 RTLD=2 | 0 | 0 | none |
| arkanos | ok | 34304 | 3 | 68 | none | GLOB_DAT=5 JMP_SLOT=113 RELATIVE=224 RTLD=2 | 0 | 0 | none |
| asteroides | ok | 116196 | 3 | 107 | none | GLOB_DAT=4 JMP_SLOT=162 RELATIVE=418 RTLD=2 | 0 | 0 | none |
| atasco | ok | 21772 | 3 | 70 | none | GLOB_DAT=4 JMP_SLOT=75 RELATIVE=221 RTLD=2 | 0 | 0 | none |
| blackjack | ok | 42184 | 3 | 94 | none | GLOB_DAT=6 JMP_SLOT=120 RELATIVE=273 RTLD=2 | 0 | 0 | none |
| ble | ok | 184756 | 3 | 155 | none | GLOB_DAT=17 JMP_SLOT=250 RELATIVE=2025 RTLD=2 | 0 | 0 | none |
| bolos | ok | 78724 | 3 | 110 | none | GLOB_DAT=18 JMP_SLOT=152 RELATIVE=247 RTLD=2 | 0 | 0 | none |
| burbujas | ok | 39516 | 3 | 76 | none | GLOB_DAT=6 JMP_SLOT=124 RELATIVE=133 RTLD=2 | 0 | 0 | none |
| buscaminas | ok | 13080 | 3 | 51 | none | GLOB_DAT=3 JMP_SLOT=48 RELATIVE=64 RTLD=2 | 0 | 0 | none |
| camaras | ok | 37596 | 3 | 97 | none | GLOB_DAT=4 JMP_SLOT=120 RELATIVE=202 RTLD=2 | 0 | 0 | none |
| canos | ok | 75208 | 3 | 97 | none | GLOB_DAT=3 JMP_SLOT=127 RELATIVE=225 RTLD=2 | 0 | 0 | none |
| cauce | ok | 32740 | 3 | 86 | none | GLOB_DAT=3 JMP_SLOT=100 RELATIVE=148 RTLD=2 | 0 | 0 | none |
| chatarra | **failed** (compile) | — | — | — | none | — | 0 | 0 | none |
| cjump | ok | 33004 | 3 | 71 | none | GLOB_DAT=8 JMP_SLOT=107 RELATIVE=129 RTLD=2 | 0 | 0 | none |
| claudito | ok | 34492 | 3 | 45 | none | GLOB_DAT=22 JMP_SLOT=69 RELATIVE=313 RTLD=2 | 0 | 0 | none |
| clima | ok | 31964 | 3 | 94 | none | GLOB_DAT=4 JMP_SLOT=106 RELATIVE=168 RTLD=2 | 0 | 0 | none |
| cotiz | ok | 13200 | 3 | 53 | none | GLOB_DAT=4 JMP_SLOT=56 RELATIVE=99 RTLD=2 | 0 | 0 | none |
| criaturas | ok | 50624 | 3 | 107 | none | GLOB_DAT=5 JMP_SLOT=161 RELATIVE=328 RTLD=2 | 0 | 0 | none |
| crucigrama | ok | 28180 | 3 | 81 | none | GLOB_DAT=4 JMP_SLOT=109 RELATIVE=225 RTLD=2 | 0 | 0 | none |
| dados | ok | 7560 | 3 | 37 | none | GLOB_DAT=4 JMP_SLOT=33 RELATIVE=43 RTLD=2 | 0 | 0 | none |
| doom | ok | 438484 | 3 | 102 | none | GLOB_DAT=1206 JMP_SLOT=806 RELATIVE=2056 RTLD=8 | 1 | 8 | none |
| escaner | ok | 7492 | 3 | 39 | none | GLOB_DAT=3 JMP_SLOT=36 RELATIVE=49 RTLD=2 | 0 | 0 | none |
| espectros | ok | 50492 | 3 | 102 | none | GLOB_DAT=11 JMP_SLOT=112 RELATIVE=163 RTLD=2 | 0 | 0 | none |
| flappy | ok | 8132 | 3 | 48 | none | GLOB_DAT=2 JMP_SLOT=46 RELATIVE=26 RTLD=2 | 0 | 0 | none |
| flipper | ok | 55368 | 3 | 100 | none | GLOB_DAT=12 JMP_SLOT=118 RELATIVE=148 RTLD=2 | 0 | 0 | none |
| fusion | ok | 42320 | 3 | 97 | none | GLOB_DAT=11 JMP_SLOT=144 RELATIVE=191 RTLD=2 | 0 | 0 | none |
| g2043 | ok | 43524 | 3 | 68 | none | GLOB_DAT=12 JMP_SLOT=113 RELATIVE=255 RTLD=2 | 0 | 0 | none |
| gameboy | ok | 78784 | 3 | 104 | none | GLOB_DAT=21 JMP_SLOT=178 RELATIVE=402 RTLD=2 | 0 | 10 | none |
| gecko | ok | 70748 | 3 | 97 | none | GLOB_DAT=10 JMP_SLOT=151 RELATIVE=199 RTLD=2 | 0 | 0 | none |
| gemas | ok | 35672 | 3 | 80 | none | GLOB_DAT=4 JMP_SLOT=106 RELATIVE=106 RTLD=2 | 0 | 0 | none |
| generala | ok | 39144 | 3 | 77 | none | GLOB_DAT=4 JMP_SLOT=86 RELATIVE=218 RTLD=2 | 0 | 0 | none |
| golf | ok | 148908 | 3 | 126 | none | GLOB_DAT=6 JMP_SLOT=275 RELATIVE=869 RTLD=4 | 0 | 0 | none |
| habitos | ok | 30144 | 3 | 87 | none | GLOB_DAT=3 JMP_SLOT=113 RELATIVE=127 RTLD=2 | 0 | 0 | none |
| hello_app | ok | 3220 | 3 | 18 | none | GLOB_DAT=1 JMP_SLOT=17 RELATIVE=11 RTLD=2 | 0 | 0 | none |
| hockey | ok | 45116 | 3 | 90 | none | GLOB_DAT=4 JMP_SLOT=103 RELATIVE=142 RTLD=2 | 0 | 0 | none |
| laberinto | ok | 12972 | 3 | 47 | none | GLOB_DAT=1 JMP_SLOT=46 RELATIVE=58 RTLD=2 | 0 | 0 | none |
| lua | ok | 149960 | 3 | 125 | none | GLOB_DAT=10 JMP_SLOT=262 RELATIVE=1419 RTLD=4 | 0 | 0 | none |
| lumbre | ok | 113540 | 3 | 118 | none | GLOB_DAT=15 JMP_SLOT=221 RELATIVE=541 RTLD=2 | 0 | 0 | none |
| mapas | ok | 77184 | 3 | 134 | none | GLOB_DAT=6 JMP_SLOT=166 RELATIVE=503 RTLD=2 | 0 | 0 | none |
| marcador | ok | 50272 | 3 | 93 | none | GLOB_DAT=10 JMP_SLOT=155 RELATIVE=206 RTLD=2 | 0 | 0 | none |
| mate | ok | 34920 | 3 | 77 | none | GLOB_DAT=3 JMP_SLOT=101 RELATIVE=199 RTLD=2 | 0 | 0 | none |
| metronomo | ok | 17564 | 3 | 66 | none | GLOB_DAT=4 JMP_SLOT=62 RELATIVE=97 RTLD=2 | 0 | 0 | none |
| mila | ok | 105836 | 3 | 135 | none | GLOB_DAT=3 JMP_SLOT=273 RELATIVE=549 RTLD=4 | 0 | 0 | none |
| monsterhop | ok | 138476 | 3 | 138 | none | GLOB_DAT=3 JMP_SLOT=266 RELATIVE=893 RTLD=4 | 0 | 0 | none |
| neon | ok | 34168 | 3 | 89 | none | GLOB_DAT=4 JMP_SLOT=103 RELATIVE=103 RTLD=2 | 0 | 0 | none |
| nes | ok | 160192 | 3 | 111 | none | GLOB_DAT=73 JMP_SLOT=216 RELATIVE=684 RTLD=2 | 0 | 7 | none |
| notas | ok | 20844 | 3 | 72 | none | GLOB_DAT=3 JMP_SLOT=75 RELATIVE=112 RTLD=2 | 0 | 0 | none |
| palabra | ok | 25480 | 3 | 73 | none | GLOB_DAT=6 JMP_SLOT=83 RELATIVE=180 RTLD=2 | 0 | 0 | none |
| parejas | ok | 58428 | 3 | 80 | none | GLOB_DAT=3 JMP_SLOT=119 RELATIVE=218 RTLD=2 | 0 | 0 | none |
| pixel | ok | 33880 | 3 | 101 | none | GLOB_DAT=4 JMP_SLOT=110 RELATIVE=270 RTLD=2 | 0 | 0 | none |
| pong | ok | 8372 | 3 | 47 | none | GLOB_DAT=3 JMP_SLOT=44 RELATIVE=33 RTLD=2 | 0 | 0 | none |
| python | ok | 325840 | 3 | 128 | none | GLOB_DAT=1114 JMP_SLOT=662 RELATIVE=2645 RTLD=6 | 0 | 0 | none |
| qr | ok | 11764 | 3 | 68 | none | GLOB_DAT=4 JMP_SLOT=64 RELATIVE=58 RTLD=2 | 0 | 0 | none |
| radar | ok | 9800 | 3 | 53 | none | GLOB_DAT=2 JMP_SLOT=51 RELATIVE=56 RTLD=2 | 0 | 0 | none |
| radio | ok | 24128 | 3 | 101 | none | GLOB_DAT=6 JMP_SLOT=116 RELATIVE=131 RTLD=2 | 0 | 0 | none |
| recorder | ok | 19472 | 3 | 79 | none | GLOB_DAT=4 JMP_SLOT=91 RELATIVE=84 RTLD=2 | 0 | 0 | none |
| reloj_ajedrez | ok | 21448 | 3 | 68 | none | GLOB_DAT=3 JMP_SLOT=73 RELATIVE=130 RTLD=2 | 0 | 0 | none |
| remoto | ok | 29044 | 3 | 95 | none | GLOB_DAT=4 JMP_SLOT=117 RELATIVE=186 RTLD=2 | 0 | 0 | none |
| respirar | ok | 19472 | 3 | 65 | none | GLOB_DAT=4 JMP_SLOT=75 RELATIVE=115 RTLD=2 | 0 | 0 | none |
| ruedas | ok | 29848 | 3 | 84 | none | GLOB_DAT=3 JMP_SLOT=105 RELATIVE=104 RTLD=2 | 0 | 0 | none |
| sensores | ok | 10876 | 3 | 52 | none | GLOB_DAT=2 JMP_SLOT=56 RELATIVE=67 RTLD=2 | 0 | 0 | none |
| simon | ok | 6456 | 3 | 35 | none | GLOB_DAT=3 JMP_SLOT=32 RELATIVE=28 RTLD=2 | 0 | 0 | none |
| solitario | ok | 58280 | 3 | 99 | none | GLOB_DAT=7 JMP_SLOT=159 RELATIVE=206 RTLD=2 | 0 | 0 | none |
| sorteos | ok | 21228 | 3 | 79 | none | GLOB_DAT=5 JMP_SLOT=82 RELATIVE=103 RTLD=2 | 0 | 0 | none |
| sudoku | ok | 79500 | 3 | 85 | none | GLOB_DAT=27 JMP_SLOT=143 RELATIVE=332 RTLD=2 | 0 | 0 | none |
| tablero | ok | 60216 | 3 | 85 | none | GLOB_DAT=3 JMP_SLOT=159 RELATIVE=247 RTLD=2 | 0 | 0 | none |
| topos | ok | 46700 | 3 | 75 | none | GLOB_DAT=6 JMP_SLOT=113 RELATIVE=365 RTLD=2 | 0 | 0 | none |
| truco | ok | 28476 | 3 | 79 | none | GLOB_DAT=2 JMP_SLOT=93 RELATIVE=157 RTLD=2 | 0 | 0 | none |
| turbo | ok | 95908 | 3 | 137 | none | GLOB_DAT=8 JMP_SLOT=221 RELATIVE=421 RTLD=2 | 0 | 0 | none |
| video | ok | 17068 | 3 | 85 | none | GLOB_DAT=3 JMP_SLOT=86 RELATIVE=52 RTLD=2 | 0 | 0 | none |
| visor3d | **failed** (cmake) | — | — | — | none | — | 0 | 0 | none |
| vitral | ok | 58936 | 3 | 85 | none | GLOB_DAT=9 JMP_SLOT=149 RELATIVE=326 RTLD=2 | 0 | 0 | none |
| vuelos | ok | 44184 | 3 | 105 | none | GLOB_DAT=16 JMP_SLOT=120 RELATIVE=465 RTLD=2 | 0 | 0 | none |
| walkie | ok | 8876 | 3 | 46 | none | GLOB_DAT=3 JMP_SLOT=45 RELATIVE=42 RTLD=2 | 0 | 0 | none |

## Watchfaces (40)

| Module | Result | Size (B) | ABI | Imports | Missing | Relocations | Warnings | s32c1i | Local paths |
| --- | --- | ---: | --- | ---: | --- | --- | ---: | ---: | --- |
| face_acuario | ok | 15236 | 1 | 49 | none | GLOB_DAT=2 JMP_SLOT=47 RELATIVE=33 RTLD=2 | 0 | 0 | none |
| face_agua | ok | 12652 | 1 | 50 | none | GLOB_DAT=2 JMP_SLOT=48 RELATIVE=28 RTLD=2 | 0 | 0 | none |
| face_agujas | ok | 14796 | 1 | 46 | none | JMP_SLOT=46 RELATIVE=47 RTLD=2 | 0 | 0 | none |
| face_arena | ok | 10928 | 1 | 44 | none | GLOB_DAT=2 JMP_SLOT=42 RELATIVE=29 RTLD=2 | 0 | 0 | none |
| face_avisos | ok | 24176 | 1 | 64 | none | GLOB_DAT=3 JMP_SLOT=61 RELATIVE=148 RTLD=2 | 0 | 0 | none |
| face_bloques | ok | 18448 | 1 | 55 | none | GLOB_DAT=1 JMP_SLOT=54 RELATIVE=51 RTLD=2 | 0 | 0 | none |
| face_casa | ok | 12320 | 1 | 58 | none | GLOB_DAT=4 JMP_SLOT=54 RELATIVE=89 RTLD=2 | 0 | 0 | none |
| face_cielo | ok | 38852 | 1 | 66 | none | GLOB_DAT=3 JMP_SLOT=63 RELATIVE=209 RTLD=2 | 0 | 0 | none |
| face_criatura | ok | 28908 | 1 | 63 | none | GLOB_DAT=3 JMP_SLOT=60 RELATIVE=68 RTLD=2 | 0 | 0 | none |
| face_crono | ok | 29648 | 1 | 55 | none | GLOB_DAT=2 JMP_SLOT=53 RELATIVE=98 RTLD=2 | 0 | 0 | none |
| face_eco | ok | 21424 | 1 | 72 | none | GLOB_DAT=2 JMP_SLOT=70 RELATIVE=59 RTLD=2 | 0 | 0 | none |
| face_esqueleto | ok | 40404 | 1 | 41 | none | JMP_SLOT=41 RELATIVE=107 RTLD=2 | 0 | 0 | none |
| face_ferro | ok | 19736 | 1 | 73 | none | GLOB_DAT=2 JMP_SLOT=71 RELATIVE=46 RTLD=2 | 0 | 0 | none |
| face_foto | ok | 15152 | 1 | 75 | none | GLOB_DAT=3 JMP_SLOT=72 RELATIVE=60 RTLD=2 | 0 | 0 | none |
| face_fuego | ok | 10972 | 1 | 47 | none | GLOB_DAT=2 JMP_SLOT=45 RELATIVE=31 RTLD=2 | 0 | 0 | none |
| face_gecko | ok | 172048 | 1 | 64 | none | GLOB_DAT=2 JMP_SLOT=62 RELATIVE=77 RTLD=2 | 0 | 0 | none |
| face_generativo | ok | 20140 | 1 | 63 | none | GLOB_DAT=2 JMP_SLOT=61 RELATIVE=78 RTLD=2 | 0 | 0 | none |
| face_glow | ok | 13088 | 1 | 55 | none | GLOB_DAT=1 JMP_SLOT=54 RELATIVE=45 RTLD=2 | 0 | 0 | none |
| face_hello | ok | 4276 | 1 | 26 | none | GLOB_DAT=2 JMP_SLOT=24 RELATIVE=14 RTLD=2 | 0 | 0 | none |
| face_horizonte | ok | 24572 | 1 | 70 | none | GLOB_DAT=3 JMP_SLOT=67 RELATIVE=95 RTLD=2 | 0 | 0 | none |
| face_info | ok | 29044 | 1 | 100 | none | GLOB_DAT=4 JMP_SLOT=96 RELATIVE=185 RTLD=2 | 0 | 0 | none |
| face_jardin | ok | 27372 | 1 | 63 | none | GLOB_DAT=3 JMP_SLOT=60 RELATIVE=75 RTLD=2 | 0 | 0 | none |
| face_kaleido | ok | 10636 | 1 | 46 | none | GLOB_DAT=2 JMP_SLOT=44 RELATIVE=25 RTLD=2 | 0 | 0 | none |
| face_lava | ok | 16444 | 1 | 58 | none | GLOB_DAT=2 JMP_SLOT=56 RELATIVE=45 RTLD=2 | 0 | 0 | none |
| face_lcd | ok | 24096 | 1 | 66 | none | GLOB_DAT=2 JMP_SLOT=64 RELATIVE=93 RTLD=2 | 0 | 0 | none |
| face_lluvia | ok | 10892 | 1 | 46 | none | GLOB_DAT=2 JMP_SLOT=44 RELATIVE=31 RTLD=2 | 0 | 0 | none |
| face_luna | ok | 20652 | 1 | 55 | none | GLOB_DAT=4 JMP_SLOT=51 RELATIVE=90 RTLD=2 | 0 | 0 | none |
| face_mascota | ok | 18320 | 1 | 62 | none | GLOB_DAT=3 JMP_SLOT=59 RELATIVE=41 RTLD=2 | 0 | 0 | none |
| face_mundo | ok | 67128 | 1 | 59 | none | GLOB_DAT=4 JMP_SLOT=55 RELATIVE=89 RTLD=2 | 0 | 0 | none |
| face_navidad | ok | 28504 | 1 | 60 | none | GLOB_DAT=2 JMP_SLOT=58 RELATIVE=106 RTLD=2 | 0 | 0 | none |
| face_ojos | ok | 24800 | 1 | 67 | none | GLOB_DAT=2 JMP_SLOT=65 RELATIVE=65 RTLD=2 | 0 | 0 | none |
| face_orbitas | ok | 10936 | 1 | 47 | none | GLOB_DAT=2 JMP_SLOT=45 RELATIVE=27 RTLD=2 | 0 | 0 | none |
| face_paisaje | ok | 27148 | 1 | 71 | none | GLOB_DAT=2 JMP_SLOT=69 RELATIVE=86 RTLD=2 | 0 | 0 | none |
| face_palabras | ok | 7736 | 1 | 25 | none | GLOB_DAT=1 JMP_SLOT=24 RELATIVE=85 RTLD=2 | 0 | 0 | none |
| face_pendulo | ok | 27292 | 1 | 57 | none | GLOB_DAT=2 JMP_SLOT=55 RELATIVE=80 RTLD=2 | 0 | 0 | none |
| face_plasma | ok | 10580 | 1 | 50 | none | GLOB_DAT=2 JMP_SLOT=48 RELATIVE=28 RTLD=2 | 0 | 0 | none |
| face_radar | ok | 19328 | 1 | 76 | none | GLOB_DAT=3 JMP_SLOT=73 RELATIVE=64 RTLD=2 | 0 | 0 | none |
| face_sismografo | ok | 20240 | 1 | 67 | none | GLOB_DAT=3 JMP_SLOT=64 RELATIVE=74 RTLD=2 | 0 | 0 | none |
| face_terminal | ok | 50232 | 1 | 65 | none | GLOB_DAT=6 JMP_SLOT=63 RELATIVE=146 RTLD=2 | 0 | 0 | none |
| face_zen | ok | 21116 | 1 | 59 | none | GLOB_DAT=2 JMP_SLOT=57 RELATIVE=68 RTLD=2 | 0 | 0 | none |

## Loader tests (1)

| Module | Result | Size (B) | ABI | Imports | Missing | Relocations | Warnings | s32c1i | Local paths |
| --- | --- | ---: | --- | ---: | --- | --- | ---: | ---: | --- |
| globtest | ok | 1708 | 3 | 1 | none | GLOB_DAT=2 JMP_SLOT=1 RELATIVE=11 RTLD=2 | 0 | 0 | none |

## Failures

* **chatarra** (app): failed, compile
  * `FAILED: esp-idf/main/CMakeFiles/__idf_main.dir/ch_world.c.obj`
  * `..\main\ch_world.c:394:5: error: missing initializer for field 'prio' of 'tile_t' [-Werror=missing-field-initializers]`
  * `..\main\ch_world.c:401:5: error: missing initializer for field 'borde' of 'tile_t' [-Werror=missing-field-initializers]`
  * `..\main\ch_world.c:402:5: error: missing initializer for field 'borde' of 'tile_t' [-Werror=missing-field-initializers]`
  * `..\main\ch_world.c:403:5: error: missing initializer for field 'borde' of 'tile_t' [-Werror=missing-field-initializers]`
  * `..\main\ch_world.c:404:5: error: missing initializer for field 'prio' of 'tile_t' [-Werror=missing-field-initializers]`
* **visor3d** (app): failed, cmake
  * `CMake Error at <esp-idf>/tools/cmake/build.cmake:707 (message):`
  * `NotADirectoryError: [WinError 267] The directory name is invalid:`

## Imported symbols

549 distinct symbols are imported by the modules, by origin:

| Origin | Distinct symbols |
| --- | ---: |
| LVGL | 263 |
| PocketOS API | 178 |
| C library (Newlib) | 90 |
| ESP-IDF / components | 10 |
| libgcc / compiler | 8 |

The SDK-dependent imports (108): `__bswapsi2`, `__divdi3`, `__divsf3`, `__errno`, `__extendsfdf2`, `__getreent`, `__moddi3`, `__truncdfsf2`, `__udivdi3`, `__umoddi3`, `_ctype_`, `abort`, `acosf`, `asinf`, `atan2f`, `atoi`, `calloc`, `ceilf`, `clock`, `closedir`, `cosf`, `exp2f`, `expf`, `fclose`, `feof`, `ferror`, `fflush`, `floorf`, `fmodf`, `fopen`, `fprintf`, `fputc`, `fputs`, `fread`, `free`, `freopen`, `frexpf`, `fseek`, `ftell`, `fwrite`, `getc`, `getenv`, `heap_caps_free`, `heap_caps_malloc`, `heap_caps_realloc`, `hypotf`, `jpeg_calloc_align`, `jpeg_dec_close`, `jpeg_dec_get_outbuf_len`, `jpeg_dec_open`, `jpeg_dec_parse_header`, `jpeg_dec_process`, `jpeg_free_align`, `localeconv`, `localtime_r`, `log10f`, `log2f`, `logf`, `longjmp`, `malloc`, `memchr`, `memcmp`, `memcpy`, `memmove`, `memset`, `mkdir`, `mktime`, `opendir`, `powf`, `printf`, `puts`, `qsort`, `readdir`, `realloc`, `remove`, `rename`, `rewind`, `roundf`, `setjmp`, `setvbuf`, `sinf`, `snprintf`, `sqrtf`, `sscanf`, `stat`, `strcasecmp`, `strcat`, `strchr`, `strcmp`, `strcoll`, `strcpy`, `strerror`, `strlen`, `strncmp`, `strncpy`, `strnlen`, `strpbrk`, `strrchr`, `strspn`, `strstr`, `strtod`, `strtof`, `strtol`, `strtoul`, `tanf`, `time`, `unlink`, `vsnprintf`.

## Compiler warnings

* doom (module): `apps/doom/main/port/dg_system.c:433: 'noreturn' function does return`

## Root causes of the failures

### chatarra — `-Werror=missing-field-initializers`

`ch_world.c`'s `TILES[]` table initialises its rows positionally and leaves out
the two trailing fields `prio` and `borde` in 34 rows. The structure's comment
says this is on purpose (the zero defaults mean "no fringe"). The `.so` itself
is compiled without `-Wextra`, but its `so` target depends on the app's `main`
component, which ESP-IDF builds with its defaults (`-Wall -Werror -Wextra
-Wno-error=extra`), and `missing-field-initializers` is an error there.

Not a migration regression: ESP-IDF 5.5.1 and 6.1.1 pass the same warning
flags, and the same file fails the same way with GCC 14.4 and with GCC 15.2,
with `-std=gnu17` and `gnu23`. (The toolchain upstream used, GCC 14.2, was not
tried.)

Verified: with `target_compile_options(${COMPONENT_LIB} PRIVATE
-Wno-missing-field-initializers)` added to `apps/chatarra/main/CMakeLists.txt`
the module builds and passes every check (194,288 B, ABI 3, 66 imports, no
warnings). The change was reverted; it is proposed, not applied. Designated
initialisers in the table would be the alternative that keeps the warning on.

### visor3d — a committed symbolic link

`apps/visor3d/managed_components` is tracked as a symbolic link (git mode
120000) to `../../../ESP32S3_AmoledOS/apps/doom/managed_components`, a path on
the upstream author's machine. On Windows (`core.symlinks=false`) it is checked
out as a 54-byte text file, and the component manager fails with
`NotADirectoryError` when it lists `managed_components`. On any other machine
it is a dangling link.

Verified: with the file moved aside, the module builds and passes every check
(24,000 B, ABI 3, 91 imports). The file was put back. Proposed fix: remove the
link from the index (`git rm --cached`) — `managed_components/` is generated —
which needs approval like any commit.

## Hardware atomics

The loader places a module's `.data`/`.bss` in PSRAM and the firmware is built
with `-mdisable-hardware-atomics` because `S32C1I` is not atomic on external
RAM; modules are compiled without it (MODULE-ABI.md, "Atomics in PSRAM").
Counted as `WSR SCOMPARE1` followed by `S32C1I` within four instructions (a
lone match is a literal pool decoded as code; eight such false matches were
discarded):

| Module | Sequences | Source |
| --- | ---: | --- |
| doom | 8 | `port/dg_video.c` (frame-slot compare-and-swap) |
| gameboy | 10 | `gb_run.c` (slot compare-and-swap, `__atomic_add_fetch`, `__atomic_exchange_n`, `__atomic_or_fetch`) |
| nes | 7 | `na_run.c` (slot compare-and-swap) |

The same counts come out of the objects compiled with GCC 14.4: pre-existing.
Python, the camera viewer, Espectros and Sudoku use only atomic loads and
stores or `__sync_synchronize`, which do not need `S32C1I`.

## Other observations

* **elf_loader version in the module projects.** Every module project
  resolves `espressif/elf_loader` 1.3.5 from the registry (`^1.3.3`; module
  `dependencies.lock` files are not tracked, so this was already the case),
  while the firmware uses the local 1.3.3 copy by `override_path`. The `.so` is
  built by the local copy's `project_so()` (`apps/common.cmake` puts it first),
  and no module includes the loader's headers, so the difference does not
  reach the binaries. Pinning the module manifests to the local copy would
  remove it.
* **`IRAM_ATTR` redefined** in the Game Boy and NES cores (`gnuboy.h`,
  `nes_rg_shim.h` and `nofrendo/nes/utils.h` define it empty; `esp_attr.h`
  redefines it when included later). Neither `.so` nor any of their objects
  contains an `.iram1` section, so no code was sent to a section the loader
  would not place.
* **DOOM warning**: `dg_system.c:433`. The file declares `dg_fatal()`
  `noreturn` (line 37) and ends it with `dg_exit()`, but it does not include
  `dg_compat.h`, where `dg_exit()` gets its `noreturn`; there the compiler
  only sees `dg_exit()`'s own definition, without the attribute. `dg_exit()`
  does not return (it ends in `longjmp` or `abort`), so the warning is
  harmless. Pre-existing.
* **Reproducibility**: the Lua `.so` built by the script is byte-identical to
  the one built earlier from a differently named directory, so module builds
  do not depend on where they are built.
* **Imported symbols**: the C-library imports involving structures (`stat`,
  `readdir`, `localtime_r`/`mktime`, `setjmp`/`longjmp`, `localeconv`, the
  `FILE` functions, `_ctype_`) all use layouts measured identical between
  Newlib 4.3.0 and 4.5.0 (MODULE-ABI.md, "ABI policy").

## How to reproduce

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build_apps.ps1 `
    -IdfPath <esp-idf 6.1.1> -ToolsPath <IDF_TOOLS_PATH> -PythonEnvPath <venv> -IncludeTests
```

Firmware first (`tools/build_firmware.ps1`). About 3 h 20 min for all 115 on a
16-thread machine, two minutes a module with the shared compiler cache.
