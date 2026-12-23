"""Tests for the firmware-internal exclusion in tools/gen_symbols.py."""

import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import gen_symbols as gs  # noqa: E402


class InternalNamesTests(unittest.TestCase):
    def test_real_header(self):
        names = gs.internal_names()
        for internal in ("aos_board_gpio_safe_init", "aos_board_display_new", "aos_board_sd_mount",
                         "aos_board_vbat_read", "aos_board_lcd_pins"):
            self.assertIn(internal, names)
        # The public board API (aos_board.h) is not excluded.
        for public in ("aos_board_init", "aos_board_imu_read", "aos_board_pmu_read",
                       "aos_board_panel_hw_reset"):
            self.assertNotIn(public, names)

    def test_comments_and_macros_ignored(self):
        text = ("/* aos_board_commented(void); */\n"
                "// aos_board_line_comment(void);\n"
                "#define AOS_BOARD_MACRO(x) (x)\n"
                "esp_err_t aos_board_real(void);\n"
                "extern const int aos_board_table[4];\n")
        with tempfile.TemporaryDirectory() as t:
            path = os.path.join(t, "h.h")
            with open(path, "w", encoding="utf-8") as f:
                f.write(text)
            self.assertEqual(gs.internal_names([path]), {"aos_board_real", "aos_board_table"})



class ExcludedPrefixTests(unittest.TestCase):
    def test_shell_internals_are_not_lent(self):
        # Beta 1.1: the shell's aos_shell_* functions stay out of the table,
        # so adding them does not change the compatibility identifier.
        self.assertTrue("aos_shell_power_get".startswith(gs.EXCLUDE_PREFIXES))
        self.assertTrue("aos_access_check".startswith(gs.EXCLUDE_PREFIXES))
        for public in ("aos_ui_toast", "aos_hal_notif_count", "aos_hal_bt_state",
                       "aos_app_notifs_get"):
            self.assertFalse(public.startswith(gs.EXCLUDE_PREFIXES), public)


if __name__ == "__main__":
    unittest.main()
