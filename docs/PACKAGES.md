# microSD packages

Beta 1.1, Section 5 of the brief. This document covers:

- the **personalization packages** format (format 1), read by
  [aos_shell_packages.c](../components/aos_ui/aos_shell_packages.c);
- the **module packages** that Files installs; see the last section and
  [FILE-MANAGER.md](FILE-MANAGER.md).

The firmware keeps only the Minimal lock screen and what it needs to start.
Everything else that changes how PocketOS looks comes from the card, and
nothing on the card is needed to start.

## Personalization packages

### Where they live

```
<card>/pocketos/packages/
    dusk/                   one folder per package; its name is the id
        package.txt         what the package is (below)
        dusk.bmp            the files package.txt names
    ocean/
        package.txt
        lock.bmp
```

They appear in **Settings → Personalization → Packages → From the card**:
- Valid packages come first, sorted by type and name.
- Packages that cannot be used are listed after them in grey, with the
  reason in orange.
- At most 24 are listed; the rest are counted.

Tap a package to open its page. The page shows a **preview before anything
is applied**: the picture, the clock in the font, the animation running, or
what a theme sets. Then apply it, or stop using it.

### package.txt

Plain UTF-8 text: one `key=value` per line. Blank lines and lines starting
with `#` are ignored, and spaces around keys and values are trimmed.

```
# A wallpaper
format=1
type=wallpaper
id=dusk
name=Dusk
version=1.0.0
author=Someone
description=A violet to orange sky.
file=dusk.bmp
```

**Keys every package has**

| Key | Required | Rule |
|---|---|---|
| `format` | yes | The format version, `1`. A higher number is refused with "needs a newer PocketOS". |
| `type` | yes | `wallpaper`, `theme`, `font` or `animation`. Any other type is listed as unknown. |
| `id` | yes | Must equal the folder's name. Lowercase letters, digits, `_` and `-`; at most 31 characters; does not start with `_` or `-`. |
| `name` | yes | What the list shows; at most 47 bytes, no control characters. |
| `version` | yes | Letters, digits, `.`, `-` and `+`; at most 19 characters. |
| `author` | no | At most 47 bytes. |
| `description` | no | At most 127 bytes. |

**Keys for each type**

| Type | Keys | What it does |
|---|---|---|
| `wallpaper` | `file=` a PNG, JPG or BMP | Offers **Lock screen** and **Home screen**. |
| `theme` | any of: `clock_color=#RRGGBB`, `clock24=yes/no`, `wallpaper_lock=` and `wallpaper_home=` (pictures in this package), `font=` (a font package's id), `animation=` (an animation package's id), `design=` (a lock screen design's id) | Applies all of them at once. At least one is required. |
| `font` | `file=` an LVGL binary font (`.bin` or `.fnt`) | Used for the Minimal lock screen's clock. |
| `animation` | `frames=` 2 to 12 pictures, comma-separated, shown in that order; `fps=` 1 to 12 (default 6) | Shown behind the Minimal lock screen's clock. |

**Forward compatibility**
- A key this firmware does not know is **ignored**, so a later format can add
  keys without breaking older firmware.
- A key that appears twice is an error.
- A change that older firmware must not misread gets a new `format`
  number, and older firmware refuses that package instead of guessing.

### Limits

| What | Limit | When exceeded |
|---|---|---|
| `package.txt` | 4 KB, lines of at most 160 characters, at most 32 keys | refused, with the reason |
| File names | A name only: letters, digits, space, `.`, `_` and `-`; at most 47 characters; no leading dot; a known extension. **No `/`**, so a package cannot reach a file outside its folder. | refused |
| Wallpaper or theme picture | File at most 1 MB; picture at most 240×536, centred on black if smaller; it must really decode | refused when listed (size) or when applied (decode) |
| Font file | At most 192 KB; LVGL binary format (checked by its `head` section before the loader runs) | refused |
| Font when opened | Line height 16 to 200 px; has the digits and `:`; "00:00" fits within the screen's width minus 8 px | refused |
| Animation frames | Each file at most 256 KB and each picture at most 240×240; all the same size; **at most 512 KB decoded together** | refused |
| Packages listed | 24 | the rest are counted, not listed |

Picture sizes and the font header are checked when the list is built. A
picture is decoded once, when it is applied or its preview opens.

### Memory

- **Wallpapers:** a picture is decoded into one screen-sized RGB565 buffer
  (257 KB, in PSRAM on the board) and drawn from there. This is the same as
  the wallpapers in `pocketos/wallpapers` (see
  [PERSONALIZATION.md](PERSONALIZATION.md)).
- **Clock font:** loaded once by LVGL's binary font loader, at most the
  file's size plus LVGL's own tables. It is freed only after the clock label
  is back on the built-in font.
- **Animations:** all frames are decoded when it is chosen, at most 512 KB.
  They are freed when another animation is chosen or the lock screen is
  taken down.
- **Previews:**
  - A package's page decodes its own picture, font or frames.
  - They belong to that page and are freed by its delete event, after the
    objects showing them.
  - A page rebuilt after **Apply** never frees what the new page uses.
- No memory pool was enlarged for any of this.

### Applying, remembering, falling back

| Type | Saved as | If it cannot be used later (no card, damaged file) |
|---|---|---|
| wallpaper | `wp_lock` or `wp_home` = `pkg:<id>` | that screen is black |
| theme | the parts below, plus `pkg_theme` = `<id>` (the theme last applied) | each part falls back on its own |
| theme pictures | `wp_lock` = `pkg:<id>#lock`, `wp_home` = `pkg:<id>#home` | black |
| theme colour | `lockcol` = -1 and `lockrgb`; a colour equal to one of the six becomes that swatch | kept: it is not on the card |
| font | `pkg_font` = `<id>` | Minimal's built-in clock font |
| animation | `pkg_anim` = `<id>` | no animation |

**Fallbacks**
- The choice is **kept**, so it comes back when the card does.
- The reason is logged: `wallpaper: …, black instead`,
  `lock: font …, built-in instead` or `lock: animation …, none instead`.
- The lock screen itself is always Minimal, or the design the owner
  chose; a theme's `design=` that is not installed leaves Minimal and says
  so.

**Applying**
- Everything that can be refused is checked first: each picture is decoded,
  the font opened and the frames decoded. A refused step changes nothing.
- For a theme, the pictures, the font and the animation are tried in that
  order. If one is refused, the parts applied before it stay, and the
  message names the part that failed.
- **Stop using** clears a wallpaper, font or animation. For a theme it only
  forgets which theme was applied: its choices stay until changed.

### Lock screen rules

- **The OS draws the time and the power line.** A package cannot hide or
  replace the clock, the date, "USB Powered" or the battery, or the unlock
  hint. Pictures sit under a 40 % black veil, and an animation is drawn at
  70 % opacity under the text.
- **Nothing animates when dimmed (always on).** The animation is hidden and
  its timer paused. Its timer exists only while an animation is chosen, and
  it advances only while the lock screen is what the screen shows, lit:
  `aos_watchface_live()`, so not under an app or the control panel.
- The wallpaper is also hidden when dimmed, as before.

### Lock screen designs

Designs are **face modules** (`face_*.so`, code), not personalization
packages. In format 1 a package cannot carry one: it would be the only
package type that is executable code. They are installed with Files
(**Install** on a `face_*.so`, which goes to `faces/`, then a restart) and
chosen under Personalization → Design.

- A theme can **name** a design with `design=`; it does not install it.
- The six inherited designs are on the card since Beta 1.1 (D-3): Analog,
  Binary, Digital, Flip, Nixie and Rings.

### What is checked, and what is not

The checks are about **compatibility and safety of resources**:

- the format version;
- names that cannot leave the package's folder;
- file and picture sizes;
- that pictures really decode, and the decoded memory;
- the font's header and its metrics.

They are **not a security signature**. A package is data: it carries no
code, and nothing in it is executed. Its pictures and font are, however,
read by LVGL's decoders (PNG, JPEG, BMP) and LVGL's font loader, and those
were not written to withstand deliberately malformed files. **Install
packages only from people you trust.** Files says the same when it installs
a module.

### Simulator notes

- **Full-screen PNGs.**
  - The simulator refuses a 240×536 PNG ("could not be decoded"), because
    its LVGL uses a built-in 1 MB pool. The board's LVGL uses the system
    allocator (`CONFIG_LV_USE_CLIB_MALLOC`, PSRAM).
  - A throwaway simulator built with `LV_STDLIB_CLIB` decoded that PNG and
    showed it as the lock wallpaper. That is the cause, confirmed.
  - The simulator's configuration was **not** changed (the brief: do not
    enlarge memory pools). Whether to make it match the board is decision
    D-24, for review.
  - **Not tested on the board.**
