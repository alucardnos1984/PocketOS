#!/usr/bin/env python3
"""
The build compatibility identifier shared by the firmware and its dynamic
modules (docs/MODULE-ABI.md, "Build compatibility identifier").

The app ABI (AOS_ABI_VERSION) and the face ABI (AOS_FACE_ABI_VERSION) say
which PocketOS interface a module was written against. They do not say which
toolchain, C library, LVGL configuration, symbol table or loader it was built
with, and a module that agrees on the ABI but not on those is still unsafe to
run. This identifier covers them: the firmware is built with one, every
module carries the one its build computed, and the firmware refuses to load
or install a module whose identifier is not its own.

The identifier is a SHA-256 of a canonical JSON document with these inputs,
and only these:

  idf         ESP-IDF major.minor.patch (not IDF_VER, which can say "-dirty")
  target      IDF target and architecture
  compiler    gcc version, target triple and the crosstool-NG build id
  libc        every CONFIG_LIBC_* option of the build's sdkconfig
  lvgl        LVGL's version (lv_version.h) and every CONFIG_LV_* option
  symbols     SHA-256 of the sorted names the firmware exports
              (components/aos_dynapp/aos_symbols.c) and how many there are
  loader      the elf_loader component version, the relocation types its
              Xtensa back end applies, and AOS_LOADER_CONTRACT_REVISION
  codegen     the flags every module object is compiled with
              (components/elf_loader/aos_module_contract.cmake)
  abi         AOS_ABI_VERSION, AOS_ABI_MIN and AOS_FACE_ABI_VERSION
  display     the screen geometry every module compiles in: AOS_SCREEN_W,
              AOS_SCREEN_H, AOS_SCREEN_RADIUS and the AOS_TOUCH_* window of
              components/aos_hal/include/aos_hal.h (schema 2, Phase 4.2b:
              the 1.91-M is 240 x 536 where the 1.8" was 368 x 448, and a
              module laid out for one is wrong on the other even when every
              symbol links)

No timestamp, absolute path, user or host name goes in, so two builds of the
same tree on two machines with the same tools agree.

    compat_id.py generate --cc GCC --idf-version 6.1.1 --target esp32s3
                          --arch xtensa --sdkconfig F --lvgl-dir D
                          --codegen-flags "..." --loader-revision N
                          --out-json F [--out-header F] [--out-note F]
    compat_id.py read MODULE.so            prints the module's identifier
    compat_id.py diff A.json B.json        lists the inputs that differ
"""
import argparse
import hashlib
import json
import os
import re
import struct
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from module_sync import read_options, SYNCED_PREFIXES  # noqa: E402

SCHEMA = 2
PREFIX = "PCOMPAT1-"
SECTION = ".pocketos.compat"
# The longest identifier any version of this scheme may produce, with its NUL.
# The firmware's reader refuses anything longer (aos_dynapp_compat.c).
MAX_LEN = 64

SYMBOLS_C = os.path.join(ROOT, "components", "aos_dynapp", "aos_symbols.c")
LOADER_DIR = os.path.join(ROOT, "components", "elf_loader")
APP_H = os.path.join(ROOT, "components", "aos_ui", "include", "aos_app.h")
FACE_H = os.path.join(ROOT, "components", "aos_ui", "include", "aos_watchface.h")
HAL_H = os.path.join(ROOT, "components", "aos_hal", "include", "aos_hal.h")
# The geometry macros a module compiles in. Their definitions are hashed as
# written (whitespace and comments dropped), so a change of value or of the
# expression behind it changes the identifier.
DISPLAY_MACROS = ("AOS_SCREEN_W", "AOS_SCREEN_H", "AOS_SCREEN_RADIUS",
                  "AOS_TOUCH_Y_MIN", "AOS_TOUCH_Y_MAX",
                  "AOS_TOUCH_LAND_TOP", "AOS_TOUCH_LAND_BOTTOM",
                  "AOS_TOUCH_LAND_LEFT", "AOS_TOUCH_LAND_RIGHT")


# ---------------------------------------------------------------------------
# Inputs


def read_text(path):
    """A text file's contents, closed again."""
    with open(path, encoding="utf-8") as f:
        return f.read()


def _run(cmd):
    out = subprocess.run(cmd, capture_output=True, text=True)
    if out.returncode != 0:
        sys.exit(f"compat_id: {' '.join(cmd)} failed: {out.stderr.strip()}")
    return out.stdout.strip()


def compiler_info(cc):
    version_line = _run([cc, "--version"]).splitlines()[0]
    # "xtensa-esp32s3-elf-gcc.exe (crosstool-NG esp-15.2.0_20251204) 15.2.0":
    # the program name differs by platform, the parentheses do not.
    build = re.search(r"\(([^)]*)\)", version_line)
    return {
        "version": _run([cc, "-dumpfullversion"]),
        "machine": _run([cc, "-dumpmachine"]),
        "build": build.group(1) if build else "",
    }


