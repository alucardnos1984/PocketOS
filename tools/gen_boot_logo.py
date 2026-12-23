#!/usr/bin/env python3
"""
Generates the PocketOS boot logo: components/aos_bootlogo/aos_boot_logo_data.h
and, on request, a PNG preview of the logo as it is read.

The design (owner, 2026-12-23): the word "PocketOS" alone, "Pocket" in white
(#FFFFFF) and "OS" in red (#FF2020), on black, in a bold sans-serif, centred,
read in landscape 536 x 240 with the board's USB-C port on the LEFT. Nothing
else: no icon, version, bar or other text.

The panel is native portrait, 240 x 536, and the rest of PocketOS stays
portrait, so the logo is not rotated at run time: this script turns it once,
here, into the panel's own frame. The orientation comes from the board's
photographed corner test (docs/PHASE42C-FIRST-FLASH.md, D3): the framebuffer's
(0, 0) is the top-left corner with USB-C at the bottom, no mirroring. Turning
the board a quarter turn clockwise puts USB-C on the left, so the landscape
pixel (u, v) -u across from the left, v down from the top- is the panel pixel
(x = v, y = 535 - u).

Each word is an LV_COLOR_FORMAT_A8 mask, cropped to its ink: LVGL 9.5 draws a
const A8 image straight from flash as a mask in the image's recolour, with no
decode buffer (lv_bin_decoder.c, lv_draw_sw_img.c). The edges are anti-aliased
with exact horizontal coverage and SUBROWS samples per pixel row.

The typeface is Montserrat Bold, the bold weight of the family the UI already
uses (SIL Open Font License 1.1). The file comes with LVGL 9.5.0, pinned in
main/idf_component.yml, so it is found in managed_components after any build;
its SHA-256 goes into the generated header. Kerning comes from the font's GPOS
'kern' pairs.

Usage (host only, no toolchain, no third-party modules):

    python tools/gen_boot_logo.py [--font FILE] [--output FILE] [--preview FILE.png]
"""
import argparse
import hashlib
import math
import os
import struct
import sys
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_FONT = os.path.join(ROOT, "managed_components", "lvgl__lvgl", "tests", "src",
                            "test_files", "fonts", "Montserrat-Bold.ttf")
DEFAULT_OUTPUT = os.path.join(ROOT, "components", "aos_bootlogo", "aos_boot_logo_data.h")

# The frame the logo is read in, and the panel's own.
LAND_W, LAND_H = 536, 240
PANEL_W, PANEL_H = 240, 536

# The approved design.
WORDS = (("Pocket", 0xFFFFFF), ("OS", 0xFF2020))
BACKGROUND = 0x000000
INK_WIDTH = 368          # px from the P's left edge to the S's right edge
SUBROWS = 16             # vertical samples per pixel row


# --------------------------------------------------------------------------
# Orientation: the one place that knows which way the board is held.
# --------------------------------------------------------------------------

def land_to_panel(u, v):
    """Landscape pixel (u across, v down, USB-C on the left) -> panel (x, y)."""
    return v, LAND_W - 1 - u


def rotate_to_panel(alpha, w, h):
    """A w x h landscape mask (rows of bytes) -> the h x w panel mask.

    The panel pixel (i, j) of the turned crop is the landscape pixel at row i,
    column w - 1 - j (land_to_panel applied to the crop)."""
    return [bytes(alpha[i][w - 1 - j] for i in range(h)) for j in range(w)]


def panel_origin(u0, v0, w, h):
    """Where a landscape crop at (u0, v0), w x h, lands on the panel (top-left)."""
    x_a, y_a = land_to_panel(u0, v0)
    x_b, y_b = land_to_panel(u0 + w - 1, v0 + h - 1)
    return min(x_a, x_b), min(y_a, y_b)


# --------------------------------------------------------------------------
# TrueType: just what a few Latin glyphs need.
# --------------------------------------------------------------------------

