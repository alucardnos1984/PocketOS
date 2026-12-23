# The lock screen (PocketOS Beta 1.1)

What the device shows when nobody is using it, how it wakes and unlocks,
and what locking costs in power. The source is
`components/aos_ui/aos_face_minimal.c` (the design) and
`components/aos_ui/aos_watchface.c` (the host that holds it).

## The design: Minimal

One design is built into the firmware: **Minimal**. Top to bottom, on black:

| Element | Where | Notes |
|---|---|---|
| A small lock | top centre, y 40 | drawn from two LVGL objects, no bitmap and no font glyph |
| The time | centre, 42 px above the middle | the large digit font scaled to 420/256 |
| AM / PM | above the time | only with the 12-hour clock |
| The date | under the time | day name, day of the month, month |
| Power | 76 px above the bottom | `USB Powered`, or the battery % (red when low) |
| `Swipe up to unlock` | 28 px above the bottom | small grey text with an up arrow |

The power line comes from `aos_shell_power` (docs/POWER.md, "The power
line"), so it matches the status bar and follows the same rules: it never
shows a % without a battery, and it never infers charging from the voltage.
"Low" is the HAL's battery warning level (15 % when the HAL gives none).

The 12- or 24-hour clock follows the `clock24` preference (24 by default).

The other designs inherited from AmoledOS (Analog, Digital, Flip, Nixie,
Rings, Binary) left the firmware (D-3). They are optional face modules on the
card, refitted to 240 × 536 ([FACES.md](FACES.md#pocketos-beta-11)), and are
chosen like any other design. A saved choice of one of them that is no longer
on the card falls back to Minimal. A personalization package can also change
Minimal's font, clock colour and a small animation
([PACKAGES.md](PACKAGES.md)).

### Choosing it

**Settings → Personalization → Design** opens the list of designs. The
portal's face setting still works.

The **double tap** and the **long press** on the lock screen no longer open
the list: a pocket or a sleeve can do either. A design that uses the long
press for itself still gets it.

### The move to Minimal on first start

The first start of Beta 1.1 sets the lock screen to Minimal once. It then
writes the preference `ls = 1` so this never happens again, and a later
choice is kept. A device that never chose a design also gets Minimal.

## Dimmed (always-on)

With **Always on** enabled (Settings → Personalization), leaving the screen alone
dims it instead of turning it off:

- **Its own brightness.** The dimmed brightness is separate from the normal
  one: "Dimmed brightness" in Settings → Personalization, 1–40 % of the panel
  (`aos_hal_aod_brightness_set`).
- **Two timeouts** (Settings → Display). From the last touch to dimming: 15 s, 30 s, 1 min or
  2 min (with no choice saved, 60 s with always-on and 30 s without). From
  dimming to off: 1, 5 or 10 min, or never (default 5 min). Always-on still
  gives way when the battery is low.
- **Grey and quiet.** The time, the date and the power line turn grey. The
  hint is hidden and the lock is drawn at half opacity. Nothing moves.
- **Updates once a minute.** The labels are rewritten only when the minute
  changes. The power line is read on each refresh while dimmed and every
  10 s while lit.
- **Pixel shift.** While dimmed, the whole design moves by up to 4 px,
  following a fixed 8-step pattern, one step per minute. This spreads the
  wear of the lit pixels on the AMOLED. Lit again, it goes back to centre.

With always-on disabled, the screen goes straight from lit to off.

## Waking and unlocking

- **Waking.** A touch or the BOOT button lights the screen. So can tilting
  the device towards you ("Raise to wake" in Settings → Display, read from
  the QMI8658). It is **off by default** since the final cleanup (D-21): its
  thresholds were tuned for a wrist, and in a hand or a pocket it would wake
  the screen too often. A saved choice is kept.
- **The waking touch only wakes.** The finger that woke the screen is
  ignored until it lifts: the board's touch task swallows it
  (`s_touch_swallow`), and the UI drops a press that lands on a screen that
  is not lit. A swipe that starts on a dark screen therefore wakes the
  screen but does not unlock it. The simulator was checked for this.
- **Unlocking.** A swipe up on the lit lock screen opens the category home
  (docs/LAUNCHER.md). A tap does nothing.
- **Coming back.** Back from the category home, or the dimming timeout,
  returns to the lock screen.

There is no PIN or password. The lock screen prevents accidental input; it
does not protect data.

## Locking is not sleeping

| | Locked, lit | Locked, dimmed | Screen off | Night deep sleep |
|---|---|---|---|---|
| Panel | on | low brightness | off | off |
| CPU | running | running | running | stopped |
| Wi-Fi, apps, timers | running | running | running | stopped |
| Main loop tick | 200 ms | 1 s | 1 s | none |
| Wake time | — | immediate | immediate | a full boot (seconds) |

Locking only changes what the screen shows. Dimming and turning the screen
off lower the panel's draw and the UI's work. The CPU, Wi-Fi and running
apps carry on: a timer keeps counting and the portal still answers.

**Night deep sleep** is a separate, older feature (docs/POWER.md, 9.6). It
is off by default, acts only on battery and is not offered while the
device is USB powered. Waking from it is a full boot. The lock screen does
not start it.

### Power implications on this board

- **On USB**, which is how this board runs today (no battery is fitted; see
  docs/POWER.md), light sleep is not armed, so the CPU stays awake while
  locked. The savings from locking come from the panel: off draws least,
  dimmed draws little because black pixels on AMOLED are switched off.
- **On battery** the firmware arms light sleep whenever the screen is not
  lit. The light-sleep and deep-sleep figures in docs/POWER.md were
  measured on the AmoledOS board. **They have not been measured on the
  1.91-M**; that needs a battery and the R_PROG change first.

## Validation

| Check | Where | Result |
|---|---|---|
| Lit, USB powered | simulator | correct layout, no audit problems |
| Battery 64 %, 11 %, 7 % (red) | simulator | correct |
| 12-hour clock (AM/PM) | simulator | correct |
| Dimmed: grey, hint hidden | simulator | correct |
| Swipe up unlocks to the category home | simulator | correct |
| A swipe on a dimmed screen only wakes it | simulator | correct |
| A saved inherited design is kept after the move | simulator | correct |
| The six inherited designs, from the card, at 240 × 536 | simulator | correct, no audit problems |
| A package's wallpaper, font, colour and animation on Minimal; dimmed hides the wallpaper and the animation | simulator | correct |
| A missing package font or animation falls back to the built-in | simulator | correct |
| Wake by touch, BOOT and raise, unlock, AOD brightness, pixel shift on the panel | **board** | **not tested** (no flashing in this stage) |
| Power draw locked, dimmed and off | **board** | **not measured** |
