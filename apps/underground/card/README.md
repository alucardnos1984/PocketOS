# The microSD package

Files to copy to the card, by path from the card's root, once the owner
approves installing on the board:

| From | To | |
| --- | --- | --- |
| `apps/underground/build/underground.so` | `apps/underground.so` | the module (built by `tools/build_apps.ps1 -Modules underground`) |
| `games/pocket_underground/` | `games/pocket_underground/` | manifest and configuration; the game creates `saves/` itself |
| `pocketos/categories.txt.add` | append its last line to `pocketos/categories.txt` | puts the game in Games until the firmware's table has it |

`config/controls.json` is optional: without it the game uses its built-in
defaults. Its tilt axis (`x`, sign `1`) is a guess until the IMU's axes are
checked on the board.
