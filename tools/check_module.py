#!/usr/bin/env python3
"""
Checks that a built dynamic module (.so) can be loaded by this firmware.
Used by tools/build_apps.sh and tools/build_apps.ps1 so that both platforms
apply exactly the same checks.

    python tools/check_module.py --so apps/x/build/x.so --kind app
                                 [--firmware-build build] [--log apps/x/build/idf_so.log]
                                 [--json out.json]

Checks (the first four are the ones build_apps.sh always made, moved here
unchanged so that Windows applies them too):

  entry     the module exports its two entry functions (aos_app_abi and
            aos_app_init, or aos_face_abi and aos_face_init). The entry point
            is two functions, not a structure: elf_loader's dlsym() only finds
            symbols of function type.
  abi       the ABI number is therefore not in the rodata but inside
            aos_app_abi()'s code, which compiles to a single 'movi' with the
            constant; it must equal the firmware's AOS_ABI_VERSION /
            AOS_FACE_ABI_VERSION.
  symbols   every undefined symbol is in the firmware's export table
            (components/aos_dynapp/aos_symbols.c), since otherwise the module
            fails only when it is loaded on the board. printf/fprintf/vfprintf
            are exempt: they come from the table elf_loader brings on its own
            (see EXTRA_SYMBOLS in gen_symbols.py), and the resolver finds them
            on the board all the same. A missing one goes into EXTRA_SYMBOLS
            and the table is regenerated.
  paths     the .so goes out in the release's apps.zip: no path of this
            machine (repo, home, ESP-IDF, tools) may ride inside it.
            elf_loader.cmake maps them away with -ffile-prefix-map; this
            catches whatever gets past the map (doom.so shipped /Users/... in
            its __FILE__ strings from v0.5.6 to v0.7.0).
  relocs    (new) every dynamic relocation type is one the loader handles. The
            list is read from components/elf_loader/src/arch/esp_elf_xtensa.c,
            the code that applies them, so the check cannot disagree with it.
  libc      (new) the module was configured with the firmware's C library
            (CONFIG_LIBC_* in both generated sdkconfig.h files).
  compat    (Phase 3.5) the module's .pocketos.compat section holds the
            firmware's build compatibility identifier (build/aos_compat.json,
            tools/compat_id.py). A module without one is a legacy build and
            fails: the firmware refuses it too. On a mismatch the inputs that
            differ are listed, from the module's own build/aos_compat.json.
  atomics   (Phase 3.5) no S32C1I sequence in the code: module data lives in
            PSRAM, where the instruction is unsafe, and modules are compiled
            -mdisable-hardware-atomics (docs/MODULE-ABI.md).

It also reports size, SHA-256, the number of symbols needed and, with --log,
the compiler warnings, split into the module's own sources, the rest of the
repository and external code (ESP-IDF and managed components).
Exit status 0 when every check passes.
"""
import argparse
import hashlib
import json
import os
import re
import subprocess
import sys

TOOLS = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(TOOLS)
sys.path.insert(0, TOOLS)
from gen_symbols import find_nm  # noqa: E402  (same toolchain discovery as the table)
import compat_id  # noqa: E402

# Resolved by elf_loader's own table, not aos_symbols.c (see build_apps.sh).
LOADER_BUILTIN = {"printf", "fprintf", "vfprintf"}

KINDS = {
    "app":  ("aos_app_abi", "aos_app_init",
             "components/aos_ui/include/aos_app.h", "AOS_ABI_VERSION"),
    "face": ("aos_face_abi", "aos_face_init",
             "components/aos_ui/include/aos_watchface.h", "AOS_FACE_ABI_VERSION"),
}


def tool(nm, name):
    """objdump/readelf next to the nm that gen_symbols found."""
    base, ext = os.path.splitext(nm)
    path = base[:-len("nm")] + name + ext
    if not os.path.isfile(path):
        sys.exit(f"{path} not found")
    return path


def run(args):
    return subprocess.run(args, capture_output=True, text=True, errors="replace").stdout


def header_constant(rel_path, name):
    with open(os.path.join(ROOT, rel_path), encoding="utf-8") as source:
        match = re.search(rf"#define\s+{name}\s+(\d+)", source.read())
    return int(match.group(1)) if match else None


def exported_table():
    with open(os.path.join(ROOT, "components", "aos_dynapp", "aos_symbols.c"), encoding="utf-8") as source:
        return set(re.findall(r"ESP_ELFSYM_EXPORT\(([^)]+)\)", source.read()))


def supported_relocations():
    path = os.path.join(ROOT, "components", "elf_loader", "src", "arch", "esp_elf_xtensa.c")
    with open(path, encoding="utf-8") as source:
        return set(re.findall(r"case\s+(R_XTENSA_[A-Z0-9_]+)\s*:", source.read()))


