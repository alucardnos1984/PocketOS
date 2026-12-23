#!/usr/bin/env python3
"""Check a PocketOS image, or a whole build's flash set, before it goes to a board.

    python tools/check_flash.py image build/pocketos.bin --project pocketos
    python tools/check_flash.py build tools/bringup/build --project pocketos_bringup

`image` checks one application image:
  - it is an ESP application image (magic 0xE9) built for the ESP32-S3
    (chip id 9), with the application descriptor (0xABCD5432);
  - its project name is the one expected (`pocketos`, or `pocketos_bringup`
    for the bring-up image), so an older AmoledOS image (`amoledos`) or any
    other program is refused;
  - it carries the board name of this tree's only board,
    "Waveshare ESP32-S3-Touch-AMOLED-1.91-M V2".

`build` checks what `idf.py flash` or esptool would write from a build folder:
  - every file in flasher_args.json exists;
  - the bootloader is at 0x0 and ends before the partition table;
  - the partition table is at its configured offset and parses;
  - the OTA data and the application go to the offsets of the `otadata`
    and the first application partition, and fit in them;
  - no two written regions overlap, and all of them fit in the flash size;
  - the bootloader and application headers agree with the flash mode,
    frequency and size passed to esptool, and are for the ESP32-S3;
  - nothing is written encrypted, and the build's configuration has secure
    boot and flash encryption off;
  - the application passes the `image` check.
It prints each file's offset, size and SHA-256, and the esptool command line
(with COMx in place of the port). It writes nothing and talks to no board.

Exit status 0 means every check passed; anything else names the failure.
"""

import argparse
import hashlib
import json
import os
import re
import struct
import sys

BOARD_NAME = b"Waveshare ESP32-S3-Touch-AMOLED-1.91-M V2"
# The build id components/aos_version keeps in the image: the git commit, with
# "-dirty" for uncommitted changes. The version is version.txt's, in the app
# descriptor (docs/VERSIONING.md).
BUILD_MARKER = b"PocketOS-build="
# MAJOR.MINOR.PATCH, then optionally -beta.M.m (Beta 1.1, the policy since
# 2026-12-23), the historical -beta.N (Beta 1 to 3) or -rc.N.
VERSION_CONVENTION = re.compile(r"^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)"
                                r"(-beta\.[1-9][0-9]*(\.(0|[1-9][0-9]*))?|-rc\.[1-9][0-9]*)?$")
CHIP_ID_ESP32S3 = 9
IMAGE_MAGIC = 0xE9
APP_DESC_MAGIC = 0xABCD5432
APP_DESC_OFFSET = 0x20          # 24-byte image header + 8-byte segment header

FLASH_MODES = {"qio": 0, "qout": 1, "dio": 2, "dout": 3}
FLASH_SIZES = {"1MB": 0x00, "2MB": 0x10, "4MB": 0x20, "8MB": 0x30, "16MB": 0x40,
               "32MB": 0x50, "64MB": 0x60, "128MB": 0x70}
FLASH_FREQS = {"80m": 0xF, "40m": 0x0, "26m": 0x1, "20m": 0x2}

PART_MAGIC = b"\xaa\x50"
PART_MD5_MAGIC = b"\xeb\xeb"
TYPE_APP, TYPE_DATA = 0x00, 0x01
SUBTYPE_OTADATA = 0x00
SUBTYPE_FACTORY = 0x00
SUBTYPE_OTA_0 = 0x10


class CheckError(Exception):
    pass


def _read(path):
    with open(path, "rb") as f:
        return f.read()


