# Files: the File Manager

Beta 1.1, decision D-11. Source: [aos_app_files.c](../components/aos_apps/aos_app_files.c).

Files (`aos.files`) is the built-in app in the **Files** category of the
launcher. It browses the microSD card and the internal storage, handles
ordinary files and folders on the card, and installs and removes card
modules.

## What it does

| Place | What you can do |
|---|---|
| **microSD** | Browse folders, see each file's type, size and date. Create a folder; copy, move, rename and delete (with a confirmation). Preview pictures, open pictures and text files, and install a `.so` module. |
| **Internal storage** | Browse, see file info, preview, and copy a file to the card. **Read only**: it holds the installed lock screens, the apps' saved state and the portal's files. |
| **Apps on the card** | Lists the modules in `<card>/apps`, with the apps each one brings. Remove a module when none of its apps is open. |

The home screen shows each storage with its capacity, used and free space.
When no card is inserted, it says so and offers only the internal storage.

### How to use it

- **Tap** a folder to open it, and a file to see its information sheet.
- **Long-press** a row for the same sheet, which also works for folders
  (Copy, Move, Rename, Delete).
- **Copy** or **Move**, then open the destination folder and tap **Paste**.
  After a copy the clipboard is kept, so you can paste the same item again.
  After a move it is emptied.
- **Back** (swipe right, or the header arrow) goes up one level. From the
  home it closes the app.

## Safety rules

All of these are enforced in one place: `name_ok()`, `path_root()`,
`protect_reason()` and `free_name()`.

- **Names**
  - These are refused: `/ \ : * ? " < > |`, control characters, `.` and `..`.
  - So are leading or trailing spaces and a trailing dot.
  - A name is at most 63 bytes and a whole path at most 255.
  - Changing only the case of a name is allowed, because the card's FAT file
    system ignores case.
- **No way out.** Every path is one of the two roots plus names already
  checked, and a `..` anywhere is refused. Files never reaches anything
  outside the card and the internal storage.
- **Protected**
  - Internal storage is read only.
  - On the card, you can look at and copy from these folders but never
    change them here: `apps`, `faces`, `lang`, `data`, `icons`,
    `System Volume Information`, and the files directly in `pocketos/`.
  - Folders inside `pocketos/`, such as `pocketos/wallpapers`, are your own
    content and can be edited.
  - A protected item shows the reason under its disabled buttons.
- **Nothing is overwritten.** If the name is taken, the copy becomes
  `name (2)`, `name (3)` and so on.
- **No folder goes inside itself**, whether by copy or by move.
- **Destructive actions ask first.** Delete names what will be removed, and
  for a folder says that everything inside goes with it.
- **Never formats.** Nothing in Files formats, repartitions or "repairs" a
  card.

## Copying and deleting

Copies and deletes run as **jobs** on a 10 ms timer, a few steps per tick
(25 ms budget), so the screen keeps responding. A progress screen shows the
current file, and **Cancel** stops between pieces.

- A file is copied 8 KB at a time. It is never read whole.
- A copy writes `<name>.part` and renames it only when it is complete. An
  interrupted copy, whether by an error, Cancel or a removed card, deletes
  the `.part`, so a half-written file never takes the real name.
- Before starting, the copy checks the card's free space, keeping a 64 KB
  margin.
- Folder trees are walked up to 8 levels deep. A delete removes the files
  first, then the folders from the deepest up.
- On the card, a move is a rename, which is instant.

If the card disappears while Files is open, it returns to the home with a
message. A running job fails its next step and stops.

## Viewing files

- **Pictures** (JPG, PNG, BMP)
  - The sheet shows a preview up to 200×200 px.
  - The viewer fits the picture to the screen.
  - A picture is decoded only if the file is at most 1 MB and at most
    640×640 px; otherwise the sheet says why.
  - It is decoded once into a small RGB565 canvas, and then the decoder's
    cache entry is dropped.
  - A file that does not decode (for example `bad.png`, which is not really
    a PNG) is detected and reported. Open is not offered for it.
- **Text** (txt, md, csv, json, log, lang, ini, cfg, lua, py, html, js, css,
  xml, yaml and others): the viewer shows the first 8 KB.
  - Control characters become dots.
  - A UTF-8 character cut by the 8 KB limit is dropped.
