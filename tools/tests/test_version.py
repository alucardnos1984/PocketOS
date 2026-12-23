#!/usr/bin/env python3
"""
The firmware version's single source (docs/VERSIONING.md). Host only:

    python tools/tests/test_version.py

version.txt at the repository's root is the version, and nothing may shadow
it: not PROJECT_VER in CMake, not the version-from-Kconfig option. The module
compatibility identifier must not depend on it.
"""
import os
import re
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.dirname(HERE))
import check_flash  # noqa: E402


def read(*parts):
    with open(os.path.join(ROOT, *parts), encoding="utf-8") as f:
        return f.read()


def code_lines(text, comment="#"):
    return [line.split(comment, 1)[0] for line in text.splitlines()]


class VersionSource(unittest.TestCase):
    def test_version_txt_is_one_conventional_line(self):
        lines = [l for l in read("version.txt").splitlines() if l.strip()]
        self.assertEqual(len(lines), 1)
        self.assertEqual(lines[0], lines[0].strip())
        self.assertTrue(check_flash.version_follows_convention(lines[0]), lines[0])
        # ESP-IDF's app descriptor holds 31 characters and a terminator.
        self.assertLessEqual(len(lines[0]), 31)

    def test_nothing_shadows_version_txt(self):
        for name in ("CMakeLists.txt", os.path.join("main", "CMakeLists.txt")):
            for line in code_lines(read(name)):
                self.assertNotRegex(line, r"\bPROJECT_VER\b", name)
                self.assertNotRegex(line, r"project\s*\([^)]*\bVERSION\b", name)
        for line in code_lines(read("sdkconfig.defaults")):
            self.assertNotRegex(line, r"^CONFIG_APP_PROJECT_VER_FROM_CONFIG=y")

    def test_compat_id_ignores_the_version(self):
        source = read("tools", "compat_id.py")
        self.assertNotIn("version.txt", source)
        self.assertNotIn("aos_version", source)
        self.assertIsNone(re.search(r"\bPROJECT_VER\b", source))

    def test_version_component_is_not_exported(self):
        source = read("tools", "gen_symbols.py")
        libs = re.search(r"DEFAULT_LIBS = \[(.*?)\]", source, re.S).group(1)
        self.assertNotIn("aos_version", libs)
        self.assertNotIn("aos_bootlogo", libs)


if __name__ == "__main__":
    unittest.main()