def _load_json(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def _cstr(raw):
    return raw.split(b"\0", 1)[0].decode("ascii", "replace")


def read_build_id(data):
    """The build id after BUILD_MARKER, or None for an image without one."""
    at = data.find(BUILD_MARKER)
    if at < 0:
        return None
    return _cstr(data[at + len(BUILD_MARKER):at + len(BUILD_MARKER) + 64])


def version_follows_convention(version):
    """MAJOR.MINOR.PATCH, optionally -beta.M.m, -beta.N or -rc.N (docs/VERSIONING.md)."""
    return bool(VERSION_CONVENTION.match(version))


def read_header(data, what):
    if len(data) < APP_DESC_OFFSET or data[0] != IMAGE_MAGIC:
        raise CheckError("%s is not an ESP image (no 0xE9 magic)" % what)
    chip_id = struct.unpack_from("<H", data, 12)[0]
    if chip_id != CHIP_ID_ESP32S3:
        raise CheckError("%s is built for chip id %d, not the ESP32-S3 (%d)"
                         % (what, chip_id, CHIP_ID_ESP32S3))
    return {"mode": data[2], "size": data[3] & 0xF0, "freq": data[3] & 0x0F, "chip_id": chip_id}


def check_app_image(path, project):
    """Check one application image; return its descriptor fields."""
    try:
        data = _read(path)
    except OSError as e:
        raise CheckError("cannot read %s: %s" % (path, e.strerror))
    header = read_header(data, path)
    if len(data) < APP_DESC_OFFSET + 176:
        raise CheckError("%s is too short for an application image" % path)
    magic = struct.unpack_from("<I", data, APP_DESC_OFFSET)[0]
    if magic != APP_DESC_MAGIC:
        raise CheckError("%s has no application descriptor (not an app image: a "
                         "bootloader, or a merged image?)" % path)
    d = APP_DESC_OFFSET
    desc = {
        "version": _cstr(data[d + 16:d + 48]),
        "project": _cstr(data[d + 48:d + 80]),
        "time": _cstr(data[d + 80:d + 96]),
        "date": _cstr(data[d + 96:d + 112]),
        "idf": _cstr(data[d + 112:d + 144]),
        "build": read_build_id(data),
        "header": header,
        "size": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
    }
    if desc["project"] != project:
        raise CheckError("%s is project '%s', not '%s'%s" % (
            path, desc["project"], project,
            " (an AmoledOS image: never flash it on the 1.91-M)" if desc["project"] == "amoledos" else ""))
    if BOARD_NAME not in data:
        raise CheckError("%s does not carry the board name '%s'" % (path, BOARD_NAME.decode()))
    return desc


def parse_partitions(data):
    parts = []
    for i in range(0, len(data), 32):
        entry = data[i:i + 32]
        if len(entry) < 32 or entry[:2] == PART_MD5_MAGIC or entry == b"\xff" * 32:
            break
        if entry[:2] != PART_MAGIC:
            raise CheckError("partition table entry %d has no magic" % (i // 32))
        ptype, subtype, offset, size = struct.unpack_from("<BBII", entry, 2)
        parts.append({"type": ptype, "subtype": subtype, "offset": offset, "size": size,
                      "label": _cstr(entry[12:28])})
    if not parts:
        raise CheckError("the partition table is empty")
    return parts


def _int(text):
    return int(str(text), 0)


def check_build(build_dir, project):
    """Check a build folder's flash set; return a report dict."""
    args_path = os.path.join(build_dir, "flasher_args.json")
    try:
        args = _load_json(args_path)
    except (OSError, ValueError) as e:
        raise CheckError("cannot read %s: %s" % (args_path, e))

    settings = args.get("flash_settings", {})
    mode, size_name, freq = settings.get("flash_mode"), settings.get("flash_size"), settings.get("flash_freq")
    if mode not in FLASH_MODES or size_name not in FLASH_SIZES or freq not in FLASH_FREQS:
        raise CheckError("unexpected flash settings %r" % settings)
    flash_bytes = (1 << 20) << (FLASH_SIZES[size_name] >> 4)
    if args.get("extra_esptool_args", {}).get("chip") != "esp32s3":
        raise CheckError("flasher_args.json is not for the esp32s3")

    files = []
    for off_text, rel in args.get("flash_files", {}).items():
        path = os.path.join(build_dir, rel)
        if not os.path.isfile(path):
            raise CheckError("%s is listed in flasher_args.json but missing" % rel)
        data = _read(path)
        files.append({"offset": _int(off_text), "file": rel, "path": path, "size": len(data),
                      "sha256": hashlib.sha256(data).hexdigest(), "data": data})
    files.sort(key=lambda f: f["offset"])

    for role in ("bootloader", "partition-table", "otadata", "app"):
        if role not in args:
            raise CheckError("flasher_args.json has no %s entry" % role)
        if str(args[role].get("encrypted", "false")).lower() != "false":
            raise CheckError("%s would be written encrypted" % role)

    def by_role(role):
        off = _int(args[role]["offset"])
        for f in files:
            if f["offset"] == off and f["file"] == args[role]["file"]:
                return f
        raise CheckError("%s (%s at 0x%x) is not in flash_files" % (role, args[role]["file"], off))

    boot, ptab, ota, app = (by_role(r) for r in ("bootloader", "partition-table", "otadata", "app"))

    # Regions: inside the flash, and no overlaps.
    for f in files:
        if f["offset"] + f["size"] > flash_bytes:
            raise CheckError("%s (0x%x + %d) runs past the %s flash" % (f["file"], f["offset"], f["size"], size_name))
    for a, b in zip(files, files[1:]):
        if a["offset"] + a["size"] > b["offset"]:
            raise CheckError("%s (0x%x..0x%x) overlaps %s at 0x%x" % (
                a["file"], a["offset"], a["offset"] + a["size"], b["file"], b["offset"]))

    # The partition table, and where each file must go.
    if boot["offset"] != 0:
        raise CheckError("the bootloader is not at 0x0")
    if boot["size"] > ptab["offset"]:
        raise CheckError("the bootloader (%d B) reaches the partition table at 0x%x" % (boot["size"], ptab["offset"]))
    parts = parse_partitions(ptab["data"])
    for p in parts:
        if p["offset"] < ptab["offset"] + 0x1000:
            raise CheckError("partition '%s' at 0x%x overlaps the partition table" % (p["label"], p["offset"]))
        if p["offset"] + p["size"] > flash_bytes:
            raise CheckError("partition '%s' runs past the %s flash" % (p["label"], size_name))
    ordered = sorted(parts, key=lambda p: p["offset"])
    for a, b in zip(ordered, ordered[1:]):
        if a["offset"] + a["size"] > b["offset"]:
            raise CheckError("partitions '%s' and '%s' overlap" % (a["label"], b["label"]))

    otadata = [p for p in parts if p["type"] == TYPE_DATA and p["subtype"] == SUBTYPE_OTADATA]
    if len(otadata) != 1 or otadata[0]["offset"] != ota["offset"] or ota["size"] > otadata[0]["size"]:
        raise CheckError("ota_data_initial.bin does not match the otadata partition")
    apps = [p for p in ordered if p["type"] == TYPE_APP]
    boot_app = next((p for p in apps if p["subtype"] == SUBTYPE_FACTORY), None) or \
        next((p for p in apps if p["subtype"] == SUBTYPE_OTA_0), None)
    if not boot_app or boot_app["offset"] != app["offset"]:
        raise CheckError("the application is not written where the bootloader looks first (%s)"
                         % (boot_app and "0x%x" % boot_app["offset"]))
    if app["size"] > boot_app["size"]:
        raise CheckError("the application (%d B) does not fit '%s' (%d B)" % (app["size"], boot_app["label"], boot_app["size"]))

    # Headers against the esptool arguments.
    for f, what in ((boot, "bootloader"), (app, "application")):
        h = read_header(f["data"], what)
        if (h["mode"], h["size"], h["freq"]) != (FLASH_MODES[mode], FLASH_SIZES[size_name], FLASH_FREQS[freq]):
            raise CheckError("the %s header (mode %d, size 0x%02x, freq 0x%x) disagrees with the flash "
                             "arguments (%s, %s, %s)" % (what, h["mode"], h["size"], h["freq"], mode, size_name, freq))
    desc = check_app_image(app["path"], project)

    # The build's security configuration.
    cfg_path = os.path.join(build_dir, "config", "sdkconfig.json")
    cfg = _load_json(cfg_path) if os.path.isfile(cfg_path) else None
    if cfg is None:
        raise CheckError("no %s: cannot confirm the security settings" % cfg_path)
    for key in ("SECURE_BOOT", "SECURE_FLASH_ENC_ENABLED", "EFUSE_VIRTUAL"):
        if cfg.get(key):
            raise CheckError("CONFIG_%s is set" % key)

    return {"settings": (mode, freq, size_name), "files": files, "partitions": ordered,
            "app": desc, "qio": bool(cfg.get("ESPTOOLPY_FLASHMODE_QIO")),
            "panic_halt": bool(cfg.get("ESP_SYSTEM_PANIC_PRINT_HALT"))}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("image", help="check one application image")
    p.add_argument("path")
    p.add_argument("--project", default="pocketos")
    p = sub.add_parser("build", help="check a build folder's flash set")
    p.add_argument("build_dir")
    p.add_argument("--project", default="pocketos")
    a = ap.parse_args(argv)

    try:
        if a.cmd == "image":
            d = check_app_image(a.path, a.project)
            print("OK  %s: project %s, version %s, build %s, ESP-IDF %s, %d B, sha256 %s"
                  % (a.path, d["project"], d["version"], d["build"] or "not recorded",
                     d["idf"], d["size"], d["sha256"]))
            return 0
        r = check_build(a.build_dir, a.project)
    except CheckError as e:
        print("FAIL  %s" % e)
        return 1

    mode, freq, size_name = r["settings"]
    d = r["app"]
    print("OK  %s: every check passed" % a.build_dir)
    print("    application: project %s, version %s, build %s, ESP-IDF %s, built %s %s"
          % (d["project"], d["version"], d["build"] or "not recorded", d["idf"],
             d["date"], d["time"]))
    dirty = [v for v in (d["version"], d["build"] or "") if v.endswith("-dirty")]
    if dirty:
        print("    WARNING: built from uncommitted changes (%s): flash only an image built "
              "from a reviewed commit" % dirty[0])
    if d["project"] == "pocketos" and not version_follows_convention(d["version"]):
        print("    WARNING: version %s does not follow docs/VERSIONING.md "
              "(MAJOR.MINOR.PATCH, -beta.N or -rc.N)" % d["version"])
    print("    configured flash mode: %s (header %s; the bootloader switches to QIO itself)"
          % ("QIO" if r["qio"] else mode.upper(), mode))
    print("    on a panic: %s" % ("print and halt" if r["panic_halt"] else "the configured default"))
    print("    files:")
    for f in r["files"]:
        print("      0x%06x  %-40s %9d B  sha256 %s" % (f["offset"], f["file"], f["size"], f["sha256"]))
    print("    partitions:")
    for p in r["partitions"]:
        print("      0x%06x  %-10s %9d B  type %d subtype 0x%02x"
              % (p["offset"], p["label"], p["size"], p["type"], p["subtype"]))
    pairs = " ".join("0x%x %s" % (f["offset"], f["file"]) for f in r["files"])
    print("    esptool (from %s):" % a.build_dir)
    print("      python -m esptool --chip esp32s3 -p COMx -b 460800 --before default-reset --after hard-reset "
          "write-flash --flash-mode %s --flash-freq %s --flash-size %s %s" % (mode, freq, size_name, pairs))
    return 0


if __name__ == "__main__":
    sys.exit(main())
