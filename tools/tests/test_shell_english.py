"""Every translatable string in PocketOS's own shell code has English.

PocketOS is English only (Beta 1.1), but its source strings are the Spanish
keys of the inherited catalogue. A key without an entry in the firmware's
catalogue (components/aos_ui/aos_lang_embedded.c) would show in Spanish on
the device. This checks the files PocketOS wrote: the shell modules, the
Minimal lock screen and the Settings pages it added.
"""

import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
UI = ROOT / "components" / "aos_ui"
CATALOGUE = UI / "aos_lang_embedded.c"

SHELL_FILES = [
    UI / "aos_shell_categories.c",
    UI / "aos_shell_power.c",
    UI / "aos_shell_personal.c",
    UI / "aos_face_minimal.c",
]
SETTINGS = ROOT / "components" / "aos_apps" / "aos_app_settings.c"
# The Settings sections PocketOS added: from this marker to the next function
# that is not part of them.
SETTINGS_SECTION = ("Personalization (PocketOS, docs/PERSONALIZATION.md)",
                    "static void raise_wake_cb")

STRING = r'"(?:[^"\\]|\\.)*"'
CALL = re.compile(r'\bN?_\(\s*((?:' + STRING + r'\s*)+)\)')


def c_unescape(lit):
    """The value of one or more adjacent C string literals."""
    parts = re.findall(STRING, lit)
    out = []
    for p in parts:
        s = p[1:-1]
        s = (s.replace('\\"', '"').replace("\\n", "\n").replace("\\t", "\t")
              .replace("\\\\", "\\"))
        out.append(s)
    return "".join(out)


def strip_comments(src):
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    return re.sub(r"//[^\n]*", "", src)


def keys_in(src):
    return {c_unescape(m.group(1)) for m in CALL.finditer(strip_comments(src))}


def catalogue_keys():
    text = CATALOGUE.read_text(encoding="utf-8")
    keys = set()
    for m in re.finditer(r'^\s*"((?:[^"\\]|\\.)*)\\t', text, flags=re.M):
        keys.add(c_unescape('"' + m.group(1) + '"'))
    return keys


class ShellEnglishTest(unittest.TestCase):
    def setUp(self):
        self.cat = catalogue_keys()
        self.assertGreater(len(self.cat), 1000, "catalogue not parsed")

    def check(self, name, src):
        missing = sorted(k for k in keys_in(src) if k not in self.cat)
        self.assertEqual(missing, [], f"{name}: no English for these keys")

    def test_shell_files(self):
        for f in SHELL_FILES:
            with self.subTest(file=f.name):
                self.check(f.name, f.read_text(encoding="utf-8"))

    def test_settings_personalization(self):
        src = SETTINGS.read_text(encoding="utf-8")
        start, end = SETTINGS_SECTION
        a = src.index(start)
        b = src.index(end, a)
        self.check("Settings > Personalization", src[a:b])


if __name__ == "__main__":
    unittest.main()