def lvgl_info(lvgl_dir):
    path = os.path.join(lvgl_dir, "lv_version.h")
    if not os.path.isfile(path):
        sys.exit(f"compat_id: {path} is missing")
    text = read_text(path)
    parts = {}
    for key in ("MAJOR", "MINOR", "PATCH"):
        match = re.search(rf"#define\s+LVGL_VERSION_{key}\s+(\d+)", text)
        if not match:
            sys.exit(f"compat_id: LVGL_VERSION_{key} not found in {path}")
        parts[key] = match.group(1)
    info = re.search(r'#define\s+LVGL_VERSION_INFO\s+"([^"]*)"', text)
    version = f"{parts['MAJOR']}.{parts['MINOR']}.{parts['PATCH']}"
    if info and info.group(1):
        version += "-" + info.group(1)
    return version


def config_info(sdkconfig):
    if not os.path.isfile(sdkconfig):
        sys.exit(f"compat_id: {sdkconfig} is missing")
    options = read_options(sdkconfig)
    return {prefix: {name: options[name] for name in sorted(options)
                     if name.startswith(prefix)}
            for prefix in SYNCED_PREFIXES}


def exported_symbols(path=SYMBOLS_C):
    text = read_text(path)
    names = sorted(set(re.findall(r"ESP_ELFSYM_EXPORT\(\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)", text)))
    if not names:
        sys.exit(f"compat_id: no ESP_ELFSYM_EXPORT entries in {path}")
    digest = hashlib.sha256("\n".join(names).encode("ascii")).hexdigest()
    return {"count": len(names), "sha256": digest}


def loader_info(revision, loader_dir=LOADER_DIR):
    manifest = read_text(os.path.join(loader_dir, "idf_component.yml"))
    version = re.search(r"^version:\s*['\"]?([^'\"\s]+)", manifest, re.M)
    if not version:
        sys.exit("compat_id: no version in the elf_loader manifest")
    arch = read_text(os.path.join(loader_dir, "src", "arch", "esp_elf_xtensa.c"))
    relocs = sorted(set(re.findall(r"case\s+(R_XTENSA_[A-Z0-9_]+)\s*:", arch)))
    if not relocs:
        sys.exit("compat_id: no relocation cases found in esp_elf_xtensa.c")
    return {"version": version.group(1), "relocations": relocs, "revision": int(revision)}


def abi_info(app_h=APP_H, face_h=FACE_H):
    def number(path, name):
        match = re.search(rf"#define\s+{name}\s+(\d+)", read_text(path))
        if not match:
            sys.exit(f"compat_id: {name} not found in {path}")
        return int(match.group(1))
    return {"app": number(app_h, "AOS_ABI_VERSION"),
            "app_min": number(app_h, "AOS_ABI_MIN"),
            "face": number(face_h, "AOS_FACE_ABI_VERSION")}


def display_info(hal_h=HAL_H):
    text = read_text(hal_h)
    out = {}
    for name in DISPLAY_MACROS:
        match = re.search(rf"^[ \t]*#define[ \t]+{name}[ \t]+(.*?)[ \t]*(?:/\*.*)?$", text, re.M)
        if not match or not match.group(1):
            sys.exit(f"compat_id: {name} not found in {hal_h}")
        out[name] = re.sub(r"\s+", "", match.group(1))
    return out


def build_inputs(args):
    config = config_info(args.sdkconfig)
    return {
        "schema": SCHEMA,
        "idf": args.idf_version,
        "target": {"idf_target": args.target, "arch": args.arch},
        "compiler": compiler_info(args.cc),
        "libc": config["CONFIG_LIBC_"],
        "lvgl": {"version": lvgl_info(args.lvgl_dir), "config": config["CONFIG_LV_"]},
        "symbols": exported_symbols(args.symbols),
        "loader": loader_info(args.loader_revision),
        "codegen": args.codegen_flags.split(),
        "abi": abi_info(),
        "display": display_info(args.hal_h),
    }


def identifier(inputs):
    canonical = json.dumps(inputs, sort_keys=True, separators=(",", ":"), ensure_ascii=True)
    return PREFIX + hashlib.sha256(canonical.encode("ascii")).hexdigest()[:32]


# ---------------------------------------------------------------------------
# Outputs


def write_if_changed(path, data):
    """Write only when the content changes, so the build does not redo work."""
    if isinstance(data, str):
        data = data.encode("utf-8")
    try:
        with open(path, "rb") as old:
            if old.read() == data:
                return False
    except OSError:
        pass
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "wb") as out:
        out.write(data)
    return True