- **Audio**: the board has no speaker, so the sheet says no app can play it
  (D-9).
- **Other types**: the sheet says no app on the device opens them.

Third-party apps cannot register as handlers for file types yet; that needs
a new app API and is left for a later version.

## Installing and removing modules

Install is offered on the sheet of a `.so` file anywhere on the card outside
`apps/`.

1. **Name check.**
   - The name must be `[a-z0-9_]+.so`, at most 31 characters.
   - The same name must not already be installed.
2. **Compatibility check.**
   - On the board this is `aos_dynapp_compat_check_file()`: the module must
     carry this firmware's compatibility identifier (`PCOMPAT1-…`).
   - A file that is not a module, or one built for another firmware, is
     refused with a message.
3. **Confirmation.** The screen says that this is a compatibility check,
   **not a security check**, and asks you to install only modules from
   people you trust. Modules are native code with full access to the
   device.
4. **Copy** as a job.
   - Copied: the `.so`, a sibling `<name>.html` if present, and any
     `lang/en/*.lang` next to it.
   - A watchface module (`face_*.so`) goes to `faces/` and needs a restart
     ("Restart PocketOS"). Any other module goes to `apps/` and is loaded at
     once.
5. **Second check.** The copied file is checked again before it is loaded.
   Then the launcher's categories are reloaded.

**Remove**, under Apps on the card:
- It is refused while any app of the module is open or running in the
  background.
- Otherwise it unloads all of the module's apps (all or nothing), then
  deletes the `.so`, its `.html` and its `lang/en/<id>.lang`.
- The app's saved data in `data/` is **kept**.

The package layout on the card is described in [PACKAGES.md](PACKAGES.md).

## Memory and size

- **Flash:** +24,605 B (`aos_app_files.c.obj`, from the map of build b11f-8).
- **Exports:** none. The getter is `aos_shell_files_app_get()`, and the
  `aos_shell_` prefix keeps it out of the table lent to modules. The two new
  aos_dynapp functions are not exported either. The exported symbols
  (2,987) and the compatibility identifier are unchanged.
- **At run time:**
  - Listings use one array of at most 256 entries, allocated when a folder
    is opened.
  - Rows are built 10 at once, then 4 per tick.
  - A copy holds one 8 KB buffer, and a preview one canvas of up to
    200×200×2 bytes.
  - Everything is freed when the app closes.

## Limits

- At most 256 entries are listed in a folder; the rest are counted as
  "N items not shown".
- Hidden files (starting with a dot) and names that fail the name rules are
  not listed.
- Internal storage is flat (SPIFFS), so a "folder" there is only part of a
  file name.
- Removing a watchface module is not offered here.
- `categories.txt` on the card is read at boot and after an install or
  removal, not continuously.

## Verification

**Simulator only.** The tests used a disposable card that
[sim/make_test_card.sh](../sim/make_test_card.sh) rebuilds before every
run. They are not hardware results.

| Test | Result |
|---|---|
| Home with card, usage bars; without card | Pass |
| Card root and nested folders; protected folders labelled | Pass |
| Internal storage listing, read only, "items not shown" | Pass |
| Text viewer (UTF-8 "Café") | Pass |
| New folder through the on-screen keyboard ("New shots" created) | Pass |
| Preview and viewer of a 320×200 PNG; a portrait BMP | Pass |
| 900×900 PNG refused for pixels; fake PNG refused as undecodable | Pass |
| Install: confirmation text; `.so`, `lang/en` copied to the card | Pass (check simulated) |
| Install of a non-module refused ("Not a module for this device") | Pass |
| Folder tree copy (3 levels) and paste | Pass |
| Paste of a folder into itself refused | Pass |
| Move of a file into another folder; clipboard emptied | Pass |
| Delete of a folder tree after confirmation | Pass |
| Protected `apps` folder: Move, Rename, Delete disabled with reason | Pass |
| Card removal during a job | **Not tested.** The simulator cannot remove its card while running. |
| Real module install, load and remove on the board | **Not tested.** No hardware testing in this phase. |
| Free-space check on a nearly full card | **Not tested** |

In the simulator, the module checks are simulated (the ELF magic only) and
modules are not loaded. On the board, all of the above remains to be
validated physically.