class Font:
    def __init__(self, data):
        self.d = data
        count = struct.unpack_from(">H", data, 4)[0]
        self.tables = {}
        for i in range(count):
            tag, _sum, off, length = struct.unpack_from(">4sIII", data, 12 + 16 * i)
            self.tables[tag.decode("latin-1")] = (off, length)
        head = self.tables["head"][0]
        self.units_per_em = struct.unpack_from(">H", data, head + 18)[0]
        self.loca_long = struct.unpack_from(">h", data, head + 50)[0] == 1
        self.num_glyphs = struct.unpack_from(">H", data, self.tables["maxp"][0] + 4)[0]
        self.num_hmetrics = struct.unpack_from(">H", data, self.tables["hhea"][0] + 34)[0]
        self._cmap4 = self._find_cmap4()
        self._kern_lookups = self._find_kern_lookups()

    # cmap ------------------------------------------------------------------
    def _find_cmap4(self):
        base = self.tables["cmap"][0]
        n = struct.unpack_from(">H", self.d, base + 2)[0]
        for i in range(n):
            pid, eid, off = struct.unpack_from(">HHI", self.d, base + 4 + 8 * i)
            if (pid, eid) in ((3, 1), (0, 3)):
                if struct.unpack_from(">H", self.d, base + off)[0] == 4:
                    return base + off
        raise ValueError("no Unicode BMP cmap (format 4)")

    def glyph_index(self, char):
        c = ord(char)
        t = self._cmap4
        seg_x2 = struct.unpack_from(">H", self.d, t + 6)[0]
        segs = seg_x2 // 2
        ends = t + 14
        starts = ends + seg_x2 + 2
        deltas = starts + seg_x2
        ranges = deltas + seg_x2
        for s in range(segs):
            end = struct.unpack_from(">H", self.d, ends + 2 * s)[0]
            if c > end:
                continue
            start = struct.unpack_from(">H", self.d, starts + 2 * s)[0]
            if c < start:
                break
            delta = struct.unpack_from(">h", self.d, deltas + 2 * s)[0]
            ro = struct.unpack_from(">H", self.d, ranges + 2 * s)[0]
            if ro == 0:
                return (c + delta) & 0xFFFF
            g = struct.unpack_from(">H", self.d, ranges + 2 * s + ro + 2 * (c - start))[0]
            return (g + delta) & 0xFFFF if g else 0
        return 0

    def advance(self, glyph):
        hmtx = self.tables["hmtx"][0]
        index = min(glyph, self.num_hmetrics - 1)
        return struct.unpack_from(">H", self.d, hmtx + 4 * index)[0]

    # glyf ------------------------------------------------------------------
    def _glyph_range(self, glyph):
        loca = self.tables["loca"][0]
        if self.loca_long:
            a, b = struct.unpack_from(">II", self.d, loca + 4 * glyph)
        else:
            a, b = (2 * v for v in struct.unpack_from(">HH", self.d, loca + 2 * glyph))
        return self.tables["glyf"][0] + a, b - a

    def contours(self, glyph):
        """The glyph's contours: lists of (x, y, on_curve) in font units."""
        off, length = self._glyph_range(glyph)
        if length == 0:
            return []
        n = struct.unpack_from(">h", self.d, off)[0]
        if n < 0:
            return self._composite(off)
        p = off + 10
        ends = struct.unpack_from(">%dH" % n, self.d, p)
        p += 2 * n
        instr = struct.unpack_from(">H", self.d, p)[0]
        p += 2 + instr
        total = ends[-1] + 1 if n else 0
        flags = []
        while len(flags) < total:
            f = self.d[p]
            p += 1
            flags.append(f)
            if f & 8:
                repeat = self.d[p]
                p += 1
                flags.extend([f] * repeat)
        coords = []
        for short_bit, same_bit in ((2, 16), (4, 32)):
            value, out = 0, []
            for f in flags:
                if f & short_bit:
                    step = self.d[p]
                    p += 1
                    value += step if f & same_bit else -step
                elif not f & same_bit:
                    value += struct.unpack_from(">h", self.d, p)[0]
                    p += 2
                out.append(value)
            coords.append(out)
        points = [(coords[0][i], coords[1][i], bool(flags[i] & 1)) for i in range(total)]
        result, start = [], 0
        for end in ends:
            result.append(points[start:end + 1])
            start = end + 1
        return result

    def _composite(self, off):
        p = off + 10
        result = []
        while True:
            flags, glyph = struct.unpack_from(">HH", self.d, p)
            p += 4
            if flags & 1:
                dx, dy = struct.unpack_from(">hh", self.d, p)
                p += 4
            else:
                dx, dy = struct.unpack_from(">bb", self.d, p)
                p += 2
            if not flags & 2:
                raise ValueError("composite glyph anchored by points: not supported")
            a, b, c, d = 1.0, 0.0, 0.0, 1.0
            if flags & 8:
                a = d = struct.unpack_from(">h", self.d, p)[0] / 16384.0
                p += 2
            elif flags & 0x40:
                a, d = (v / 16384.0 for v in struct.unpack_from(">hh", self.d, p))
                p += 4
            elif flags & 0x80:
                a, b, c, d = (v / 16384.0 for v in struct.unpack_from(">hhhh", self.d, p))
                p += 8
            for contour in self.contours(glyph):
                result.append([(a * x + c * y + dx, b * x + d * y + dy, on)
                               for x, y, on in contour])
            if not flags & 0x20:
                return result

    # GPOS kerning ----------------------------------------------------------
    def _find_kern_lookups(self):
        if "GPOS" not in self.tables:
            return []
        g = self.tables["GPOS"][0]
        feature_list = g + struct.unpack_from(">H", self.d, g + 6)[0]
        lookup_list = g + struct.unpack_from(">H", self.d, g + 8)[0]
        indices = set()
        for i in range(struct.unpack_from(">H", self.d, feature_list)[0]):
            tag, off = struct.unpack_from(">4sH", self.d, feature_list + 2 + 6 * i)
            if tag != b"kern":
                continue
            feature = feature_list + off
            count = struct.unpack_from(">H", self.d, feature + 2)[0]
            indices.update(struct.unpack_from(">%dH" % count, self.d, feature + 4))
        subtables = []
        for index in sorted(indices):
            lookup = lookup_list + struct.unpack_from(">H", self.d, lookup_list + 2 + 2 * index)[0]
            kind, _flag, count = struct.unpack_from(">HHH", self.d, lookup)
            group = []
            for s in range(count):
                sub = lookup + struct.unpack_from(">H", self.d, lookup + 6 + 2 * s)[0]
                sub_kind = kind
                if kind == 9:
                    sub_kind, ext = struct.unpack_from(">HI", self.d, sub + 2)
                    sub += ext
                if sub_kind == 2:
                    group.append(sub)
            if group:
                subtables.append(group)
        return subtables

    def _coverage(self, table, glyph):
        fmt = struct.unpack_from(">H", self.d, table)[0]
        count = struct.unpack_from(">H", self.d, table + 2)[0]
        if fmt == 1:
            for i in range(count):
                if struct.unpack_from(">H", self.d, table + 4 + 2 * i)[0] == glyph:
                    return i
        else:
            for i in range(count):
                start, end, first = struct.unpack_from(">HHH", self.d, table + 4 + 6 * i)
                if start <= glyph <= end:
                    return first + glyph - start
        return -1

    def _class(self, table, glyph):
        fmt = struct.unpack_from(">H", self.d, table)[0]
        if fmt == 1:
            start, count = struct.unpack_from(">HH", self.d, table + 2)
            if start <= glyph < start + count:
                return struct.unpack_from(">H", self.d, table + 6 + 2 * (glyph - start))[0]
            return 0
        count = struct.unpack_from(">H", self.d, table + 2)[0]
        for i in range(count):
            start, end, value = struct.unpack_from(">HHH", self.d, table + 4 + 6 * i)
            if start <= glyph <= end:
                return value
        return 0

    @staticmethod
    def _value_size(fmt):
        return 2 * bin(fmt & 0xFF).count("1")

    def _x_advance(self, at, fmt):
        if not fmt & 4:
            return 0
        skip = 2 * bin(fmt & 3).count("1")
        return struct.unpack_from(">h", self.d, at + skip)[0]

    def kerning(self, left, right):
        total = 0
        for group in self._kern_lookups:
            for sub in group:
                fmt, cov, vf1, vf2 = struct.unpack_from(">HHHH", self.d, sub)
                index = self._coverage(sub + cov, left)
                if index < 0:
                    continue
                size1, size2 = self._value_size(vf1), self._value_size(vf2)
                if fmt == 1:
                    sets = struct.unpack_from(">H", self.d, sub + 8)[0]
                    if index >= sets:
                        continue
                    pair_set = sub + struct.unpack_from(">H", self.d, sub + 10 + 2 * index)[0]
                    count = struct.unpack_from(">H", self.d, pair_set)[0]
                    record = 2 + size1 + size2
                    hit = None
                    for r in range(count):
                        at = pair_set + 2 + r * record
                        if struct.unpack_from(">H", self.d, at)[0] == right:
                            hit = at + 2
                            break
                    if hit is None:
                        continue
                    total += self._x_advance(hit, vf1)
                    break
                if fmt == 2:
                    cd1, cd2, n1, n2 = struct.unpack_from(">HHHH", self.d, sub + 8)
                    c1, c2 = self._class(sub + cd1, left), self._class(sub + cd2, right)
                    if c1 >= n1 or c2 >= n2:
                        break
                    at = sub + 16 + (c1 * n2 + c2) * (size1 + size2)
                    total += self._x_advance(at, vf1)
                    break
        return total