def cmd_generate(args):
    inputs = build_inputs(args)
    ident = identifier(inputs)
    manifest = {"id": ident, "inputs": inputs}
    write_if_changed(args.out_json, json.dumps(manifest, indent=2, sort_keys=True) + "\n")
    if args.out_header:
        write_if_changed(args.out_header,
                         "/* GENERATED by tools/compat_id.py - do not edit. */\n"
                         "#pragma once\n"
                         f'#define AOS_COMPAT_ID "{ident}"\n')
    if args.out_note:
        # The bytes objcopy puts in the module's .pocketos.compat section.
        write_if_changed(args.out_note, ident.encode("ascii") + b"\0")
    print(ident)
    return 0


# ---------------------------------------------------------------------------
# Reading a module


class CompatError(Exception):
    pass


def read_section(path, name=SECTION):
    """The bytes of section `name` of a 32-bit little-endian ELF, or None."""
    with open(path, "rb") as source:
        data = source.read()
    if len(data) < 52 or data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
        raise CompatError("not a 32-bit little-endian ELF")
    shoff, = struct.unpack_from("<I", data, 32)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, 46)
    if shentsize != 40 or shnum == 0 or shstrndx >= shnum or shoff + shnum * 40 > len(data):
        raise CompatError("bad section header table")
    sections = [struct.unpack_from("<IIIIIIIIII", data, shoff + 40 * i) for i in range(shnum)]
    str_off, str_size = sections[shstrndx][4], sections[shstrndx][5]
    if str_off + str_size > len(data):
        raise CompatError("bad section name table")
    names = data[str_off:str_off + str_size]
    found = None
    for sh_name, sh_type, _flags, _addr, off, size, *_rest in sections:
        end = names.find(b"\0", sh_name)
        if sh_name >= len(names) or end < 0 or names[sh_name:end] != name.encode("ascii"):
            continue
        if found is not None:
            raise CompatError(f"two {name} sections")
        if off + size > len(data):
            raise CompatError(f"{name} runs past the end of the file")
        found = data[off:off + size]
    return found


def module_identifier(path):
    """(status, identifier): status is ok, missing or malformed."""
    try:
        raw = read_section(path)
    except (OSError, CompatError) as err:
        return "malformed", str(err)
    if raw is None:
        return "missing", None
    # at least one character and its NUL, as aos_dynapp_compat.c requires
    if len(raw) < 2 or len(raw) > MAX_LEN or raw[-1] != 0 or b"\0" in raw[:-1]:
        return "malformed", raw.hex()
    text = raw[:-1].decode("ascii", errors="replace")
    if not all(0x21 <= b < 0x7f for b in raw[:-1]):
        return "malformed", raw.hex()
    return "ok", text


def cmd_read(args):
    status, ident = module_identifier(args.module)
    if status == "ok":
        print(ident)
        return 0
    print(f"{status}: {ident or 'no ' + SECTION + ' section'}", file=sys.stderr)
    return 1


def flatten(value, prefix=""):
    if isinstance(value, dict):
        out = {}
        for key, item in value.items():
            out.update(flatten(item, f"{prefix}{key}."))
        return out
    return {prefix.rstrip("."): value}


def differences(a, b):
    fa, fb = flatten(a.get("inputs", a)), flatten(b.get("inputs", b))
    return [(key, fa.get(key, "(absent)"), fb.get(key, "(absent)"))
            for key in sorted(set(fa) | set(fb)) if fa.get(key) != fb.get(key)]


def cmd_diff(args):
    a = json.loads(read_text(args.a))
    b = json.loads(read_text(args.b))
    diff = differences(a, b)
    for key, va, vb in diff:
        print(f"{key}: {va!r} != {vb!r}")
    return 1 if diff else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = parser.add_subparsers(dest="cmd", required=True)
    g = sub.add_parser("generate")
    g.add_argument("--cc", required=True)
    g.add_argument("--idf-version", required=True)
    g.add_argument("--target", required=True)
    g.add_argument("--arch", required=True)
    g.add_argument("--sdkconfig", required=True)
    g.add_argument("--lvgl-dir", required=True)
    g.add_argument("--codegen-flags", required=True)
    g.add_argument("--loader-revision", required=True, type=int)
    g.add_argument("--symbols", default=SYMBOLS_C)
    g.add_argument("--hal-h", default=HAL_H)
    g.add_argument("--out-json", required=True)
    g.add_argument("--out-header")
    g.add_argument("--out-note")
    r = sub.add_parser("read")
    r.add_argument("module")
    d = sub.add_parser("diff")
    d.add_argument("a")
    d.add_argument("b")
    args = parser.parse_args()
    return {"generate": cmd_generate, "read": cmd_read, "diff": cmd_diff}[args.cmd](args)


if __name__ == "__main__":
    sys.exit(main())
