"""Tests for tools/check_flash.py on synthetic images and build folders."""

import hashlib
import json
import os
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import check_flash as cf  # noqa: E402


def write(path, data, mode="wb"):
    with open(path, mode) as f:
        f.write(data)


def image(chip_id=9, project=b"pocketos", board=cf.BOARD_NAME, app=True, mode=2, size=0x40, freq=0xF,
          build=None):
    hdr = bytearray(24)
    hdr[0] = 0xE9
    hdr[1] = 1
    hdr[2] = mode
    hdr[3] = size | freq
    struct.pack_into("<H", hdr, 12, chip_id)
    seg = struct.pack("<II", 0x3C000020, 256)
    desc = bytearray(256)
    if app:
        struct.pack_into("<I", desc, 0, cf.APP_DESC_MAGIC)
        desc[16:16 + 8] = b"abc12345"
        desc[48:48 + len(project)] = project
        desc[112:118] = b"v6.1.1"
    tail = cf.BUILD_MARKER + build + b"\0" if build is not None else b""
    return bytes(hdr) + seg + bytes(desc) + b"\0" * 64 + board + b"\0" * 32 + tail


def partition(ptype, subtype, offset, size, label):
    lab = label.encode().ljust(16, b"\0")
    return b"\xaa\x50" + struct.pack("<BBII", ptype, subtype, offset, size) + lab + b"\0" * 4


def table(app_offset=0x20000):
    rows = [partition(1, 0x02, 0x9000, 0x6000, "nvs"),
            partition(1, 0x00, 0xF000, 0x2000, "otadata"),
            partition(1, 0x01, 0x11000, 0x1000, "phy_init"),
            partition(0, 0x10, app_offset, 0x500000, "ota_0")]
    body = b"".join(rows)
    return body + b"\xeb\xeb" + b"\xff" * 14 + hashlib.md5(body).digest() + b"\xff" * (3072 - len(body) - 32)


class BuildFolder:
    def __init__(self, tmp, app=None, boot=None, ptab=None, app_offset=0x20000, ota_offset=0xF000,
                 cfg=None, mode="dio"):
        self.dir = tmp
        os.makedirs(os.path.join(tmp, "bootloader"))
        os.makedirs(os.path.join(tmp, "partition_table"))
        os.makedirs(os.path.join(tmp, "config"))
        write(os.path.join(tmp, "bootloader", "bootloader.bin"), boot or image(app=False))
        write(os.path.join(tmp, "partition_table", "partition-table.bin"), ptab or table())
        write(os.path.join(tmp, "ota_data_initial.bin"), b"\xff" * 0x2000)
        write(os.path.join(tmp, "pocketos.bin"), app or image())
        files = {"0x0": "bootloader/bootloader.bin", "0x8000": "partition_table/partition-table.bin",
                 hex(ota_offset): "ota_data_initial.bin", hex(app_offset): "pocketos.bin"}
        args = {
            "flash_settings": {"flash_mode": mode, "flash_size": "16MB", "flash_freq": "80m"},
            "flash_files": files,
            "bootloader": {"offset": "0x0", "file": "bootloader/bootloader.bin", "encrypted": "false"},
            "partition-table": {"offset": "0x8000", "file": "partition_table/partition-table.bin",
                                "encrypted": "false"},
            "otadata": {"offset": hex(ota_offset), "file": "ota_data_initial.bin", "encrypted": "false"},
            "app": {"offset": hex(app_offset), "file": "pocketos.bin", "encrypted": "false"},
            "extra_esptool_args": {"chip": "esp32s3"},
        }
        write(os.path.join(tmp, "flasher_args.json"), json.dumps(args), "w")
        conf = {"SECURE_BOOT": False, "SECURE_FLASH_ENC_ENABLED": False, "EFUSE_VIRTUAL": False,
                "ESPTOOLPY_FLASHMODE_QIO": True}
        conf.update(cfg or {})
        write(os.path.join(tmp, "config", "sdkconfig.json"), json.dumps(conf), "w")


