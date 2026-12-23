# Reliability investigation (Beta 1.1)

What was found about the four reliability problems seen on 1.0.0-beta.1 and
1.0.0-beta.2, what was changed, and what still needs the board.

The evidence is:

- the recorded consoles of the Beta 2 session on 2026-12-23
  ([PHASE42G 12.4 and 12.5](PHASE42G-FULL-FIRMWARE-FLASH.md#124-controlled-restarts));
- the ESP-IDF 6.1.1 sources;
- the desktop simulator and QEMU.

Neither the simulator nor QEMU models the USB PHY, the PSRAM timing or the
panel. So every finding below about those comes from the sources and the
recorded logs, **not from a run on the board**.

| # | Problem | Status in Beta 1.1 |
| --- | --- | --- |
| R1 | The USB console goes silent once PocketOS starts | **Corrected in code, not verified on the board** |
| R2 | The intentional USB disconnect at startup | Now happens only when the previous run left USB in an OTG mode |
| R3 | PSRAM timing tuning fails on fast restarts | Explained, not corrected; a diagnostic plan for the owner |
| R4 | One freeze at a cold boot (F1, beta.1) | Not reproduced; diagnostics planned |

## USB

### R1 — what is seen

- On the board, the computer keeps listing the USB serial/JTAG port while
  PocketOS runs. The recording never reports the connection lost.
- Yet nothing arrives after `main_task: Calling app_main()`. Once, a single
  line more came through: "safe GPIO state applied", the first thing
  `app_main` logs.
- The flashing tools could not reach the chip either until the cable was
  pulled.

### R2 — the cause

`aos_usb_init()` runs early in `app_main`. Up to Beta 3 it always dropped
the USB pad for 100 ms. The drop is inherited code, meant for one case:

- after a restart from one of the OTG modes (USB keyboard, disk), the
  computer may still hold the OTG device's address;
- the drop forces a detach, so that the Serial-JTAG enumerates again.

At an ordinary start the Serial-JTAG is already enumerated: the ROM and the
bootloader have just printed through it. A 100 ms drop is then evidently not
a detach that a Windows host registers. The chip's USB side comes back
reset, while the host keeps its old state for it. The result is the "listed
but dead" port.

### Causes ruled out

| Candidate | Why it is ruled out |
| --- | --- |
| Light sleep | Only allowed on battery. With no battery configured, the board counts itself as USB-powered (`usb_present = !fitted \|\| host`). |
| The CPU clock stopping the USB | The DFS minimum is 80 MHz, so the PLL that the USB needs stays on. |
| A sticky error on `stdout` | The C library is Newlib. Its stream error flag does not block later writes. |
| The GPIO19/20 pins being reused | Both are on the board layer's forbidden list. Nothing drives them. |
| The USB driver | ESP-IDF's Serial-JTAG console write does return an error when it sees no SOF from the host for three ticks. That only happens if the host stops polling, which is what the pad drop provokes. |

### The correction (Beta 1.1)

`components/aos_usb/aos_usb.c`, `aos_usb_init()`, now drops the pad only
when the previous run had the PHY on the OTG side. It knows this two ways:

1. **The mux register.** `RTC_CNTL.usb_conf.sw_hw_usb_phy_sel` and
   `sw_usb_phy_sel` are both set. This register survives a software
   restart, because `esp_restart()` resets only the CPUs
   (`esp_restart_noos()` in `esp_system/port/soc/esp32s3/system_internal.c`).
   Nothing in the bootloader or the IDF start-up touches it with the
   Serial-JTAG console.
2. **A marker in RTC memory.** It is set before an OTG mode starts and
   cleared once the console is back. It covers the resets that do clear the
   mux while an OTG mode was on: an RTC watchdog or a brownout.

Any other start leaves the pad alone:

- a power-on;
- the RESET button;
- a restart, panic or watchdog from the console mode.

The start-up log line `aos_usb: boot: rtc usb_conf …, previous life …,
PHY …` records which case applied.

`docs/USB.md` used to say that every reset boots with the PHY on the
Serial-JTAG. That is not true of a software restart. The line is corrected.

**Unchanged:**

- the console configuration;
- the ROM log ring;
- the OTG modes and the way they leave (`phy_back_to_console()`);
- BOOT and RESET recovery. Download mode is the ROM's and does not run
  this code.

**Still needs the board:**

| Test | Expected |
| --- | --- |
| USB-1 | After a cold start, the console keeps logging past `aos_usb: boot:` |
| USB-2 | After the RESET button, the same |
| USB-3 | `esptool` reaches the chip while PocketOS runs, with no cable pull |
| USB-4 | After a restart from an OTG mode (on a board that offers one), the Serial-JTAG enumerates again |

## PSRAM

### R3 — what is seen

The warning is `W MSPI Timing: tuning fail, best point is fallen back to
index 5`. In the Beta 2 session it appeared on four of six starts:

- after a 10 s power-off, three times out of three;
- after the RESET button.

It did not appear in two cases:

- after a 60 s power-off;
- after a long stay in download mode.

The beta.1 start that froze had the same warning. The PSRAM memory test that
follows the tuning passed on every start.

### What the warning means (ESP-IDF 6.1.1)

The source is
`esp_hw_support/mspi/mspi_timing_tuning/port/esp32s3/mspi_timing_by_mspi_delay.c`,
in `s_select_best_tuning_config_dtr()`. It applies to octal PSRAM at
80 MHz DTR with a 160 MHz MSPI core clock, which is this configuration.

- **The test.** The tuning reads a reference pattern at each candidate
  delay point. It then takes the longest run of consecutive good points.
- **A run of 3 to 5 points** is a success, and the middle of it is used.
- **A run of 2 or fewer, or 6 or more,** is called a failure. The chip then
  uses the **default point**, index 5: the same timing it would use with no
  tuning.

So the warning does not by itself mean that PSRAM is failing. Either the
good window is narrower than expected, or it is wider. A wider window is the
better case, but the source still reports it as a failure. The per-point map
that would tell the two apart is logged only at debug level, so the
recordings do not show which case it was.

### Hypothesis, unverified

The good window shifts with the chip's temperature or supply state shortly
after it was last running. That fits the pattern: a fail after seconds off,
a pass after a minute off.

The default point passed the memory test every time. It may still have less
margin than a tuned point. A freeze came with the warning once and did not
come four times. **The warning is a lead, not a demonstrated cause.**

### Why no code change

None of the possible changes is supported by the evidence yet:

| Possible change | Why not now |
| --- | --- |
| Hiding the warning | It is the only sign we have. |
| Adding a delay at start-up | It would be a guess. The brief rules out arbitrary delays. |
| Lowering PSRAM to 40 MHz, where no tuning runs | Halves the PSRAM bandwidth, which the display and the emulators rely on. That is a product decision. |

### Diagnostic plan (needs the owner's approval and the board)

1. **P-1: a diagnostic build** with the MSPI log at debug level. This is
   enough to see the window map, `test nums… [id][good/bad]`. Only one
   build directory changes; the release configuration does not.
2. **P-2: 20 restarts per case**, each case recorded:
   - warm restart from the portal;
   - 10 s power-off;
   - 60 s power-off;
   - RESET.

   Count the warnings, the window lengths and any freeze.
3. **P-3: only if P-2 links freezes to the warning,** a comparison build
   with PSRAM at 40 MHz, with the frame rate and emulator speed measured.

## Cold-boot freeze

### R4 — what is known

- It happened once on 1.0.0-beta.1, with the PSRAM warning above.
- It has not happened since: five controlled restarts and six other boots of
  Beta 2 came up normally.
- The console could not show where it stopped, because of R1.

### What Beta 1.1 changes for it

- **R1 fixed** (if the board confirms it): the console stays alive. The next
  freeze will have a log up to the moment it stops.
- **The System Monitor** (a later Beta 1.1 stage) shows the reset reason of
  the previous start and the USB boot step left in RTC memory. A freeze
  followed by a RESET then leaves a trace on the screen.
- **No watchdog or diagnostic is disabled.**

### Still needs the board

- **F1:** cold starts counted against freezes, together with P-2.

## Offline checks done

| Check | Where | Result |
| --- | --- | --- |
| Firmware build with the USB change | ESP-IDF 6.1.1 | OK. Only the 3 known warnings. |
| Exported module symbols | `gen_symbols.py` | 2,987, identical to Beta 3 |
| Compatibility identifier | `aos_compat.json` | `PCOMPAT1-93f75a5a…`, unchanged |
| Host unit tests | Windows | 56/56 (1 skipped: needs a host C compiler, passes in WSL) |
| USB PHY behaviour | simulator, QEMU | **Not possible:** neither models the USB PHY |
| PSRAM timing | simulator, QEMU | **Not possible:** neither models the PSRAM timing |
