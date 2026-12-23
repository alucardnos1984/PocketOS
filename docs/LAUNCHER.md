# The home screen: categories (Beta 1.1)

PocketOS opens on a home screen of eight categories, not on one long list of
apps. This page describes what it shows, how apps are sorted, how the card
can change that, and how Home and Back move between the screens.

- Code: `components/aos_ui/aos_launcher.c` (the screens) and
  `components/aos_ui/aos_shell_categories.c` (the sorting).
- Inventory behind the sorting: [BETA11-OS-AUDIT.md](BETA11-OS-AUDIT.md).

## What it shows

Under the status bar, the PocketOS name ("Pocket" in white, "OS" in red),
then eight tiles in two columns. Each tile has an icon, the category's name
and how many apps it holds.

| Category | What goes in it |
| --- | --- |
| Games | arcade, puzzle and board games, emulators |
| Tools | calculator, converter, notes, checklists, QR, level, Activity, the USB keyboard tools, the Wi-Fi-backed tools |
| Wireless | Link, the BLE and Wi-Fi scanners, radar, flights |
| Media | photos, video, music, pixel art, cameras, maps, 3D viewer |
| Clock | alarms, calendar, timer, stopwatch, world clock, Pomodoro |
| Files | nothing yet: no file manager exists (audit decision D-11) |
| Live | Life, pets and animations |
| Settings | Settings |

Tapping a tile opens the category: a list of its apps, with the category's
name at the top. An empty category says so.

The tiles use the same icon code as the apps: a gradient circle with a vector
drawing or a font glyph. The home screen adds no bitmaps to the firmware.

## How an app finds its category

In this order:

1. **The card's file.** `pocketos/categories.txt` at the card's root, if
   there is one (see below).
2. **The firmware's table**, in `aos_shell_categories.c`. It covers every
   built-in app and the 74 loadable apps of the inventory.
3. **Tools**, for any other app.

The order inside a category is `menu.txt`'s (see [MENU.md](MENU.md)). An app
hidden there is hidden here too. `menu.txt` folders no longer show on the
device: every app is in a category. The portal's `/menu` page still edits
the order and hidden apps.

### Apps that need missing hardware

The 1.91-M has no speaker and no microphone. On a board without them, five
apps are hidden: the tuner, the recorder and the walkie-talkie (they need a
microphone), the metronome and the radio (they need a speaker). Apps that
only play sounds, such as the emulators, stay: they run silently.

Hiding removes them from the home screen only. Nothing is uninstalled from
the card, and the card's file can bring one back by naming its category.

### The card's file

```
# PocketOS category overrides
demo.notas   = tools
aos.calc     = media     # a comment after the value is fine
aos.stopwatch = hidden
```

Each line is `<app id> = <category>`. Every line is checked:

| Check | Limit |
| --- | --- |
| App id | letters, digits, `.`, `_`, `-`; 1 to 47 characters |
| Category | `games`, `tools`, `wireless`, `media`, `clock`, `files`, `live`, `settings` or `hidden`, in lower case |
| Anything after the category | only a `#` comment |
| Line length | 127 characters; a longer line is skipped whole |
| File | the first 8 KB, at most 128 accepted lines |

A line that fails a check is skipped. The log says how many lines were taken
and skipped:

```
[shell] categories: 3 from the card, 3 lines skipped
```

The file is read at start-up and whenever `menu.txt` is reloaded. With no
card, or with no file, the firmware's table alone decides. Nothing in the
file can stop PocketOS from starting.

## Home and Back

| Where | Back (swipe right, or BOOT pressed) | Home (BOOT held) |
| --- | --- | --- |
| An app | the app's own back, then its category | the category home |
| A category | the category home | the category home |
| The category home | the lock screen | stays |
| The lock screen | — | the category home |

- Swiping up on the lock screen opens the home screen.
- Swiping down on the home screen goes to the lock screen, as Back does.
- The portal's "menu" navigation goes to the category home. Its "home"
  navigation, and dimming, still go to the lock screen.

`aos_ui_home()`, which loadable modules can call, still goes to the lock
screen. Home is the new firmware-internal `aos_shell_go_home()`, which no
module can reach. So the module symbol table and the compatibility
identifier are unchanged.

## What went away

- **The launcher style.** List, grid and honeycomb are no longer offered,
  in Settings or in the portal. The honeycomb's name also ran off the Settings
  page at 240 px. The grid and honeycomb code is still in the firmware,
  unused; removing it is a size clean-up for later.
- **Folders on the device**, as above.

Settings → **Home screen** (formerly Menu) now says how sorting works and
links to the portal's `/menu` page.

## Favourites and recents: the plan

Not built in Beta 1.1. The plan, for review:

- **Recents.** The last four apps opened, as a row of small icons under the
  PocketOS name. Kept in RAM and saved in NVS (`recent`, four ids) at most once
  a minute, so it costs no flash wear per launch.
- **Favourites.** Up to four apps pinned by holding an app in a category
  list. Shown in the same row before the recents. Saved in NVS.
- **Room.** The row takes about 56 px. The tiles shrink from 103 px to
  about 89 px, which still fits the icon, the name and the count.
- **Neither one** changes what a module can call, nor the compatibility
  identifier.

## Validation

In the simulator, at 240 × 536:

- The home screen and every category page: no overflow, clipping or
  off-screen object in the layout audit.
- The card file: 3 of 6 test lines accepted and 3 rejected, as above. The
  counts on the tiles moved accordingly.
- Navigation: category → app → Back returns to the category; Home returns to
  the category home; Back twice from a category reaches the lock screen.

Not yet checked on the board: touch accuracy on the tiles, and the time to
build the home screen with all 74 loadable apps on a real card.
