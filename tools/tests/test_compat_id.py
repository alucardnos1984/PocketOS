#!/usr/bin/env python3
"""
Tests for tools/compat_id.py (docs/MODULE-ABI.md, "Build compatibility
identifier"). Host only, no toolchain needed:

    python tools/tests/test_compat_id.py

Positive: the same inputs give the same identifier, wherever the files are.
Negative: every input that is part of the contract changes it, and the module
reader refuses a missing, malformed or duplicated identifier.
"""
import copy
import os
import shutil
import struct
import sys
import tempfile
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import compat_id  # noqa: E402

SDKCONFIG = """\
CONFIG_IDF_TARGET="esp32s3"
CONFIG_LIBC_NEWLIB=y
# CONFIG_LIBC_PICOLIBC is not set
CONFIG_LV_COLOR_DEPTH_16=y
CONFIG_LV_MEM_SIZE_KILOBYTES=64
# CONFIG_LV_USE_LOG is not set
CONFIG_UNRELATED=7
"""
LV_VERSION_H = """\
#define LVGL_VERSION_MAJOR 9
#define LVGL_VERSION_MINOR 5
#define LVGL_VERSION_PATCH 0
#define LVGL_VERSION_INFO ""
"""
SYMBOLS_C = """\
const struct esp_elfsym aos_symbol_table[] = {
    ESP_ELFSYM_EXPORT(lv_obj_create),
    ESP_ELFSYM_EXPORT(aos_hal_uptime_ms),
    ESP_ELFSYM_EXPORT(__atomic_fetch_add_4),
    ESP_ELFSYM_END,
};
"""
HAL_H = """\
#define AOS_SCREEN_W        240
#define AOS_SCREEN_H        536
#define AOS_SCREEN_RADIUS   0       /* rounded corners: to be measured */
#define AOS_TOUCH_Y_MAX     (AOS_SCREEN_H - 16)     /* comfortable window, bottom */
#define AOS_TOUCH_Y_MIN     16
#define AOS_TOUCH_LAND_TOP     0
#define AOS_TOUCH_LAND_BOTTOM  (AOS_SCREEN_H - 1)
#define AOS_TOUCH_LAND_LEFT    0
#define AOS_TOUCH_LAND_RIGHT   (AOS_SCREEN_W - 1)
"""
COMPILER = {"version": "15.2.0", "machine": "xtensa-esp-elf", "build": "crosstool-NG esp-15.2.0_20251204"}


class Tree:
    """sdkconfig, lv_version.h and a symbol table in a directory of their own."""

    def __init__(self, root, sdkconfig=SDKCONFIG, lv=LV_VERSION_H, symbols=SYMBOLS_C, hal=HAL_H):
        self.root = root
        os.makedirs(os.path.join(root, "lvgl"), exist_ok=True)
        self.sdkconfig = os.path.join(root, "sdkconfig")
        self.lvgl = os.path.join(root, "lvgl")
        self.symbols = os.path.join(root, "aos_symbols.c")
        self.hal_h = os.path.join(root, "aos_hal.h")
        for path, text in ((self.sdkconfig, sdkconfig), (os.path.join(self.lvgl, "lv_version.h"), lv),
                           (self.symbols, symbols), (self.hal_h, hal)):
            with open(path, "w", encoding="utf-8", newline="\n") as out:
                out.write(text)

    def args(self, **over):
        a = mock.Mock()
        a.cc = over.get("cc", "/opt/tools/xtensa-esp32s3-elf-gcc")
        a.idf_version = over.get("idf_version", "6.1.1")
        a.target = over.get("target", "esp32s3")
        a.arch = over.get("arch", "xtensa")
        a.sdkconfig = self.sdkconfig
        a.lvgl_dir = self.lvgl
        a.codegen_flags = over.get("codegen_flags",
                                   "-fPIC -Os -ffunction-sections -fdata-sections -mdisable-hardware-atomics")
        a.loader_revision = over.get("loader_revision", 1)
        a.symbols = self.symbols
        a.hal_h = self.hal_h
        return a


def ident(tree, compiler=COMPILER, **over):
    with mock.patch.object(compat_id, "compiler_info", return_value=dict(compiler)):
        return compat_id.identifier(compat_id.build_inputs(tree.args(**over)))


