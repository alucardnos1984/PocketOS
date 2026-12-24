# Pocket Underground: known issues and limitations

| # | Issue | Where | Status |
| --- | --- | --- | --- |
| K1 | The IMU's axes against the panel are not verified on the 1.91-M; the landscape default (axis x, sign +1) is a guess | `pu_pocketos.c`, `card/.../controls.json` | open: one board check (tilt right, read the sign) settles it; the player can already invert in Controls |
| K2 | No card module has been loaded on the physical board yet (PocketOS acceptance test F17) | PocketOS | open, outside the game; the game is tested in the simulator and on the host until then |
| K3 | Frame rate, render and push times are unmeasured on the board, so the 30 fps target is not claimed; the developer overlay (Controls > Developer overlay) shows them | `pu_game.c`, `pu_pocketos.c` | open: needs the board |
| K4 | ~~Phase 1 renders in the LVGL timer with a full-screen rotation pass~~ | `pu_pocketos.c` | **fixed in Phase 2**: a core-0 worker draws 24-row bands and rotates each straight into one of three panel frames |
| K5 | The touch controller reports taps aimed inside the screen near its edges on this board (PocketOS open item) | PocketOS touch | open, outside the game; race controls do not depend on the position, menus use large targets |
| K6 | No audio: the board has none | hardware | by design; sound events are issued for a future Android backend |
| K7 | The Games category needs the card override line until the firmware's table has `aos.underground` | `card/pocketos/categories.txt.add` | open: one firmware line at the next approved update |
| K8 | The developer font is upper case only | `pu_gfx.c` | **fixed in Phase 3** for what the player reads (the game's font); the developer overlay keeps the 5x7 font |
| K9 | The race's artwork is temporary, painted by code | `pu_art.c` | **replaced in Phase 3** by the packs; the painted art stays as the fallback |
| K10 | The worker runs at priority 3 on core 0 (below LVGL's 4, as aos_hal.h asks); Turbo uses 5. Whether 3 costs frames is unmeasured | `pu_pocketos.c` | open: measure on the board, both values |
| K11 | On exit, the panel frames are freed after the worker stops and the push timer is deleted, as Turbo does; whether a blit can still be reading the last frame at that moment depends on the HAL | `pu_pocketos.c` | open: watch for a corrupt last frame on exit on the board |
| K12 | No rivals yet: races are against the clock, with traffic | `pu_race.c` | by design: rivals and race types are Phase 4 |
| K13 | The simulator reports a core dump when killed by `timeout`; the stock apps do the same | simulator | not the game's; noted so it is not mistaken for one |
| K14 | Menu screens still use the development style; the packed backgrounds, logo and icons are not drawn yet | `pu_game.c` | open at the ESP32 checkpoint |
| K15 | Pack corruption and no-card fallback paths have no automated test | `tests/test_core.c` | open at the ESP32 checkpoint |
| K16 | Race memory with the packed art is 2,057 KB on the host; PSRAM use on the board is unmeasured | `pu_art.c`, `pu_render.c` | open: needs the board |
| K17 | ESP32 development stopped on 2026-12-24; the project continues for Android and Windows | — | by decision of the owner |
