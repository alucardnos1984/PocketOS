# Distribution: firmware updates and the Store

PocketOS inherited two ways of fetching code from the internet from AmoledOS:
the firmware update (Settings → Update, `/api/update`,
[UPDATE.md](UPDATE.md)) and the Store (`/tienda`, `/api/store`,
[STORE.md](STORE.md)). In AmoledOS both read the upstream project's GitHub
releases. PocketOS must never install upstream AmoledOS firmware, and must not
install upstream modules automatically. Until official PocketOS releases
exist, both downloads are **off**, and so is the third way new firmware could
arrive: an image uploaded by hand through the web portal.

## What the firmware does today

| Path | Default in this tree | With the option off |
|---|---|---|
| Firmware update, check and install (Settings → Update, `POST /api/update accion=buscar/instalar`) | off: `CONFIG_POCKETOS_OTA_ENABLE` is not set | `aos_update_check()` and `aos_update_install()` fail at once with `AOS_UPD_E_DISABLED`. Nothing is fetched, not even from a test source saved earlier. Settings shows the reason and does not check on its own. |
| Store, catalogue refresh and install (`POST /api/store accion=refrescar`, `POST /api/store/install`) | off: `CONFIG_POCKETOS_STORE_ENABLE` is not set | Both answer `409` with the reason. The job starter refuses them as well, so no other route can start a download. |
| Store, verify, look and remove | always available | Local only: they hash, list or delete files already on the card or in the flash. |
| `POST /api/ota`, an image uploaded through the portal (and `tools/install_fw.sh`) | off: `CONFIG_POCKETOS_WEB_FW_UPLOAD_ENABLE` is not set | Answers `403` before writing a byte. `/api/status` and `/api/update` report `"fw_upload":false`; the portal's firmware button is disabled with the reason. |
| `aos_hal_ota_begin()`, the firmware writer every path goes through (loadable modules can import it too) | refuses unless the OTA download or the portal upload is enabled (`AOS_FW_INSTALL_ENABLED`) | Fails with the reason. In this build `esp_ota_begin()` is not linked at all, so nothing can write an application image. |
| Going back to the other OTA slot (Settings → Update, `POST /api/update accion=volver`) | refused while no install path is enabled | PocketOS has then never written the other slot: what is there predates it (upstream AmoledOS, a factory image) and booting it would install it. Settings does not offer it; `/api/update` reports `"rollback":false`. |
| Serial flashing (`idf.py flash`, esptool) | not affected | A physical connection and the developer's own tools. |

The three options are in `menuconfig` → *PocketOS distribution*
(`components/aos_hal/Kconfig`), and `sdkconfig.defaults` sets them off
explicitly. The firmware reads them through
`components/aos_hal/include/aos_distribution.h`. That header also works
without an `sdkconfig.h` (the simulator, `tools/update_harness.c`). Then
everything is off unless the build defines the symbol itself.

The Store never writes firmware: it writes files on the card and in the
watchfaces' flash partition only. No other path (USB, the ESP-NOW link, the
card) writes an application image; this was checked with `git grep` for
`esp_ota_*`, `esp_partition_write` and `esp_https_ota` over `components/` and
`main/`, and no module imports a firmware or flash writer (the Phase 3.5
module matrix).

## Compatibility, integrity and authenticity

Three different properties, often confused:

| Property | Question it answers | What PocketOS has today |
|---|---|---|
| **Build compatibility** | Was this module built for this firmware's toolchain, C library, LVGL configuration, symbol table and loader? | The build compatibility identifier (`PCOMPAT1-…`, [MODULE-ABI.md](MODULE-ABI.md)), checked before any module is loaded or installed. It is a fingerprint of build inputs, not a secret: anyone can compute it and put it in a file. It prevents accidents (a legacy or mismatched module crashing the watch), not attacks. |
| **Integrity** | Did the file arrive intact, exactly as published? | SHA-256 of Store pieces against the catalogue, and of a downloaded firmware image against its manifest; ESP-IDF's image checksum and appended SHA-256, checked by `esp_ota_end()`. Integrity only says the bytes are the ones someone published or built, not who that was. |
| **Authenticity** | Was this built and published by PocketOS? | **Nothing yet.** No image or catalogue is signed, and secure boot is not enabled. HTTPS to GitHub proves only that the bytes came from that address. |

Because of the last row, every path that could install new firmware is off.
Authenticity needs its own design (signed images or signed manifests, key
custody, what happens to a device that is already flashed, and recovery when
an update fails) before any install path is turned on. That design is not
part of this checkpoint, and nothing here touches eFuses.

## Addresses

There is one base address, `CONFIG_POCKETOS_RELEASES_URL`, which defaults to
`https://github.com/alucardnos1984/PocketOS/releases/`:

| What | Address |
|---|---|
| Update manifest | `<base>latest/download/pocketos-update.json` |
| Store catalogue | `<base>latest/download/pocketos-store.json` |
| Store pieces (the only official origin accepted) | `<base>download/<tag>/<file>` |

**None of these files exists yet.** No PocketOS release has been published,
and this tree does not assume one. With the options on and no release, the
watch would get a 404 (`AOS_UPD_E_NOT_THERE`, or "no catalogue").

