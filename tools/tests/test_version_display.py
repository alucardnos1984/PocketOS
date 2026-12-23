#!/usr/bin/env python3
"""
The firmware's display name for a version (aos_version_display_from() in
components/aos_version/include/aos_version.h, docs/VERSIONING.md).

The function is C. This test compiles a tiny driver around the real header
with the host C compiler and checks its output; without a host compiler
(Windows with only the ESP-IDF toolchain) it is skipped, not faked:

    python3 tools/tests/test_version_display.py     (Linux, WSL, macOS)
"""
import os
import shutil
import subprocess
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
INCLUDE = os.path.join(ROOT, "components", "aos_version", "include")

CASES = [
    ("1.0.0-beta.1.1", "Beta 1.1"),
    ("1.0.0-beta.1.0", "Beta 1.0"),
    ("1.0.0-beta.2.13", "Beta 2.13"),
    ("1.0.0-beta.3", "Beta 3"),          # history: Beta 1 to 3
    ("1.0.0-beta.1", "Beta 1"),
    ("1.0.0-rc.2", "1.0.0 RC 2"),
    ("1.0.0", "1.0.0"),
    ("1.2.10", "1.2.10"),
    ("5a42dde7", "5a42dde7"),            # before version.txt: shown as it is
    ("", ""),
]

DRIVER = r"""
#include <stdio.h>
#include "aos_version.h"
int main(int argc, char **argv)
{
    char out[40];
    for (int i = 1; i < argc; i++) {
        aos_version_display_from(argv[i], out, sizeof(out));
        printf("%s\n", out);
    }
    /* NULL input and a tiny buffer must not crash or overflow */
    aos_version_display_from(NULL, out, sizeof(out));
    printf("[%s]\n", out);
    char tiny[5];
    aos_version_display_from("1.0.0-beta.1.1", tiny, sizeof(tiny));
    printf("[%s]\n", tiny);
    return 0;
}
"""


def host_compiler():
    for name in ("cc", "gcc", "clang"):
        path = shutil.which(name)
        if path:
            return path
    return None


@unittest.skipIf(host_compiler() is None, "no host C compiler")
class VersionDisplay(unittest.TestCase):
    def test_display_names(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, "driver.c")
            exe = os.path.join(tmp, "driver")
            with open(src, "w") as f:
                f.write(DRIVER)
            subprocess.run([host_compiler(), "-std=c11", "-Wall", "-Werror",
                            "-I", INCLUDE, "-o", exe, src], check=True)
            out = subprocess.run([exe] + [c[0] for c in CASES], check=True,
                                 capture_output=True, text=True).stdout.split("\n")
        for (version, expected), got in zip(CASES, out):
            self.assertEqual(got, expected, version)
        self.assertEqual(out[len(CASES)], "[]")
        self.assertEqual(out[len(CASES) + 1], "[Beta]")


if __name__ == "__main__":
    unittest.main()