# --------------------------------------------------------------------------
# Outlines to polygons, polygons to coverage.
# --------------------------------------------------------------------------

def flatten(contour, transform, tolerance=0.02):
    """A TrueType contour (quadratic, implied on-points) -> closed polyline."""
    pts = [(transform(x, y), on) for x, y, on in contour]
    if not pts:
        return []
    # Start on an on-curve point; if there is none, on the first midpoint.
    first = next((i for i, (_p, on) in enumerate(pts) if on), None)
    if first is None:
        (ax, ay), _ = pts[0]
        (bx, by), _ = pts[1]
        pts = [((0.5 * (ax + bx), 0.5 * (ay + by)), True)] + pts[1:] + pts[:1]
    else:
        pts = pts[first:] + pts[:first]
    start = pts[0][0]
    out = [start]
    cur = start
    i, n = 1, len(pts)
    while i <= n:
        p, on = pts[i % n] if i < n else (start, True)
        if on:
            out.append(p)
            cur = p
            i += 1
            continue
        nxt, nxt_on = pts[(i + 1) % n] if i + 1 < n else (start, True)
        end = nxt if nxt_on else (0.5 * (p[0] + nxt[0]), 0.5 * (p[1] + nxt[1]))
        dev = math.hypot(cur[0] - 2 * p[0] + end[0], cur[1] - 2 * p[1] + end[1])
        steps = max(1, int(math.ceil(math.sqrt(dev / (8 * tolerance)))))
        for s in range(1, steps + 1):
            t = s / steps
            mt = 1 - t
            out.append((mt * mt * cur[0] + 2 * mt * t * p[0] + t * t * end[0],
                        mt * mt * cur[1] + 2 * mt * t * p[1] + t * t * end[1]))
        cur = end
        i += 2 if nxt_on else 1
    return out