def libc_options(build_dir):
    path = os.path.join(build_dir, "config", "sdkconfig.h")
    if not os.path.isfile(path):
        return None
    with open(path, encoding="utf-8") as source:
        return dict(re.findall(r"#define\s+(CONFIG_LIBC_[A-Z0-9_]+)\s+(\S+)", source.read()))


def local_paths():
    """Strings that would identify this machine inside a binary."""
    found = set()
    for value in (ROOT, os.environ.get("HOME"), os.environ.get("USERPROFILE"),
                  os.environ.get("IDF_PATH"), os.environ.get("IDF_TOOLS_PATH")):
        if value and len(value) >= 6:
            value = os.path.normpath(value)
            found.add(value.replace("\\", "/").lower())
            found.add(value.replace("/", "\\").lower())
    return sorted(found)


WARNING = re.compile(r"^(?P<file>[A-Za-z]:[\\/][^:]*|[^:\s][^:]*):(?P<line>\d+):(?P<col>\d+): warning: (?P<text>.*)$")


def warnings(log_path, module_dir):
    if not log_path or not os.path.isfile(log_path):
        return None
    module_dir = os.path.normcase(os.path.normpath(module_dir))
    root = os.path.normcase(os.path.normpath(ROOT))
    seen = {"module": set(), "repo": set(), "external": set()}
    with open(log_path, encoding="utf-8", errors="replace") as source:
        for raw in source:
            line = re.sub(r"\x1b\[[0-9;]*m", "", raw.strip())
            match = WARNING.match(line)
            if not match:
                continue
            path = match.group("file")
            # ninja runs in the module's build/ and names the app's own
            # sources relative to it ("..\\main\\x.c").
            if not os.path.isabs(path):
                path = os.path.join(module_dir, "build", path)
            path = os.path.normcase(os.path.normpath(path))
            key = f"{match.group('file')}:{match.group('line')}: {match.group('text')}"
            if path.startswith(module_dir) and "managed_components" not in path:
                seen["module"].add(key)
            elif path.startswith(root) and "managed_components" not in path and "build" + os.sep not in path:
                seen["repo"].add(key)
            else:
                seen["external"].add(key)
    return {k: sorted(v) for k, v in seen.items()}


