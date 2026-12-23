"""The launcher's category table against the apps that exist.

components/aos_ui/aos_shell_categories.c sorts apps by id. An app the table
does not know lands in Tools, which is safe but easy to miss: these tests
make every loadable app in apps/ and every built-in app appear in the table,
once, with a category the firmware knows.
"""
import glob
import os
import re
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TABLE_C = os.path.join(REPO, "components", "aos_ui", "aos_shell_categories.c")

ID_RE = re.compile(r'\.id\s*=\s*"([^"]+)"')
ROW_RE = re.compile(r'\{\s*"([^"]+)",\s*AOS_SHELL_CAT_([A-Z]+),')
CATEGORIES = {"GAMES", "TOOLS", "WIRELESS", "MEDIA", "CLOCK", "FILES", "LIVE",
              "SETTINGS", "HIDDEN"}

# Registered but switched off on PocketOS (CONFIG_AOS_PHONE_LINK), so they
# never reach the launcher: no row needed.
PHONE_ONLY = {"aos.notifs", "aos.remote"}


def table():
    with open(TABLE_C, encoding="utf-8") as f:
        text = f.read()
    body = text[text.index("static const cat_entry_t TABLE[]"):text.index("#define TABLE_LEN")]
    return ROW_RE.findall(body)


def ids_in(paths):
    found = set()
    for path in paths:
        with open(path, encoding="utf-8", errors="replace") as f:
            m = ID_RE.search(f.read())
        if m:
            found.add(m.group(1))
    return found


class CategoryTableTests(unittest.TestCase):
    def test_rows_are_unique_and_valid(self):
        rows = table()
        self.assertGreater(len(rows), 90)
        ids = [r[0] for r in rows]
        self.assertEqual(len(ids), len(set(ids)), "an app id appears twice")
        for app_id, cat in rows:
            self.assertIn(cat, CATEGORIES, app_id)
            self.assertLess(len(app_id), 48, app_id)
            self.assertRegex(app_id, r"^[A-Za-z0-9._-]+$")

    def test_every_builtin_app_has_a_row(self):
        builtin = ids_in(glob.glob(os.path.join(REPO, "components", "aos_apps", "aos_app_*.c")))
        known = {r[0] for r in table()}
        missing = sorted(builtin - known - PHONE_ONLY)
        self.assertEqual(missing, [], "built-in apps with no category")

    def test_every_loadable_app_has_a_row(self):
        apps_dir = os.path.join(REPO, "apps")
        if not os.path.isdir(apps_dir):
            self.skipTest("no apps/ folder")
        sources = []
        for app in sorted(os.listdir(apps_dir)):
            sources += glob.glob(os.path.join(apps_dir, app, "main", "*.c"))
            sources += glob.glob(os.path.join(apps_dir, app, "main", "*.cpp"))
        loadable = ids_in(sources)
        self.assertGreater(len(loadable), 60)
        known = {r[0] for r in table()}
        missing = sorted(loadable - known)
        self.assertEqual(missing, [], "loadable apps with no category")


if __name__ == "__main__":
    unittest.main()
