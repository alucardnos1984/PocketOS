# The System Monitor (PocketOS Beta 1.1)

**Settings → System Monitor** (also at the bottom of Settings → About)
shows what the device is doing, from real measurements. It replaces the
inherited Diagnostics page and keeps everything Diagnostics showed. The
code is the "Diagnostics" section of `components/aos_apps/aos_app_settings.c`.
The flash facts come from `components/aos_hal/aos_sysinfo.c`.

When a value cannot be measured, the page says **"not available"** or why,
in grey, and never shows a guess. A sensor the board does not have (a
PMU's) gets no row at all.

Values marked *live* are read again every 2 seconds while the page is
open. The charts gain one point a minute, from the HAL's last hour.

## What it shows

| Section | Row | Source | Notes |
|---|---|---|---|
| Firmware | Version | `aos_version_display()` | "Beta 1.1" |
| | Build | `aos_version_build()` | the commit the image was built from |
| | Base | `aos_hal_firmware_version()` | the machine-readable version |
| | Board | `aos_hal_board_name()` | |
| Processor | Frequency | `aos_hal_power_info().cpu_mhz` | live; "saving" when the power saver is on |
| | Core 0, Core 1 | `aos_hal_sys_stats().cpu_load` | live; load over the last second, plus an hour's chart |
| Temperature | Processor | the ESP32-S3's own sensor | live; chart of the last hour. The chip's sensor reads the die, not the room |
| | PMU, Board | a PMU's sensors | **only on boards with a PMU**; the 1.91-M has none, so no rows |
| Memory | Internal RAM, PSRAM, App code | `aos_hal_sys_stats()` | live; free of total, with a bar; the largest free block for code and the apps loaded underneath |
| Storage | Flash | `esp_flash_get_size()` | the chip's size |
| | Firmware | the running partition and the image in it | for example "4.1 MB of 6.0 MB (ota_0)" |
| | Internal storage | `aos_hal_flash_fs_usage()` | the internal file system, free of total |
| | Card | `aos_hal_sd_usage()` | free of total, or "no card" |
| Power | Source | `aos_shell_power` (docs/POWER.md) | live; "USB Powered" or the battery % |
| | Charging | | "this board cannot tell" unless the hardware reports the charge state; the 1.91-M has no charge-status signal |
| Display | Resolution | the panel's constants | 240 x 536 |
| | Brightness | `aos_hal_brightness_get()` | live |
| | Dimmed brightness, Always on | the always-on settings | |
| Wireless | Wi-Fi, Signal, IP address | `aos_hal_net_*` | live; "—" for signal and address while not connected |
| | Bluetooth | `aos_hal_bt_state()` | live |
| System | Up for | the uptime | live |
| | Last reset | `aos_hal_boot_reason()` | why the chip last restarted |
| | PMU powered on by, Last power-off | a PMU's records | **only on boards with a PMU** |

## What changed from Diagnostics

- **Nothing is cut.** Diagnostics put each name and value on one line and
  cut the name to fit ("Fre...", "PMU pow...", "Last ..."). Each row now
  keeps both on one line when they fit and moves the value under the name
  when they do not.
- **New sections:** firmware, storage, power, display and wireless.
- **No made-up values.** A temperature that cannot be read says "not
  available" instead of "--". The PMU's temperatures and records are left
  out on a board without a PMU.
- **Memory totals.** Memory shows "free of total", not only what is free.
- **Two ways in.** It is on the first page of Settings, under System, and
  still at the bottom of About. Back returns to where it was opened from.

## Not shown

- **The USB boot step.** There is no record of how far the USB stack got
  at start; adding one needs a HAL change (docs/USB.md).
- **CPU use per task.** The firmware does not collect FreeRTOS run-time
  statistics.
- **The display's refresh rate.** It is not measured.

## Validation

| Check | Where | Result |
|---|---|---|
| Every section laid out, no audit problems, nothing cut | simulator | correct |
| Opened from About, Back returns to About | simulator | correct |
| Battery % instead of USB Powered | simulator (`AOS_SIM_BATTERY`) | correct |
| Flash and firmware partition | simulator | "not available", as designed |
| No card (`AOS_SIM_NO_CARD=1`) | simulator | "Card: no card" |
| Flash size, firmware partition, the chip's temperature, no PMU rows on the 1.91-M | **board** | **not tested** |
