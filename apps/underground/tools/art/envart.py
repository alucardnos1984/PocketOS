"""
Pocket Underground - the city at night: backgrounds, roadside scenery, road surfaces

Everything is painted at twice the PocketOS size into assets_src/env/ and
listed in assets_src/env/index.json for tools/pack_assets.py. Deterministic:
each piece has its own seed.

Zones of Harbor Loop: downtown (towers, shops, neon), harbor (warehouses,
cranes, containers, palms) and highway (hills, pylons, gantries). Spare
pieces for later tracks (tunnel, industrial, mountain) are made too.
"""
import json
import math
import os

import pxl
from pxl import Image, Rng, hexc, mix, fill_poly, rect, disc, line, radial, vnoise, fbm, smooth

S = 2  # masters are twice the game's size


# ---- fast painting helpers ----------------------------------------------------------------------

def frect(im, x0, y0, x1, y1, c, a=1.0):
    """Integer rectangle [x0, x1) x [y0, y1), no anti-aliasing."""
    x0, y0 = max(0, int(x0)), max(0, int(y0))
    x1, y1 = min(im.w, int(x1)), min(im.h, int(y1))
    if x1 <= x0 or y1 <= y0:
        return
    r, g, b = c[0], c[1], c[2]
    for y in range(y0, y1):
        row = y * im.w
        for x in range(x0, x1):
            i = row + x
            if a >= 1.0:
                im.r[i], im.g[i], im.b[i], im.a[i] = r, g, b, 1.0
            else:
                im.blend(i, (r, g, b, 1.0), a)


def fadd(im, x0, y0, x1, y1, c, k):
    x0, y0 = max(0, int(x0)), max(0, int(y0))
    x1, y1 = min(im.w, int(x1)), min(im.h, int(y1))
    for y in range(y0, y1):
        row = y * im.w
        for x in range(x0, x1):
            i = row + x
            im.r[i] += c[0] * k
            im.g[i] += c[1] * k
            im.b[i] += c[2] * k


def vgrad_rect(im, x0, y0, x1, y1, top, bot):
    h = max(1, y1 - y0)
    for y in range(max(0, int(y0)), min(im.h, int(y1))):
        t = (y - y0) / h
        frect(im, x0, y, x1, y + 1, mix(top, bot, t))


def glow_add(im, cx, cy, r, c, k=1.0, power=2.0):
    radial(im, cx, cy, r, (c[0], c[1], c[2], k), power, "add")


def shade_mul(im, x0, y0, x1, y1, k):
    x0, y0 = max(0, int(x0)), max(0, int(y0))
    x1, y1 = min(im.w, int(x1)), min(im.h, int(y1))
    for y in range(y0, y1):
        row = y * im.w
        for x in range(x0, x1):
            i = row + x
            im.r[i] *= k
            im.g[i] *= k
            im.b[i] *= k


NEON = {
    "pink": hexc(0xFF3C9A), "cyan": hexc(0x36E2FF), "amber": hexc(0xFFB43C), "green": hexc(0x5CFF8A),
    "violet": hexc(0xB060FF), "red": hexc(0xFF4040), "white": hexc(0xF4F0FF),
}

# a chunky original pixel font for signs: 5x7, upper case
SIGN_FONT = {
    "A": ".###.#...##...#######...##...##...#", "B": "####.#...#####.#...##...##...#####.",
    "C": ".#####....#....#....#....#.....####", "D": "####.#...##...##...##...##...#####.",
    "E": "######....####.#....#....#....#####", "F": "######....####.#....#....#....#....",
    "G": ".#####....#....#.####...##...#.####", "H": "#...##...#######...##...##...##...#",
    "I": ".###...#....#....#....#....#...###.", "K": "#...##..#.###..#..#.#...##...##...#",
    "L": "#....#....#....#....#....#....#####", "M": "#...###.###.#.##.#.##...##...##...#",
    "N": "#...###..##.#.##..###...##...##...#", "O": ".###.#...##...##...##...##...#.###.",
    "P": "####.#...##...#####.#....#....#....", "R": "####.#...##...#####.#..#.#...##...#",
    "S": ".#####....#.....###.....#....#####.", "T": "#####..#....#....#....#....#....#..",
    "U": "#...##...##...##...##...##...#.###.", "V": "#...##...##...##...##...#.#.#...#..",
    "W": "#...##...##...##.#.##.#.###.###...#", "X": "#...##...#.#.#...#...#.#.#...##...#",
    "Y": "#...##...#.#.#...#....#....#....#..", "Z": "#####....#...#...#...#...#....#####",
    "0": ".###.#...##..###.#.###..##...#.###.", "1": "..#...##....#....#....#....#...###.",
    "2": ".###.#...#....#...#...#...#...#####", "3": "#####...#...#......#....##...#.###.",
    "4": "...#...##..#.#.#..#.#####...#....#.", "5": "######....####.....#....##...#.###.",
    "6": "..##..#...#....####.#...##...#.###.", "7": "#####....#...#...#...#....#....#...",
    "8": ".###.#...##...#.###.#...##...#.###.", "9": ".###.#...##...#.####....#...#..##..",
    " ": "...................................", "-": "...............###.................",
    ".": "..............................##...", "'": "..#....#...#.......................",
    "/": "....#...#...#...#...#...#....#.....", "&": ".##..#..#.#.#...#...#.#.##..#..##.#",
    "+": ".......#....#..#####..#....#.......", "%": "##..###..#...#...#...#...#..###..##",
}


def glyph(ch):
    g = SIGN_FONT.get(ch, SIGN_FONT[" "])
    return [g[i * 5:i * 5 + 5] for i in range(7)]


def text_w(s, px, gap=1):
    return sum((len(glyph(c)[0]) + gap) * px for c in s) - gap * px


