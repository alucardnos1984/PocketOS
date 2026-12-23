# The home screen: categories (Beta 1.1)

PocketOS opens on a home screen of eight categories, not on one long list of
apps. This page describes what it shows, how apps are sorted, how the card
can change that, and how Home and Back move between the screens.

- Code: `components/aos_ui/aos_launcher.c` (the screens) and
  `components/aos_ui/aos_shell_categories.c` (the sorting).
- Inventory behind the sorting: [BETA11-OS-AUDIT.md](BETA11-OS-AUDIT.md).

## What it shows

Under the status bar, the PocketOS name ("Pocket" in white, "OS" in red),
then, when there are any, the **Favourites** and **Recent** rows, then eight
tiles in two columns. Each tile has an icon, the category's name and how many
apps it holds. With no favourites and no recent apps the home fits the
screen exactly; with them, the tiles keep their size and the home scrolls.

| Category | What goes in it |
| --- | --- |
| Games | arcade, puzzle and board games, emulators |
| Tools | calculator, converter, notes, checklists, QR, level, Activity, the USB keyboard tools, the Wi-Fi-backed tools |
| Wireless | Link, the BLE and Wi-Fi scanners, radar, flights |
| Media | photos, video, music, pixel art, cameras, maps, 3D viewer |
| Clock | alarms, calendar, timer, stopwatch, world clock, Pomodoro |
| Files | the File Manager (D-11) |
| Live | Life, pets and animations, Rubber Duck (D-4) |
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

Inside a category the apps are sorted by their descriptor's `order` field,
then by name. To hide an app, or to move it, the card's file names it (see
below). `menu.txt`, which ordered the AmoledOS launcher and grouped apps into
folders, is no longer read (D-19, below).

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

The file is read at start-up, and again when the firmware asks the UI to
reload the menu (`aos_ui_request_menu()`, which modules can call). With no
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

## Favourites and recent apps

- **Favourites.** Touch and hold an app in a category list to pin it; touch
  and hold it again, in the list or on the home, to unpin it. A toast says
  which happened. Up to 8; a ninth is refused with a toast, and nothing
  changes. They show on the home in the order they were pinned, 4 icons to a
  row.
- **Recent.** The last 4 apps opened, newest first, in a row under the
  favourites. An app that is already a favourite is not repeated there. Only
  apps the launcher shows are noted (not hidden ones). Settings → Home screen
  switches the row off, which also forgets it.
- **Icons only.** At 240 px a row of four leaves 55 px a cell, where the
  small font fitted four letters of a name ("Stop…", "Calc…"). The icon says
  more, as on a dock.
- **Saved** in the preferences `fav` and `recent`, each a comma-separated
  list of app ids, and `recent_on`. The recent list is written only when its
  order changes: opening the app already at the front writes nothing.
  Nothing runs in the background.
- **Missing apps.** An id whose app is not installed (a module off the card,
  the card out) stays in the list and is simply not shown; it comes back with
  the app. An id that could not be an app id (spaces, commas, 48 characters
  or more) is dropped when the list is read.
- **Clearing.** Settings → Home screen → Clear favourites, or Clear recent
  apps. Each takes a second tap within three seconds.
- **The home is rebuilt** only when a list changed since it was built, just
  before the launcher shows: about 3 ms in the simulator.
- **Backups.** The portal's backup carries `fav`, `recent` and `recent_on`
  with the other preferences.
- The functions are firmware-internal (`aos_shell_favorites*`,
  `aos_shell_recent*` in `aos_shell.h`): `aos_shell_` names are not exported,
  so the module symbol table and the compatibility identifier do not change.

## What went away (D-19)

The AmoledOS launcher infrastructure, after checking nothing kept depends on
it:

- **The launcher styles.** List, grid and honeycomb are gone; the category
  list is the only layout. `aos_ui_launcher_set_style()` does nothing and
  `aos_ui_launcher_get_style()` always says list. The saved `launcher`
  preference is no longer read.
- **`menu.txt`** (order, folders and hidden apps), its parser
  (`aos_menu.c`), the folder icons (`aos_folder_icon.c`), their glyph font
  and table (`aos_folder_font.c`, `aos_folder_glyphs.c`), the portal's
  `/menu` page (`menu.html`), its glyph catalogue (`glifos.js`) and
  `/api/menu`. The portal's backup no longer carries a menu; a `menu` in an
  older backup file is ignored.
- **The launcher style in the portal's Settings page** and the `menu` field
  of `/api/ajustes`.
- `tools/gen_folder_glyphs.py` is now `tools/gen_settings_glyphs.py`: it
  only generates the Settings app's icon font, which stays.

Removed from the image, measured in the link map against Beta 3: 133.2 KB
(the `/menu` page 40.1 KB, the folder font 38.3 KB, the parser 29.5 KB, the
portal's glyph catalogue 22.8 KB, the folder icons 2.0 KB, the glyph table
0.5 KB). The stubs cost 0.24 KB. Favourites and recent apps add about 2 KB
(`aos_shell_favorites.c`) and 0.9 KB in the launcher.

**Compatibility.** These names were exported to the card's modules, and the
modules' compatibility identifier is computed from the exported names. They
stay, with the same signatures, as stubs in `aos_launcher_compat.c`
(decision D-23): no menu file and no folder (`aos_menu_folder_count()` is 0),
`aos_menu_root()` lists every app the launcher shows, `aos_menu_validate()`
refuses with a message, the folder font has no glyphs and a folder icon is an
empty object of the size asked for. No module in the repository uses any of
them. The identifier is unchanged.

Settings → **Home screen** explains favourites and recent apps, switches the
recent row and clears either list.

## Validation

In the simulator, at 240 × 536 (Beta 1.1, with D-19):

- Home with 5 favourites and 3 recent apps (one of them also a favourite,
  shown once): two strips, tiles pushed down, home scrolls. Layout audit: no
  problem.
- Home with a favourite that names no installed app, and one whose app is
  hidden (Music, no speaker): neither shown, nothing else disturbed.
- Long press on Activity in Tools: "Added to favourites", and after Back the
  home shows it.
- Opening Activity from Tools with Timer and Calculator recent: back on the
  home the row is Activity, Timer, Calculator, and the preference says so.
- Settings → Home screen: no layout problem.

Earlier (Beta 1.1, before D-19):

- The home screen and every category page: no overflow, clipping or
  off-screen object in the layout audit.
- The card file: 3 of 6 test lines accepted and 3 rejected, as above. The
  counts on the tiles moved accordingly.
- Navigation: category → app → Back returns to the category; Home returns to
  the category home; Back twice from a category reaches the lock screen.

Not yet checked on the board: touch accuracy on the tiles, and the time to
build the home screen with all 74 loadable apps on a real card.