def coverage(polygons, x0, y0, w, h, subrows=SUBROWS):
    """Non-zero coverage of the polygons over the w x h pixels at (x0, y0)."""
    edges = []
    for poly in polygons:
        for a, b in zip(poly, poly[1:] + poly[:1]):
            if a[1] != b[1]:
                edges.append((a[0], a[1], b[0], b[1]))
    grid = [[0.0] * w for _ in range(h)]
    weight = 1.0 / subrows
    for row in range(h):
        acc = grid[row]
        for k in range(subrows):
            y = y0 + row + (k + 0.5) / subrows
            hits = []
            for ax, ay, bx, by in edges:
                if (ay <= y < by) or (by <= y < ay):
                    hits.append((ax + (y - ay) * (bx - ax) / (by - ay), 1 if by > ay else -1))
            hits.sort()
            winding, span = 0, None
            for x, d in hits:
                was = winding
                winding += d
                if was == 0 and winding != 0:
                    span = x
                elif was != 0 and winding == 0:
                    add_span(acc, span - x0, x - x0, weight)
    return grid


def add_span(acc, a, b, weight):
    a = max(a, 0.0)
    b = min(b, float(len(acc)))
    if b <= a:
        return
    ia, ib = int(math.floor(a)), int(math.floor(b))
    if ia == ib:
        acc[ia] += (b - a) * weight
        return
    acc[ia] += (ia + 1 - a) * weight
    for i in range(ia + 1, ib):
        acc[i] += weight
    if ib < len(acc):
        acc[ib] += (b - ib) * weight


def to_alpha(grid):
    return [bytes(min(255, max(0, int(round(c * 255)))) for c in row) for row in grid]


def trim(alpha, x0, y0):
    """Drop fully transparent border rows and columns."""
    rows = [i for i, r in enumerate(alpha) if any(r)]
    cols = [j for j in range(len(alpha[0])) if any(r[j] for r in alpha)]
    r0, r1, c0, c1 = rows[0], rows[-1] + 1, cols[0], cols[-1] + 1
    return [r[c0:c1] for r in alpha[r0:r1]], x0 + c0, y0 + r0


