# Personalization (PocketOS Beta 1.1)

**Settings → Personalization** chooses how the lock screen and the home
screen look. The code is in `components/aos_ui/aos_shell_personal.c` (the
rules and the pictures) and the Personalization page of
`components/aos_apps/aos_app_settings.c`.

## The page

| Section | Control | Saved as |
|---|---|---|
| Lock screen | **Design**: opens the list of lock screen designs | `face` |
| | **24-hour clock**: off gives 12-hour with AM/PM | `clock24` (default on) |
| Clock colour | six colours: white, red, amber, green, blue, purple | `lockcol` (default white) |
| Wallpaper | **Lock / Home**: which screen the list below sets | — |
| | a preview at a quarter of the screen's size, with the file's name (or why it is not shown, in red) | — |
| | **None**, then each picture found on the card | `wp_lock`, `wp_home` |
| Packages | **From the card**: wallpapers, themes, clock fonts and animated backgrounds, with a preview before applying ([PACKAGES.md](PACKAGES.md)) | `pkg_*`, `wp_*` |
| Dimmed | **Always on**: dim instead of switching off | (HAL) |
| | **Dimmed brightness**: 1–40 %, separate from the normal brightness | (HAL) |

Changes apply at once, also to the lock screen waiting under Settings.

Settings → Display keeps the normal brightness, Raise to wake and the two
timeouts, and points to Personalization for the rest. Always on and the
dimmed brightness moved here from Display; they are the same settings, not
copies.

The clock colour, the 12/24-hour clock and the lock wallpaper apply to the
**Minimal** design. The other designs draw their own clock and ignore them.

## What is built in and what comes from the card

| Item | Where | Notes |
|---|---|---|
| Minimal lock screen | firmware | always there; the fallback for everything below |
| Analog, Digital, Flip, Nixie, Rings, Binary | card | inherited from AmoledOS; face modules on the card since Beta 1.1 (D-3), laid out for 240 x 536 |
| Other lock screen designs | card | the existing face modules (`face.*`), loaded as before; installed with Files |
| Wallpapers | card | `pocketos/wallpapers/` (below), or wallpaper packages |
| Themes, clock fonts, animated backgrounds | card | personalization packages in `pocketos/packages/`: **Packages → From the card** at the end of this page ([PACKAGES.md](PACKAGES.md)) |

**Fallback.** When the saved design cannot be shown (the card is missing,
or its module does not load), the lock screen shows Minimal. The saved
choice is kept, so the design comes back on the next start that finds it.
The same applies to wallpapers: a missing or bad picture leaves that screen
black and keeps the choice.

**The OS draws the time and the power line.** On Minimal, a wallpaper is
only the bottom layer: the time, the date, "USB Powered" or the battery %
and the unlock hint are drawn by the firmware above it, over a 40 % black
veil. A picture cannot hide or replace them.

## Wallpapers

Put pictures in **`pocketos/wallpapers/`** on the microSD. Nothing is ever
written to the card, and a card is never formatted.

| Rule | Value | When it fails |
|---|---|---|
| File name | letters, digits, space, `.`, `_`, `-`; under 48 characters; no leading dot; no folders | not listed |
| Format | `.jpg`, `.jpeg`, `.png`, `.bmp` | not listed |
| File size | at most 1 MB | "over 1 MB" |
| Picture | readable by the firmware's decoders | "not a valid picture" |
| Size | at most 240 × 536 (the screen); a smaller one is centred on black; nothing is scaled | "larger than 240x536" |
| Decode | the picture must really draw | "could not be decoded" |
| Memory | a 257 KB buffer is available | "not enough memory" |

The list shows at most 24 pictures, sorted by name.

A picture is checked and decoded when it is chosen. If it fails, nothing is
saved and a message says why. At each start the saved picture is checked
again; a picture that failed is tried again only at the next start or when
it is chosen again. If it fails, the screen stays black, the reason is logged (`wallpaper: <name>: <why>,
black instead`), and Settings shows it in red under the preview.

**Dimmed, the lock screen has no wallpaper.** It is black with grey text,
because lit pixels cost power on AMOLED.

### Memory

- **One decode per picture.** A picture is decoded once into a
  screen-sized RGB565 buffer (240 × 536 × 2 = 257,280 bytes), then shown
  from memory. The JPEG decoder streams, and showing a `.jpg` straight from
  the card would read it again on every frame.
- **At most two buffers.** Lock and home share a buffer when they use the
  same file, so the cost is 257 KB with one picture and 514 KB with two.
  With no wallpaper, nothing is allocated. On the board, `malloc` puts
  buffers this size in PSRAM.
- **While decoding.** PNG decoding needs a temporary buffer of about
  w × h × 4 bytes, plus lodepng's own (about 0.9 MB in all for a full-screen
  PNG). It is freed right after.
- **Simulator limit.** LVGL's 1 MB pool in the simulator cannot hold a
  full-screen PNG decode, so the simulator refuses one with "could not be
  decoded". The firmware uses the system allocator and a 4 MB image cache.
  A throwaway simulator built with the system allocator, as the board,
  decoded and showed a 240 x 536 PNG: the pool is the whole cause. The
  simulator was left as it is (D-24, for review; see PACKAGES.md).
  **A full-screen PNG has not been tried on the board.**
- **Never shown from freed memory.** Before a buffer is freed, every image
  showing it (lock, home, preview) is pointed at the new one or hidden.

## Decisions for review

| # | Decision | Why | Alternative |
|---|---|---|---|
| D-12 | Wallpapers are not scaled; up to 240 × 536, centred | no resampling code or second buffer; the result is exact | scale to cover, at the cost of decode time and memory |
| D-13 | Always on and the dimmed brightness moved from Display to Personalization | the brief puts the lock screen's brightness and always-on there | keep a copy in Display |
| D-14 | The lock wallpaper is hidden when dimmed | power: black pixels are off on AMOLED | a dimmed copy of the wallpaper |

## Validation

| Check | Where | Result |
|---|---|---|
| The page, with and without a wallpaper | simulator | correct, no audit problems |
| Pick a picture: tick, preview and the lock screen update at once | simulator | correct |
| Pick a picture that is too large: refused with a message, the old one kept | simulator | correct |
| Badly named file not listed; fake `.png` and too-large PNG refused | simulator | correct |
| Full-screen BMP on the lock screen, small BMP centred on home | simulator | correct |
| Clock colour and the 12-hour clock on the lock screen | simulator | correct |
| Dimmed: no wallpaper, grey text | simulator | correct |
| No card (`AOS_SIM_NO_CARD=1`): lock and home black, the choice kept and shown in red as "no card" | simulator | correct |
| Fallback to Minimal when a design does not mount | code review | Minimal is tried first |
| JPEG and full-screen PNG wallpapers; PSRAM use; speed of the first decode | **board** | **not tested** |
| Wallpapers from a physical microSD; card removed and reinserted | **board** | **not tested** (no microSD tests in this stage) |
