"""Pocket Underground - the interface's art: screens, the logo, component icons.

Writes assets_src/ui/*.png and index.json; tools/pack_assets.py packs them
into ui.pua. Masters are twice the game's size (536 x 240 screens).

  bg/title     the city at night from a wet street: the title screen
  bg/garage    Grandpa's garage: an old mechanic's workshop at night
  bg/dealer    the dealership's showroom, its turntable and the city outside
  bg/loading   light trails on the highway: the loading screen
  logo         POCKET UNDERGROUND, chrome and neon (keyed)
  icons        the components, 24 x 24 each, in one strip (keyed)

All of it is original: invented signs and names, no real brands.
"""

import json
import math
import os

import pxl
from pxl import Image, Rng, hexc, mix, fbm, vnoise
import envart
from envart import frect, fadd, vgrad_rect, glow_add, shade_mul, neon_text, paint_text, text_w, NEON

S = 2
W, H = 536 * S, 240 * S


def clamp(im):
    im.clamp()
    return im


def opaque(im):
    for i in range(im.w * im.h):
        im.a[i] = 1.0
    return im


def paste_over(dst, src, x0, y0):
    for y in range(src.h):
        ty = y + y0
        if ty < 0 or ty >= dst.h:
            continue
        for x in range(src.w):
            tx = x + x0
            if tx < 0 or tx >= dst.w:
                continue
            j = y * src.w + x
            a = src.a[j]
            if a <= 0.0:
                continue
            dst.blend(ty * dst.w + tx, (src.r[j], src.g[j], src.b[j], 1.0), a)


def sky(im, stops, y1):
    z0, z1, z2, z3 = (hexc(v) for v in stops)
    for y in range(min(y1, im.h)):
        t = y / max(1, y1)
        c = mix(z0, z1, t / 0.45) if t < 0.45 else mix(z1, z2, (t - 0.45) / 0.4) if t < 0.85 else mix(z2, z3, (t - 0.85) / 0.15)
        frect(im, 0, y, im.w, y + 1, c)


def stars(im, rng, n, y1):
    for _ in range(n):
        x, y = rng.below(im.w), rng.below(int(y1))
        b = rng.range(0.3, 1.0)
        frect(im, x, y, x + S, y + S, (0.8 * b, 0.78 * b, 1.0 * b))


def reflect(im, horizon, y1, k=0.45, tint=(0.55, 0.65, 1.0), seed=3, wobble=1.0):
    """A wet street: the scene above, mirrored, darkened and broken up by ripples."""
    for y in range(horizon, y1):
        d = y - horizon
        sy = horizon - 1 - int(d * 1.15)
        if sy < 0:
            sy = 0
        fade = k * (1.0 - d / max(1, (y1 - horizon))) ** 0.6
        wob = int(3 * S * wobble * math.sin(y * 0.7 / S) * (0.3 + d / max(1, y1 - horizon)))
        for x in range(im.w):
            sx = min(im.w - 1, max(0, x + wob))
            j = sy * im.w + sx
            i = y * im.w + x
            n = vnoise(x * 0.02 / S, y * 0.12 / S, seed)
            f = fade * (0.55 + 0.6 * n)
            im.r[i] += im.r[j] * f * tint[0]
            im.g[i] += im.g[j] * f * tint[1]
            im.b[i] += im.b[j] * f * tint[2]


def street(im, y0, y1, base=0x15121E):
    b = hexc(base)
    for y in range(y0, y1):
        t = (y - y0) / max(1, y1 - y0)
        c = mix(mix(b, hexc(0x000000), 0.25), b, t)
        for x in range(im.w):
            n = fbm(x * 0.05 / S, y * 0.2 / S, 7, 2)
            k = 0.85 + 0.3 * n
            i = y * im.w + x
            im.r[i], im.g[i], im.b[i], im.a[i] = c[0] * k, c[1] * k, c[2] * k, 1.0


# ---- the title -----------------------------------------------------------------------------------

