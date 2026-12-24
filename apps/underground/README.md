# Pocket Underground

A retro pixel-art street racing career game for PocketOS, with a portable core
meant for a later Android release. **Development build: Phases 0–2 of 13.**
The title screen, controls, saves, an input test, and TEST DRIVE: two laps of
a 4.1 km development circuit in any of the five cars, with temporary art.

- Card module `underground.so`, id `aos.underground`, in the Games category.
- Data on the card in `games/pocket_underground/`.
- Steer by tilting (landscape, USB-C on the left), hold to brake, double tap
  for NOS, pause button top right.

## Build

```powershell
# the module (firmware built first, as for every module)
.\tools\build_apps.ps1 -IdfPath C:\esp-pocketOS\v6.1.1\esp-idf -ToolsPath C:\Espressif `
  -PythonEnvPath C:\Espressif\tools\python\v6.1.1\venv -Modules underground
```

```sh
# the core's unit tests, on Linux or in WSL (gcc, ASan, UBSan)
sh apps/underground/tests/run_tests.sh            # add --shots for screenshots in tests/out/
```

The simulator (`sim/`) compiles the game in like every app; open it with
`AOS_SIM_VIEW=aos.underground`.

## Documents

[Phase 0 report](docs/PHASE0_REPORT.md) ·
[Status](docs/DEVELOPMENT_STATUS.md) ·
[Architecture](docs/ARCHITECTURE.md) ·
[Game design](docs/GAME_DESIGN.md) ·
[Asset pipeline](docs/ASSET_PIPELINE.md) ·
[Economy](docs/ECONOMY_BALANCE.md) ·
[Tests](docs/TEST_REPORT.md) ·
[Known issues](docs/KNOWN_ISSUES.md) ·
[Android](docs/ANDROID_PORTING.md) ·
[Changelog](docs/CHANGELOG.md) ·
[microSD package](card/README.md)