class Identifier(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.tree = Tree(os.path.join(self.tmp, "a"))
        self.base = ident(self.tree)

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def test_format(self):
        self.assertRegex(self.base, r"^PCOMPAT1-[0-9a-f]{32}$")
        self.assertLess(len(self.base) + 1, compat_id.MAX_LEN)

    def test_deterministic(self):
        self.assertEqual(self.base, ident(self.tree))

    def test_independent_of_paths(self):
        other = Tree(os.path.join(self.tmp, "somewhere", "else", "entirely"))
        self.assertEqual(self.base, ident(other, cc=r"C:\Espressif\tools\bin\xtensa-esp32s3-elf-gcc.exe"))

    def test_independent_of_unrelated_config_and_line_endings(self):
        other = Tree(os.path.join(self.tmp, "b"),
                     sdkconfig=SDKCONFIG.replace("CONFIG_UNRELATED=7", "CONFIG_UNRELATED=8").replace("\n", "\r\n"))
        self.assertEqual(self.base, ident(other))

    def test_symbol_order_does_not_matter(self):
        lines = SYMBOLS_C.splitlines()
        shuffled = "\n".join([lines[0], lines[3], lines[1], lines[2]] + lines[4:]) + "\n"
        self.assertEqual(self.base, ident(Tree(os.path.join(self.tmp, "c"), symbols=shuffled)))

    def changed(self, name, **kw):
        tree_kw = {k: kw.pop(k) for k in ("sdkconfig", "lv", "symbols", "hal") if k in kw}
        tree = Tree(os.path.join(self.tmp, name), **tree_kw) if tree_kw else self.tree
        got = ident(tree, **kw)
        self.assertNotEqual(self.base, got, f"{name} did not change the identifier")

    def test_each_input_changes_it(self):
        self.changed("idf", idf_version="6.1.2")
        self.changed("target", target="esp32p4")
        self.changed("arch", arch="riscv")
        self.changed("gcc", compiler=dict(COMPILER, version="14.4.0"))
        self.changed("crosstool", compiler=dict(COMPILER, build="crosstool-NG esp-15.2.0_20260101"))
        self.changed("libc", sdkconfig=SDKCONFIG.replace("CONFIG_LIBC_NEWLIB=y", "CONFIG_LIBC_NEWLIB=n"))
        self.changed("lvconf", sdkconfig=SDKCONFIG.replace("KILOBYTES=64", "KILOBYTES=48"))
        self.changed("lvset", sdkconfig=SDKCONFIG.replace("# CONFIG_LV_USE_LOG is not set", "CONFIG_LV_USE_LOG=y"))
        self.changed("lvver", lv=LV_VERSION_H.replace("MINOR 5", "MINOR 4"))
        self.changed("symadd", symbols=SYMBOLS_C.replace("    ESP_ELFSYM_END",
                                                         "    ESP_ELFSYM_EXPORT(new_fn),\n    ESP_ELFSYM_END"))
        self.changed("symdel", symbols=SYMBOLS_C.replace("    ESP_ELFSYM_EXPORT(__atomic_fetch_add_4),\n", ""))
        self.changed("flags", codegen_flags="-fPIC -Os -ffunction-sections -fdata-sections")
        self.changed("loader", loader_revision=2)
        # the screen geometry modules compile in (schema 2, Phase 4.2b)
        self.changed("screen_w", hal=HAL_H.replace("AOS_SCREEN_W        240", "AOS_SCREEN_W        368"))
        self.changed("screen_h", hal=HAL_H.replace("AOS_SCREEN_H        536", "AOS_SCREEN_H        448"))
        self.changed("radius", hal=HAL_H.replace("RADIUS   0 ", "RADIUS   38 "))
        self.changed("touch", hal=HAL_H.replace("(AOS_SCREEN_H - 16)", "390"))

    def test_display_comments_and_spacing_do_not_matter(self):
        other = HAL_H.replace("/* rounded corners: to be measured */", "/* measured */") \
                     .replace("(AOS_SCREEN_W - 1)", "( AOS_SCREEN_W-1 )")
        self.assertEqual(self.base, ident(Tree(os.path.join(self.tmp, "d"), hal=other)))

    def test_display_macro_missing_is_an_error(self):
        broken = HAL_H.replace("#define AOS_SCREEN_RADIUS", "#define AOS_SCREEN_ROUND")
        with self.assertRaises(SystemExit):
            ident(Tree(os.path.join(self.tmp, "e"), hal=broken))

    def test_loader_and_abi_inputs(self):
        inputs = None
        with mock.patch.object(compat_id, "compiler_info", return_value=dict(COMPILER)):
            inputs = compat_id.build_inputs(self.tree.args())
        # read from the real repository files
        self.assertEqual(inputs["loader"]["relocations"],
                         ["R_XTENSA_GLOB_DAT", "R_XTENSA_JMP_SLOT", "R_XTENSA_RELATIVE", "R_XTENSA_RTLD"])
        self.assertEqual(inputs["abi"], {"app": 3, "app_min": 2, "face": 1})
        for key in ("loader", "abi"):
            other = copy.deepcopy(inputs)
            if key == "loader":
                other["loader"]["relocations"].append("R_XTENSA_32")
            else:
                other["abi"]["app"] += 1
            self.assertNotEqual(compat_id.identifier(inputs), compat_id.identifier(other))

    def test_diff_names_the_input(self):
        with mock.patch.object(compat_id, "compiler_info", return_value=dict(COMPILER)):
            a = compat_id.build_inputs(self.tree.args())
            b = compat_id.build_inputs(self.tree.args(idf_version="6.1.2"))
        self.assertEqual([d[0] for d in compat_id.differences({"inputs": a}, {"inputs": b})], ["idf"])


def elf(sections, machine=94):
    """A minimal ELF32 LE with the given (name, bytes) sections."""
    names = b"\0"
    offsets = []
    for name, _data in sections + [(".shstrtab", b"")]:
        offsets.append(len(names))
        names += name.encode() + b"\0"
    body = b""
    headers = [struct.pack("<10I", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)]
    cursor = 52
    for (name, data), name_off in zip(sections, offsets):
        headers.append(struct.pack("<10I", name_off, 1, 0, 0, cursor + len(body), len(data), 0, 0, 1, 0))
        body += data
    headers.append(struct.pack("<10I", offsets[-1], 3, 0, 0, cursor + len(body), len(names), 0, 0, 1, 0))
    body += names
    shoff = cursor + len(body)
    shnum = len(headers)
    ehdr = (b"\x7fELF\x01\x01\x01" + b"\0" * 9 +
            struct.pack("<HHIIIIIHHHHHH", 3, machine, 1, 0, 0, shoff, 0, 52, 0, 0, 40, shnum, shnum - 1))
    return ehdr + body + b"".join(headers)


class Reader(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def status(self, data):
        path = os.path.join(self.tmp, "m.so")
        with open(path, "wb") as out:
            out.write(data)
        return compat_id.module_identifier(path)

    def test_ok(self):
        good = "PCOMPAT1-" + "0123456789abcdef" * 2
        self.assertEqual(self.status(elf([(".text", b"\0" * 8), (compat_id.SECTION, good.encode() + b"\0")])),
                         ("ok", good))

    def test_missing_is_unverified(self):
        self.assertEqual(self.status(elf([(".text", b"\0" * 8)]))[0], "missing")

    def test_malformed(self):
        for data in (b"\0" * 40,                                                     # not an ELF
                     elf([(compat_id.SECTION, b"PCOMPAT1-abc")]),                    # no NUL
                     elf([(compat_id.SECTION, b"PCOMPAT1\0abc\0")]),                 # early NUL
                     elf([(compat_id.SECTION, b"\0")]),                              # empty
                     elf([(compat_id.SECTION, b"P" * 80 + b"\0")]),                  # too long
                     elf([(compat_id.SECTION, b"PCOMPAT1 x\0")]),                    # not printable
                     elf([(compat_id.SECTION, b"A\0"), (compat_id.SECTION, b"B\0")]),  # two of them
                     elf([(compat_id.SECTION, b"PCOMPAT1-x\0")])[:-30]):             # truncated
            self.assertEqual(self.status(data)[0], "malformed", data[:20])


if __name__ == "__main__":
    unittest.main(verbosity=2)
