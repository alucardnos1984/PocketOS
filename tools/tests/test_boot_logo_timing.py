#!/usr/bin/env python3
"""
The boot logo's minimum time on the glass (1.0.0-beta.3, docs/BOOT-LOGO.md
"Timing"). Host only, no toolchain:

    python tools/tests/test_boot_logo_timing.py

There is no host C compiler or board in these tests, so they check the
source: the minimum is 2,000 ms, it counts from the moment the panel is lit
on the logo, the wait comes after the start-up work and before the interface
is built (outside the LVGL lock), the interface still replaces the logo in
one locked block, and every touch read path drops touches while the logo is
up.
"""
import os
import re
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))


def read(*parts):
    with open(os.path.join(ROOT, *parts), encoding="utf-8") as f:
        return f.read()


def strip_c_comments(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def function_body(code, name):
    """The body of the C function `name` (first definition), braces matched."""
    m = re.search(r"\b%s\s*\([^;{]*\)\s*\{" % re.escape(name), code)
    if not m:
        raise AssertionError("function %s not found" % name)
    depth, i = 1, m.end()
    while depth:
        if code[i] == "{":
            depth += 1
        elif code[i] == "}":
            depth -= 1
        i += 1
    return code[m.end():i - 1]


def order(text, *needles):
    """Positions of the needles in text; each must occur exactly once."""
    pos = []
    for n in needles:
        count = text.count(n)
        if count != 1:
            raise AssertionError("%r occurs %d times" % (n, count))
        pos.append(text.index(n))
    return pos


HEADER = strip_c_comments(read("components", "aos_bootlogo", "include", "aos_boot_logo.h"))
LOGO_C = strip_c_comments(read("components", "aos_bootlogo", "aos_boot_logo.c"))
MAIN_C = strip_c_comments(read("main", "main.c"))
HAL_C = strip_c_comments(read("components", "aos_hal", "aos_hal_esp32.c"))


class MinimumTime(unittest.TestCase):
    def test_minimum_is_two_seconds(self):
        m = re.search(r"#define\s+AOS_BOOT_LOGO_MIN_MS\s+(\d+)\b", HEADER)
        self.assertIsNotNone(m)
        self.assertEqual(int(m.group(1)), 2000)

    def test_counted_from_the_panel_being_lit(self):
        body = function_body(HAL_C, "aos_hal_init")
        show, lit, mark = order(body, "boot_logo_show();",
                                "panel_brightness(s_brightness);",
                                "aos_boot_logo_mark_visible();")
        self.assertLess(show, lit)
        self.assertLess(lit, mark)

    def test_hold_waits_for_what_is_left_and_only_that(self):
        body = function_body(LOGO_C, "aos_boot_logo_hold")
        # nothing to wait for when the logo was never shown or never lit
        self.assertRegex(body, r"if\s*\(\s*!s_active\s*\|\|\s*s_visible_us\s*==\s*0\s*\)\s*\{\s*return 0;")
        # the deadline is from the lit moment, not from the call
        self.assertRegex(body, r"until\s*=\s*s_visible_us\s*\+\s*\(int64_t\)min_ms\s*\*\s*1000")
        # it sleeps (yields to every other task), never spins
        self.assertIn("vTaskDelay(", body)
        self.assertNotRegex(body, r"esp_rom_delay_us|ets_delay_us|vTaskSuspendAll")

    def test_mark_is_once_and_only_while_shown(self):
        body = function_body(LOGO_C, "aos_boot_logo_mark_visible")
        self.assertRegex(body, r"if\s*\(\s*s_active\s*&&\s*s_visible_us\s*==\s*0\s*\)")

    def test_active_flag_follows_show_and_hide(self):
        self.assertIn("s_active = true;", function_body(LOGO_C, "aos_boot_logo_show"))
        self.assertIn("s_active = false;", function_body(LOGO_C, "aos_boot_logo_hide"))
        self.assertRegex(LOGO_C, r"static volatile bool s_active;")


class StartupOrder(unittest.TestCase):
    def setUp(self):
        self.body = function_body(MAIN_C, "app_main")

    def test_hold_after_startup_work_and_before_the_interface(self):
        hal, faces, hold, lock, ui, hide = order(
            self.body,
            "aos_hal_init()",
            "aos_dynapp_faces_init()",
            "aos_boot_logo_hold(AOS_BOOT_LOGO_MIN_MS)",
            "if (aos_hal_lock(portMAX_DELAY)) {\n        aos_ui_init();",
            "aos_ui_init();",
            "aos_boot_logo_hide();")
        self.assertLess(hal, faces)
        self.assertLess(faces, hold)
        # the wait is outside the LVGL lock
        self.assertLess(hold, lock)
        self.assertLess(ui, hide)

    def test_interface_replaces_the_logo_in_one_locked_block(self):
        block = re.search(r"if \(aos_hal_lock\(portMAX_DELAY\)\) \{(.*?)\n    \}",
                          self.body, re.S).group(1)
        self.assertIn("aos_ui_init();", block)
        self.assertIn("aos_boot_logo_hide();", block)
        self.assertLess(block.index("aos_ui_init();"), block.index("aos_boot_logo_hide();"))
        self.assertNotIn("aos_boot_logo_hold", block)
        self.assertTrue(block.rstrip().endswith("aos_hal_unlock();"))

    def test_buttons_and_power_notices_connect_after_the_logo(self):
        hide, button, power = order(self.body, "aos_boot_logo_hide();",
                                    "aos_hal_set_button_cb(button_cb);",
                                    "aos_hal_set_power_event_cb(power_cb);")
        self.assertLess(hide, button)
        self.assertLess(hide, power)


class NoTouchDuringTheLogo(unittest.TestCase):
    def test_gate_holds_while_shown_and_until_the_finger_lifts(self):
        body = function_body(HAL_C, "touch_boot_gate")
        self.assertRegex(body, r"if\s*\(\s*aos_boot_logo_active\(\)\s*\)\s*\{\s*s_touch_boot_gate\s*=\s*true;")
        self.assertRegex(body, r"else if\s*\(\s*!down\s*\)\s*\{\s*s_touch_boot_gate\s*=\s*false;")

    def test_cst820_path_is_gated_before_anything_is_published(self):
        body = function_body(HAL_C, "touch_decode_publish")
        gate = body.index("touch_boot_gate(")
        self.assertLess(gate, body.index("s_touch_lvgl_pressed ="))
        self.assertLess(gate, body.index("frame_publish("))
        self.assertRegex(body, r"touch_boot_gate\([^)]*\)\)\s*\{\s*n = 0;\s*p2 = false;")

    def test_driver_path_is_gated_before_anything_is_published(self):
        body = function_body(HAL_C, "touch_read_frame")
        tail = body[body.index("s_touch_orig_read(tp)"):]
        gate = tail.index("touch_boot_gate(count != 0)")
        self.assertLess(gate, tail.index("frame_publish("))
        gated = tail[gate:tail.index("frame_publish(")]
        self.assertIn("count = 0;", gated)
        self.assertIn("tp->data.points = 0;", gated)


if __name__ == "__main__":
    unittest.main()