def count_s32c1i(disassembly):
    lines = [l for l in disassembly.splitlines() if re.match(r"^\s+[0-9a-f]+:\t", l)]
    count = 0
    for i, line in enumerate(lines):
        if re.search(r"\bwsr(?:\.scompare1\b|\s+a\d+,\s*scompare1\b)", line):
            if any(re.search(r"\bs32c1i\b", l) for l in lines[i + 1:i + 5]):
                count += 1
    return count


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--so", required=True)
    parser.add_argument("--kind", choices=sorted(KINDS), required=True)
    parser.add_argument("--firmware-build", default=os.path.join(ROOT, "build"))
    parser.add_argument("--log")
    parser.add_argument("--json")
    args = parser.parse_args()

    nm = find_nm()
    if not nm:
        sys.exit("Xtensa nm not found; activate the selected ESP-IDF environment or set IDF_TOOLS_PATH")
    objdump, readelf = tool(nm, "objdump"), tool(nm, "readelf")
    entry_abi, entry_init, header, constant = KINDS[args.kind]
    so = os.path.abspath(args.so)
    module_build = os.path.dirname(so)
    module_dir = os.path.dirname(module_build)

    with open(so, "rb") as binary:
        data = binary.read()
    report = {
        "module": os.path.basename(module_dir), "kind": args.kind, "so": so,
        "size": len(data), "sha256": hashlib.sha256(data).hexdigest(),
        "checks": {}, "problems": [],
    }

    def check(name, ok, detail):
        report["checks"][name] = {"ok": ok, "detail": detail}
        if not ok:
            report["problems"].append(f"{name}: {detail}")

    defined = set(run([nm, "-D", "--defined-only", so]).split())
    missing_entries = [e for e in (entry_abi, entry_init) if e not in defined]
    check("entry", not missing_entries,
          "exports " + ", ".join((entry_abi, entry_init)) if not missing_entries
          else "does not export " + ", ".join(missing_entries))

    want_abi = header_constant(header, constant)
    abi = None
    if entry_abi in defined:
        match = re.search(r"movi(?:\.n)?\s+a\d+,\s*(-?\d+)",
                          run([objdump, "-d", f"--disassemble={entry_abi}", so]))
        abi = int(match.group(1)) if match else None
    report["abi"], report["abi_expected"] = abi, want_abi
    check("abi", abi is not None and abi == want_abi, f"module {abi}, firmware {want_abi}")

    undefined = sorted({line.split()[-1] for line in run([nm, "-D", "-u", so]).splitlines()
                        if line.strip()})
    table = exported_table()
    missing = [s for s in undefined if s not in table and s not in LOADER_BUILTIN]
    report["symbols_required"] = len(undefined)
    report["symbols_missing"] = missing
    check("symbols", not missing,
          f"{len(undefined)} required, all resolvable" if not missing
          else f"{len(missing)} outside the firmware table: {' '.join(missing)}")

    relocs = {}
    for line in run([readelf, "-rW", so]).splitlines():
        match = re.search(r"\b(R_XTENSA_[A-Z0-9_]+)\b", line)
        if match:
            relocs[match.group(1)] = relocs.get(match.group(1), 0) + 1
    supported = supported_relocations()
    unsupported = sorted(set(relocs) - supported)
    report["relocations"] = relocs
    check("relocs", not unsupported,
          ", ".join(f"{k} {v}" for k, v in sorted(relocs.items())) if not unsupported
          else "not handled by the loader: " + ", ".join(unsupported))

    lowered = data.lower()
    leaks = [p for p in local_paths() if p.encode("utf-8", "ignore") in lowered]
    check("paths", not leaks, "no local paths" if not leaks else "embedded: " + ", ".join(leaks))

    module_libc = libc_options(module_build)
    firmware_libc = libc_options(os.path.abspath(args.firmware_build))
    if module_libc is None or firmware_libc is None:
        check("libc", False, "generated sdkconfig.h not found "
              f"({'module' if module_libc is None else 'firmware'})")
    else:
        selected = lambda opts: sorted(k for k in opts if k in ("CONFIG_LIBC_NEWLIB", "CONFIG_LIBC_PICOLIBC"))
        same = module_libc == firmware_libc
        check("libc", same, f"{selected(module_libc)} matches the firmware" if same
              else f"module {selected(module_libc)} / firmware {selected(firmware_libc)}, "
                   f"differing: {sorted(set(module_libc.items()) ^ set(firmware_libc.items()))}")

    firmware_compat_json = os.path.join(os.path.abspath(args.firmware_build), "aos_compat.json")
    status, module_id = compat_id.module_identifier(so)
    report["compat"] = {"status": status, "module": module_id, "firmware": None}
    if not os.path.isfile(firmware_compat_json):
        check("compat", False, f"{firmware_compat_json} not found: build the firmware first")
    else:
        firmware_manifest = json.load(open(firmware_compat_json, encoding="utf-8"))
        report["compat"]["firmware"] = firmware_manifest["id"]
        if status == "missing":
            check("compat", False, "no .pocketos.compat section: an unverified legacy build")
        elif status == "malformed":
            check("compat", False, f"unreadable identifier ({module_id})")
        elif module_id != firmware_manifest["id"]:
            detail = f"module {module_id}, firmware {firmware_manifest['id']}"
            module_manifest_path = os.path.join(module_build, "aos_compat.json")
            if os.path.isfile(module_manifest_path):
                diff = compat_id.differences(json.load(open(module_manifest_path, encoding="utf-8")),
                                             firmware_manifest)
                report["compat"]["differences"] = [{"input": k, "module": a, "firmware": b}
                                                   for k, a, b in diff]
                if diff:
                    detail += "; differing: " + ", ".join(k for k, _a, _b in diff[:12])
                else:
                    detail += ("; its build/aos_compat.json matches the firmware's inputs, "
                               "so the identifier in the .so was altered after the build")
            check("compat", False, detail)
        else:
            check("compat", True, module_id)

    # The full import list, for ABI review (informational).
    report["symbols"] = undefined
    # The loader puts a module's .data/.bss in PSRAM, where the firmware itself
    # never uses S32C1I (CONFIG_STDATOMIC_S32C1I_SPIRAM_WORKAROUND); modules are
    # compiled -mdisable-hardware-atomics, so there must be none. A real S32C1I
    # sequence writes SCOMPARE1 and issues S32C1I a few instructions later.
    # objdump also decodes the literal pools in .text, and their bytes produce
    # a stray "s32c1i" or "wsr.scompare1" now and then, so only the pair is
    # counted.
    report["hw_atomics_s32c1i"] = count_s32c1i(run([objdump, "-d", so]))
    check("atomics", report["hw_atomics_s32c1i"] == 0,
          "no S32C1I sequences" if report["hw_atomics_s32c1i"] == 0
          else f"{report['hw_atomics_s32c1i']} S32C1I sequences: rebuild with -mdisable-hardware-atomics")

    report["warnings"] = warnings(args.log, module_dir)
    report["ok"] = not report["problems"]

    if args.json:
        with open(args.json, "w", encoding="utf-8") as out:
            json.dump(report, out, indent=1)
    if report["ok"]:
        w = report["warnings"]
        print(f"  ok  {os.path.basename(so)}  {len(data)} B  ABI {abi}  {len(undefined)} symbols  "
              f"relocs {'/'.join(sorted(r.replace('R_XTENSA_', '') for r in relocs))}"
              + (f"  warnings {len(w['module'])}+{len(w['repo'])}" if w else "")
              + f"  {module_id}")
    else:
        for problem in report["problems"]:
            print(f"  FAIL: {problem}")
    return 0 if report["ok"] else 1


if __name__ == "__main__":
    sys.exit(main())