def title_bg():
    im = Image(W, H, (0, 0, 0, 1))
    horizon = 168 * S
    sky(im, envart.SKY["downtown"], horizon)
    rng = Rng(77)
    stars(im, rng, 220, horizon * 0.6)
    pxl.disc(im, 470 * S, 30 * S, 13 * S, hexc(0xE8DCC8))
    pxl.disc(im, 476 * S, 26 * S, 11 * S, mix(hexc(0x05030F), hexc(0x1A0B33), 0.2))
    glow_add(im, 470 * S, 30 * S, 40 * S, hexc(0x8060C0), 0.25)
    # the far city, then towers near the street
    far = envart.far_layer("downtown", 101)
    paste_over(im, far, 0, horizon - far.h - 20 * S)
    sk = envart.skyline_downtown(202)
    paste_over(im, sk, -200 * S, horizon - sk.h)
    for v, x in ((0, -40), (2, 70), (1, 420), (3, 500)):
        t = envart.tower(v, 400 + v)[0]
        t2 = pxl.downsample(t, 2)
        paste_over(im, t2, x * S, horizon - t2.h + 6 * S)
    # neon on the street
    for (x, y, s, c) in ((250, 128, "DINER", "cyan"), (300, 145, "OPEN 24H", "pink")):
        neon_text(im, x * S, y * S, s, 2 * S, NEON[c])
    street(im, horizon, H)
    # kerb and the street's lights
    frect(im, 0, horizon, W, horizon + 2 * S, hexc(0x4A4058))
    lamp = pxl.downsample(envart.lamp(0)[0], 2)
    for x in (226 * S, 400 * S):
        paste_over(im, lamp, x, horizon - lamp.h + 4 * S)
    reflect(im, horizon + 2 * S, H, 0.55)
    # a puddle's sheen and the lane line
    for x in range(0, W, 46 * S):
        frect(im, x, 212 * S, x + 24 * S, 214 * S, hexc(0xB8B0A0))
    return opaque(clamp(im))


def chrome_text(im, x, y, s, px, top, mid, bot, edge, glow=None):
    """Letters filled with a chrome gradient, a dark edge and a neon glow behind."""
    cx = x
    cells = []
    for ch in s:
        g = envart.glyph(ch)
        for r, row in enumerate(g):
            for c, v in enumerate(row):
                if v == "#":
                    cells.append((cx + c * px, y + r * px, r))
        cx += (len(g[0]) + 1) * px
    if glow:
        for (gx, gy, r) in cells:
            glow_add(im, gx + px / 2, gy + px / 2, px * 3.0, glow, 0.20, 1.5)
    for (gx, gy, r) in cells:
        frect(im, gx - S, gy - S, gx + px + S, gy + px + S, edge)
    hgt = 7 * px
    for (gx, gy, r) in cells:
        for yy in range(int(gy), int(gy + px)):
            t = (yy - y) / hgt
            c = mix(top, mid, t / 0.5) if t < 0.5 else mix(mid, bot, (t - 0.5) / 0.5)
            if abs(t - 0.5) < 0.04:
                c = mix(c, hexc(0xFFFFFF), 0.6)          # the chrome's horizon line
            frect(im, gx, yy, gx + px, yy + 1, c)
    return cx - x


def logo():
    lw, lh = 300 * S, 70 * S
    im = Image(lw, lh)
    big = 4 * S
    tw = text_w("UNDERGROUND", big)
    x0 = (lw - tw) // 2
    # a speed slash behind the word
    for i in range(6):
        y = 50 * S + i * 2 * S
        frect(im, x0 - 10 * S + i * 6 * S, y, x0 + tw + 10 * S - i * 6 * S, y + S, mix(NEON["pink"], NEON["violet"], i / 6))
    chrome_text(im, x0, 21 * S, "UNDERGROUND", big, hexc(0xE8F8FF), hexc(0x40C8FF), hexc(0x5020A0), hexc(0x080414),
                glow=NEON["cyan"])
    small = 2 * S
    sw = text_w("POCKET", small)
    chrome_text(im, x0 + 2 * S, 2 * S, "POCKET", small, hexc(0xFFF0F8), hexc(0xFF60B0), hexc(0x801850),
                hexc(0x080414), glow=NEON["pink"])
    # the trim at the right of POCKET
    frect(im, x0 + sw + 8 * S, 8 * S, x0 + tw, 9 * S, NEON["pink"])
    frect(im, x0 + sw + 8 * S, 11 * S, x0 + tw - 30 * S, 12 * S, mix(NEON["pink"], hexc(0x000000), 0.4))
    # keep the glow but drop the faint haze (keyed in the game)
    for i in range(lw * lh):
        if im.a[i] < 0.35:
            im.a[i] = 0.0
    return clamp(im)


# ---- Grandpa's garage -----------------------------------------------------------------------------