- The test packages use BMP for full-screen pictures and small PNGs for
  frames, which decode within the simulator's pool.
- `sim/make_test_card.sh` builds the test packages:
  - valid: `dusk`, `ocean`, `pulse` and `round24`, the last a sample LVGL
    font (Montserrat, OFL) copied from the simulator's LVGL tree;
  - refused: `future`, `noname`, `wrongid`, `escape`, `sound`, `bigframes`
    and `notfont`.

### Verification (simulator only)

| Check | Result |
|---|---|
| List: the valid packages first, the refused ones with their reasons (newer format, missing name, wrong id, a path in a name, unknown type, frame too large, not a font) | Pass |
| Wallpaper package: preview, applied to the lock screen, saved as `pkg:dusk`, shown on the lock screen | Pass |
| Theme: preview and summary; Apply saved the wallpaper, font, animation, colour (`lockcol=-1`, `lockrgb`) and 12-hour clock; the lock screen shows all of them | Pass |
| Font package: "12:34" preview in the font; the lock screen's clock uses it | Pass |
| Animation: the preview runs; on the lock screen the frames advance | Pass |
| Dimmed: no wallpaper and no animation; lit again, the animation comes back | Pass |
| No card (`AOS_SIM_NO_CARD=1`): black, the built-in font, no animation, the choices kept and logged | Pass |
| A damaged font and a deleted animation package: fallback, logged | Pass |
| Speed and PSRAM use of decoding, a full-screen PNG and a real microSD | **Board, not tested** |

## Module packages (Files)

Apps and lock screen designs are native modules, which Files installs (see
[FILE-MANAGER.md](FILE-MANAGER.md)). A module package is one or more files
next to each other on the card:

| File | Required | Goes to |
|---|---|---|
| `<name>.so` | yes. `<name>` is `[a-z0-9_]+`, at most 31 characters; a design is `face_<name>.so` | `apps/`, or `faces/` for a design |
| `<name>.html` | no: the module's portal page | `apps/` |
| `lang/en/*.lang` | no: the module's English strings | `lang/en/` |

**Compatibility check.** Before installing, Files checks the module's
compatibility identifier (`PCOMPAT1-…`, see [VERSIONING.md](VERSIONING.md)
and [MODULE-ABI.md](MODULE-ABI.md)) against the firmware's, and checks it
again after copying. This is a compatibility check, not a signature.
