#!/usr/bin/env python3
"""
Tests for tools/gen_boot_logo.py (the boot logo). Host only, no toolchain:

    python tools/tests/test_gen_boot_logo.py

The orientation tests need nothing. The ones that render need Montserrat Bold,
which LVGL 9.5.0 brings into managed_components with the first build; without
it they are skipped, not failed.
"""
import os
import re
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import gen_boot_logo as g  # noqa: E402

HAVE_FONT = os.path.isfile(g.DEFAULT_FONT)


class Orientation(unittest.TestCase):
    """USB-C is at the panel's bottom edge (y = 535) in portrait; read in
    landscape it must be on the LEFT, and nothing may be mirrored."""

    def test_corners(self):
        self.assertEqual(g.land_to_panel(0, 0), (0, 535))          # top-left
        self.assertEqual(g.land_to_panel(535, 0), (0, 0))          # top-right
        self.assertEqual(g.land_to_panel(0, 239), (239, 535))      # bottom-left
        self.assertEqual(g.land_to_panel(535, 239), (239, 0))      # bottom-right

    def test_usb_edge_is_the_left_edge(self):
        for v in range(g.LAND_H):
            self.assertEqual(g.land_to_panel(0, v)[1], g.PANEL_H - 1)

    def test_is_a_rotation_not_a_mirror(self):
        # Going right in landscape goes up the panel; going down goes right.
        x0, y0 = g.land_to_panel(10, 10)
        x1, y1 = g.land_to_panel(11, 10)
        x2, y2 = g.land_to_panel(10, 11)
        self.assertEqual((x1 - x0, y1 - y0), (0, -1))
        self.assertEqual((x2 - x0, y2 - y0), (1, 0))

    def test_crop_rotation_matches_pixel_map(self):
        w, h, u0, v0 = 5, 3, 100, 40
        mask = [bytes(10 * r + c + 1 for c in range(w)) for r in range(h)]
        panel = g.rotate_to_panel(mask, w, h)
        px, py = g.panel_origin(u0, v0, w, h)
        self.assertEqual((len(panel[0]), len(panel)), (h, w))
        for r in range(h):
            for c in range(w):
                x, y = g.land_to_panel(u0 + c, v0 + r)
                self.assertEqual(panel[y - py][x - px], mask[r][c])


class Design(unittest.TestCase):
    def test_approved_design(self):
        self.assertEqual(g.WORDS, (("Pocket", 0xFFFFFF), ("OS", 0xFF2020)))
        self.assertEqual(g.BACKGROUND, 0x000000)
        self.assertEqual((g.LAND_W, g.LAND_H), (536, 240))
        self.assertEqual((g.PANEL_W, g.PANEL_H), (240, 536))


@unittest.skipUnless(HAVE_FONT, "Montserrat-Bold.ttf not in managed_components (build first)")
class Rendered(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with open(g.DEFAULT_FONT, "rb") as f:
            cls.font = g.Font(f.read())
        cls.parts, cls.scale = g.render(cls.font)

    def test_centred(self):
        u0 = min(u for _t, _c, _a, u, _v in self.parts)
        u1 = max(u + len(a[0]) for _t, _c, a, u, _v in self.parts)
        v0 = min(v for _t, _c, _a, _u, v in self.parts)
        v1 = max(v + len(a) for _t, _c, a, _u, v in self.parts)
        self.assertLessEqual(abs(u0 - (g.LAND_W - u1)), 1)
        self.assertLessEqual(abs(v0 - (g.LAND_H - v1)), 1)

    def test_fits_the_panel(self):
        for _t, _c, a, u0, v0 in self.parts:
            x, y = g.panel_origin(u0, v0, len(a[0]), len(a))
            self.assertGreaterEqual(min(x, y), 0)
            self.assertLessEqual(x + len(a), g.PANEL_W)
            self.assertLessEqual(y + len(a[0]), g.PANEL_H)

    def test_words_in_reading_order(self):
        (_t, _c, pocket, pu, _pv), (_t2, _c2, _os, ou, _ov) = self.parts
        self.assertLess(pu + len(pocket[0]), ou + 1)

    def test_committed_header_is_current(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = os.path.join(tmp, "aos_boot_logo_data.h")
            g.main(["--output", out])
            with open(out, encoding="utf-8") as f:
                fresh = f.read()
        with open(g.DEFAULT_OUTPUT, encoding="utf-8") as f:
            committed = f.read()
        self.assertEqual(committed.replace("\r\n", "\n"), fresh,
                         "run tools/gen_boot_logo.py and commit the header")

    def test_header_lists_both_words_in_colour(self):
        with open(g.DEFAULT_OUTPUT, encoding="utf-8") as f:
            text = f.read()
        entries = re.findall(r"\{ &s_boot_logo_(\w+), 0x([0-9A-F]{6}),", text)
        self.assertEqual(entries, [("pocket", "FFFFFF"), ("os", "FF2020")])
        self.assertEqual(len(re.findall(r"\.cf\s*=\s*LV_COLOR_FORMAT_A8,", text)), 2)


if __name__ == "__main__":
    unittest.main()