def neon_text(im, x, y, s, px, col, core=True, halo=True, gap=1):
    """Neon tube lettering: a soft halo, the coloured tube and a white-hot core."""
    cx = x
    pts = []
    for ch in s:
        g = glyph(ch)
        for r, row in enumerate(g):
            for c, v in enumerate(row):
                if v == "#":
                    pts.append((cx + c * px, y + r * px))
        cx += (len(g[0]) + gap) * px
    if halo:
        for (gx, gy) in pts:
            glow_add(im, gx + px / 2, gy + px / 2, px * 2.6, col, 0.30, 1.6)
    for (gx, gy) in pts:
        frect(im, gx, gy, gx + px, gy + px, col)
    if core:
        hot = mix(col, (1.0, 1.0, 1.0, 1.0), 0.65)
        k = max(1, px // 3)
        for (gx, gy) in pts:
            frect(im, gx + k, gy + k, gx + px - k, gy + px - k, hot)
    return cx - x


def paint_text(im, x, y, s, px, col, gap=1, shadow=None):
    cx = x
    for ch in s:
        g = glyph(ch)
        for r, row in enumerate(g):
            for c, v in enumerate(row):
                if v == "#":
                    if shadow:
                        frect(im, cx + c * px + px // 2 + 1, y + r * px + px // 2 + 1,
                              cx + (c + 1) * px + px // 2 + 1, y + (r + 1) * px + px // 2 + 1, shadow)
                    frect(im, cx + c * px, y + r * px, cx + (c + 1) * px, y + (r + 1) * px, col)
        cx += (len(g[0]) + gap) * px
    return cx - x


# ---- skies and skylines -------------------------------------------------------------------------

SKY = {
    # zenith, mid, horizon glow, haze; the city lights the low sky
    "downtown": (0x05030F, 0x1A0B33, 0x5A1E5E, 0xB0407A),
    "harbor": (0x030612, 0x0B1630, 0x1E3E5A, 0xC07040),
    "highway": (0x02030B, 0x0A0E28, 0x22205A, 0x7A3A78),
}


def sky_stops(zone):
    return [hexc(v) for v in SKY[zone]]


def far_layer(zone, seed):
    """Clouds, the moon and a far silhouette, over the sky gradient (keyed at the top)."""
    W, H = 768 * S, 104 * S
    im = Image(W, H)
    rng = Rng(seed)
    z0, z1, z2, z3 = sky_stops(zone)
    # the gradient itself is drawn by the game; here only what sits in front of it.
    # stars (only where the sky is dark)
    for _ in range(260):
        x, y = rng.below(W), rng.below(int(H * 0.55))
        b = rng.range(0.35, 1.0)
        c = (0.75 * b, 0.72 * b, 0.95 * b, 1.0)
        frect(im, x, y, x + S, y + S, c)
        if b > 0.92:
            glow_add(im, x + 1, y + 1, 5 * S, (0.6, 0.6, 1.0), 0.35)
    # the moon (downtown and highway)
    if zone != "harbor":
        mx, my, mr = (W * 0.78, H * 0.22, 13 * S)
        glow_add(im, mx, my, mr * 4, (0.55, 0.45, 0.75), 0.35, 1.5)
        disc(im, mx, my, mr, hexc(0xEDE4D0))
        for k in range(14):
            a = rng.range(0, 6.28)
            d = rng.range(0, mr * 0.8)
            disc(im, mx + math.cos(a) * d, my + math.sin(a) * d, rng.range(1.5, 3.5) * S, hexc(0xC8BEA8, 0.6))
    # clouds lit from below by the city
    for c in range(7):
        cx = rng.range(0, W)
        cy = rng.range(H * 0.15, H * 0.55)
        cw = rng.range(90, 220) * S
        ch = rng.range(10, 20) * S
        lit = mix(z2, z3, 0.5)
        for y in range(int(cy - ch), int(cy + ch)):
            if y < 0 or y >= H:
                continue
            for x in range(int(cx - cw), int(cx + cw)):
                xx = x % W
                dx = (x - cx) / cw
                dy = (y - cy) / ch
                d = dx * dx + dy * dy * 2.2
                n = fbm(x * 0.012 / S, y * 0.05 / S, seed + c, 4)
                v = (1.0 - d) * 1.3 + (n - 0.5) * 1.6
                if v <= 0.15:
                    continue
                k = min(1.0, (v - 0.15) * 2.0)
                bottom = smooth(cy - ch * 0.4, cy + ch * 0.8, y)
                col = mix(mix(z1, z2, 0.6), lit, bottom * 0.8)
                i = y * W + xx
                im.blend(i, (col[0], col[1], col[2], 1.0), k * 0.85)
    # a far silhouette along the bottom
    base = H
    if zone == "downtown":
        x = 0
        while x < W:
            bw = rng.range(10, 34) * S
            bh = rng.range(16, 52) * S
            col = mix(z2, z1, 0.55)
            frect(im, x, base - bh, x + bw, base, col)
            for wy in range(int(base - bh + 4 * S), int(base - 2 * S), 4 * S):
                for wx in range(int(x + 2 * S), int(x + bw - 2 * S), 3 * S):
                    if rng.rand() < 0.16:
                        frect(im, wx, wy, wx + S, wy + S, mix(hexc(0xFFC070), col, 0.45))
            x += bw
    elif zone == "harbor":
        # far hills across the water and a lighthouse
        for x in range(W):
            hh = (18 + 14 * fbm(x * 0.004 / S, 3.0, seed, 4)) * S
            frect(im, x, base - hh, x + 1, base, mix(z1, z2, 0.35))
        lx = W * 0.32
        frect(im, lx, base - 44 * S, lx + 4 * S, base, mix(z1, z2, 0.2))
        glow_add(im, lx + 2 * S, base - 46 * S, 18 * S, (1.0, 0.85, 0.6), 0.9)
    else:
        # mountains under the stars
        for x in range(W):
            n = fbm(x * 0.003 / S, 7.0, seed, 5)
            hh = (20 + 46 * n) * S
            col = mix(z1, z2, 0.25 + 0.2 * n)
            frect(im, x, base - hh, x + 1, base, col)
            # a lit ridge line
            frect(im, x, base - hh, x + 1, base - hh + S, mix(col, z3, 0.5))
    return im


def skyline_downtown(seed):
    W, H = 768 * S, 92 * S
    im = Image(W, H)
    rng = Rng(seed)
    x = 0
    while x < W:
        bw = int(rng.range(26, 70)) * S
        bh = int(rng.range(30, 90)) * S
        if x + bw > W:
            bw = W - x
        wall = mix(hexc(0x0E0A1E), hexc(0x1C1234), rng.rand())
        frect(im, x, H - bh, x + bw, H, wall)
        frect(im, x, H - bh, x + 2 * S, H, mix(wall, hexc(0x000000), 0.4))         # the shaded side
        frect(im, x + bw - S, H - bh, x + bw, H, mix(wall, hexc(0xFF3C9A), 0.25))   # neon rim
        # windows in a grid, lit unevenly in floors
        cols = max(1, (bw - 6 * S) // (5 * S))
        for wy in range(H - bh + 6 * S, H - 6 * S, 5 * S):
            floor_lit = rng.rand()
            for c in range(cols):
                wx = x + 4 * S + c * 5 * S
                k = rng.rand()
                if k < 0.25 + floor_lit * 0.35:
                    col = hexc(0xFFC870) if rng.rand() < 0.75 else hexc(0x9EE4FF)
                    frect(im, wx, wy, wx + 3 * S, wy + 2 * S, mix(col, wall, rng.range(0.0, 0.5)))
        # rooftops: antennas, a lit crown or a sign
        r = rng.rand()
        top = H - bh
        if r < 0.3:
            frect(im, x + bw // 2, top - 14 * S, x + bw // 2 + S, top, hexc(0x3A3448))
            glow_add(im, x + bw // 2, top - 14 * S, 4 * S, hexc(0xFF3030), 0.9)
            frect(im, x + bw // 2 - S, top - 15 * S, x + bw // 2 + 2 * S, top - 13 * S, hexc(0xFF5050))
        elif r < 0.55:
            c = NEON[rng.pick(["pink", "cyan", "amber", "violet"])]
            frect(im, x + 2 * S, top, x + bw - 2 * S, top + 2 * S, c)
            fadd(im, x, top - 4 * S, x + bw, top + 6 * S, c, 0.12)
        elif r < 0.7 and bw > 40 * S:
            word = rng.pick(["HOTEL", "BAR", "CLUB", "88", "NEON"])
            c = NEON[rng.pick(["pink", "cyan", "amber"])]
            tw = text_w(word, 2 * S)
            if tw < bw - 4 * S:
                neon_text(im, x + (bw - tw) // 2, top - 18 * S, word, 2 * S, c)
        x += bw + int(rng.range(0, 6)) * S
    # haze at the street: the lights below
    for y in range(H - 18 * S, H):
        t = (y - (H - 18 * S)) / (18 * S)
        fadd(im, 0, y, W, y + 1, hexc(0xB0407A), 0.10 * t)
    return im


def skyline_harbor(seed):
    W, H = 768 * S, 92 * S
    im = Image(W, H)
    rng = Rng(seed)
    water_top = H - 22 * S
    # the far quay: ships and cranes against the sky
    x = 0
    while x < W:
        k = rng.rand()
        if k < 0.35:
            # a container ship
            sw = int(rng.range(110, 190)) * S
            hull = hexc(0x0C1018)
            frect(im, x, water_top - 14 * S, x + sw, water_top, hull)
            for cx in range(x + 20 * S, x + sw - 30 * S, 7 * S):
                stack = int(rng.range(1, 4))
                for s in range(stack):
                    col = mix(rng.pick([hexc(0x6A2A22), hexc(0x24506A), hexc(0x2E5A3A), hexc(0x6A5A2A)]),
                              hexc(0x0A0C14), 0.55)
                    frect(im, cx, water_top - 14 * S - (s + 1) * 5 * S, cx + 6 * S, water_top - 14 * S - s * 5 * S,
                          col)
            frect(im, x + sw - 26 * S, water_top - 34 * S, x + sw - 12 * S, water_top - 14 * S, hexc(0x141822))
            for wy in range(water_top - 32 * S, water_top - 16 * S, 4 * S):
                frect(im, x + sw - 24 * S, wy, x + sw - 14 * S, wy + S, hexc(0xFFD08A))
            glow_add(im, x + sw - 18 * S, water_top - 38 * S, 4 * S, hexc(0xFF3030), 1.0)
            x += sw + int(rng.range(10, 40)) * S
        else:
            # a gantry crane
            cw = int(rng.range(40, 60)) * S
            ch = int(rng.range(50, 68)) * S
            col = hexc(0x1A1E2A)
            for lx in (x + 6 * S, x + cw - 8 * S):
                frect(im, lx, water_top - ch, lx + 2 * S, water_top, col)
            frect(im, x - 14 * S, water_top - ch, x + cw + 24 * S, water_top - ch + 3 * S, col)
            frect(im, x + cw // 2, water_top - ch - 10 * S, x + cw // 2 + 2 * S, water_top - ch, col)
            for i in range(0, ch, 6 * S):
                line(im, x + 6 * S, water_top - i, x + cw - 6 * S, water_top - i - 6 * S, S, col)
            glow_add(im, x - 12 * S, water_top - ch, 3 * S, hexc(0xFF3030), 1.0)
            glow_add(im, x + cw + 22 * S, water_top - ch, 3 * S, hexc(0xFF3030), 1.0)
            x += cw + int(rng.range(30, 70)) * S
    # the water: dark, with long broken reflections of the lights
    for y in range(water_top, H):
        t = (y - water_top) / (H - water_top)
        frect(im, 0, y, W, y + 1, mix(hexc(0x0A1A2A), hexc(0x04080E), t))
    src = im.copy()
    for y in range(water_top, H):
        d = y - water_top
        sy = water_top - 1 - d * 2
        if sy < 0:
            break
        wob = int(3 * S * math.sin(y * 0.9 / S))
        for x in range(W):
            j = sy * W + ((x + wob) % W)
            if src.a[j] > 0 and (src.r[j] + src.g[j] > 0.9):
                if (x // S + y // S) % 3 == 0:
                    continue
                i = y * W + x
                k = 0.55 * (1 - d / (H - water_top))
                im.r[i] += src.r[j] * k
                im.g[i] += src.g[j] * k
                im.b[i] += src.b[j] * k
    return im


def skyline_highway(seed):
    W, H = 768 * S, 92 * S
    im = Image(W, H)
    rng = Rng(seed)
    # near hills with scrub, the city glow behind, pylons with their lamps
    for x in range(W):
        n = fbm(x * 0.006 / S, 1.0, seed, 4)
        hh = (16 + 30 * n) * S
        col = mix(hexc(0x0A0C18), hexc(0x121428), n)
        frect(im, x, H - hh, x + 1, H, col)
        if (x // S) % 7 == 0 and rng.rand() < 0.5:
            th = rng.range(3, 7) * S
            frect(im, x, H - hh - th, x + S, H - hh, hexc(0x080A12))
    x = int(40 * S)
    while x < W:
        ph = int(rng.range(46, 60)) * S
        col = hexc(0x161A28)
        base = H - 8 * S
        line(im, x, base, x + 6 * S, base - ph, S, col)
        line(im, x + 12 * S, base, x + 6 * S, base - ph, S, col)
        for k in range(1, 6):
            yy = base - ph * k / 6
            line(im, x + 6 * S * k / 6, yy, x + 12 * S - 6 * S * k / 6, yy, S, col)
        frect(im, x - 4 * S, base - ph + 4 * S, x + 16 * S, base - ph + 5 * S, col)
        glow_add(im, x + 6 * S, base - ph - S, 3 * S, hexc(0xFF3030), 1.0)
        # the cables sag to the next pylon
        nx = x + int(rng.range(150, 210)) * S
        for t in range(0, 101, 2):
            tt = t / 100.0
            px = x + 6 * S + (nx - x) * tt
            py = base - ph + 5 * S + math.sin(tt * math.pi) * 8 * S
            if 0 <= px < W:
                frect(im, px, py, px + S, py + S // 2 + 1, hexc(0x20243A))
        x = nx
    return im


# ---- roadside scenery -------------------------------------------------------------------------------

def tower(variant, seed):
    """A downtown tower: lit floors, pilasters, a shop at the street, a crown."""
    rng = Rng(seed)
    wm = 15.0
    hm = [30.0, 38.0, 24.0, 33.0][variant]
    ppm = 11 * S
    W, H = int(wm * ppm), int(hm * ppm)
    im = Image(W, H)
    walls = [(0x1A1430, 0x2A2040), (0x101A2C, 0x1C2A44), (0x24182A, 0x382638), (0x161620, 0x262434)][variant]
    wall_t, wall_b = hexc(walls[0]), hexc(walls[1])
    side = int(W * 0.12)
    shop_h = int(4.2 * ppm)
    crown_h = int(2.2 * ppm)
    # the face and its shaded side
    vgrad_rect(im, side, crown_h, W, H, wall_t, wall_b)
    vgrad_rect(im, 0, crown_h, side, H, mix(wall_t, hexc(0x000000), 0.45), mix(wall_b, hexc(0x000000), 0.45))
    # pilasters and floor bands
    cols = [5, 6, 4, 5][variant]
    bay = (W - side - 2 * S) / cols
    floor_h = int(3.1 * ppm)
    accent = NEON[["pink", "cyan", "amber", "violet"][variant]]
    for c in range(cols + 1):
        px_ = side + int(c * bay)
        frect(im, px_, crown_h, px_ + 3 * S, H - shop_h, mix(wall_b, hexc(0x8888AA), 0.18))
        frect(im, px_, crown_h, px_ + S, H - shop_h, mix(wall_b, hexc(0xC0C0E0), 0.22))
    y = crown_h + int(0.8 * ppm)
    fl = 0
    while y + floor_h <= H - shop_h:
        frect(im, side, y + floor_h - 2 * S, W, y + floor_h, mix(wall_t, hexc(0x000000), 0.35))
        frect(im, side, y + floor_h - 2 * S, W, y + floor_h - S, mix(wall_b, hexc(0xA0A0C0), 0.15))
        lit_floor = rng.rand()
        for c in range(cols):
            x0 = side + int(c * bay) + 5 * S
            x1 = side + int((c + 1) * bay) - 2 * S
            wy0, wy1 = y + 4 * S, y + floor_h - 5 * S
            k = rng.rand()
            if k < 0.30 + 0.45 * lit_floor:
                warm = rng.rand() < 0.7
                col = hexc(0xFFC46A) if warm else hexc(0xA8E8FF)
                vgrad_rect(im, x0, wy0, x1, wy1, mix(col, hexc(0xFFFFFF), 0.25), mix(col, hexc(0x000000), 0.30))
                # blinds or a figure
                if rng.rand() < 0.35:
                    for by in range(wy0 + 2 * S, wy1, 3 * S):
                        frect(im, x0, by, x1, by + S, mix(col, hexc(0x000000), 0.5))
                elif rng.rand() < 0.15:
                    fx = x0 + (x1 - x0) // 2
                    frect(im, fx - 2 * S, wy1 - 9 * S, fx + 2 * S, wy1, mix(col, hexc(0x000000), 0.75))
                    disc(im, fx, wy1 - 11 * S, 2.5 * S, mix(col, hexc(0x000000), 0.75))
            else:
                vgrad_rect(im, x0, wy0, x1, wy1, hexc(0x141A2A), hexc(0x0A0C16))
                frect(im, x0, wy0, x0 + S, wy1, hexc(0x2A3450))          # a glint on the glass
            frect(im, x0 - S, wy1, x1 + S, wy1 + S, mix(wall_b, hexc(0xB0B0C8), 0.35))   # the sill
        y += floor_h
        fl += 1
    # the crown
    frect(im, side, 0, W, crown_h, mix(wall_t, hexc(0x000000), 0.3))
    frect(im, 0, 0, side, crown_h, mix(wall_t, hexc(0x000000), 0.55))
    frect(im, side, crown_h - 3 * S, W, crown_h, accent)
    fadd(im, side, crown_h, W, crown_h + 8 * S, accent, 0.18)
    if variant in (0, 3):
        word = ["HOTEL", "", "", "PLAZA"][variant]
        tw = text_w(word, 3 * S)
        neon_text(im, side + (W - side - tw) // 2, (crown_h - 3 * S - 7 * 3 * S) // 2, word, 3 * S, accent)
    elif variant == 1:
        for k in range(6):
            frect(im, side + 8 * S + k * 20 * S, 6 * S, side + 16 * S + k * 20 * S, crown_h - 7 * S,
                  mix(accent, hexc(0xFFFFFF), 0.3))
    # the shop at the street
    sy = H - shop_h
    frect(im, side, sy, W, sy + 4 * S, mix(wall_t, hexc(0x000000), 0.25))
    awning = NEON[["red", "green", "pink", "amber"][variant]]
    for i, x in enumerate(range(side + 4 * S, W - 4 * S, 6 * S)):
        frect(im, x, sy + 4 * S, x + 6 * S, sy + 12 * S, mix(awning, hexc(0x000000), 0.25 if i % 2 else 0.6))
    gl0, gl1 = sy + 14 * S, H - 3 * S
    vgrad_rect(im, side + 6 * S, gl0, W - 6 * S, gl1, hexc(0xFFE0A8), hexc(0xB06A40))
    for x in range(side + 6 * S, W - 6 * S, 22 * S):
        frect(im, x, gl0, x + 2 * S, gl1, hexc(0x1A1420))
    # shelves and silhouettes inside
    for k in range(5):
        x = side + int(rng.range(14, W - side - 20)) * 1
        frect(im, x, gl1 - 14 * S, x + 6 * S, gl1, hexc(0x5A3428))
    word = ["DINER", "24H", "PARTS", "BAR"][variant]
    c2 = NEON[["cyan", "pink", "amber", "violet"][variant]]
    tw = text_w(word, 2 * S)
    neon_text(im, side + (W - side - tw) // 2, gl0 + 4 * S, word, 2 * S, c2)
    frect(im, side, H - 3 * S, W, H, hexc(0x2A2630))
    # a neon rim down the street-side edge
    frect(im, W - 2 * S, crown_h, W, H - shop_h, mix(accent, wall_b, 0.4))
    return im, wm, 0.5


def warehouse(variant, seed):
    rng = Rng(seed)
    wm, hm = 24.0, 9.5
    ppm = 11 * S
    W, H = int(wm * ppm), int(hm * ppm)
    im = Image(W, H)
    wall = hexc([0x2A3038, 0x3A2E2A, 0x26323A][variant])
    roof_h = int(1.6 * ppm)
    # corrugated walls: vertical ribs
    for x in range(W):
        rib = 0.85 + 0.25 * (((x // S) % 4) == 0) - 0.12 * (((x // S) % 4) == 2)
        vgrad_rect(im, x, roof_h, x + 1, H, mix(wall, hexc(0x000000), 0.25 * rib), mix(wall, hexc(0xFFB060), 0.10))
        shade_mul(im, x, roof_h, x + 1, H, rib)
    # the roof edge and gutter
    frect(im, 0, 0, W, roof_h, mix(wall, hexc(0x000000), 0.5))
    frect(im, 0, roof_h - 2 * S, W, roof_h, mix(wall, hexc(0xFFFFFF), 0.2))
    # roller doors with numbers
    nd = 3
    for d in range(nd):
        x0 = int(W * (0.08 + d * 0.31))
        x1 = x0 + int(W * 0.22)
        y0 = H - int(4.4 * ppm)
        frect(im, x0 - 2 * S, y0 - 2 * S, x1 + 2 * S, H, hexc(0x14161C))
        open_ = rng.rand() < 0.35
        if open_:
            vgrad_rect(im, x0, y0 + int(2.8 * ppm), x1, H, hexc(0xFFD890), hexc(0xC07A3A))
            y1 = y0 + int(2.8 * ppm)
        else:
            y1 = H
        for y in range(y0, y1, 2 * S):
            frect(im, x0, y, x1, y + S, mix(wall, hexc(0xC8C8D0), 0.35))
            frect(im, x0, y + S, x1, y + 2 * S, mix(wall, hexc(0x000000), 0.2))
        num = str(d + 1 + variant * 3)
        paint_text(im, x0 + (x1 - x0) // 2 - text_w(num, 2 * S) // 2, y0 - 17 * S, num, 2 * S, hexc(0xE8D8A0))
        # a lamp over the door
        lx = x0 + (x1 - x0) // 2
        frect(im, lx - 5 * S, y0 - 5 * S, lx + 5 * S, y0 - 3 * S, hexc(0x40444C))
        glow_add(im, lx, y0 - 3 * S, 30 * S, hexc(0xFFB050), 0.35, 1.4)
        frect(im, lx - 4 * S, y0 - 3 * S, lx + 4 * S, y0 - 2 * S, hexc(0xFFE0A0))
    # a painted name on the wall
    name = ["HARBOR FREIGHT", "DOCK 7", "COLD STORE"][variant]
    tw = text_w(name, 2 * S)
    paint_text(im, (W - tw) // 2, roof_h + 4 * S, name, 2 * S, mix(hexc(0xE8E0C8), wall, 0.3))
    return im, wm, 0.5


def lamp(variant):
    """A street lamp: the pole on the left, the arm reaching over the road."""
    wm, hm = 3.0, 9.0
    ppm = 22 * S
    W, H = int(wm * ppm), int(hm * ppm)
    im = Image(W, H)
    pole = hexc(0x3A3848)
    hi = hexc(0x6A6880)
    px0 = int(0.12 * ppm)
    pw = int(0.16 * ppm)
    frect(im, px0, int(0.6 * ppm), px0 + pw, H, pole)
    frect(im, px0, int(0.6 * ppm), px0 + max(S, pw // 4), H, hi)
    frect(im, px0 - 2 * S, H - int(0.5 * ppm), px0 + pw + 2 * S, H, hexc(0x2A2834))
    # the arm and the head
    ay = int(0.62 * ppm)
    if variant == 1:
        # a curved arm
        pts = [(px0 + pw / 2 + (W * 0.75) * t, ay + 30 * S * (1 - t) ** 2 * 0 - 14 * S * math.sin(t * math.pi) + 10 * S)
               for t in [i / 16 for i in range(17)]]
        pxl.polyline(im, pts, 3 * S, pole)
    else:
        frect(im, px0, ay, int(W * 0.86), ay + 3 * S, pole)
        frect(im, px0, ay, int(W * 0.86), ay + S, hi)
    hx0, hx1 = int(W * 0.62), int(W * 0.98)
    hy = ay + 2 * S
    frect(im, hx0, hy, hx1, hy + 5 * S, hexc(0x50505C))
    col = [hexc(0xF4ECD8), hexc(0xF4ECD8), hexc(0xFFB040), hexc(0xC8F0FF)][variant]   # harbor sodium, highway cool
    frect(im, hx0 + 2 * S, hy + 5 * S, hx1 - 2 * S, hy + 8 * S, col)
    frect(im, hx0 + 4 * S, hy + 8 * S, hx1 - 4 * S, hy + 9 * S, mix(col, hexc(0xFFFFFF), 0.5))
    return im, wm, (px0 + pw / 2) / W, {"head": ((hx0 + hx1) / 2 / W, (hy + 8 * S) / H)}, col


def palm(variant, seed):
    rng = Rng(seed)
    wm, hm = 5.0, 9.0
    ppm = 18 * S
    W, H = int(wm * ppm), int(hm * ppm)
    im = Image(W, H)
    # the trunk, gently bent, with rings
    top = (W * (0.52 + 0.06 * (variant - 0.5)), H * 0.20)
    pts = []
    for i in range(41):
        t = i / 40
        x = W * 0.5 + (top[0] - W * 0.5) * t + math.sin(t * 2.5) * W * 0.05 * (1 if variant else -1)
        y = H - (H - top[1]) * t
        pts.append((x, y))
    for i in range(len(pts) - 1):
        (x0, y0), (x1, y1) = pts[i], pts[i + 1]
        w = (0.26 - 0.10 * (i / 40)) * ppm
        ring = (i % 3 == 0)
        col = hexc(0x4A3828) if not ring else hexc(0x2E2218)
        line(im, x0, y0, x1, y1, w, col)
        line(im, x0 - w * 0.25, y0, x1 - w * 0.25, y1, w * 0.3, hexc(0x6A5038) if not ring else hexc(0x3A2C20))
    # fronds: arcs of leaflets, lit on top by the street, cyan rim from the neon
    cx, cy = top
    for k in range(9):
        a = -math.pi / 2 + (k - 4) * 0.42 + rng.range(-0.1, 0.1)
        L = ppm * rng.range(1.9, 2.5)
        droop = rng.range(0.5, 1.1)
        prev = (cx, cy)
        for s in range(1, 13):
            t = s / 12
            ang = a + droop * t * t * (1 if math.cos(a) >= 0 else -1) * 1.2
            x = cx + math.cos(a) * L * t
            y = cy + math.sin(a) * L * t + droop * L * 0.6 * t * t
            leaf = (1 - t) * 0.35 * ppm + 2 * S
            dx, dy = x - prev[0], y - prev[1]
            dl = math.hypot(dx, dy) or 1
            nx, ny = -dy / dl, dx / dl
            col = mix(hexc(0x1E4A32), hexc(0x2E7A4A), 1 - t)
            line(im, x, y, x + nx * leaf + dx * 0.3, y + ny * leaf + leaf * 0.6, 2 * S, col)
            line(im, x, y, x - nx * leaf + dx * 0.3, y - ny * leaf + leaf * 0.6, 2 * S, mix(col, hexc(0x0A1A10), 0.4))
            line(im, prev[0], prev[1], x, y, 2.4 * S, hexc(0x3A6A3A))
            prev = (x, y)
    disc(im, cx, cy + 2 * S, 0.22 * ppm, hexc(0x3A2A1A))
    return im, wm, 0.5


def container_stack(variant, seed):
    rng = Rng(seed)
    wm, hm = 6.5, 5.4
    ppm = 16 * S
    W, H = int(wm * ppm), int(hm * ppm)
    im = Image(W, H)
    cols = [0x8A2A22, 0x245A78, 0x2E6A3A, 0x8A6A22, 0x5A2A6A]
    rows = 2
    ch = H // rows
    for r in range(rows):
        col = hexc(cols[(variant + r * 2) % len(cols)])
        y0 = H - (r + 1) * ch
        frect(im, 0, y0, W, y0 + ch, col)
        for x in range(0, W, 3 * S):
            frect(im, x, y0 + 3 * S, x + S, y0 + ch - 3 * S, mix(col, hexc(0x000000), 0.35))
            frect(im, x + S, y0 + 3 * S, x + 2 * S, y0 + ch - 3 * S, mix(col, hexc(0xFFFFFF), 0.12))
        frect(im, 0, y0, W, y0 + 2 * S, mix(col, hexc(0xFFFFFF), 0.35))
        frect(im, 0, y0 + ch - 2 * S, W, y0 + ch, mix(col, hexc(0x000000), 0.5))
        frect(im, 0, y0, 3 * S, y0 + ch, mix(col, hexc(0x000000), 0.45))
        frect(im, W - 3 * S, y0, W, y0 + ch, mix(col, hexc(0x000000), 0.45))
        # a stencilled code
        code = rng.pick(["PUX 88", "HBR 41", "UGL 07", "NTX 81", "KRO 96"])
        paint_text(im, 6 * S, y0 + ch // 2 - 7 * S // 2 * 1, code, S * 2, mix(hexc(0xE8E0D0), col, 0.35))
    return im, wm, 0.5


def crane(seed):
    wm, hm = 22.0, 30.0
    ppm = 8 * S
    W, H = int(wm * ppm), int(hm * ppm)
    im = Image(W, H)
    col = hexc(0xB8862A)
    dark = hexc(0x5A4218)
    legs = (int(W * 0.30), int(W * 0.62))
    top = int(H * 0.18)
    for lx in legs:
        line(im, lx, H, lx + (W * 0.47 - lx) * 0.12, top, 3 * S, col)
        line(im, lx + 2 * S, H, lx + 2 * S + (W * 0.47 - lx) * 0.12, top, S, mix(col, hexc(0xFFFFFF), 0.3))
    for y in range(top + 10 * S, H, 14 * S):
        line(im, legs[0] + 2 * S, y, legs[1], y + 12 * S, S * 1.5, dark)
        line(im, legs[1], y, legs[0] + 2 * S, y + 12 * S, S * 1.5, dark)
    frect(im, 0, top - 6 * S, W, top, col)
    frect(im, 0, top - 6 * S, W, top - 5 * S, mix(col, hexc(0xFFFFFF), 0.4))
    for x in range(0, W, 8 * S):
        line(im, x, top - 6 * S, x + 4 * S, top - 12 * S, S, dark)
        line(im, x + 4 * S, top - 12 * S, x + 8 * S, top - 6 * S, S, dark)
    frect(im, 0, top - 13 * S, W, top - 12 * S, dark)
    # the cab and the hoist
    frect(im, int(W * 0.40), top, int(W * 0.52), top + 9 * S, hexc(0x3A3A44))
    frect(im, int(W * 0.42), top + 2 * S, int(W * 0.50), top + 6 * S, hexc(0xFFD890))
    hx = int(W * 0.80)
    frect(im, hx, top, hx + S, top + 50 * S, hexc(0x202028))
    frect(im, hx - 6 * S, top + 50 * S, hx + 7 * S, top + 56 * S, hexc(0x3A3A44))
    # warning lights
    for x in (2 * S, W - 3 * S, int(W * 0.47)):
        glow_add(im, x, top - 14 * S, 8 * S, hexc(0xFF2020), 0.9)
        frect(im, x - S, top - 15 * S, x + 2 * S, top - 12 * S, hexc(0xFF6060))
    return im, wm, 0.46


def neon_sign(variant):
    words = [("BAR", "pink"), ("MOTEL", "cyan"), ("88", "amber"), ("OPEN", "green"), ("TUNE", "violet")]
    word, cname = words[variant]
    col = NEON[cname]
    px = 3 * S
    tw = text_w(word, px)
    W = tw + 16 * S
    Hb = 7 * px + 14 * S
    H = Hb + 30 * S
    im = Image(W, H)
    frect(im, W // 2 - 2 * S, Hb, W // 2 + 2 * S, H, hexc(0x302C3A))
    frect(im, 0, 0, W, Hb, hexc(0x0E0A16))
    pxl.rect(im, 0, 0, W, 2 * S, mix(col, hexc(0x000000), 0.3))
    frect(im, 2 * S, 2 * S, W - 2 * S, 4 * S, mix(col, hexc(0x000000), 0.6))
    neon_text(im, 8 * S, 7 * S, word, px, col)
    # a tube border
    for (x0, y0, x1, y1) in ((3 * S, 3 * S, W - 3 * S, 4 * S), (3 * S, Hb - 4 * S, W - 3 * S, Hb - 3 * S),
                             (3 * S, 3 * S, 4 * S, Hb - 3 * S), (W - 4 * S, 3 * S, W - 3 * S, Hb - 3 * S)):
        frect(im, x0, y0, x1, y1, mix(col, hexc(0xFFFFFF), 0.3))
    wm = W / (20 * S)
    return im, wm, 0.5, col


def billboard(variant):
    ads = [("MIDNIGHT", "RADIO 88.8", 0x4A1440, "pink", "amber"),
           ("TURBO", "AUTO PARTS", 0x14244A, "cyan", "white"),
           ("NEON", "NIGHTS CLUB", 0x2A0A3A, "violet", "pink")]
    a, b, bg, c1, c2 = ads[variant]
    W, H = 104 * S, 80 * S
    im = Image(W, H)
    frect(im, 22 * S, 50 * S, 26 * S, H, hexc(0x302C3A))
    frect(im, 78 * S, 50 * S, 82 * S, H, hexc(0x302C3A))
    vgrad_rect(im, 0, 0, W, 52 * S, hexc(bg), mix(hexc(bg), hexc(0x000000), 0.6))
    # a sunset stripe motif
    for k in range(5):
        y = 28 * S + k * 4 * S
        frect(im, 60 * S, y, 98 * S, y + 2 * S, mix(NEON[c1], hexc(bg), k * 0.18))
    disc(im, 79 * S, 26 * S, 13 * S, mix(NEON[c2], hexc(0xFFFFFF), 0.2))
    for k in range(5):
        frect(im, 64 * S, 26 * S + k * 4 * S, 95 * S, 27 * S + k * 4 * S, hexc(bg))
    paint_text(im, 6 * S, 8 * S, a, 2 * S, NEON[c1], shadow=hexc(0x05030A))
    paint_text(im, 6 * S, 30 * S, b, S + S // 2 if S > 1 else 1, NEON[c2], shadow=hexc(0x05030A))
    frect(im, 0, 0, W, 2 * S, hexc(0xE8E0D0))
    frect(im, 0, 50 * S, W, 52 * S, hexc(0xE8E0D0))
    # the lamps that light it from below
    for x in (20 * S, 52 * S, 84 * S):
        frect(im, x, 52 * S, x + 6 * S, 55 * S, hexc(0x40404C))
    fadd(im, 0, 30 * S, W, 52 * S, hexc(0xFFF0D0), 0.06)
    return im, 9.0, 0.5


def chevron():
    W, H = 32 * S, 48 * S
    im = Image(W, H)
    frect(im, 14 * S, 28 * S, 18 * S, H, hexc(0x404048))
    frect(im, 0, 0, W, 28 * S, hexc(0xE8E0D0))
    frect(im, 0, 0, W, 2 * S, hexc(0xFFFFFF))
    frect(im, 0, 26 * S, W, 28 * S, hexc(0x8A8478))
    r = hexc(0xD02020)
    for k in range(2):
        x = 6 * S + k * 11 * S
        line(im, x, 5 * S, x + 8 * S, 14 * S, 4 * S, r)
        line(im, x + 8 * S, 14 * S, x, 23 * S, 4 * S, r)
    return im, 1.6, 0.5


def gantry():
    """The start/finish gantry; its lights are drawn by the game (countdown)."""
    W, H = 256 * S, 96 * S
    im = Image(W, H)
    steel = hexc(0x34344A)
    for x0 in (6 * S, 242 * S):
        frect(im, x0, 20 * S, x0 + 8 * S, H, steel)
        frect(im, x0, 20 * S, x0 + 2 * S, H, hexc(0x5A5A78))
        for y in range(26 * S, H, 10 * S):
            line(im, x0, y, x0 + 8 * S, y + 8 * S, S, hexc(0x24243A))
    vgrad_rect(im, 0, 14 * S, W, 40 * S, hexc(0x1C1428), hexc(0x0E0A16))
    for (x0, y0, x1, y1) in ((0, 14 * S, W, 16 * S), (0, 38 * S, W, 40 * S)):
        frect(im, x0, y0, x1, y1, NEON["pink"])
    for i in range(16):
        frect(im, 8 * S + i * 15 * S, 4 * S, 16 * S + i * 15 * S, 12 * S, hexc(0xF0F0F0) if i & 1 else hexc(0x202020))
    word = "UNDERGROUND"
    tw = text_w(word, 2 * S)
    neon_text(im, (W - tw) // 2, 20 * S, word, 2 * S, NEON["cyan"])
    for i in range(5):
        disc(im, 96 * S + i * 16 * S, 47 * S, 5 * S, hexc(0x14101C))
        disc(im, 96 * S + i * 16 * S, 47 * S, 4 * S, hexc(0x401010))
    return im, 16.0, 0.5


def barrier_tex():
    """The concrete barrier's face, tiled along the wall (64 x 16 at the game's size)."""
    W, H = 64 * S, 16 * S
    im = Image(W, H)
    for y in range(H):
        for x in range(W):
            n = vnoise(x * 0.3 / S, y * 0.3 / S, 3)
            v = 0.42 + 0.10 * n + 0.10 * (1 - y / H)
            i = y * W + x
            im.r[i], im.g[i], im.b[i], im.a[i] = v * 0.95, v * 0.92, v, 1.0
    frect(im, 0, 0, W, 2 * S, hexc(0xC8C4D0))
    frect(im, 0, H - 2 * S, W, H, hexc(0x3A3640))
    for x in range(0, W, 32 * S):
        frect(im, x, 0, x + S, H, hexc(0x2A2630))
        frect(im, x + 14 * S, 5 * S, x + 18 * S, 8 * S, hexc(0xFF3030))     # a reflector
    return im


def road_tex(zone, seed):
    """Wet asphalt (64 x 32 at the game's size, 16 colours): grain, patches, puddles."""
    W, H = 64 * S, 32 * S
    im = Image(W, H)
    rng = Rng(seed)
    base = {"downtown": 0x2E2A38, "harbor": 0x2C2C34, "highway": 0x302C36}[zone]
    b = hexc(base)
    for y in range(H):
        for x in range(W):
            n = fbm(x * 0.08 / S, y * 0.16 / S, seed, 3)
            g = hash_grain(x // S, y // S, seed)
            k = 0.86 + 0.22 * n + (0.10 if g > 0.93 else 0.0) - (0.08 if g < 0.05 else 0.0)
            # puddles: smooth darker pools with a sky glint
            p = fbm(x * 0.03 / S + 9, y * 0.06 / S, seed + 5, 3)
            i = y * W + x
            c = (b[0] * k, b[1] * k, b[2] * k)
            if p > 0.62:
                c = mix(c, hexc(0x1A1630), 0.55)
                if p > 0.70 and (x // S + y // S) % 5 == 0:
                    c = mix(c, hexc(0x6A4A8A), 0.5)
            im.r[i], im.g[i], im.b[i], im.a[i] = c[0], c[1], c[2], 1.0
    # tar seams
    for k in range(3):
        x = rng.range(0, W)
        for y in range(H):
            xx = int(x + math.sin(y * 0.2 / S + k) * 3 * S) % W
            frect(im, xx, y, xx + S, y + 1, mix(b, hexc(0x000000), 0.45))
    return im


def hash_grain(x, y, s):
    return pxl.hash2(x, y, s)


def ground_tex(zone, seed):
    """What lies beside the road (64 x 32): pavement, quay concrete, verge."""
    W, H = 64 * S, 32 * S
    im = Image(W, H)
    for y in range(H):
        for x in range(W):
            i = y * W + x
            if zone == "downtown":
                # paving slabs with lit joints
                n = vnoise(x * 0.1 / S, y * 0.2 / S, seed)
                c = mix(hexc(0x3A3448), hexc(0x463E54), n)
                if (x // S) % 16 == 0 or (y // S) % 8 == 0:
                    c = mix(c, hexc(0x201C2A), 0.6)
            elif zone == "harbor":
                n = fbm(x * 0.05 / S, y * 0.1 / S, seed, 3)
                c = mix(hexc(0x2A2E34), hexc(0x3A3E44), n)
                if fbm(x * 0.02 / S, y * 0.05 / S, seed + 3, 2) > 0.66:
                    c = mix(c, hexc(0x14161A), 0.5)                    # oil stains
            else:
                n = fbm(x * 0.12 / S, y * 0.3 / S, seed, 3)
                c = mix(hexc(0x14221A), hexc(0x22362A), n)
                if pxl.hash2(x // S, y // S, seed) > 0.96:
                    c = hexc(0x3A4A30)
            im.r[i], im.g[i], im.b[i], im.a[i] = c[0], c[1], c[2], 1.0
    return im


# future tracks: a tunnel wall with lamps, a rock face, a pine, a factory stack
def tunnel_wall():
    W, H = 64 * S, 48 * S
    im = Image(W, H)
    vgrad_rect(im, 0, 0, W, H, hexc(0x3A3440), hexc(0x24202A))
    for y in range(0, H, 8 * S):
        frect(im, 0, y, W, y + S, hexc(0x1A1820))
    frect(im, 24 * S, 6 * S, 40 * S, 10 * S, hexc(0xFFE8B0))
    glow_add(im, 32 * S, 8 * S, 20 * S, hexc(0xFFC070), 0.5)
    return im, 4.0, 0.5


def pine(seed):
    rng = Rng(seed)
    W, H = 40 * S, 80 * S
    im = Image(W, H)
    frect(im, W // 2 - 2 * S, H - 14 * S, W // 2 + 2 * S, H, hexc(0x2A1E14))
    for k in range(7):
        y = H - 14 * S - k * 9 * S
        w = (18 - k * 2.2) * S
        fill_poly(im, [(W / 2 - w, y), (W / 2 + w, y), (W / 2, y - 16 * S)], mix(hexc(0x0E2418), hexc(0x1E3E2A), k / 7))
        line(im, W / 2, y - 16 * S, W / 2 + w * 0.9, y - S, S, hexc(0x2E5A3A))
    return im, 4.0, 0.5


def stack(seed):
    W, H = 40 * S, 120 * S
    im = Image(W, H)
    vgrad_rect(im, 12 * S, 0, 28 * S, H, hexc(0x4A3A3A), hexc(0x2A2024))
    for y in range(8 * S, H, 16 * S):
        frect(im, 12 * S, y, 28 * S, y + 3 * S, hexc(0xD8D0C0) if (y // (16 * S)) % 2 else hexc(0xB02020))
    glow_add(im, 20 * S, 2 * S, 8 * S, hexc(0xFF2020), 1.0)
    return im, 5.0, 0.5


# ---- the build ------------------------------------------------------------------------------------------

def save(folder, name, im):
    im.clamp()
    im.save(os.path.join(folder, name), 4)


def col_meta(c):
    """A colour as a meta point that fits two int16: x = R << 7 | G >> 1, y = B."""
    return ((pxl.to8(c[0]) << 7) | (pxl.to8(c[1]) >> 1), pxl.to8(c[2]))


def build(src_root, jobs=1):
    folder = os.path.join(src_root, "env")
    os.makedirs(folder, exist_ok=True)
    index = {"images": [], "meta": []}

    def add(eid, name, im, fmt="idx8mip", mips=3, keyed=True, **meta):
        save(folder, name, im)
        item = {"id": eid, "file": name, "format": fmt, "mips": mips, "keyed": keyed}
        item.update(meta)
        index["images"].append(item)

    def prop(eid, name, res, extra=None):
        im, wm, ax = res[0], res[1], res[2]
        add(eid, name, im)
        pts = {"wm": (int(round(wm * 100)), 0), "ax": (int(round(ax * 1000)), 0)}
        if extra:
            for k, v in extra.items():
                pts[k] = (int(round(v[0] * 1000)), int(round(v[1] * 1000)))
        index["meta"].append({"id": eid + "/m", "points": pts})

    zones = ("downtown", "harbor", "highway")
    for zi, z in enumerate(zones):
        add("bg/%s/far" % z[:4], "bg_%s_far.png" % z, far_layer(z, 100 + zi), fmt="idx8")
        sk = {"downtown": skyline_downtown, "harbor": skyline_harbor, "highway": skyline_highway}[z](200 + zi)
        add("bg/%s/mid" % z[:4], "bg_%s_mid.png" % z, sk, fmt="idx8")
        add("road/%s" % z[:4], "road_%s.png" % z, road_tex(z, 300 + zi), fmt="idx8mip", keyed=False)
        add("gnd/%s" % z[:4], "ground_%s.png" % z, ground_tex(z, 310 + zi), fmt="idx8mip", keyed=False)
        stops = sky_stops(z)
        index["meta"].append({"id": "sky/%s" % z[:4], "points": {
            "s%d" % i: col_meta(c) for i, c in enumerate(stops)}})
    for v in range(4):
        prop("p/tower%d" % v, "tower%d.png" % v, tower(v, 400 + v))
    for v in range(3):
        prop("p/wareh%d" % v, "warehouse%d.png" % v, warehouse(v, 420 + v))
    for v in range(4):
        im, wm, ax, extra, col = lamp(v)
        prop("p/lamp%d" % v, "lamp%d.png" % v, (im, wm, ax), extra)
        index["meta"][-1]["points"]["col"] = col_meta(col)
    for v in range(2):
        prop("p/palm%d" % v, "palm%d.png" % v, palm(v, 440 + v))
    for v in range(3):
        prop("p/cont%d" % v, "container%d.png" % v, container_stack(v, 450 + v))
    prop("p/crane0", "crane0.png", crane(460))
    for v in range(5):
        im, wm, ax, col = neon_sign(v)
        prop("p/neon%d" % v, "neon%d.png" % v, (im, wm, ax))
        index["meta"][-1]["points"]["col"] = col_meta(col)
    for v in range(3):
        prop("p/bill%d" % v, "billboard%d.png" % v, billboard(v))
    prop("p/chev0", "chevron0.png", chevron())
    prop("p/gantry0", "gantry0.png", gantry())
    add("wall/0", "barrier.png", barrier_tex(), fmt="idx8", keyed=False)
    prop("x/tunnel0", "tunnel_wall.png", tunnel_wall())
    prop("x/pine0", "pine0.png", pine(470))
    prop("x/stack0", "stack0.png", stack(480))
    with open(os.path.join(folder, "index.json"), "w") as f:
        json.dump(index, f, indent=1, sort_keys=True)
        f.write("\n")
    print("env: %d images" % len(index["images"]))
