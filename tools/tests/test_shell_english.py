"""Every translatable string in PocketOS's own shell code has English.

PocketOS is English only (Beta 1.1), but its source strings are the Spanish
keys of the inherited catalogue. A key without an entry in the firmware's
catalogue (components/aos_ui/aos_lang_embedded.c) would show in Spanish on
the device. This checks the files PocketOS wrote: the shell modules, the
Minimal lock screen and the Settings pages it added.

Strings PocketOS added since Beta 1.1 are written in English in the source
and need no entry (the key is what shows); a key with no entry passes only if
it does not look Spanish. A later language (Greek) translates them by key.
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
    UI / "aos_launcher.c",
    UI / "aos_shell_favorites.c",
    ROOT / "components" / "aos_apps" / "aos_app_files.c",
    ROOT / "components" / "aos_ui" / "aos_shell_packages.c",
    ROOT / "components" / "aos_ui" / "aos_shell_packages_ui.c",
]
SETTINGS = ROOT / "components" / "aos_apps" / "aos_app_settings.c"
# The Settings sections PocketOS added or rewrote: from a marker to the next
# function that is not part of them.
SETTINGS_SECTIONS = {
    "Settings > Personalization": ("Personalization (PocketOS, docs/PERSONALIZATION.md)",
                                   "static void raise_wake_cb"),
    "Settings > System Monitor": ("/* ---- Diagnostics ----",
                                  "Opening and closing a category page"),
    "Settings > Home screen": ("/* ---- Home screen (PocketOS",
                               "static void build_time"),
}

# What gives a key away as Spanish: its letters, or its little words.
SPANISH = re.compile(
    r"[áéíóúñü¿¡]|\b(el|la|los|las|del|que|una|para|con|sin|por|hay|aqu[ií]|"
    r"todav[ií]a|reloj|tarjeta|pantalla|ajustes|abrir|guardar|cancelar|borrar)\b",
    re.I)


def looks_english(key):
    return not SPANISH.search(key)

STRING = r'"(?:[^"\\]|\\.)*"'
CALL = re.compile(r'\bN?_\(\s*((?:' + STRING + r'\s*)+)\)')


ESCAPES = {"n": "\n", "t": "\t", "\\": "\\", '"': '"', "'": "'", "r": "\r"}


def unescape(s):
    """C's (and the catalogue loader's, aos_i18n.c) backslash escapes."""
    out, i = [], 0
    while i < len(s):
        if s[i] == "\\" and i + 1 < len(s) and s[i + 1] in ESCAPES:
            out.append(ESCAPES[s[i + 1]])
            i += 2
        else:
            out.append(s[i])
            i += 1
    return "".join(out)


def c_unescape(lit):
    """The value of one or more adjacent C string literals."""
    return "".join(unescape(p[1:-1]) for p in re.findall(STRING, lit))


def strip_comments(src):
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    return re.sub(r"//[^\n]*", "", src)


def keys_in(src):
    return {c_unescape(m.group(1)) for m in CALL.finditer(strip_comments(src))}


def catalogue_keys():
    """The keys of the firmware's own catalogue: the _sistema block, the only
    one embedded since Beta 1.1 (D-8). The card modules' catalogues travel
    with them, in <module>/lang/en/."""
    text = CATALOGUE.read_text(encoding="utf-8")
    start = text.index("blob_en__sistema_lang[] =")
    # Since Beta 1.1 (D-8) the system block is the only one: the table of
    # files follows it.
    end = text.index("static const aos_lang_file_t", start + 1)
    text = text[start:end]
    keys = set()
    for m in re.finditer(r'^\s*"((?:[^"\\]|\\.)*)\\t', text, flags=re.M):
        # C unescapes the literal, then the loader unescapes the entry
        keys.add(unescape(c_unescape('"' + m.group(1) + '"')))
    return keys


class ShellEnglishTest(unittest.TestCase):
    def test_detector(self):
        self.assertFalse(looks_english("Todavía no hay apps aquí"))
        self.assertFalse(looks_english("Abrir en el portal"))
        self.assertTrue(looks_english("Added to favourites"))
        self.assertTrue(looks_english("Show recent apps"))

    def setUp(self):
        self.cat = catalogue_keys()
        self.assertGreater(len(self.cat), 500, "catalogue not parsed")

    def check(self, name, src):
        missing = sorted(k for k in keys_in(src)
                         if k not in self.cat and not looks_english(k))
        self.assertEqual(missing, [], f"{name}: no English for these keys")

    def test_shell_files(self):
        for f in SHELL_FILES:
            with self.subTest(file=f.name):
                self.check(f.name, f.read_text(encoding="utf-8"))

    def test_settings_sections(self):
        src = SETTINGS.read_text(encoding="utf-8")
        for name, (start, end) in SETTINGS_SECTIONS.items():
            with self.subTest(section=name):
                a = src.index(start)
                b = src.index(end, a)
                self.check(name, src[a:b])


if __name__ == "__main__":
    unittest.main()