class ImageTests(unittest.TestCase):
    def check(self, data, project="pocketos"):
        with tempfile.TemporaryDirectory() as t:
            p = os.path.join(t, "x.bin")
            write(p, data)
            return cf.check_app_image(p, project)

    def test_good_image(self):
        d = self.check(image())
        self.assertEqual(d["project"], "pocketos")
        self.assertEqual(d["idf"], "v6.1.1")

    def test_build_id_read(self):
        self.assertEqual(self.check(image(build=b"f20c5760"))["build"], "f20c5760")
        self.assertEqual(self.check(image(build=b"f20c5760-dirty"))["build"], "f20c5760-dirty")

    def test_no_build_id(self):
        self.assertIsNone(self.check(image())["build"])

    def test_version_convention(self):
        for good in ("1.0.0-beta.1", "1.0.0-beta.2", "1.0.0-rc.1", "1.0.0", "1.2.10", "2.0.0-rc.12",
                     "1.0.0-beta.1.1", "1.0.0-beta.1.0", "1.0.0-beta.2.13"):
            self.assertTrue(cf.version_follows_convention(good), good)
        for bad in ("5a42dde7", "v1.0.0", "1.0", "1.0.0-beta", "1.0.0-beta.0", "1.0.0-alpha.1",
                    "01.0.0", "1.0.0-beta.2-dirty", "1.0.0 ", "1.0.0-beta.1.01",
                    "1.0.0-beta.1.1.1", "1.0.0-rc.1.1", "1.0.0-beta.0.1"):
            self.assertFalse(cf.version_follows_convention(bad), bad)

    def test_amoledos_refused(self):
        with self.assertRaisesRegex(cf.CheckError, "AmoledOS"):
            self.check(image(project=b"amoledos"))

    def test_wrong_project_refused(self):
        with self.assertRaises(cf.CheckError):
            self.check(image(project=b"pocketos_bringup"))

    def test_other_chip_refused(self):
        with self.assertRaisesRegex(cf.CheckError, "chip id"):
            self.check(image(chip_id=0))

    def test_missing_board_refused(self):
        with self.assertRaisesRegex(cf.CheckError, "board name"):
            self.check(image(board=b"Waveshare ESP32-S3-Touch-AMOLED-1.8"))

    def test_not_an_app_refused(self):
        with self.assertRaisesRegex(cf.CheckError, "descriptor"):
            self.check(image(app=False))
        with self.assertRaisesRegex(cf.CheckError, "magic"):
            self.check(b"\0" * 512)


class BuildTests(unittest.TestCase):
    def run_build(self, **kw):
        with tempfile.TemporaryDirectory() as t:
            BuildFolder(t, **kw)
            return cf.check_build(t, "pocketos")

    def test_good_build(self):
        r = self.run_build()
        self.assertEqual([f["offset"] for f in r["files"]], [0x0, 0x8000, 0xF000, 0x20000])
        self.assertTrue(r["qio"])

    def test_app_not_at_ota0(self):
        with self.assertRaisesRegex(cf.CheckError, "bootloader looks first"):
            self.run_build(app_offset=0x30000)

    def test_otadata_mismatch(self):
        with self.assertRaisesRegex(cf.CheckError, "otadata"):
            self.run_build(ota_offset=0x10000)

    def test_bootloader_into_partition_table(self):
        with self.assertRaisesRegex(cf.CheckError, "partition table|overlaps"):
            self.run_build(boot=image(app=False) + b"\0" * 0x9000)

    def test_header_disagrees_with_arguments(self):
        with self.assertRaisesRegex(cf.CheckError, "disagrees"):
            self.run_build(mode="qio")

    def test_security_options_refused(self):
        for key in ("SECURE_BOOT", "SECURE_FLASH_ENC_ENABLED", "EFUSE_VIRTUAL"):
            with self.assertRaisesRegex(cf.CheckError, key):
                self.run_build(cfg={key: True})

    def test_app_too_big(self):
        big = image() + b"\0" * 0x500000
        with self.assertRaisesRegex(cf.CheckError, "does not fit|past"):
            self.run_build(app=big)


if __name__ == "__main__":
    unittest.main()
