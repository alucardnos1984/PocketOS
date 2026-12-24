# Pocket Underground: known issues and limitations

| # | Issue | Where | Status |
| --- | --- | --- | --- |
| K1 | The IMU's axes against the panel are not verified on the 1.91-M; the landscape default (axis x, sign +1) is a guess | `pu_pocketos.c`, `card/.../controls.json` | open: one board check (tilt right, read the sign) settles it; the player can already invert in Controls |
| K2 | No card module has been loaded on the physical board yet (PocketOS acceptance test F17) | PocketOS | open, outside the game; the game is tested in the simulator and on the host until then |
| K3 | Frame push and render timing are unmeasured on the board; the developer overlay (Controls > Developer overlay) shows them | `pu_game.c` | open: needs the board |
| K4 | Phase 1 renders in the LVGL timer; the full-screen rotation pass costs a whole frame copy | `pu_pocketos.c` | by design for Phase 1; Phase 2 renders in bands straight into the panel frame on a core-0 worker |
| K5 | The touch controller reports taps aimed inside the screen near its edges on this board (PocketOS open item) | PocketOS touch | open, outside the game; race controls do not depend on the position, menus use large targets |
| K6 | No audio: the board has none | hardware | by design; sound events are issued for a future Android backend |
| K7 | The Games category needs the card override line until the firmware's table has `aos.underground` | `card/pocketos/categories.txt.add` | open: one firmware line at the next approved update |
| K8 | The developer font is upper case only | `pu_gfx.c` | by design; the game's pixel font arrives in Phase 3 |