def bricks(im, x0, y0, x1, y1, rng, base=0x5A2E24):
    b = hexc(base)
    bw, bh = 16 * S, 6 * S
    for y in range(y0, y1, bh):
        off = (bw // 2) if ((y - y0) // bh) % 2 else 0
        for x in range(x0 - off, x1, bw):
            k = rng.range(0.70, 1.05)
            c = (b[0] * k, b[1] * k * rng.range(0.9, 1.05), b[2] * k)
            frect(im, max(x0, x + S), y + S, min(x1, x + bw), min(y1, y + bh), c)
            # a lighter top edge per brick
            frect(im, max(x0, x + S), y + S, min(x1, x + bw), y + 2 * S, mix(c, hexc(0xFFD0A0), 0.15))
        frect(im, x0, y, x1, y + S, hexc(0x2A1E1C))         # the mortar
    # grime and plaster patches
    for y in range(y0, y1):
        for x in range(x0, x1):
            n = fbm(x * 0.01 / S, y * 0.015 / S, 31, 3)
            i = y * im.w + x
            if n > 0.68:
                t = min(1.0, (n - 0.68) * 6)
                im.r[i] = im.r[i] * (1 - t) + 0.42 * t
                im.g[i] = im.g[i] * (1 - t) + 0.38 * t
                im.b[i] = im.b[i] * (1 - t) + 0.34 * t
            k = 0.75 + 0.35 * (1 - (y - y0) / (y1 - y0)) * 0.0 + 0.25 * n
            im.r[i] *= k
            im.g[i] *= k
            im.b[i] *= k


def wrench(im, x, y, ln, c):
    pxl.line(im, x, y, x, y + ln, 2.4 * S, c)
    pxl.disc(im, x, y, 3.2 * S, c)
    pxl.disc(im, x, y - 1.2 * S, 1.6 * S, hexc(0x3A2A20))
    pxl.disc(im, x, y + ln, 2.4 * S, c)


def garage_bg():
    im = Image(W, H, (0, 0, 0, 1))
    rng = Rng(5)
    floor_y = 168 * S
    bricks(im, 0, 0, W, floor_y, rng)
    # the roller door on the right, half open on the night street
    dx0, dx1, dy0 = 392 * S, 524 * S, 34 * S
    frect(im, dx0 - 4 * S, dy0 - 4 * S, dx1 + 4 * S, floor_y, hexc(0x2A2830))
    open_y = 96 * S
    outside = Image(dx1 - dx0, floor_y - open_y, (0, 0, 0, 1))
    sky(outside, envart.SKY["downtown"], outside.h)
    sk = envart.skyline_downtown(206)
    paste_over(outside, sk, -300 * S, outside.h - sk.h + 10 * S)
    frect(outside, 0, outside.h - 14 * S, outside.w, outside.h, hexc(0x121018))
    reflect(outside, outside.h - 14 * S, outside.h, 0.5)
    paste_over(im, outside, dx0, open_y)
    for y in range(dy0, open_y, 3 * S):
        frect(im, dx0, y, dx1, y + 2 * S, hexc(0x6A6C78))
        frect(im, dx0, y + 2 * S, dx1, y + 3 * S, hexc(0x3A3C48))
    frect(im, dx0, open_y - 2 * S, dx1, open_y, hexc(0x8A8C98))
    # the workbench on the left
    bx0, bx1, by = 14 * S, 170 * S, 126 * S
    frect(im, bx0, by, bx1, by + 6 * S, hexc(0x6A4A2C))
    frect(im, bx0, by, bx1, by + S, hexc(0x9A7448))
    for lx in (bx0 + 4 * S, bx1 - 10 * S):
        frect(im, lx, by + 6 * S, lx + 6 * S, floor_y, hexc(0x4A3420))
    frect(im, bx0 + 8 * S, by + 26 * S, bx1 - 8 * S, by + 29 * S, hexc(0x4A3420))
    # a red tool chest under the bench
    frect(im, 100 * S, by + 10 * S, 160 * S, floor_y - 2 * S, hexc(0x9A1C1C))
    for k in range(4):
        y = by + 13 * S + k * 8 * S
        frect(im, 102 * S, y, 158 * S, y + 6 * S, hexc(0xB82A26))
        frect(im, 120 * S, y + 2 * S, 140 * S, y + 3 * S, hexc(0xD8D0C8))
    # the vise and an old radio on the bench
    frect(im, 24 * S, by - 10 * S, 40 * S, by, hexc(0x4A5868))
    frect(im, 20 * S, by - 14 * S, 44 * S, by - 10 * S, hexc(0x5A6878))
    frect(im, 120 * S, by - 16 * S, 152 * S, by, hexc(0x5A3A24))
    frect(im, 124 * S, by - 13 * S, 138 * S, by - 4 * S, hexc(0x2A1C14))
    for k in range(4):
        frect(im, 125 * S, by - 12 * S + k * 2 * S, 137 * S, by - 11 * S + k * 2 * S, hexc(0x7A5A3A))
    pxl.disc(im, 145 * S, by - 9 * S, 3 * S, hexc(0xC89A50))
    glow_add(im, 145 * S, by - 9 * S, 8 * S, hexc(0xFFB050), 0.4)
    # the pegboard and its tools
    px0, px1, py0, py1 = 14 * S, 170 * S, 40 * S, 118 * S
    frect(im, px0, py0, px1, py1, hexc(0x7A6448))
    for y in range(py0 + 4 * S, py1, 7 * S):
        for x in range(px0 + 4 * S, px1, 7 * S):
            frect(im, x, y, x + S, y + S, hexc(0x3A2C1C))
    steel = hexc(0xA8B0BC)
    for k in range(7):
        wrench(im, (26 + k * 9) * S, 50 * S, (20 + k * 3) * S, mix(steel, hexc(0xFFFFFF), 0.1 * (k % 2)))
    # a hammer and a saw
    frect(im, 104 * S, 48 * S, 108 * S, 88 * S, hexc(0x8A5A30))
    frect(im, 96 * S, 46 * S, 116 * S, 54 * S, hexc(0x5A6068))
    pxl.fill_poly(im, [(124 * S, 50 * S), (160 * S, 50 * S), (160 * S, 64 * S), (124 * S, 74 * S)], hexc(0xB8C0C8))
    frect(im, 152 * S, 46 * S, 164 * S, 66 * S, hexc(0x6A3A20))
    # a coil of hose and a tyre on the board
    for r in range(10, 4, -2):
        pxl.disc(im, 136 * S, 98 * S, r * S, hexc(0x2A5A3A) if r % 4 else hexc(0x1E4A2C))
    pxl.disc(im, 136 * S, 98 * S, 4 * S, hexc(0x7A6448))
    # shelves with oil cans (no labels anyone would know)
    sx0, sx1 = 196 * S, 300 * S
    for k, y in enumerate((56 * S, 86 * S)):
        frect(im, sx0, y, sx1, y + 3 * S, hexc(0x5A4A3A))
        x = sx0 + 4 * S
        while x < sx1 - 12 * S:
            cw, chh = rng.range(8, 14) * S, rng.range(10, 18) * S
            col = rng.pick([hexc(0x2A5AA0), hexc(0xC83A2A), hexc(0xE0B030), hexc(0x3A8A4A), hexc(0x8A8A90)])
            frect(im, x, y - chh, x + cw, y, col)
            frect(im, x, y - chh, x + S, y, mix(col, hexc(0xFFFFFF), 0.3))
            frect(im, x + 2 * S, y - chh * 0.6, x + cw - 2 * S, y - chh * 0.35, hexc(0xE8E0D0))
            x += cw + rng.range(2, 6) * S
    # Grandpa's calendar: a hand-drawn car, the month crossed off
    cx0, cy0 = 316 * S, 40 * S
    frect(im, cx0, cy0, cx0 + 52 * S, cy0 + 64 * S, hexc(0xE8E0CC))
    frect(im, cx0, cy0, cx0 + 52 * S, cy0 + 26 * S, hexc(0x4A6A9A))
    pxl.fill_poly(im, [(cx0 + 6 * S, cy0 + 20 * S), (cx0 + 14 * S, cy0 + 12 * S), (cx0 + 34 * S, cy0 + 11 * S),
                       (cx0 + 46 * S, cy0 + 18 * S), (cx0 + 46 * S, cy0 + 22 * S), (cx0 + 6 * S, cy0 + 22 * S)],
                  hexc(0xC82A2A))
    pxl.disc(im, cx0 + 14 * S, cy0 + 22 * S, 3 * S, hexc(0x141418))
    pxl.disc(im, cx0 + 38 * S, cy0 + 22 * S, 3 * S, hexc(0x141418))
    for r in range(5):
        for c in range(7):
            x, y = cx0 + 3 * S + c * 7 * S, cy0 + 30 * S + r * 6 * S
            frect(im, x, y, x + 5 * S, y + 4 * S, hexc(0xC8C0AC))
            if r * 7 + c < 17:
                pxl.line(im, x, y, x + 5 * S, y + 4 * S, S, hexc(0xB02020))
    # a stack of old tyres by the door: rounded sides, tread, a worn highlight
    for k in range(4):
        y = floor_y - (k + 1) * 11 * S
        x0, x1, r = 338 * S, 386 * S, 5 * S
        pxl.fill_poly(im, pxl.ellipse_pts(x0 + r, y + 5 * S, r, 5 * S, a0=math.pi / 2, a1=3 * math.pi / 2) +
                      pxl.ellipse_pts(x1 - r, y + 5 * S, r, 5 * S, a0=-math.pi / 2, a1=math.pi / 2), hexc(0x16161A))
        for tx in range(x0 + 4 * S, x1 - 4 * S, 3 * S):
            frect(im, tx, y + 1 * S, tx + S, y + 9 * S, hexc(0x24242A))
        frect(im, x0 + 3 * S, y + 2 * S, x1 - 3 * S, y + 3 * S, hexc(0x3A3A42))
        frect(im, x0 + r, y + 9 * S, x1 - r, y + 10 * S, hexc(0x060608))
    # Grandpa's sign, painted by hand on a plank
    frect(im, 186 * S, 8 * S, 394 * S, 24 * S, hexc(0x6A4A2A))
    for y in range(8 * S, 24 * S, 4 * S):
        frect(im, 186 * S, y, 394 * S, y + S, hexc(0x5A3C22))
    frect(im, 186 * S, 8 * S, 394 * S, 9 * S, hexc(0x9A7448))
    paint_text(im, 192 * S, 10 * S, "GRANDPA'S GARAGE", 2 * S, hexc(0xF0E0B0), shadow=hexc(0x2A1A0C))
    for x in (190 * S, 389 * S):
        pxl.disc(im, x, 16 * S, 1.5 * S, hexc(0xB8B0A0))
    # the floor: stained concrete, a drain, the lamp's pool
    for y in range(floor_y, H):
        t = (y - floor_y) / (H - floor_y)
        for x in range(W):
            n = fbm(x * 0.03 / S, y * 0.08 / S, 9, 3)
            k = 0.17 + 0.09 * n + 0.05 * t
            i = y * W + x
            im.r[i], im.g[i], im.b[i] = k * 1.0, k * 0.93, k * 0.88
            st = fbm(x * 0.012 / S + 4, y * 0.04 / S, 17, 3)
            if st > 0.62:
                f = min(1.0, (st - 0.62) * 5)
                im.r[i] *= 1 - 0.55 * f
                im.g[i] *= 1 - 0.55 * f
                im.b[i] *= 1 - 0.50 * f
    frect(im, 0, floor_y, W, floor_y + 2 * S, hexc(0x2A2420))
    for x in range(0, W, 120 * S):
        frect(im, x, floor_y + 2 * S, x + S, H, hexc(0x141210))
    # the floor is old and sealed: it mirrors the wall, dimly
    reflect(im, floor_y + 2 * S, H, 0.22, (1.0, 0.9, 0.8), wobble=0.1)
    # the light falls off away from the lamps: night outside, two lamps in here
    lights = ((268 * S, 40 * S, 260 * S, 1.10, (1.0, 0.86, 0.66)), (90 * S, 26 * S, 170 * S, 0.65, (0.85, 0.95, 0.9)),
              (458 * S, 150 * S, 120 * S, 0.35, (0.6, 0.6, 1.0)))
    for y in range(H):
        for x in range(W):
            lr, lg, lb = 0.30, 0.28, 0.34
            for (lx, ly, rad, k, c) in lights:
                d = math.hypot((x - lx) * 0.8, y - ly) / rad
                if d < 1.0:
                    f = k * (1.0 - d) ** 1.6
                    lr += f * c[0]
                    lg += f * c[1]
                    lb += f * c[2]
            i = y * W + x
            im.r[i] *= lr
            im.g[i] *= lg
            im.b[i] *= lb
    # the lights: a tube over the bench, a bulb over the car
    frect(im, 30 * S, 22 * S, 150 * S, 26 * S, hexc(0xE8F0E8))
    glow_add(im, 90 * S, 26 * S, 90 * S, hexc(0xC8E0D0), 0.22, 1.4)
    pxl.line(im, 268 * S, 0, 268 * S, 30 * S, S, hexc(0x202020))
    pxl.fill_poly(im, [(258 * S, 30 * S), (278 * S, 30 * S), (284 * S, 38 * S), (252 * S, 38 * S)], hexc(0x3A4A3A))
    pxl.disc(im, 268 * S, 39 * S, 3 * S, hexc(0xFFF0C0))
    # the bulb's cone onto the floor where the car stands
    for y in range(40 * S, H):
        t = (y - 40 * S) / (H - 40 * S)
        hw = (12 + 150 * t) * S
        for x in range(int(268 * S - hw), int(268 * S + hw)):
            if 0 <= x < W:
                e = abs(x - 268 * S) / hw
                k = (1 - e * e) * 0.10 * (1.0 - 0.4 * t)
                im.add(y * W + x, hexc(0xFFD8A0), k)
    glow_add(im, 268 * S, 205 * S, 170 * S, hexc(0xFFC080), 0.22, 1.8)
    glow_add(im, 268 * S, 40 * S, 30 * S, hexc(0xFFE0A0), 0.5)
    # a vignette
    for y in range(H):
        for x in range(W):
            dx, dy = (x - W / 2) / (W / 2), (y - H / 2) / (H / 2)
            k = 1.0 - 0.30 * min(1.0, (dx * dx + dy * dy) * 0.6)
            i = y * W + x
            im.r[i] *= k
            im.g[i] *= k
            im.b[i] *= k
    return opaque(clamp(im))


# ---- the dealership -------------------------------------------------------------------------------

def dealer_bg():
    im = Image(W, H, (0, 0, 0, 1))
    floor_y = 150 * S
    # the city through the glass wall
    sky(im, envart.SKY["harbor"], floor_y)
    rng = Rng(19)
    stars(im, rng, 120, 60 * S)
    sk = envart.skyline_harbor(220)
    paste_over(im, sk, -100 * S, floor_y - sk.h)
    sk2 = envart.skyline_downtown(221)
    paste_over(im, sk2, -500 * S, floor_y - sk2.h + 20 * S)
    shade_mul(im, 0, 0, W, floor_y, 0.75)
    # the glass: mullions and a reflection streak
    for x in range(0, W, 67 * S):
        frect(im, x, 0, x + 4 * S, floor_y, hexc(0x1A1A24))
        frect(im, x + 4 * S, 0, x + 5 * S, floor_y, hexc(0x4A4A5A))
    for y in range(floor_y):
        for x in range(W):
            d = (x - y * 0.6 - 120 * S) % (260 * S)
            if d < 22 * S:
                im.add(y * W + x, (0.6, 0.7, 0.9), 0.05)
    frect(im, 0, 0, W, 10 * S, hexc(0x0C0A12))
    # the ceiling's spotlights
    for x in range(40 * S, W, 76 * S):
        frect(im, x - 6 * S, 10 * S, x + 6 * S, 13 * S, hexc(0xE8E8F0))
        glow_add(im, x, 13 * S, 22 * S, hexc(0xD0D8FF), 0.4)
    # the showroom's sign (an invented name)
    neon_text(im, 150 * S, 20 * S, "MIDNIGHT MOTORS", 3 * S, NEON["pink"])
    # the floor: polished, mirroring the glass
    for y in range(floor_y, H):
        t = (y - floor_y) / (H - floor_y)
        for x in range(W):
            i = y * W + x
            c = (0.06 + 0.05 * t, 0.055 + 0.05 * t, 0.08 + 0.06 * t)
            im.r[i], im.g[i], im.b[i] = c
    reflect(im, floor_y, H, 0.6, (0.8, 0.8, 1.0), wobble=0.15)
    # floor tiles' joints
    for x in range(-W, 2 * W, 60 * S):
        pts = []
        for y in range(floor_y, H, S):
            t = (y - floor_y) / (H - floor_y)
            xx = int(W / 2 + (x - W / 2) * (0.35 + 0.65 * t * 1.8))
            if 0 <= xx < W:
                fadd(im, xx, y, xx + S, y + S, (1, 1, 1), 0.05)
    # the turntable: a disc of light where the car will stand
    cx, cy = 268 * S, 200 * S
    pxl.disc(im, cx, cy, 170 * S, (0.10, 0.10, 0.14, 1.0), ry=26 * S)
    pxl.disc(im, cx, cy, 164 * S, (0.16, 0.16, 0.22, 1.0), ry=23 * S)
    for k in range(48):
        a = k / 48 * 2 * math.pi
        x, y = cx + math.cos(a) * 167 * S, cy + math.sin(a) * 24.5 * S
        frect(im, x - S, y - S, x + S, y + S, NEON["cyan"] if k % 2 else hexc(0xFFFFFF))
    glow_add(im, cx, cy - 10 * S, 160 * S, hexc(0xA0B8FF), 0.20, 1.6)
    # the spot cones onto the turntable
    for sx in (150 * S, 386 * S):
        for y in range(14 * S, int(cy)):
            t = (y - 14 * S) / (cy - 14 * S)
            hw = (6 + 70 * t) * S
            mid = sx + (cx - sx) * t
            for x in range(int(mid - hw), int(mid + hw)):
                if 0 <= x < W:
                    e = abs(x - mid) / hw
                    im.add(y * W + x, hexc(0xE0E8FF), (1 - e * e) * 0.045)
    return opaque(clamp(im))


# ---- loading ----------------------------------------------------------------------------------------

def loading_bg():
    im = Image(W, H, (0, 0, 0, 1))
    horizon = 120 * S
    sky(im, envart.SKY["highway"], horizon)
    rng = Rng(41)
    stars(im, rng, 160, horizon * 0.7)
    sk = envart.skyline_highway(231)
    paste_over(im, sk, -50 * S, horizon - sk.h)
    for y in range(horizon, H):
        frect(im, 0, y, W, y + 1, mix(hexc(0x0E0C16), hexc(0x1C1826), (y - horizon) / (H - horizon)))
    # the road and its light trails, converging on the horizon
    vx = W / 2
    for (xb, c, k) in ((-0.9, hexc(0xFF3030), 0.9), (-0.55, hexc(0xFF5040), 0.6), (0.55, hexc(0xFFF0D0), 0.7),
                       (0.9, hexc(0xFFE0A0), 0.9), (0.0, hexc(0xE8E0D0), 0.3)):
        for y in range(horizon, H):
            t = (y - horizon) / (H - horizon)
            x = vx + xb * t * W * 0.62
            w = max(S, 3 * S * t)
            for xx in range(int(x - w * 3), int(x + w * 3)):
                if 0 <= xx < W:
                    e = abs(xx - x) / (w * 3)
                    im.add(y * W + xx, c, k * (1 - e) ** 2 * (0.3 + 0.7 * t))
    glow_add(im, vx, horizon, 120 * S, hexc(0xFF6080), 0.25, 1.5)
    return opaque(clamp(im))


# ---- icons --------------------------------------------------------------------------------------------

ICONS = ("engine", "turbo", "intake", "exhaust", "ecu", "gearbox", "tyres", "brakes", "suspension", "weight",
         "nos", "body", "spoiler", "rims", "paint", "neon")


def icon(name):
    n = 24 * S
    im = Image(n, n)
    c1, c2, c3 = hexc(0xE8ECF8), hexc(0x8A94B0), hexc(0x36E2FF)
    hot = hexc(0xFF3C9A)
    m = n / 24.0

    def R(x0, y0, x1, y1, c):
        frect(im, x0 * m, y0 * m, x1 * m, y1 * m, c)

    def D(x, y, r, c):
        pxl.disc(im, x * m, y * m, r * m, c)

    def L(x0, y0, x1, y1, t, c):
        pxl.line(im, x0 * m, y0 * m, x1 * m, y1 * m, t * m, c)

    if name == "engine":
        R(5, 8, 19, 18, c2); R(6, 9, 18, 17, c1); R(8, 5, 16, 8, c2); R(2, 11, 5, 15, c2); R(19, 11, 22, 15, c2)
        for x in (8, 11, 14):
            R(x, 10, x + 2, 16, c2)
    elif name == "turbo":
        D(12, 12, 9, c2); D(12, 12, 7, c1)
        for k in range(6):
            a = k / 6 * 2 * math.pi
            L(12, 12, 12 + math.cos(a) * 6, 12 + math.sin(a) * 6, 1.6, c2)
        D(12, 12, 2, c3); R(18, 3, 23, 8, c2)
    elif name == "intake":
        D(12, 13, 8, c2); D(12, 13, 6, c1)
        for k in range(5):
            R(7 + k * 2.2, 9, 8 + k * 2.2, 17, c2)
        R(10, 2, 14, 6, c2)
    elif name == "exhaust":
        R(2, 9, 16, 15, c2); R(2, 10, 16, 14, c1); D(18, 12, 5, c2); D(18, 12, 3, hexc(0x202028))
        D(21, 12, 2, hexc(0xFF8030))
    elif name == "ecu":
        R(5, 5, 19, 19, c2); R(7, 7, 17, 17, hexc(0x1A1E2C)); R(9, 9, 15, 15, c3)
        for k in range(4):
            R(2, 7 + k * 3, 5, 8 + k * 3, c1); R(19, 7 + k * 3, 22, 8 + k * 3, c1)
    elif name == "gearbox":
        for x, y in ((6, 6), (12, 6), (18, 6), (6, 18), (12, 18)):
            D(x, y, 2.2, c1)
        L(6, 6, 6, 18, 2, c2); L(12, 6, 12, 18, 2, c2); L(18, 6, 18, 12, 2, c2); L(6, 12, 18, 12, 2, c2)
        D(12, 12, 2.6, c3)
    elif name == "tyres":
        D(12, 12, 10, hexc(0x1A1A20)); D(12, 12, 9, hexc(0x2A2A32))
        for k in range(12):
            a = k / 12 * 2 * math.pi
            L(12 + math.cos(a) * 7.5, 12 + math.sin(a) * 7.5, 12 + math.cos(a) * 9.5, 12 + math.sin(a) * 9.5, 1.2, c2)
        D(12, 12, 5.5, c1); D(12, 12, 2, c2)
    elif name == "brakes":
        D(12, 12, 9, c2); D(12, 12, 7.5, c1)
        for k in range(8):
            a = k / 8 * 2 * math.pi
            D(12 + math.cos(a) * 5, 12 + math.sin(a) * 5, 0.9, c2)
        D(12, 12, 3, c2)
        pxl.fill_poly(im, [(14 * m, 2 * m), (22 * m, 6 * m), (22 * m, 14 * m), (17 * m, 12 * m), (14 * m, 6 * m)], hot)
    elif name == "suspension":
        for k in range(6):
            L(7, 5 + k * 2.6, 17, 6.3 + k * 2.6, 1.8, c1)
        R(10, 2, 14, 5, c2); R(10, 19, 14, 22, c2); R(11, 4, 13, 20, c2)
    elif name == "weight":
        pxl.fill_poly(im, [(6 * m, 8 * m), (18 * m, 8 * m), (21 * m, 21 * m), (3 * m, 21 * m)], c2)
        pxl.fill_poly(im, [(7 * m, 9 * m), (17 * m, 9 * m), (19.5 * m, 20 * m), (4.5 * m, 20 * m)], c1)
        D(12, 6, 3, c2); D(12, 6, 1.5, hexc(0x000000, 0.0))
        R(9, 13, 15, 15, c2)
    elif name == "nos":
        R(8, 6, 16, 22, c3); R(9, 7, 15, 21, hexc(0x2A6AE0)); R(10, 2, 14, 6, c2); R(6, 2, 18, 4, c2)
        R(10, 10, 14, 17, c1)
    elif name == "body":
        pxl.fill_poly(im, [(2 * m, 16 * m), (5 * m, 11 * m), (9 * m, 8 * m), (16 * m, 8 * m), (20 * m, 11 * m),
                           (22 * m, 13 * m), (22 * m, 17 * m), (2 * m, 17 * m)], c1)
        pxl.fill_poly(im, [(7 * m, 11 * m), (10 * m, 9 * m), (15 * m, 9 * m), (18 * m, 11 * m)], hexc(0x2A3450))
        D(7, 17, 3, hexc(0x1A1A20)); D(18, 17, 3, hexc(0x1A1A20))
        R(2, 14, 22, 15, hot)
    elif name == "spoiler":
        R(2, 7, 22, 10, c1); R(2, 7, 22, 8, hexc(0xFFFFFF)); R(6, 10, 8, 18, c2); R(16, 10, 18, 18, c2)
        R(1, 5, 3, 12, c2); R(21, 5, 23, 12, c2); R(3, 18, 21, 20, c2)
    elif name == "rims":
        D(12, 12, 10, c2); D(12, 12, 8.5, c1)
        for k in range(5):
            a = k / 5 * 2 * math.pi - math.pi / 2
            L(12, 12, 12 + math.cos(a) * 7.5, 12 + math.sin(a) * 7.5, 2.6, c2)
        D(12, 12, 2.4, c3)
    elif name == "paint":
        pxl.fill_poly(im, [(4 * m, 6 * m), (14 * m, 6 * m), (14 * m, 20 * m), (4 * m, 20 * m)], c2)
        R(5, 7, 13, 19, hot); R(5, 7, 13, 10, hexc(0xFF90C8))
        R(7, 2, 11, 6, c1); L(14, 9, 20, 6, 1.5, c1); D(20.5, 5.5, 1.6, c1)
        for k in range(5):
            D(19 + (k % 2) * 2, 8 + k * 1.6, 0.6, hot)
    elif name == "neon":
        pxl.fill_poly(im, [(2 * m, 12 * m), (6 * m, 8 * m), (18 * m, 8 * m), (22 * m, 12 * m), (22 * m, 14 * m),
                           (2 * m, 14 * m)], c2)
        D(7, 14, 2.6, hexc(0x1A1A20)); D(17, 14, 2.6, hexc(0x1A1A20))
        for k in range(4):
            glow_add(im, 12 * m, 19 * m, (10 - k * 2) * m, c3, 0.5)
        R(4, 17, 20, 18, c3)
    im.clamp()
    return im


def icon_strip():
    """The master strip (twice the size) and the game's: halved, hard edges, a dark outline
    drawn at the game's size so it stays one crisp pixel."""
    n = 24 * S
    strip = Image(n * len(ICONS), n)
    for k, name in enumerate(ICONS):
        paste_over(strip, icon(name), k * n, 0)
    game = pxl.downsample(strip, S)
    for i in range(game.w * game.h):
        game.a[i] = 1.0 if game.a[i] >= 0.45 else 0.0
    game = pxl.outline(game, hexc(0x06040C))
    return strip, game


# ---- the build ------------------------------------------------------------------------------------------

def build(src_root, jobs=1):
    folder = os.path.join(src_root, "ui")
    os.makedirs(folder, exist_ok=True)
    index = {"images": [], "meta": []}

    def add(eid, name, im, fmt="idx8", keyed=False, master=2):
        im.clamp()
        im.save(os.path.join(folder, name), 4)
        index["images"].append({"id": eid, "file": name, "format": fmt, "keyed": keyed, "master": master})

    jobs_list = [("bg/title", "bg_title.png", title_bg), ("bg/garage", "bg_garage.png", garage_bg),
                 ("bg/dealer", "bg_dealer.png", dealer_bg), ("bg/loading", "bg_loading.png", loading_bg)]
    if jobs > 1:
        from multiprocessing import Pool
        with Pool(min(jobs, len(jobs_list))) as pool:
            ims = pool.map(_run, [j[2].__name__ for j in jobs_list])
    else:
        ims = [j[2]() for j in jobs_list]
    for (eid, name, _), im in zip(jobs_list, ims):
        add(eid, name, im)
    add("logo", "logo.png", logo(), keyed=True)
    master, game = icon_strip()
    master.clamp()
    master.save(os.path.join(folder, "icons_master.png"), 4)      # kept for larger screens, not packed
    add("icons", "icons.png", game, keyed=True, master=1)
    index["meta"].append({"id": "icons/m", "points": {"n": (len(ICONS), 24)}})
    with open(os.path.join(folder, "index.json"), "w") as f:
        json.dump(index, f, indent=1, sort_keys=True)
        f.write("\n")
    print("ui: %d images" % len(index["images"]))


def _run(fname):
    return globals()[fname]()


if __name__ == "__main__":
    build(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets_src"), 4)
