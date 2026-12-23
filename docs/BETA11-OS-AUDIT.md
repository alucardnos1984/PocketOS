# PocketOS Beta 1.1 — audit of the inherited OS

Every part of the inherited AmoledOS firmware and content, checked against
the source tree at `e782e7f6` and the Beta 3 link map (`be165bb0`). Each part
gets one class:

| Class | Meaning |
| --- | --- |
| **KEEP** | Useful for PocketOS as it is. |
| **CONVERT** | Useful, but needs adapting. |
| **MOVE TO SD** | Optional: belongs on the microSD card. |
| **DISABLE** | Unsupported on this board, or not available yet. The code stays and can come back. |
| **REMOVE** | Unwanted or obsolete. |
| **REVIEW** | The owner decides. |

[APP_INVENTORY.md](APP_INVENTORY.md) (Phase 3.5) was the starting point.
Each entry here was checked against the code, the imports and the link map.
Sizes are flash bytes from the Beta 3 map (`esp_idf_size`), unless they say
RAM.

**Nothing is deleted from the tree in Beta 1.1.** What the brief explicitly
approves is switched off:

- the iPhone notification mirroring;
- the smartphone integration;
- the controls for hardware the board does not have;
- the honeycomb launcher, which the new launcher supersedes.

Everything that a permanent removal would affect is listed under
[Decisions for the owner](#decisions-for-the-owner).

## The rule that shapes every removal: module compatibility

Loadable modules link against the firmware's exported symbol table: 2,987
names from `lvgl`, `aos_hal`, `aos_ui`, `aos_apps`, `aos_board`, `aos_fonts`,
`aos_usb` and `aos_hal_ble_*`. The compatibility identifier
`PCOMPAT1-93f75a5a…` hashes those names.

- **Removing a function that a module may call:**
  - changes the identifier;
  - makes all 115 modules incompatible until they are rebuilt.
- **Disabling the feature behind the function** keeps the name, so
  the identifier stays the same:
  - `aos_hal_notif_count()` returns 0;
  - `aos_hal_media_link()` returns `AOS_MEDIA_OFF`.

Beta 1.1 therefore **disables rather than removes** anything a module can
reach. Code that no module can reach could be removed without changing the
identifier. Even so, it is only switched off in Beta 1.1, until the owner
decides.

New Beta 1.1 code (launcher categories, lock screen, Personalization, System
Monitor) uses the firmware-internal prefix `aos_shell_`. `gen_symbols.py`
excludes it, the way it already excludes `aos_access_`, so the table and the
identifier do not change.

## Summary

| | KEEP | CONVERT | MOVE TO SD | DISABLE | REMOVE | REVIEW |
| --- | --- | --- | --- | --- | --- | --- |
| Built-in apps (20) | 10 | 1 | 5 | 2 | 0 | 2 |
| Built-in faces (7) | 0 | 1 | 0 | 0 | 0 | 6 |
| Loadable apps (74) | 66 on SD | 0 | — | 6 | 0 | 2 |
| Loadable faces (40) | — | 39 | — | 0 | 0 | 1 |
| Settings pages (14) | 8 | 4 | — | 2 | 0 | 0 |
| Services and tasks (23) | 15 | 0 | — | 6 | 0 | 2 |
| Libraries (main ones) | 20 | 0 | 1 | 2 | 0 | 4 |
| Portal pages (16) | 11 | 1 | — | 2 | 0 | 2 |

The rows with a REMOVE of 0 are deliberate: see the rule above.

## 1. Built-in apps (`components/aos_apps`, 123 KB)

| App | ID | Class | Launcher category | Notes |
| --- | --- | --- | --- | --- |
| Activity | `aos.activity` | KEEP | Tools | Steps from the IMU. A fitness tool, so Tools rather than Live. |
| Stopwatch | `aos.stopwatch` | KEEP | Clock | |
| Timer | `aos.timer` | KEEP | Clock | |
| Pomodoro | `aos.pomodoro` | MOVE TO SD (later) | Clock | 3.2 KB. Stays in Beta 1.1: the brief lists Pomodoro under Clock. |
| World clock | `aos.worldclock` | MOVE TO SD (later) | Clock | 4.3 KB. As Pomodoro. |
| Alarm | `aos.alarm` | KEEP | Clock | Must work without a card. |
| Calendar | `aos.calendar` | KEEP | Clock | |
| Music | `aos.music` | **REVIEW** | Media | 8 KB plus the player, which lives in the HAL. The board has no speaker or headphone output, so it plays nothing on this board. |
| BT remote | `aos.remote` | **DISABLE** | — | Controls the phone's music over Apple AMS. Smartphone integration: approved. Not registered; 2.4 KB. |
| PC remote | `aos.pcremote` | MOVE TO SD (later) | Tools | USB HID keyboard and media keys. 8.4 KB. Kept for now: needs the USB device mode, which the 1.91-M offers. |
| Rubber duck | `aos.pato` | **REVIEW** | Tools | USB keyboard scripts. 9.4 KB, plus the 25.6 KB portal page. Dual use; confirms every run. |
| Link | `aos.link` | KEEP | Wireless | ESP-NOW pairing for the two-device games. |
| Photos | `aos.photos` | KEEP | Media | |
| Flashlight | `aos.flashlight` | KEEP | Tools | |
| Level | `aos.level` | MOVE TO SD (later) | Tools | 2.4 KB. Uses the IMU. |
| Calculator | `aos.calc` | KEEP | Tools | |
| Converter | `aos.convert` | MOVE TO SD (later) | Tools | 6.3 KB. |
| Life | `aos.life` | CONVERT | Live | Game of Life and Langton's ant: an animation, so it goes under Live. 3.4 KB. |
| Notifications | `aos.notifs` | **DISABLE** | — | iPhone notifications over Apple ANCS: approved. Not registered; 1.7 KB, plus 2.4 KB for the overlay. |
| Settings | `aos.settings` | KEEP | Settings | Gains Personalization and System Monitor. |

**Moving built-in apps to the card later.** Each one would have to become a
`.so` module built against the identifier.

- The five MOVE TO SD apps together are about 25 KB.
- Moving them before the module rebuild would leave them unreachable.
- So they stay built in for Beta 1.1. The class records the target.

## 2. Watchfaces

### Built-in faces (`components/aos_ui/aos_face_*.c`, about 10 KB in all)

| Face | Class | Notes |
| --- | --- | --- |
| minimal | **CONVERT** → the Minimal lock screen | The only built-in lock screen. Redrawn to the brief: lock icon, large clock, date, power line, swipe up. **Done** (docs/LOCKSCREEN.md); the first start of Beta 1.1 switches to it once. |
| analog, binary, digital, flip, nixie, rings | **REVIEW** | The brief keeps only Minimal in the firmware. All six can still be chosen, in Settings → Personalization → Design. See D-3. |

### Face management

| Part | Class | Notes |
| --- | --- | --- |
| Watchface picker (long press or double tap on the face) | **REMOVE from navigation** | **Done**: neither gesture opens it now. Settings → Personalization → Design opens it. The code stays. |
| "Watchfaces (internal memory)" in About | **CONVERT** | **Done**: About's card is "Internal storage", and the System Monitor's storage section has it too. |
| Faces copied from the card into the internal SPIFFS | KEEP | That is how a face runs today. |

### Loadable faces (`faces/`, 40)

They draw their own time and indicators. The brief says the OS must own the
clock and power indicators. So a loadable face is **not** a lock-screen
design. It becomes a **Live** entry: a full-screen animation opened from the
launcher, with Back to return. That is CONVERT for 39 of them.

| Group | Faces | Class |
| --- | --- | --- |
| Toys and pets | acuario, criatura, gecko, mascota, ojos | CONVERT → Live |
| Animations | agua, arena, eco, ferro, fuego, generativo, glow, horizonte, kaleido, lava, lluvia, navidad, orbitas, plasma, sismografo, zen | CONVERT → Live |
| Clock styles | agujas, bloques, crono, esqueleto, foto, lcd, palabras, pendulo, terminal | CONVERT → Live (clock art) |
| Widgets | casa, cielo, jardin, luna, mundo, paisaje, radar, info | CONVERT → Live |
| Phone | avisos | **REVIEW → remove** (D-5). Shows iPhone notifications and the phone's battery. With ANCS disabled it shows an empty sky. |

`face_info` and `face_terminal` read the notification count. Once it is 0,
those gauges show nothing. No module breaks.

**Lock-screen designs on the card** are a new format. They do not run code:

- a wallpaper plus colours;
- the OS draws the clock, the date and the power line on top.

See [PERSONALIZATION.md](PERSONALIZATION.md).

## 3. Loadable apps (`apps/`, 74, on the card)

They already live on the microSD. They stay there (KEEP on SD) and are
sorted into the launcher's categories by the table in
`components/aos_ui/aos_shell_categories.c`. The card can add or override
categories through `pocketos/categories.txt`.

| Category | Apps |
| --- | --- |
| Games (44) | arkanos, asteroides, atasco, blackjack, bolos, burbujas, buscaminas, canos, cauce, chatarra, cjump, crucigrama, dados, doom, espectros, flappy, flipper, fusion, 2043, gameboy, gecko, gemas, generala, golf, hockey, laberinto, lumbre, mate, mila, monsterhop, neon, nes, palabra, parejas, pong, ruedas, simon, solitario, sudoku, tablero, topos, truco, turbo, vitral |
| Live (3) | claudito, criaturas, respirar |
| Tools (12) | habitos, marcador, notas, qr, reloj_ajedrez, sorteos, clima, cotiz, remoto (Home Assistant), sensores, lua, python |
| Wireless (4) | ble, escaner, radar, vuelos |
| Media (6) | camaras, mapas, pixel, video, visor3d, radio |
| Files (0) | none yet: the file manager is a gap |

`camaras`, `mapas` and `pixel` go under Media because the brief lists
"photos, video, GIFs, drawing" there, and these show images or make them.
The Wi-Fi-backed tools (`clima`, `cotiz`, `remoto`, `sensores`) go under
Tools. `hello_app` is the SDK sample and is not shipped.

Some loadable apps need hardware the 1.91-M does not have:

| App | Needs | Class |
| --- | --- | --- |
| afinador (tuner) | microphone | **DISABLE** on this board: hidden from the launcher |
| recorder | microphone | **DISABLE**: hidden |
| walkie | microphone and speaker | **DISABLE**: hidden |
| metronome | speaker | **DISABLE**: hidden |
| radio | speaker | **DISABLE**: hidden |
| video | speaker for its sound | KEEP: the picture works without sound |
| doom, gameboy, nes, asteroides and the others with sound | speaker | KEEP: they play silently |

Hiding them uses the category table's "needs" column, together with a
firmware-internal check of whether the board has a speaker and a
microphone: `aos_shell_audio_out()` and `aos_shell_audio_in()`. These are
not exported to modules. Nothing is uninstalled from the card.

## 4. Settings pages (`aos_app_settings.c`)

| Page | Class | Beta 1.1 |
| --- | --- | --- |
| Wi-Fi | KEEP | |
| Bluetooth | **CONVERT** | Keeps the on/off switch: BLE apps and the scanner need the stack. Loses phone pairing, "forget phone" and the phone's battery. |
| USB | KEEP | Console, keyboard, disk. Host mode was already refused on this board. |
| Display | **CONVERT** | Brightness, Raise to wake and the timeouts stay. **Done**: the design choice, Always on and the dimmed brightness moved to Personalization. |
| Sound | **DISABLE** | Hidden: the board has no speaker. |
| Notifications | **DISABLE** | Hidden: iPhone notifications are disabled. Its do-not-disturb schedule also sets the night deep-sleep window, which only acts on battery. Until a battery is configured, that schedule is set from the portal only. Move it to the Energy page with battery support. |
| Menu (launcher style, QR) | **CONVERT** | The style choice is gone: the category launcher is the only home. The honeycomb overflow goes with it. The portal QR stays. |
| Personalization | **new** | Lock screen, wallpapers, clock colour, 12/24 h, lock brightness, always-on display. **Done** (docs/PERSONALIZATION.md); fonts, themes and animations from the card are not implemented. |
| Time | KEEP | |
| Language | KEEP | |
| Energy / battery | KEEP | Text fixed for 240 px. Shows "USB Powered" with no battery configured. |
| Touch | KEEP | |
| Update | KEEP | OTA stays disabled by default. The page says so. |
| About | KEEP | Layout fixed. |
| Diagnostics | **CONVERT** | **Done**: it is the System Monitor (docs/SYSTEM-MONITOR.md), on the first page of Settings and in About. Nothing is cut any more. |

## 5. Background services and tasks

| Task or service | Where | Class | Notes |
| --- | --- | --- | --- |
| LVGL / UI tick, `aos_hk` housekeeping, `touch`, `aos_disp_init` | HAL | KEEP | |
| `aos_http`, `aos_fetch`, `aos_tcp` | HAL | KEEP | Networking for the apps |
| `aos_link` (ESP-NOW) | HAL | KEEP | |
| `aos_scan`, `aos_netscan` | HAL | KEEP | Wi-Fi scanning |
| BLE host (NimBLE) and `aos_ble_scan` | aos_ble | KEEP | The scanner and BLE apps |
| BLE advertising as a "watch" for phones, ANCS and AMS | aos_ble | **DISABLE** | Approved. With Bluetooth on, the stack runs for the scanner, but nothing advertises to phones. |
| `aos_update` (OTA job) | HAL | KEEP, disabled | Disabled by default until signed images exist |
| `aos_store` job | aos_web | KEEP, disabled | Store installation is disabled by default |
| `aos_restart`, `panic` (`/api/coredump/test`) | aos_web | KEEP | Recovery and diagnostics |
| `aos_player`, `aos_play_out`, `aos_spk`, `aos_mic`, `tts` | HAL | **DISABLE** (dormant) | No codec on the board: `s_speaker` and `s_mic` are NULL and the tasks never start. Nothing to change at run time. Flash: `aos_audio.c` 25 KB plus the player. |
| `aos_radio` reader, `aos_cover` | HAL / apps | **DISABLE** (dormant) | The radio app is hidden; the code only starts on demand |
| `usb_lib`, `usb_cli` (USB host) | aos_usb | **DISABLE** | Host mode is refused on the 1.91-M, but the host stack is still linked (~30 KB). See D-6. |
| `usb_sw` | aos_usb | KEEP | Mode switch |
| `h264bench`, `aos_park` (jpegbench) | aos_web | **REVIEW** | Developer benchmarks behind `/api/h264bench` and `/api/jpegbench`, 12 KB. See D-7. |

## 6. Libraries and dependencies (Beta 3 map)

| Library | Flash | Class | Notes |
| --- | --- | --- | --- |
| lvgl | 461 KB | KEEP | |
| aos_fonts (Montserrat 20/28/36/48) | 554 KB | KEEP | Modules link the fonts by name. A smaller font set would change the identifier. |
| aos_ui | 440 KB | KEEP | 244 KB of it is the embedded translations. See below. |
| aos_ui: embedded EN/DE catalogues | 244 KB | **MOVE TO SD** (partly) | 47 KB is the system's own text and stays. About 211 KB is the 100 card modules' text, which could travel with the modules on the card. D-8. |
| aos_web: portal pages and code | 418 KB | KEEP | The portal is how the card is managed |
| BT controller + NimBLE (btdm, bt) | 352 KB | KEEP | The scanner |
| Wi-Fi (net80211, pp, wpa, phy, lwip) | 425 KB | KEEP | |
| **picotts** | 159 KB | **REVIEW** | Speech synthesis. The board has no speaker. No module calls `aos_hal_say`; only `/api/say` does. D-1. |
| **esp_audio_codec** (AAC) | 114 KB | **REVIEW** | For the internet radio, which needs a speaker. D-2. |
| tinyh264 / esp_h264 | 63 KB | KEEP | The `camaras` module uses `aos_hal_h264_*` |
| esp_new_jpeg | 71 KB | KEEP | Photos, cameras, faces |
| lodepng | 58 KB | KEEP | PNG icons and wallpapers |
| mdns | 45 KB | KEEP | `pocketos.local` |
| tinyusb, esp_tinyusb | 55 KB | KEEP | USB device modes |
| usb host, usb_host_msc, usb_host_hid | 45 KB | **DISABLE** → D-6 | No VBUS on the 1.91-M |
| mbedtls / PSA crypto | 160 KB | KEEP | TLS for the apps |
| esp_lcd_co5300, esp_lcd_touch_ft5x06, qmi8658 | 6 KB | KEEP | These drive the RM67162, the FT3168 and the IMU |
| esp_codec_dev | small | KEEP | Probes for a codec; finds none |
| `esp_stdio` (263 KB in the map) | — | not real | Alignment padding attributed to `stdio_vfs.c`: the object has 0x18 bytes of code |

## 7. Web portal (`components/aos_web`, pages embedded in flash)

| Page | Size | Class | Notes |
| --- | --- | --- | --- |
| portal, inicio, aos.js, aos.css, glifos.js, aic.js | 125 KB | KEEP | The shell |
| wifi, red, ap | 34 KB | KEEP | |
| ajustes | 36 KB | **CONVERT** | Loses notification settings; gains Personalization later |
| menu | 40 KB | KEEP | The menu editor: favourites and order |
| iconos | 11 KB | KEEP | |
| pantalla, alarmas | 18 KB | KEEP | |
| usb | 17 KB | KEEP | |
| registro (log) | 12 KB | KEEP | |
| tienda (Store) | 27 KB | **DISABLE** | Store distribution stays off. The page says so. |
| pato | 26 KB | **REVIEW** | Goes with the Rubber Duck app (D-4) |
| `/api/say` | — | **DISABLE** | Returns "not available on this board" |
| `/api/h264bench`, `/api/jpegbench` | — | **REVIEW** | D-7 |
| `/api/ota`, `/api/update` | — | KEEP, disabled | |

## 8. Networking

The following are all **KEEP**:

- Wi-Fi station and AP;
- the HTTP portal with access control;
- mDNS;
- ESP-NOW link;
- NTP time;
- the network and BLE scanners;
- the HTTP client for apps.

Nothing in the network stack is phone-specific.

## 9. Start-up sequence (`main/main.c`)

1. Safe GPIO state.
2. Log ring.
3. USB init: **changed in Beta 1.1**, see [RELIABILITY.md](RELIABILITY.md).
4. HAL init (panel, touch, IMU, card mount without formatting, Wi-Fi/BT from preferences).
5. Faces copied from the card.
6. Boot logo held for at least 2 s.
7. UI and built-in apps.
8. Buttons and power callbacks.
9. Card modules scanned.
10. OTA trial check.
11. Main loop.

All **KEEP**. Beta 1.1 changes which built-in apps register, and what the
UI's first screen is: the lock screen, then the launcher.

## 10. Internal storage (16 MB flash)

| Partition | Size | Used | Class |
| --- | --- | --- | --- |
| bootloader, partition table, NVS, otadata, phy | 128 KB | | KEEP |
| ota_0 | 5 MB | 4.30 MB image | KEEP |
| ota_1 | 5 MB | empty (OTA disabled) | KEEP: needed for OTA later |
| storage (SPIFFS) | 5 MB | faces copied from the card, preferences files | KEEP |
| coredump | 512 KB | | KEEP: diagnostics |

The image uses 82 % of its slot. The candidates D-1, D-2 and D-6 to D-8 would
free about 590 KB.

## 11. Exported module APIs

| Group | Class | Notes |
| --- | --- | --- |
| `aos_hal_notif_*` (25 functions) | **DISABLE** | Kept as functions. Notifications are off: count 0, enable refused. |
| `aos_hal_media_*` (7) | **DISABLE** | Kept. Link always `AOS_MEDIA_OFF`. |
| `aos_hal_bt_pair_*`, `aos_hal_bt_phone_battery` | **DISABLE** | Kept. Pairing refused; no phone battery. |
| `aos_hal_say*` | **REVIEW** | D-1. Kept either way. |
| Everything else | KEEP | |

The identifier stays `PCOMPAT1-93f75a5a…` through Beta 1.1. The 115 modules
need no rebuild.

## Decisions for the owner

> **Outcome.** The owner approved D-1 to D-11 for the Beta 1.1 final
> cleanup, and they were carried out. The table below is the audit as it was
> written. What was done, in which commit and how it was checked is in
> [Outcome of the decisions](#outcome-of-the-decisions) at the end, and in
> [BETA11-REPORT.md](BETA11-REPORT.md).

The audit itself changed nothing permanent for any of these.

| # | Component | Recommendation | Saves | What it affects |
| --- | --- | --- | --- | --- |
| D-1 | PicoTTS (speech) | Compile out on the 1.91-M; keep `aos_hal_say*` as stubs | ~160 KB flash | `/api/say` only. No module calls it. The identifier is unchanged if the stubs stay. |
| D-2 | AAC decoder (esp_audio_codec) | Compile out with the radio. MP3/WAV playback code stays. | ~114 KB | The radio app (hidden already) and AAC music files |
| D-3 | Six built-in clock faces | Move to the card as lock-screen designs, or remove | ~9 KB | Nothing else |
| D-4 | Rubber Duck (USB keyboard scripts) | Move to the card as a module, or remove | ~35 KB with its page | Owner's scripts on the card |
| D-5 | `face_avisos` (iPhone notifications face) | Remove from the card set | card only | None |
| D-6 | USB host stack | Compile out where `CONFIG_AOS_BOARD_HAS_USB_HOST` is unset | ~45 KB, plus 2 tasks never started | None on this board |
| D-7 | JPEG and H.264 benchmarks | Remove from release builds | ~12 KB | Developer endpoints only |
| D-8 | Card modules' embedded translations | Ship them with the modules on the card | ~211 KB | The module packaging tool. The card already takes precedence over the embedded text. |
| D-9 | Music app with no audio output | Hide on boards without audio, like the radio | — | None |
| D-10 | Moving Pomodoro, World clock, Level, Converter and PC remote to the card | At the next module rebuild | ~25 KB | Needs them built as modules |
| D-11 | A file manager for the Files category | New work | — | Files is empty until it exists |

## Outcome of the decisions

Sizes are the change in the image that each decision's commit made,
measured with `esp_idf_size` from the build before it. "Simulator" means
the desktop simulator; nothing was run on the board.

| # | Done | Commit | Measured | Checked |
| --- | --- | --- | --- | --- |
| D-1 | PicoTTS compiled out. `aos_hal_say*` stay and report that speech is unavailable; `/api/say` answers so | `25256f5b` | −163.3 KB | build, symbols and compat identifier unchanged |
| D-2 | AAC decoder and the internet radio compiled out; their source stays | `63a9a57f` | −132.7 KB | build, symbols, compat |
| D-3 | Minimal is the only built-in face; Digital, Analog, Flip, Binary, Nixie and Rings are card modules, refitted to 240 × 536 | `77c22d06`, `57cf4a97` | −9.2 KB | the six modules built (0 warnings, same identifier); simulator, no layout problems |
| D-4 | Rubber Duck is a Live module on the card | `9b5a132a` | −35.1 KB | module built; simulator |
| D-5 | `face_avisos` removed from the tree and the card set | `ce8b5713` | card only | nothing referenced it |
| D-6 | USB host stack compiled out; USB device, Serial/JTAG, download mode, HID, mass storage and the USB fix kept | `e59a007d` | −30.5 KB | build; the USB fix's code unchanged |
| D-7 | JPEG and H.264 benchmarks only in a developer build | `158cd313` | −8.7 KB | build |
| D-8 | Module translations left the firmware; each module carries `lang/en/<id>.lang` | `fd79777c`, `5f1926ea` | −222,082 B | catalogue format test; all module strings have English |
| D-9 | Music hidden on a board with no audio output | `2f21268a` | — | simulator |
| D-10 | Pomodoro, World Clock, Level, Converter and PC Remote are card modules | `9b5a132a` | −24.4 KB | modules built; simulator |
| D-11 | A native File Manager in the Files category | `056288ee`, `e5238753` | +24,605 B | simulator, every operation ([FILE-MANAGER.md](FILE-MANAGER.md)) |

D-12 to D-22 are listed in [BETA11-REPORT.md](BETA11-REPORT.md#decisions).
The exported symbol table (2,987 names) and the identifier
`PCOMPAT1-93f75a5a152a490b655eaddd94ddf5f4` did not change through any of them.