# --------------------------------------------------------------------------
# The logo
# --------------------------------------------------------------------------

def layout(font, words=WORDS, ink_width=INK_WIDTH):
    """The words' polygons in landscape pixels, the whole ink box centred."""
    glyph_runs, pen, previous = [], 0, None
    for text, _color in words:
        run = []
        for ch in text:
            g = font.glyph_index(ch)
            if not g:
                raise ValueError("the font has no glyph for %r" % ch)
            if previous is not None:
                pen += font.kerning(previous, g)
            run.append((g, pen))
            pen += font.advance(g)
            previous = g
        glyph_runs.append(run)

    def outlines(scale, dx, dy):
        out = []
        for run in glyph_runs:
            polys = []
            for g, x in run:
                for contour in font.contours(g):
                    polys.append(flatten(contour,
                                         lambda px, py, x=x: ((px + x) * scale + dx,
                                                              dy - py * scale)))
            out.append(polys)
        return out

    raw = outlines(1.0, 0.0, 0.0)
    xs = [p[0] for polys in raw for poly in polys for p in poly]
    ys = [p[1] for polys in raw for poly in polys for p in poly]
    scale = ink_width / (max(xs) - min(xs))
    # Centre the ink box on the frame: (LAND_W / 2, LAND_H / 2) in pixel edges.
    dx = LAND_W / 2 - scale * (min(xs) + max(xs)) / 2
    dy = LAND_H / 2 - scale * (min(ys) + max(ys)) / 2
    return outlines(scale, dx, dy), scale


def render(font):
    """[(text, color, alpha rows, u0, v0)] in the landscape frame."""
    word_polys, scale = layout(font)
    parts = []
    for (text, color), polys in zip(WORDS, word_polys):
        xs = [p[0] for poly in polys for p in poly]
        ys = [p[1] for poly in polys for p in poly]
        x0, y0 = int(math.floor(min(xs))), int(math.floor(min(ys)))
        w, h = int(math.ceil(max(xs))) - x0, int(math.ceil(max(ys))) - y0
        alpha, u0, v0 = trim(to_alpha(coverage(polys, x0, y0, w, h)), x0, y0)
        parts.append((text, color, alpha, u0, v0))
    return parts, scale


def rgb565(color):
    r, g, b = (color >> 16) & 0xFF, (color >> 8) & 0xFF, color & 0xFF
    return r >> 3, g >> 2, b >> 3


def composite_landscape(parts, rgb565_output=True):
    """The landscape frame as the panel shows it: RGB888 rows.

    With rgb565_output the words are blended the way LVGL does on an RGB565
    display (the colour in 5/6/5 bits, mixed with the black behind it), so the
    preview shows what the glass gets."""
    bg = BACKGROUND
    frame = [[bg] * LAND_W for _ in range(LAND_H)]
    for _text, color, alpha, u0, v0 in parts:
        for r, row in enumerate(alpha):
            for c, a in enumerate(row):
                if a:
                    frame[v0 + r][u0 + c] = blend(color, frame[v0 + r][u0 + c], a, rgb565_output)
    return frame