Nothing in the firmware names the upstream repository, and there is no
fallback to it. This was checked with
`git grep -n "charliejgallo\|ESP32S3_AmoledOS\|amoledos-store\|amoledos-update"`
over `components/` and `main/`: there are no matches outside the comments
the font generator wrote. A test source saved in NVS (`upd_url`,
`store_url`) is still honoured once the option is on, as it was. With the
option off it is never fetched.

## Executable modules are also checked for compatibility

Independently of where a module comes from, the firmware installs or loads
an `.so` only when its build compatibility identifier is the firmware's
([MODULE-ABI.md](MODULE-ABI.md)):

- The Store checks the downloaded file before it replaces the installed one.
- The face sync checks a card face before it copies it into the flash.
- The loader checks every app and face before `dlopen()`.

A module without an identifier is a legacy build. It is refused, so upstream
AmoledOS modules, which never carried one, cannot be installed or loaded even
when their symbols would resolve.

## The tools that make a release

| Tool | Default now |
|---|---|
| `tools/gen_update.py` | `--repo alucardnos1984/PocketOS`, writes `pocketos-update.json` |
| `tools/gen_store.py` | `--repo alucardnos1984/PocketOS`, writes `pocketos-store.json`; refuses any `.so` whose identifier is not the firmware's (`--compat build/aos_compat.json`) and records it per file and for the catalogue |
| `tools/coredump.sh` | downloads a release's ELF, to read a crash dump, from `${POCKETOS_REPO:-alucardnos1984/PocketOS}` |
| `tools/update_harness.c` | reads `AOS_RELEASES_URL`; skips its GitHub redirect case while no release exists |

The project page and its tools:

- `site/index.html` is a PocketOS development page. It says no release
  exists, installs nothing, links to no firmware, and credits AmoledOS and
  Charlie Gallo as the origin. The inherited AmoledOS page (with its browser
  installer, upstream user reports and the upstream owner's Search Console
  verification file) is in the git history only.
- `.github/workflows/pages.yml` runs only by hand (`workflow_dispatch`), and
  its job is skipped unless the repository variable `POCKETOS_PAGES_ENABLE`
  is `true`. It reads releases of the repository it runs in only, by their
  PocketOS names (`pocketos-store.json`, `pocketos-firmware-files.zip`).
- `tools/gen_site.py` refuses a catalogue without a PocketOS build
  compatibility identifier, and a firmware whose app image does not carry
  that identifier, so an AmoledOS release cannot be published as PocketOS.
- `tools/site_og.py` and `tools/map_pack.py` (its HTTP User-Agent) name
  PocketOS.

Since Phase 4.2b the firmware's own names are PocketOS too: the CMake project
and image (`pocketos.bin`, `pocketos.elf`), the default mDNS name
(`pocketos.local`), the softAP, BLE and USB names and the NVS namespace. The
release and install tools (`install_fw.sh`, `gen_update.py`) refuse any image
whose project is not `pocketos` or that is not built for this tree's board
(`tools/check_flash.py`).

## Turning it on later (the future architecture)

1. Publish a PocketOS release built from a tagged commit. Its assets are:
   - `pocketos.bin`, the application image;
   - `pocketos-update.json`, from `tools/gen_update.py`;
   - the modules, built with `tools/build_apps.ps1` against that firmware's
     build, and `pocketos-store.json`, from `tools/gen_store.py --compat
     build/aos_compat.json`.
2. Check by hand that the manifest's image URL and every catalogue piece URL
   are under `<base>download/<tag>/`.
3. Only then set `CONFIG_POCKETOS_OTA_ENABLE` and/or
   `CONFIG_POCKETOS_STORE_ENABLE` for the firmware of the *next* release, so
   that the first release able to download already has somewhere to
   download from.
4. Before turning on any firmware install path (the OTA download or
   `CONFIG_POCKETOS_WEB_FW_UPLOAD_ENABLE`): implement the authenticity design
   above, and take `aos_hal_ota_*` out of the symbol table lent to modules
   (it is there today because `tools/gen_symbols.py` exports every global of
   the firmware's libraries). The gate in `aos_hal_ota_begin()` is what stops
   a module now; with an install path enabled, only removing the export
   would. Removing it changes the compatibility identifier, so every module
   is rebuilt.
5. Keep the Store's catalogue and modules tied to one firmware build. The
   identifier changes whenever the toolchain, the C library or LVGL
   configuration, the symbol table, the loader or the module flags change, and
   then every module must be rebuilt and republished with the firmware.

## Known limits

- With `CONFIG_POCKETOS_WEB_FW_UPLOAD_ENABLE` set, `POST /api/ota` would
  accept any valid ESP32-S3 application image, AmoledOS's included. Since
  Phase 4.2b the project names differ (`pocketos` against `amoledos`), and the
  host-side tools check them, but a name is not authenticity: nothing signs
  the images. That is why it is off.
- Serial flashing is not restricted, and cannot be without secure boot.
- The official manifest's image URL only has to be `https://`. It does not
  have to be under the releases' address. Constraining it to `<base>download/`
  is a candidate change for when OTA is enabled.