def blend(fg, bg, a, rgb565_output):
    if rgb565_output:
        fr, fg_, fb = rgb565(fg)
        br, bg_, bb = rgb565(bg)
        r = (fr * a + br * (255 - a) + 127) // 255
        g = (fg_ * a + bg_ * (255 - a) + 127) // 255
        b = (fb * a + bb * (255 - a) + 127) // 255
        return ((r * 255 + 15) // 31) << 16 | ((g * 255 + 31) // 63) << 8 | ((b * 255 + 15) // 31)
    out = 0
    for shift in (16, 8, 0):
        f, k = (fg >> shift) & 0xFF, (bg >> shift) & 0xFF
        out |= ((f * a + k * (255 - a) + 127) // 255) << shift
    return out


def write_png(path, frame):
    h, w = len(frame), len(frame[0])
    raw = bytearray()
    for row in frame:
        raw.append(0)
        for px in row:
            raw += bytes(((px >> 16) & 0xFF, (px >> 8) & 0xFF, px & 0xFF))

    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def c_symbol(text):
    return "s_boot_logo_" + text.lower()


def emit_header(parts, font_name, font_sha, scale):
    lines = [
        "/*",
        " * GENERATED by tools/gen_boot_logo.py: do not edit by hand, run the script.",
        " *",
        " * The PocketOS boot logo, already turned into the panel's portrait frame",
        " * (%d x %d): read with the board's USB-C port on the left it is the" % (PANEL_W, PANEL_H),
        " * landscape %d x %d design, \"Pocket\" #FFFFFF and \"OS\" #FF2020 on black." % (LAND_W, LAND_H),
        " * One LV_COLOR_FORMAT_A8 mask per word, drawn from flash in its colour.",
        " *",
        " * Typeface: %s, SIL Open Font License 1.1." % font_name,
        " * Font file SHA-256: %s" % font_sha,
        " * Ink width %d px (scale %.6f px per font unit), %d samples per row." % (INK_WIDTH, scale, SUBROWS),
        " */",
        "#pragma once",
        "",
        "#include <stdint.h>",
        '#include "lvgl.h"',
        "",
        "#define AOS_BOOT_LOGO_PANEL_W %d" % PANEL_W,
        "#define AOS_BOOT_LOGO_PANEL_H %d" % PANEL_H,
        "",
        "typedef struct {",
        "    const lv_image_dsc_t *image;",
        "    uint32_t color;        /* 0xRRGGBB */",
        "    int32_t x, y;          /* top-left on the panel */",
        "} aos_boot_logo_part_t;",
        "",
    ]
    entries = []
    for text, color, alpha, u0, v0 in parts:
        h, w = len(alpha), len(alpha[0])
        panel = rotate_to_panel(alpha, w, h)
        pw, ph = h, w
        px, py = panel_origin(u0, v0, w, h)
        sym = c_symbol(text)
        data = b"".join(panel)
        lines.append("/* \"%s\": %d x %d on the panel at (%d, %d), %d bytes */" %
                     (text, pw, ph, px, py, len(data)))
        lines.append("static const uint8_t %s_map[%d] = {" % (sym, len(data)))
        for k in range(0, len(data), 16):
            lines.append("    " + ", ".join("0x%02x" % b for b in data[k:k + 16]) + ",")
        lines.append("};")
        lines.append("")
        lines.append("static const lv_image_dsc_t %s = {" % sym)
        lines.append("    .header = {")
        lines.append("        .magic  = LV_IMAGE_HEADER_MAGIC,")
        lines.append("        .cf     = LV_COLOR_FORMAT_A8,")
        lines.append("        .w      = %d," % pw)
        lines.append("        .h      = %d," % ph)
        lines.append("        .stride = %d," % pw)
        lines.append("    },")
        lines.append("    .data_size = sizeof(%s_map)," % sym)
        lines.append("    .data      = %s_map," % sym)
        lines.append("};")
        lines.append("")
        entries.append("    { &%s, 0x%06X, %d, %d }," % (sym, color, px, py))
    lines.append("static const aos_boot_logo_part_t s_boot_logo_parts[%d] = {" % len(entries))
    lines.extend(entries)
    lines.append("};")
    return "\n".join(lines) + "\n"


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--font", default=DEFAULT_FONT, help="Montserrat Bold (TTF)")
    parser.add_argument("--output", default=DEFAULT_OUTPUT, help="the generated header")
    parser.add_argument("--preview", help="also write the landscape preview PNG here")
    args = parser.parse_args(argv)

    if not os.path.isfile(args.font):
        sys.exit("font not found: run a build first (LVGL brings Montserrat-Bold.ttf) or pass --font")
    with open(args.font, "rb") as f:
        data = f.read()
    font = Font(data)
    parts, scale = render(font)

    header = emit_header(parts, "Montserrat Bold", hashlib.sha256(data).hexdigest(), scale)
    with open(args.output, "w", newline="\n") as f:
        f.write(header)
    total = sum(len(a) * len(a[0]) for _t, _c, a, _u, _v in parts)
    print("wrote %s: %d parts, %d bytes of mask" % (os.path.basename(args.output),
                                                   len(parts), total))
    for text, _c, alpha, u0, v0 in parts:
        print("  %-7s landscape %3d x %2d at (%d, %d)" % (text, len(alpha[0]), len(alpha), u0, v0))
    if args.preview:
        write_png(args.preview, composite_landscape(parts))
        print("preview: %s" % args.preview)


if __name__ == "__main__":
    main()
