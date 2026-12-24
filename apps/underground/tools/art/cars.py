"""
Pocket Underground - the five cars and the traffic, as 3D models

Every car is original: the shapes follow the brief's period inspirations
(see docs/GAME_DESIGN.md) without any real maker's badge, logo or exact
design. Dimensions are metres; z is forward, the body centred on z = 0.

Each class gives the loft keyframes (carlib.section's parameters), the
wheels, the extra parts and the decals that make it recognisable.
"""
import math

import r3d
import carlib
from pxl import Rng
from carlib import (Car, M_PAINT, M_TRIM, M_GLASS, M_CHROME, M_LENS, M_HEAD, M_PLATE, M_GRILLE, M_EXHAUST,
                    M_CARBON, M_AMBER, M_REVERSE, M_RUBBER, M_METAL, M_HOLE, M_INTERIOR)


def rrect(ax, y, x0, y0, x1, y1, r=0.0):
    """Inside a rounded rectangle (in |x|, y)."""
    if ax < x0 or ax > x1 or y < y0 or y > y1:
        return False
    if r <= 0:
        return True
    cx = min(max(ax, x0 + r), x1 - r)
    cy = min(max(y, y0 + r), y1 - r)
    return (ax - cx) ** 2 + (y - cy) ** 2 <= r * r


def ellipse_in(ax, y, cx, cy, rx, ry):
    return ((ax - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1.0


def frac(v):
    return v - math.floor(v)


# glyphs for the number plates: 3x5, original
PLATE_FONT = {
    "0": ("###", "#.#", "#.#", "#.#", "###"), "1": (".#.", "##.", ".#.", ".#.", "###"),
    "2": ("###", "..#", "###", "#..", "###"), "3": ("###", "..#", ".##", "..#", "###"),
    "4": ("#.#", "#.#", "###", "..#", "..#"), "5": ("###", "#..", "###", "..#", "###"),
    "6": ("###", "#..", "###", "#.#", "###"), "7": ("###", "..#", ".#.", ".#.", ".#."),
    "8": ("###", "#.#", "###", "#.#", "###"), "9": ("###", "#.#", "###", "..#", "###"),
    "P": ("###", "#.#", "###", "#..", "#.."), "U": ("#.#", "#.#", "#.#", "#.#", "###"),
    "D": ("##.", "#.#", "#.#", "#.#", "##."), "K": ("#.#", "#.#", "##.", "#.#", "#.#"),
    "M": ("#.#", "###", "###", "#.#", "#.#"), "S": ("###", "#..", "###", "..#", "###"),
    "T": ("###", ".#.", ".#.", ".#.", ".#."), "G": ("###", "#..", "#.#", "#.#", "###"),
    "R": ("##.", "#.#", "##.", "#.#", "#.#"), "-": ("...", "...", "###", "...", "..."),
    " ": ("...", "...", "...", "...", "..."),
}


def plate(x, y, x0, y0, w, h, text):
    """A number plate centred at x = 0: (M_PLATE, ink?)."""
    u = (x - (x0)) / w
    v = (y0 + h - y) / h
    if u < 0 or u > 1 or v < 0 or v > 1:
        return None
    if u < 0.04 or u > 0.96 or v < 0.08 or v > 0.92:
        return (M_PLATE, True) if (u < 0.02 or u > 0.98 or v < 0.04 or v > 0.96) else (M_PLATE, False)
    n = len(text)
    cw = 0.92 / (n * 4 - 1)
    gx = (u - 0.04) / cw
    ci = int(gx // 4)
    col = int(gx % 4)
    row = int((v - 0.22) / 0.56 * 5)
    if 0 <= ci < n and col < 3 and 0 <= row < 5:
        g = PLATE_FONT.get(text[ci], PLATE_FONT[" "])
        if g[row][col] == "#":
            return (M_PLATE, True)
    return (M_PLATE, False)


def mirror_parts(car, z, side_len=0.15, h=0.075, d=0.09, name="mirror"):
    """Door mirrors at station z: attached at the foot of the side glass."""
    pr = car.params(z)
    x0 = pr["wg"] - 0.02
    x1 = max(x0 + side_len, pr["wsh"] + 0.05)
    y0 = pr["ysh"] + 0.035
    out = []
    for sx in (-1, 1):
        a, b = (x0, x1) if sx > 0 else (-x1, -x0)
        m = r3d.box_mesh(a, y0, z - d / 2, b, y0 + h, z + d / 2, name, "mirror")
        out.append((name, m))
    return out


def wing_parts(span, y, z, chord, thick=0.035, upright_h=0.16, upright_x=0.55, name="wing", pitch=0.10,
               endplates=True):
    m = r3d.airfoil_mesh(-span, span, z + chord * 0.5, chord, y, thick, name, "wing", pitch=pitch)
    out = [(name, m)]
    for sx in (-1, 1):
        x = sx * upright_x
        out.append((name, r3d.box_mesh(x - 0.018, y - upright_h, z - 0.04, x + 0.018, y, z + 0.04, name, "upright")))
        if endplates:
            ex = sx * (span + 0.008)
            out.append((name, r3d.box_mesh(ex - 0.006, y - 0.045, z - chord * 0.45, ex + 0.006, y + 0.03,
                                           z + chord * 0.45, name, "endplate")))
    return out


def exhaust_parts(tips, r=0.035, depth=0.14):
    out = []
    for (x, y, z) in tips:
        out.append(("exhaust", r3d.cylinder_mesh((x, y, z + depth), (x, y, z), r, "exhaust", "pipe", segs=12)))
    return out


class Generic(Car):
    """Common decal pieces, the body kits' surfaces and the damage."""

    def surface(self, p, n, fn, tag):
        mat = Car.surface(self, p, n, fn, tag)
        if self.kit and tag[0] == "body":
            mat = self.kit_surface(mat, p, n, fn, tag[1])
        if self.damage and tag[0] in ("body", "mirror", "spoiler", "hoop", "roofwing"):
            mat = self.damage_surface(mat, p, n, fn, tag[1])
        return mat

    def kit_surface(self, mat, p, n, fn, band):
        x, y, z = p
        pr = self.params(z)
        # the skirts and lips are painted: they replace the black sills
        if band in ("side", "under") and y < pr["yb"] + 0.09 and mat[0] == M_TRIM:
            return (M_PAINT, 0.85)
        if fn[2] < -0.5 and y < pr["yb"] + 0.05 and abs(x) < 0.6:
            return (M_CARBON,) if frac(abs(x) / 0.12) > 0.22 else (M_TRIM, 2.0)     # the diffuser
        if fn[2] > 0.5 and y < pr["yb"] + 0.035:
            return (M_CARBON,)                                                     # the front splitter
        if self.kit == 2 and band == "side":
            for (zw, r) in self.axles:
                d = math.hypot(z - zw, y - r)
                if r + 0.04 < d < r + 0.075 and y > r * 0.6:
                    return (M_PAINT, 0.55)                                         # the flare's lip
        return mat

    def damage_surface(self, mat, p, n, fn, band):
        x, y, z = p
        lvl = self.damage
        # damage gathers on the corners and the flanks
        ends = max(carlib.smooth(abs(self.zf - 0.9), abs(self.zf), abs(z)), 0.35 + 0.0 * x)
        k = carlib.vnoise(z * 5.0 + x * 3.7 + 11.0, y * 5.0 + x * 1.9, 77)
        if mat[0] == M_PAINT:
            # scratches: a few thin strokes, keyed to the face they lie on
            if self.on_scratch(p, n):
                return (M_METAL, (0.55, 0.55, 0.58))
            # dents: the shade dips in blotches
            thr = 0.84 - 0.05 * lvl - 0.06 * ends
            if k > thr:
                dip = min(1.0, (k - thr) / 0.06)
                return (M_PAINT, mat[1] * (1.0 - (0.16 + 0.06 * lvl) * dip))
            # grime low on the body
            if lvl == 2 and y < 0.45:
                return (M_PAINT, mat[1] * (0.80 + 0.15 * carlib.vnoise(z * 8, y * 8, 3)))
            return mat
        if mat[0] in (M_LENS, M_HEAD, M_AMBER, M_REVERSE) and lvl == 2:
            crack = abs(frac(x * 9.0 + y * 13.0 + carlib.vnoise(x * 6, y * 6, 9) * 2.0) - 0.5)
            if crack < 0.06:
                return (M_TRIM, 0.7)
        return mat

    def scratches(self):
        """Explicit strokes per face: (face, u0, v0, du, dv, len2, half_width)."""
        if getattr(self, "_scr", None) is not None:
            return self._scr
        rng = Rng(9100 + 17 * self.damage + int(abs(self.zf) * 100))
        out = []
        for _ in range(9 * self.damage):
            face = rng.pick(["l", "r", "l", "r", "rear", "front"])
            if face in ("l", "r"):
                # along the flank, mostly near the ends
                t = rng.rand()
                t = t * t * 0.5 if rng.rand() < 0.5 else 1.0 - t * t * 0.5
                u = self.zr + 0.2 + (self.zf - self.zr - 0.4) * t
                v = 0.38 + rng.rand() * 0.35
                ln = 0.10 + rng.rand() * 0.30
            else:
                u = (rng.rand() - 0.5) * 1.3
                v = 0.30 + rng.rand() * 0.45
                ln = 0.06 + rng.rand() * 0.18
            a = (rng.rand() - 0.5) * 0.7
            du, dv = math.cos(a) * ln, math.sin(a) * ln
            out.append((face, u - du / 2, v - dv / 2, du, dv, du * du + dv * dv, 0.0045 + rng.rand() * 0.004))
        self._scr = out
        return out

    def on_scratch(self, p, n):
        x, y, z = p
        if abs(n[0]) > 0.55:
            face, u, v = ("r" if x > 0 else "l"), z, y
        elif n[2] < -0.55:
            face, u, v = "rear", x, y
        elif n[2] > 0.55:
            face, u, v = "front", x, y
        else:
            return False
        for (f, u0, v0, du, dv, l2, hw) in self.scratches():
            if f != face:
                continue
            t = ((u - u0) * du + (v - v0) * dv) / l2
            if t < 0.0 or t > 1.0:
                continue
            ex, ey = u - (u0 + du * t), v - (v0 + dv * t)
            w = hw * (0.4 + 0.6 * math.sin(t * math.pi))     # thinner towards the ends
            if ex * ex + ey * ey < w * w:
                return True
        return False

    def extra_surface(self, p, n, fn, tag):
        part, band = tag
        if part == "mirror":
            if self.mirror_paint and fn[2] > 0.5:
                return (M_PAINT, 0.95)
            if fn[2] < -0.5:
                return (M_GLASS, 0.8)
            return (M_PAINT, 1.0) if self.mirror_paint else (M_TRIM, 1.2)
        if part == "exhaust":
            if band == "pipe_cap":
                r = math.hypot(p[0] - self.exh_center(p)[0], p[1] - self.exh_center(p)[1])
                return (M_EXHAUST,) if r > 0.024 else (M_HOLE,)
            return (M_CHROME,)
        if part in ("wing", "spoiler"):
            return self.wing_surface(p, n, fn, band)
        if part == "kit":
            return (M_PAINT, 0.95)
        return (M_TRIM,)

    def wing_surface(self, p, n, fn, band):
        if band == "upright":
            return (M_TRIM, 1.2)
        if band == "endplate":
            return (M_CARBON,) if self.wing_carbon else (M_TRIM, 0.9)
        return (M_CARBON,) if self.wing_carbon else (M_PAINT, 1.0)

    wing_carbon = False
    mirror_paint = True

    def exh_center(self, p):
        best = None
        for e in self.exhausts:
            d = (p[0] - e[0]) ** 2 + (p[1] - e[1]) ** 2
            if best is None or d < best[0]:
                best = (d, e)
        return best[1] if best else (0.0, 0.0, 0.0)

    # aftermarket parts shared by every car: spoilers and kits
    def spoiler_parts(self):
        z = self.zr + 0.22
        y = self.params(z)["yd"]
        if self.spoiler == 1:            # a ducktail lip on the boot
            pr = self.params(z)
            m = r3d.airfoil_mesh(-pr["wsh"] * 0.92, pr["wsh"] * 0.92, z + 0.10, 0.20, y + 0.015, 0.03, "spoiler",
                                 "wing", pitch=0.35)
            return [("spoiler", m)]
        if self.spoiler == 2:            # a street wing on short uprights
            return wing_parts(0.78, y + 0.17, z, 0.20, upright_h=0.15, upright_x=0.50, name="spoiler", pitch=0.08)
        if self.spoiler == 3:            # a tall GT wing with end plates
            return wing_parts(0.86, y + 0.30, z - 0.04, 0.27, thick=0.04, upright_h=0.28, upright_x=0.42,
                              name="spoiler", pitch=0.12)
        return []


# ---- Chronos D88: the stainless wedge from 1981 -------------------------------------------------

class Chronos(Generic):
    name = "chronos"
    mirror_paint = False
    length = 4.23
    paint = (0.58, 0.61, 0.66)
    finish = "brushed"
    wheelbase = 2.41
    wheel_z = 0.06
    track = 1.58
    wheel_r = (0.300, 0.318)
    wheel_w = 0.21
    sharp = [0.74, -0.96]
    keys = [
        dict(z=-2.115, yb=0.30, wb=0.80, ys=0.46, ws=0.855, ysh=0.83, wsh=0.85, yd=0.88, crown=0.010, rc=0.03,
             wg=0.55, wr=0.45, yr=0.88, rcrown=0.0, tuck=0.6),
        dict(z=-2.06, yb=0.24, wb=0.86, ys=0.50, ws=0.905, ysh=0.855, wsh=0.885, yd=0.915),
        dict(z=-1.78, yb=0.20, wb=0.88, ys=0.52, ws=0.925, ysh=0.865, wsh=0.90, yd=0.945, wg=0.60, wr=0.50,
             yr=0.945, rcrown=0.0),
        dict(z=-1.15, yb=0.19, wb=0.885, ys=0.52, ws=0.93, ysh=0.865, wsh=0.905, yd=0.945, wg=0.66, wr=0.54,
             yr=0.945, rcrown=0.0),
        dict(z=-0.96, yb=0.19, wb=0.885, ys=0.52, ws=0.93, ysh=0.865, wsh=0.905, yd=0.94, wg=0.70, wr=0.56,
             yr=0.955, rcrown=0.0),
        dict(z=-0.45, yb=0.19, wb=0.885, ys=0.52, ws=0.93, ysh=0.86, wsh=0.90, yd=0.89, wg=0.75, wr=0.59,
             yr=1.140, rcrown=0.015, crown=0.01),
        dict(z=0.05, yb=0.19, ys=0.51, ws=0.928, ysh=0.835, wsh=0.895, yd=0.87, wg=0.75, wr=0.59, yr=1.140,
             rcrown=0.015),
        dict(z=0.74, yb=0.19, ys=0.50, ws=0.925, ysh=0.80, wsh=0.895, yd=0.85, wg=0.72, wr=0.60, yr=0.85,
             rcrown=0.0, crown=0.012),
        dict(z=1.30, yb=0.20, ys=0.48, ws=0.92, ysh=0.74, wsh=0.895, yd=0.79, wg=0.70, wr=0.60, yr=0.79),
        dict(z=1.95, yb=0.22, wb=0.86, ys=0.45, ws=0.89, ysh=0.665, wsh=0.875, yd=0.705),
        dict(z=2.115, yb=0.30, wb=0.80, ys=0.44, ws=0.83, ysh=0.62, wsh=0.82, yd=0.655, crown=0.005, wg=0.55,
             wr=0.45, yr=0.655),
    ]
    exhausts = ((-0.42, 0.25, -2.12), (-0.30, 0.25, -2.12))
    lamps = ((-0.62, 0.70, -2.12), (0.62, 0.70, -2.12))

    def __init__(self, **kw):
        super().__init__(**kw)
        self.interior = [(-0.46, 0.84, -0.28, -0.20, 1.04, -0.14), (0.20, 0.84, -0.28, 0.46, 1.04, -0.14)]

    def rims_style(self):
        return [("turbine", (0.74, 0.75, 0.78)), ("5spoke", (0.80, 0.80, 0.84)), ("mesh", (0.70, 0.70, 0.72)),
                ("turbine", (0.92, 0.86, 0.60))][self.rims]

    def extra_parts(self):
        return mirror_parts(self, 0.60, h=0.065, d=0.08) + exhaust_parts(self.exhausts) + self.spoiler_parts()

    def rear(self, ax, y, p, n):
        # the black bumper and its plate
        if y < 0.50:
            pl = plate(p[0], y, -0.25, 0.345, 0.50, 0.12, "D88")
            if pl:
                return pl
            if self.gap(y, 0.47, 0.006):
                return (M_TRIM, 0.6)
            return (M_TRIM, 1.0 + 0.3 * (y > 0.40))
        # the light band across the tail: lamps, reversing lamps, a grille between
        if 0.60 < y < 0.79 and ax < 0.82:
            if ax < 0.27:
                if frac((y - 0.60) / 0.024) < 0.35:
                    return (M_GRILLE, 3.0)
                return (M_GRILLE,)
            cell_w = 0.11
            k = (ax - 0.27) / cell_w
            if frac(k) < 0.07 or frac((y - 0.60) / 0.095) < 0.08:
                return (M_TRIM, 0.5)
            ci = int(k)
            if ci == 0:
                return (M_REVERSE, 1.0 if y > 0.695 else 0.9) if y > 0.695 else (M_AMBER, 1.0)
            cell = 0.85 + 0.25 * frac(k * 3.0)
            return (M_LENS, cell)
        if self.gap(y, 0.795, 0.008) or self.gap(y, 0.595, 0.006):
            return (M_PAINT, 0.35)
        return None

    def front(self, ax, y, p, n):
        if y < 0.47:
            if 0.30 < y < 0.40 and 0.50 < ax < 0.72:
                return (M_AMBER, 0.9)
            if 0.31 < y < 0.39 and ax < 0.38:
                return (M_GRILLE,)
            return (M_TRIM, 1.0)
        if 0.49 < y < 0.62:
            if 0.34 < ax < 0.79:
                q = ax < 0.565
                if self.gap(ax, 0.565, 0.012):
                    return (M_TRIM, 0.5)
                return (M_HEAD, 0.9 + 0.2 * q)
            if ax < 0.30:
                return (M_GRILLE, 1.0 + 1.5 * (frac((y - 0.49) / 0.026) < 0.3))
        return None

    def side(self, ax, y, z, p, n, pr):
        if y < 0.33 and z < 1.95 and z > -1.95:
            return (M_TRIM, 0.9)                     # the black sills
        if self.gap(y, 0.52, 0.007):
            return (M_PAINT, 0.45)                   # the crease along the flanks
        # the doors: hinged in the roof, so the gap runs up into it
        if (self.gap(z, 0.86) or self.gap(z, -0.48)) and y > 0.33:
            return (M_PAINT, 0.30)
        if self.gap(y, 0.335, 0.006) and -0.48 < z < 0.86:
            return (M_PAINT, 0.30)
        # side markers
        if 0.46 < y < 0.50 and 1.80 < z < 1.95:
            return (M_AMBER, 1.0)
        if 0.46 < y < 0.50 and -1.98 < z < -1.86:
            return (M_LENS, 1.0)
        if 0.55 < y < 0.62 and -1.62 < z < -1.42:
            # the intake slats behind the doors
            if frac((y - 0.55) / 0.023) < 0.5:
                return (M_TRIM, 0.6)
        return None

    def side_glass(self, p, n, pr):
        z, y = p[2], p[1]
        if -0.42 < z < 0.66:
            # a black frame, the fixed lower pane and the small opening one
            if self.gap(z, -0.42, 0.03) or self.gap(z, 0.66, 0.03):
                return (M_TRIM, 0.7)
            if self.gap(y, pr["ysh"] + (pr["yr"] - pr["ysh"]) * 0.48, 0.012) and z < 0.25:
                return (M_TRIM, 0.7)
            return (M_GLASS,)
        return (M_PAINT, 0.98)                       # the stainless sail panel

    def cabin_glass(self, p, n, pr):
        z, ax = p[2], abs(p[0])
        if z > 0.06:
            # the windscreen and its black surround
            if ax > pr["wr"] - 0.03:
                return (M_TRIM, 0.7)
            return (M_GLASS,)
        if z < -0.48:
            # the louvres over the engine cover: eight black slats
            if ax > pr["wr"] - 0.03 or z < -0.93 or z > -0.52:
                return (M_PAINT, 0.95)
            if frac((z + 0.52) / 0.10) < 0.55:
                return (M_TRIM, 0.35)
            return (M_PAINT, 1.25)
        if self.gap(z, -0.47, 0.012) or self.gap(z, 0.05, 0.012):
            return (M_PAINT, 0.35)
        return None

    def top(self, ax, y, z, p, n, pr):
        # the bonnet: its gaps and the cowl at the screen
        if z > 0.74:
            if self.gap(ax, 0.63, 0.006) and 0.78 < z < 2.0:
                return (M_PAINT, 0.35)
            if 0.74 < z < 0.84 and ax < 0.62:
                return (M_TRIM, 0.7 + 0.4 * (frac(ax / 0.04) < 0.5))
            if self.gap(z, 1.98, 0.006):
                return (M_PAINT, 0.35)
        if -1.95 < z < -0.98:
            # the engine cover: its gaps and a row of vents
            if self.gap(ax, 0.60, 0.006) or self.gap(z, -1.95, 0.006) or self.gap(z, -0.99, 0.006):
                return (M_PAINT, 0.35)
            if ax < 0.45 and -1.20 < z < -1.04 and frac(ax / 0.05) < 0.45:
                return (M_TRIM, 0.6)
        return None


CARS = {"chronos": Chronos}


# ---- Kairo EK-R: the light, high-revving hatch -----------------------------------------------

class Kairo(Generic):
    name = "kairo"
    length = 4.18
    paint = (0.95, 0.74, 0.08)
    finish = "gloss"
    wheelbase = 2.62
    wheel_z = -0.07
    track = 1.475
    wheel_r = (0.295, 0.295)
    wheel_w = 0.195
    sharp = [0.85, -1.76]
    keys = [
        dict(z=-2.09, yb=0.32, wb=0.72, ys=0.52, ws=0.79, ysh=0.86, wsh=0.78, yd=0.92, crown=0.01, rc=0.05,
             wg=0.62, wr=0.55, yr=0.92, rcrown=0.0, tuck=0.65),
        dict(z=-2.03, yb=0.26, wb=0.77, ys=0.52, ws=0.825, ysh=0.87, wsh=0.805, yd=0.935, wg=0.64, wr=0.55,
             yr=0.99),
        dict(z=-1.76, yb=0.22, wb=0.80, ys=0.51, ws=0.845, ysh=0.865, wsh=0.82, yd=0.92, wg=0.70, wr=0.57,
             yr=1.265, rcrown=0.02),
        dict(z=-1.38, yb=0.20, ws=0.8475, ys=0.50, ysh=0.86, wsh=0.82, yd=0.89, wg=0.735, wr=0.59, yr=1.31),
        dict(z=-0.70, yb=0.20, ws=0.847, ys=0.50, ysh=0.855, wsh=0.82, yd=0.89, wg=0.745, wr=0.60, yr=1.345),
        dict(z=0.20, yb=0.20, ws=0.845, ys=0.50, ysh=0.85, wsh=0.82, yd=0.89, wg=0.745, wr=0.60, yr=1.36,
             rcrown=0.02),
        dict(z=0.85, ys=0.49, ws=0.843, ysh=0.83, wsh=0.82, yd=0.88, wg=0.73, wr=0.62, yr=0.88, rcrown=0.0,
             crown=0.015),
        dict(z=1.24, yb=0.21, ys=0.48, ws=0.84, ysh=0.77, wsh=0.815, yd=0.81, wg=0.70, wr=0.60, yr=0.81),
        dict(z=1.95, yb=0.24, wb=0.78, ys=0.47, ws=0.82, ysh=0.69, wsh=0.79, yd=0.725, crown=0.02),
        dict(z=2.09, yb=0.29, wb=0.72, ys=0.45, ws=0.77, ysh=0.65, wsh=0.75, yd=0.68, wg=0.55, wr=0.45,
             yr=0.68, rc=0.07),
    ]
    exhausts = ((0.46, 0.27, -2.10),)
    lamps = ((-0.68, 0.78, -2.09), (0.68, 0.78, -2.09))

    def __init__(self, **kw):
        super().__init__(**kw)
        self.interior = [(-0.50, 0.86, -0.30, -0.22, 1.10, -0.16), (0.22, 0.86, -0.30, 0.50, 1.10, -0.16),
                         (-0.55, 0.86, -1.10, 0.55, 0.98, -0.95)]

    def rims_style(self):
        return [("5spoke", (0.82, 0.82, 0.86)), ("mesh", (0.85, 0.85, 0.88)), ("6spoke", (0.20, 0.20, 0.22)),
                ("dish", (0.80, 0.80, 0.84))][self.rims]

    def extra_parts(self):
        pr = self.params(-1.74)
        roof_wing = r3d.airfoil_mesh(-0.60, 0.60, -1.68, 0.24, pr["yr"] + 0.004, 0.035, "roofwing", "wing",
                                     pitch=-0.30)
        return (mirror_parts(self, 0.72) + exhaust_parts(self.exhausts)
                + ([("roofwing", roof_wing)] if self.spoiler == 0 else []) + self.spoiler_parts())

    def extra_surface(self, p, n, fn, tag):
        if tag[0] == "roofwing":
            return (M_PAINT, 1.0)
        return Generic.extra_surface(self, p, n, fn, tag)

    def rear(self, ax, y, p, n):
        if y < 0.34:
            return (M_TRIM, 0.9)
        if y < 0.56:
            pl = plate(p[0], y, -0.26, 0.40, 0.52, 0.12, "EK-R")
            if pl:
                return pl
            if 0.44 < y < 0.48 and 0.55 < ax < 0.74:
                return (M_LENS, 0.7)                 # bumper reflectors
            if self.gap(y, 0.555, 0.007):
                return (M_PAINT, 0.35)
            return None
        # the corner lamps, tall: lamp over indicator over reversing lamp
        if 0.56 < ax < 0.79 and 0.60 < y < 0.90:
            if self.gap(ax, 0.56, 0.008) or self.gap(y, 0.60, 0.008):
                return (M_TRIM, 0.6)
            if y > 0.74:
                return (M_LENS, 0.9 + 0.25 * (frac(y / 0.03) < 0.5))
            if y > 0.67:
                return (M_AMBER, 1.0)
            return (M_REVERSE, 1.0)
        if 0.58 < y < 0.88 and ax < 0.54:
            if 0.62 < y < 0.70 and ax < 0.12:
                return (M_CHROME,)                   # the badge
            if self.gap(y, 0.88, 0.008) or self.gap(ax, 0.54, 0.008):
                return (M_PAINT, 0.35)
        return None

    def cabin_glass(self, p, n, pr):
        z, ax = p[2], abs(p[0])
        if z < -1.76 or z > 0.20:
            if ax > pr["wr"] - 0.035:
                return (M_TRIM, 0.7)
            if z < -1.76 and p[1] < pr["yd"] + 0.05:
                return (M_PAINT, 1.0)
            return (M_GLASS,)
        return None

    def side_glass(self, p, n, pr):
        z, y = p[2], p[1]
        if -1.70 < z < 0.80:
            if self.gap(z, -0.30, 0.04) or self.gap(z, -1.70, 0.025) or self.gap(z, 0.80, 0.03):
                return (M_TRIM, 0.6)
            if y > pr["yr"] - 0.035:
                return (M_TRIM, 0.6)
            return (M_GLASS,)
        return (M_PAINT, 1.0)

    def front(self, ax, y, p, n):
        if y < 0.36:
            if ax < 0.50 and y > 0.27:
                return (M_GRILLE,)
            return (M_TRIM, 0.9)
        if 0.48 < y < 0.62:
            if 0.36 < ax < 0.76:
                d = (ax - 0.36) / 0.40
                top = 0.62 - 0.05 * d
                if y < top:
                    if ax > 0.68 and y < 0.54:
                        return (M_AMBER, 1.0)
                    return (M_HEAD, 0.9 + 0.25 * (frac(ax / 0.07) < 0.5))
            if ax < 0.30 and 0.50 < y < 0.58:
                if ax < 0.06 and 0.52 < y < 0.56:
                    return (M_CHROME,)
                return (M_GRILLE, 1.0 + 1.2 * (frac((y - 0.50) / 0.02) < 0.35))
        if self.gap(y, 0.44, 0.007):
            return (M_PAINT, 0.35)
        return None

    def side(self, ax, y, z, p, n, pr):
        if y < 0.27 and -1.95 < z < 1.95:
            return (M_TRIM, 1.0)
        if (self.gap(z, 0.80) or self.gap(z, -0.32)) and 0.30 < y:
            return (M_PAINT, 0.30)
        if self.gap(y, 0.30, 0.006) and -0.32 < z < 0.80:
            return (M_PAINT, 0.30)
        if 0.72 < y < 0.75 and -0.24 < z < -0.12:
            return (M_TRIM, 0.6)                     # the door handle
        if 0.46 < y < 0.49 and 1.65 < z < 1.80:
            return (M_AMBER, 1.0)
        return None

    def top(self, ax, y, z, p, n, pr):
        if z > 0.85:
            if self.gap(ax, 0.66, 0.006) and 0.9 < z < 2.0:
                return (M_PAINT, 0.35)
            if self.gap(z, 2.00, 0.006):
                return (M_PAINT, 0.35)
            if 0.85 < z < 0.93:
                return (M_TRIM, 0.8)
        return None


# ---- Mizuno Roadster: the small, light two-seater ------------------------------------------------

class Mizuno(Generic):
    name = "mizuno"
    length = 3.97
    paint = (0.80, 0.05, 0.06)
    finish = "gloss"
    wheelbase = 2.265
    wheel_z = 0.0725
    track = 1.41
    wheel_r = (0.288, 0.288)
    wheel_w = 0.185
    sharp = [0.80, -0.80]
    keys = [
        dict(z=-1.985, yb=0.30, wb=0.68, ys=0.45, ws=0.75, ysh=0.70, wsh=0.73, yd=0.755, crown=0.03, rc=0.08,
             wg=0.58, wr=0.50, yr=0.755, rcrown=0.0, tuck=0.8),
        dict(z=-1.88, yb=0.24, wb=0.76, ys=0.46, ws=0.805, ysh=0.735, wsh=0.785, yd=0.795),
        dict(z=-1.06, yb=0.18, wb=0.79, ys=0.46, ws=0.8375, ysh=0.75, wsh=0.81, yd=0.80, crown=0.035,
             wg=0.64, wr=0.53, yr=0.80),
        dict(z=-0.80, ys=0.46, ws=0.835, ysh=0.75, wsh=0.81, yd=0.80, wg=0.66, wr=0.55, yr=0.80, rcrown=0.0),
        dict(z=-0.42, ys=0.455, ws=0.83, ysh=0.735, wsh=0.805, yd=0.785, wg=0.68, wr=0.53, yr=1.195,
             rcrown=0.03),
        dict(z=0.15, ys=0.45, ws=0.83, ysh=0.73, wsh=0.805, yd=0.78, wg=0.68, wr=0.53, yr=1.215, rcrown=0.03),
        dict(z=0.80, ys=0.45, ws=0.83, ysh=0.72, wsh=0.80, yd=0.775, wg=0.66, wr=0.58, yr=0.775, rcrown=0.0),
        dict(z=1.205, yb=0.19, ys=0.44, ws=0.835, ysh=0.665, wsh=0.80, yd=0.70, wg=0.62, wr=0.55, yr=0.70),
        dict(z=1.85, yb=0.21, wb=0.74, ys=0.40, ws=0.80, ysh=0.56, wsh=0.76, yd=0.60, crown=0.04),
        dict(z=1.985, yb=0.25, wb=0.64, ys=0.38, ws=0.70, ysh=0.50, wsh=0.66, yd=0.545, wg=0.50, wr=0.42,
             yr=0.545, rc=0.12),
    ]
    exhausts = ((0.42, 0.24, -1.99), (0.52, 0.24, -1.99))
    lamps = ((-0.58, 0.61, -1.985), (0.58, 0.61, -1.985))

    def __init__(self, **kw):
        super().__init__(**kw)
        self.interior = [(-0.48, 0.80, -0.62, -0.22, 1.02, -0.50), (0.22, 0.80, -0.62, 0.48, 1.02, -0.50)]

    def rims_style(self):
        return [("6spoke", (0.80, 0.80, 0.84)), ("5spoke", (0.86, 0.86, 0.90)), ("dish", (0.80, 0.80, 0.84)),
                ("mesh", (0.90, 0.78, 0.40))][self.rims]

    def extra_parts(self):
        return mirror_parts(self, 0.64, h=0.065, d=0.08) + exhaust_parts(self.exhausts, 0.03) \
            + self.spoiler_parts()

    def rear(self, ax, y, p, n):
        if y < 0.33:
            return (M_TRIM, 0.9)
        if 0.40 < y < 0.53:
            pl = plate(p[0], y, -0.24, 0.415, 0.48, 0.11, "MZ-89")
            if pl:
                return pl
        # the soft-cornered lamp units: red outside, amber and white inside
        if rrect(ax, y, 0.34, 0.555, 0.74, 0.665, 0.04):
            if not rrect(ax, y, 0.35, 0.565, 0.73, 0.655, 0.035):
                return (M_CHROME,)
            if ax > 0.52:
                return (M_LENS, 0.9 + 0.3 * (frac((ax - 0.52) / 0.05) < 0.5))
            if ax > 0.43:
                return (M_AMBER, 1.0)
            return (M_REVERSE, 1.0)
        if self.gap(y, 0.385, 0.006):
            return (M_PAINT, 0.35)
        return None

    def cabin_glass(self, p, n, pr):
        z, ax = p[2], abs(p[0])
        if z > 0.15:
            if ax > pr["wr"] - 0.03:
                return (M_CHROME,) if ax > pr["wr"] - 0.012 else (M_TRIM, 0.6)
            return (M_GLASS,)
        # the soft top: black cloth with its seams; a small rear window
        if -0.78 < z < -0.48 and ax < 0.34 and p[1] > 0.88:
            return (M_GLASS, 0.6)
        seam = frac((z + 0.42) / 0.20) < 0.06
        return (M_TRIM, 0.85 if seam else 1.25)

    def side_glass(self, p, n, pr):
        z = p[2]
        if -0.30 < z < 0.75:
            if self.gap(z, 0.75, 0.03):
                return (M_CHROME,)
            return (M_GLASS,)
        if -0.80 < z <= -0.30:
            return (M_TRIM, 1.2)                     # the top's quarter
        return (M_PAINT, 1.0)

    def front(self, ax, y, p, n):
        if y < 0.42 and ax < 0.42:
            if 0.28 < y < 0.39 and rrect(ax, y, 0.0, 0.28, 0.40, 0.39, 0.05):
                return (M_GRILLE, 1.0 + 1.3 * (frac((y - 0.28) / 0.022) < 0.3))
        if y < 0.27:
            return (M_TRIM, 0.9)
        if 0.40 < y < 0.45 and 0.46 < ax < 0.64:
            return (M_AMBER, 1.0)
        return None

    def side(self, ax, y, z, p, n, pr):
        if (self.gap(z, 0.78) or self.gap(z, -0.36)) and 0.26 < y:
            return (M_PAINT, 0.30)
        if 0.43 < y < 0.46 and 1.66 < z < 1.80:
            return (M_AMBER, 1.0)
        if 0.43 < y < 0.46 and -1.88 < z < -1.76:
            return (M_LENS, 1.0)
        return None

    def top(self, ax, y, z, p, n, pr):
        if z > 0.80:
            # the pop-up lamps, folded flush: their outlines in the bonnet
            if 1.30 < z < 1.66 and 0.44 < ax < 0.70:
                if ax < 0.452 or ax > 0.688 or z < 1.312 or z > 1.648:
                    return (M_PAINT, 0.30)
            if self.gap(ax, 0.36, 0.006) and 0.85 < z < 1.85 and not (1.30 < z < 1.66):
                return (M_PAINT, 0.38)
            if 0.80 < z < 0.86:
                return (M_TRIM, 0.7)
        if -1.80 < z < -0.86 and (self.gap(ax, 0.62, 0.006) or self.gap(z, -1.80, 0.006)):
            return (M_PAINT, 0.35)
        return None


# ---- Shinobi S13: the long-bonnet coupe that slides -------------------------------------------------

class Shinobi(Generic):
    name = "shinobi"
    length = 4.47
    paint = (0.33, 0.20, 0.48)
    finish = "metallic"
    wheelbase = 2.475
    wheel_z = 0.0475
    track = 1.465
    wheel_r = (0.300, 0.300)
    wheel_w = 0.195
    sharp = [0.95, -1.22]
    keys = [
        dict(z=-2.235, yb=0.32, wb=0.74, ys=0.48, ws=0.80, ysh=0.84, wsh=0.80, yd=0.90, crown=0.02, rc=0.05,
             wg=0.60, wr=0.52, yr=0.90, rcrown=0.0, tuck=0.65),
        dict(z=-2.10, yb=0.24, wb=0.80, ys=0.50, ws=0.835, ysh=0.86, wsh=0.82, yd=0.93),
        dict(z=-1.22, yb=0.19, ys=0.50, ws=0.845, ysh=0.86, wsh=0.82, yd=0.94, wg=0.70, wr=0.54, yr=0.94),
        dict(z=-0.40, ys=0.49, ws=0.845, ysh=0.84, wsh=0.82, yd=0.89, wg=0.72, wr=0.56, yr=1.29, rcrown=0.02),
        dict(z=0.25, ys=0.49, ws=0.845, ysh=0.83, wsh=0.82, yd=0.88, wg=0.72, wr=0.56, yr=1.29, rcrown=0.02),
        dict(z=0.95, ys=0.48, ws=0.843, ysh=0.80, wsh=0.82, yd=0.865, wg=0.72, wr=0.60, yr=0.865, rcrown=0.0),
        dict(z=1.285, yb=0.20, ys=0.47, ws=0.84, ysh=0.77, wsh=0.82, yd=0.82, wg=0.70, wr=0.60, yr=0.82,
             crown=0.02),
        dict(z=2.10, yb=0.23, wb=0.80, ys=0.45, ws=0.83, ysh=0.66, wsh=0.81, yd=0.70),
        dict(z=2.235, yb=0.30, wb=0.74, ys=0.42, ws=0.78, ysh=0.62, wsh=0.76, yd=0.66, wg=0.55, wr=0.45,
             yr=0.66, rc=0.06),
    ]
    exhausts = ((0.48, 0.26, -2.24),)
    lamps = ((-0.60, 0.75, -2.235), (0.60, 0.75, -2.235))

    def __init__(self, **kw):
        super().__init__(**kw)
        self.interior = [(-0.50, 0.86, -0.20, -0.22, 1.10, -0.06), (0.22, 0.86, -0.20, 0.50, 1.10, -0.06)]

    def rims_style(self):
        return [("dish", (0.76, 0.76, 0.80)), ("mesh", (0.88, 0.88, 0.90)), ("5spoke", (0.20, 0.20, 0.22)),
                ("6spoke", (0.85, 0.72, 0.35))][self.rims]

    def extra_parts(self):
        return mirror_parts(self, 0.82) + exhaust_parts(self.exhausts, 0.04) \
            + self.spoiler_parts()

    def rear(self, ax, y, p, n):
        if y < 0.34:
            return (M_TRIM, 0.9)
        if 0.40 < y < 0.52:
            pl = plate(p[0], y, -0.26, 0.405, 0.52, 0.115, "S-13")
            if pl:
                return pl
        if 0.68 < y < 0.82 and ax < 0.79:
            if ax > 0.42:
                # slim lamps with fine ribs, an amber stripe on the inner edge
                if self.gap(y, 0.68, 0.006) or self.gap(y, 0.82, 0.006):
                    return (M_TRIM, 0.6)
                if ax < 0.48:
                    return (M_AMBER, 1.0)
                if y < 0.715 and ax < 0.60:
                    return (M_REVERSE, 1.0)
                return (M_LENS, 0.9 + 0.3 * (frac((y - 0.68) / 0.028) < 0.4))
            # the garnish between them
            if ax < 0.08 and 0.73 < y < 0.77:
                return (M_CHROME,)
            return (M_LENS, 0.45)
        if self.gap(y, 0.86, 0.007) or self.gap(y, 0.58, 0.006):
            return (M_PAINT, 0.35)
        return None

    def cabin_glass(self, p, n, pr):
        z, ax = p[2], abs(p[0])
        if z > 0.25 or z < -0.40:
            if ax > pr["wr"] - 0.03:
                return (M_TRIM, 0.7)
            return (M_GLASS,)
        return None

    def side_glass(self, p, n, pr):
        z, y = p[2], p[1]
        if -1.05 < z < 0.88:
            if self.gap(z, -0.22, 0.035) or self.gap(z, 0.88, 0.03):
                return (M_TRIM, 0.6)
            if y > pr["yr"] - 0.03:
                return (M_TRIM, 0.6)
            return (M_GLASS,)
        return (M_PAINT, 1.0)

    def front(self, ax, y, p, n):
        if y < 0.38:
            if ax < 0.55 and 0.27 < y < 0.36:
                return (M_GRILLE,)
            return (M_TRIM, 0.9)
        if 0.53 < y < 0.62 and 0.38 < ax < 0.77:
            # slim lamps with two projectors
            for cx in (0.48, 0.62):
                if (ax - cx) ** 2 + (y - 0.575) ** 2 < 0.035 ** 2:
                    return (M_HEAD, 1.3)
            if ax > 0.71:
                return (M_AMBER, 1.0)
            return (M_HEAD, 0.7)
        if ax < 0.34 and 0.55 < y < 0.60:
            return (M_GRILLE, 1.8)
        if self.gap(y, 0.47, 0.007):
            return (M_PAINT, 0.35)
        return None

    def side(self, ax, y, z, p, n, pr):
        if y < 0.27 and -2.10 < z < 2.10:
            return (M_TRIM, 1.0)
        if (self.gap(z, 0.92) or self.gap(z, -0.30)) and 0.30 < y:
            return (M_PAINT, 0.30)
        if self.gap(y, 0.60, 0.005):
            return (M_PAINT, 0.6)
        if 0.73 < y < 0.76 and -0.20 < z < -0.08:
            return (M_TRIM, 0.6)
        return None

    def top(self, ax, y, z, p, n, pr):
        if z > 0.95:
            if self.gap(ax, 0.68, 0.006) and 1.0 < z < 2.10:
                return (M_PAINT, 0.35)
            if self.gap(z, 2.12, 0.006):
                return (M_PAINT, 0.35)
            if 0.95 < z < 1.02:
                return (M_TRIM, 0.8)
        if -2.10 < z < -1.24:
            if self.gap(ax, 0.66, 0.006) or self.gap(z, -1.26, 0.006):
                return (M_PAINT, 0.35)
        return None


# ---- Tora GT-R: the twin-turbo grand tourer ----------------------------------------------------------

class Tora(Generic):
    name = "tora"
    length = 4.52
    paint = (0.96, 0.38, 0.05)
    finish = "metallic"
    wheelbase = 2.55
    wheel_z = -0.015
    track = 1.52
    wheel_r = (0.320, 0.320)
    wheel_w = 0.24
    sharp = [0.85, -1.30]
    keys = [
        dict(z=-2.26, yb=0.30, wb=0.76, ys=0.50, ws=0.83, ysh=0.79, wsh=0.81, yd=0.835, crown=0.04, rc=0.09,
             wg=0.60, wr=0.50, yr=0.835, rcrown=0.0, tuck=0.75),
        dict(z=-2.12, yb=0.22, wb=0.83, ys=0.52, ws=0.885, ysh=0.835, wsh=0.865, yd=0.88),
        dict(z=-1.30, yb=0.19, wb=0.85, ys=0.50, ws=0.905, ysh=0.82, wsh=0.86, yd=0.89, crown=0.045,
             wg=0.68, wr=0.52, yr=0.89, rcrown=0.0),
        dict(z=-0.45, ys=0.49, ws=0.89, ysh=0.80, wsh=0.85, yd=0.85, wg=0.72, wr=0.55, yr=1.27, rcrown=0.045,
             gbulge=0.10),
        dict(z=0.15, ys=0.48, ws=0.885, ysh=0.79, wsh=0.85, yd=0.84, wg=0.72, wr=0.56, yr=1.275,
             rcrown=0.045),
        dict(z=0.85, ys=0.47, ws=0.89, ysh=0.76, wsh=0.85, yd=0.835, wg=0.72, wr=0.62, yr=0.835, rcrown=0.0),
        dict(z=1.26, yb=0.19, ys=0.46, ws=0.905, ysh=0.72, wsh=0.86, yd=0.77, wg=0.70, wr=0.60, yr=0.77),
        dict(z=2.10, yb=0.20, wb=0.80, ys=0.42, ws=0.86, ysh=0.58, wsh=0.82, yd=0.62, crown=0.05),
        dict(z=2.26, yb=0.24, wb=0.70, ys=0.38, ws=0.78, ysh=0.50, wsh=0.74, yd=0.54, wg=0.52, wr=0.42,
             yr=0.54, rc=0.11),
    ]
    exhausts = ((0.50, 0.26, -2.27),)
    lamps = ((-0.60, 0.67, -2.26), (0.60, 0.67, -2.26))
    wing_carbon = False

    def __init__(self, **kw):
        super().__init__(**kw)
        self.interior = [(-0.50, 0.84, -0.30, -0.22, 1.08, -0.16), (0.22, 0.84, -0.30, 0.50, 1.08, -0.16)]

    def rims_style(self):
        return [("5spoke", (0.80, 0.80, 0.84)), ("6spoke", (0.18, 0.18, 0.20)), ("mesh", (0.86, 0.86, 0.90)),
                ("dish", (0.82, 0.82, 0.86))][self.rims]

    def extra_parts(self):
        out = mirror_parts(self, 0.70, d=0.10) + exhaust_parts(self.exhausts, 0.055)
        if self.spoiler == 0:
            # the stock hoop wing: tall uprights out at the corners
            out += wing_parts(0.78, 1.07, -1.98, 0.20, thick=0.032, upright_h=0.21, upright_x=0.72, name="hoop",
                              pitch=0.06, endplates=False)
        return out + self.spoiler_parts()

    def extra_surface(self, p, n, fn, tag):
        if tag[0] == "hoop":
            return (M_PAINT, 1.0)
        return Generic.extra_surface(self, p, n, fn, tag)

    def rear(self, ax, y, p, n):
        if y < 0.33:
            if ax < 0.55 and y < 0.30 and frac(ax / 0.09) < 0.25:
                return (M_TRIM, 2.0)                 # diffuser fins
            return (M_TRIM, 0.9)
        if 0.37 < y < 0.50:
            pl = plate(p[0], y, -0.26, 0.38, 0.52, 0.115, "TR-6")
            if pl:
                return pl
        # four round lamps in dark housings
        if 0.38 < ax < 0.81 and 0.595 < y < 0.745:
            for cx in (0.50, 0.69):
                d = math.hypot(ax - cx, y - 0.67)
                if d < 0.068:
                    if d > 0.060:
                        return (M_CHROME,)
                    if cx == 0.50 and d < 0.028:
                        return (M_REVERSE, 1.0)
                    return (M_LENS, 1.25 if d < 0.040 else 0.85)
            return (M_LENS, 0.30)
        if ax < 0.38 and 0.62 < y < 0.72:
            if ax < 0.10 and 0.65 < y < 0.69:
                return (M_CHROME,)
            return (M_LENS, 0.35)
        if self.gap(y, 0.56, 0.006) or self.gap(y, 0.78, 0.007):
            return (M_PAINT, 0.35)
        return None

    def cabin_glass(self, p, n, pr):
        z, ax = p[2], abs(p[0])
        if z > 0.15 or z < -0.45:
            if ax > pr["wr"] - 0.03:
                return (M_TRIM, 0.7)
            return (M_GLASS,)
        return None

    def side_glass(self, p, n, pr):
        z, y = p[2], p[1]
        if -1.05 < z < 0.78:
            if self.gap(z, 0.78, 0.03) or self.gap(z, -1.05, 0.02):
                return (M_TRIM, 0.6)
            if y > pr["yr"] - 0.03:
                return (M_TRIM, 0.6)
            return (M_GLASS,)
        return (M_PAINT, 1.0)

    def front(self, ax, y, p, n):
        if y < 0.42:
            if ax < 0.46 and 0.24 < y < 0.40:
                return (M_GRILLE, 1.0 + 1.0 * (frac((y - 0.24) / 0.025) < 0.25))
            if 0.55 < ax < 0.72 and 0.30 < y < 0.36:
                return (M_GRILLE,)
            return None
        if 0.44 < y < 0.53 and 0.34 < ax < 0.75:
            for cx in (0.44, 0.55, 0.66):
                if (ax - cx) ** 2 + (y - 0.485) ** 2 < 0.034 ** 2:
                    return (M_HEAD, 1.3)
            return (M_HEAD, 0.6)
        return None

    def side(self, ax, y, z, p, n, pr):
        if (self.gap(z, 0.82) or self.gap(z, -0.35)) and 0.28 < y:
            return (M_PAINT, 0.30)
        if y < 0.24 and -2.0 < z < 2.0:
            return (M_TRIM, 1.0)
        if 0.40 < y < 0.43 and 1.78 < z < 1.92:
            return (M_AMBER, 1.0)
        return None

    def top(self, ax, y, z, p, n, pr):
        if z > 0.85:
            if self.gap(ax, 0.64, 0.006) and 0.9 < z < 2.10:
                return (M_PAINT, 0.35)
            if 1.45 < z < 1.75 and ax < 0.16 and frac(ax / 0.04) < 0.5:
                return (M_TRIM, 0.6)                 # the bonnet vents
            if 0.85 < z < 0.92:
                return (M_TRIM, 0.8)
        if -2.15 < z < -1.32 and (self.gap(ax, 0.68, 0.006) or self.gap(z, -1.34, 0.006)):
            return (M_PAINT, 0.35)
        return None


CARS.update({"kairo": Kairo, "mizuno": Mizuno, "shinobi": Shinobi, "tora": Tora})


# ---- traffic -------------------------------------------------------------------------------------

class Sedan(Generic):
    """A plain four-door saloon of the period."""
    name = "sedan"
    paint = (0.35, 0.38, 0.44)
    finish = "gloss"
    wheelbase = 2.65
    wheel_z = 0.0
    track = 1.50
    wheel_r = (0.300, 0.300)
    wheel_w = 0.19
    sharp = [0.95, -1.25]
    keys = [
        dict(z=-2.30, yb=0.33, wb=0.74, ys=0.52, ws=0.80, ysh=0.86, wsh=0.80, yd=0.92, crown=0.015, rc=0.05,
             wg=0.62, wr=0.55, yr=0.92, rcrown=0.0, tuck=0.6),
        dict(z=-2.18, yb=0.26, wb=0.80, ys=0.52, ws=0.85, ysh=0.88, wsh=0.83, yd=0.95),
        dict(z=-1.25, yb=0.21, ys=0.52, ws=0.865, ysh=0.88, wsh=0.84, yd=0.96, wg=0.72, wr=0.58, yr=0.96),
        dict(z=-0.55, ys=0.51, ws=0.865, ysh=0.87, wsh=0.84, yd=0.92, wg=0.75, wr=0.62, yr=1.40, rcrown=0.02),
        dict(z=0.35, ys=0.51, ws=0.865, ysh=0.86, wsh=0.84, yd=0.91, wg=0.75, wr=0.62, yr=1.40, rcrown=0.02),
        dict(z=0.95, ys=0.50, ws=0.86, ysh=0.84, wsh=0.84, yd=0.90, wg=0.74, wr=0.64, yr=0.90, rcrown=0.0),
        dict(z=2.15, yb=0.25, wb=0.80, ys=0.47, ws=0.84, ysh=0.72, wsh=0.82, yd=0.76),
        dict(z=2.30, yb=0.31, wb=0.74, ys=0.45, ws=0.79, ysh=0.68, wsh=0.77, yd=0.72, wg=0.55, wr=0.45, yr=0.72),
    ]
    exhausts = ((0.45, 0.27, -2.31),)
    lamps = ((-0.62, 0.75, -2.30), (0.62, 0.75, -2.30))

    def rims_style(self):
        return ("steel", (0.55, 0.56, 0.60))

    def extra_parts(self):
        return mirror_parts(self, 0.82) + exhaust_parts(self.exhausts, 0.03) + self.roof_parts()

    def roof_parts(self):
        return []

    def rear(self, ax, y, p, n):
        if y < 0.36:
            return (M_TRIM, 0.9)
        if 0.40 < y < 0.52:
            pl = plate(p[0], y, -0.26, 0.40, 0.52, 0.115, "PU-5")
            if pl:
                return pl
        if 0.64 < y < 0.84 and 0.50 < ax < 0.80:
            if y < 0.69:
                return (M_AMBER, 1.0)
            return (M_LENS, 0.95)
        if self.gap(y, 0.88, 0.007) or self.gap(y, 0.58, 0.006):
            return (M_PAINT, 0.35)
        return None

    def cabin_glass(self, p, n, pr):
        if p[2] > 0.35 or p[2] < -0.55:
            if abs(p[0]) > pr["wr"] - 0.03:
                return (M_TRIM, 0.7)
            return (M_GLASS,)
        return None

    def side_glass(self, p, n, pr):
        z = p[2]
        if -1.10 < z < 0.88:
            if self.gap(z, -0.10, 0.035) or self.gap(z, 0.88, 0.03):
                return (M_TRIM, 0.6)
            return (M_GLASS,)
        return (M_PAINT, 1.0)

    def side(self, ax, y, z, p, n, pr):
        if self.gap(y, 0.50, 0.012):
            return (M_TRIM, 0.8)                     # the rubbing strip
        return None


class Taxi(Sedan):
    name = "taxi"
    paint = (0.92, 0.70, 0.06)

    def roof_parts(self):
        return [("sign", r3d.box_mesh(-0.24, 1.40, -0.30, 0.24, 1.53, -0.10, "sign", "sign"))]

    def extra_surface(self, p, n, fn, tag):
        if tag[0] == "sign":
            if fn[1] > 0.5:
                return (M_PLATE, False)
            return (M_REVERSE, 1.6) if abs(p[0]) < 0.20 and 1.43 < p[1] < 1.50 else (M_TRIM, 1.0)
        return Sedan.extra_surface(self, p, n, fn, tag)

    def side(self, ax, y, z, p, n, pr):
        if 0.62 < y < 0.70:
            k = int((z + 3.0) / 0.08) + int((y - 0.62) / 0.04)
            return (M_TRIM, 0.8) if k & 1 else (M_PLATE, False)   # the chequered band
        return Sedan.side(self, ax, y, z, p, n, pr)


class Van(Generic):
    """A tall delivery van."""
    name = "van"
    paint = (0.80, 0.80, 0.78)
    finish = "gloss"
    wheelbase = 2.90
    wheel_z = 0.20
    track = 1.62
    wheel_r = (0.33, 0.33)
    wheel_w = 0.20
    sharp = [1.30]
    keys = [
        dict(z=-2.40, yb=0.36, wb=0.84, ys=0.60, ws=0.90, ysh=1.85, wsh=0.86, yd=1.90, crown=0.02, rc=0.05,
             wg=0.70, wr=0.65, yr=1.90, rcrown=0.0, tuck=0.6),
        dict(z=-2.32, yb=0.30, wb=0.86, ys=0.60, ws=0.92, ysh=1.88, wsh=0.89, yd=1.95, wg=0.72, wr=0.66, yr=1.95),
        dict(z=1.10, yb=0.30, ys=0.60, ws=0.92, ysh=1.88, wsh=0.89, yd=1.95, wg=0.72, wr=0.66, yr=1.95),
        dict(z=1.30, ysh=1.02, wsh=0.88, yd=1.05, ys=0.58, wg=0.80, wr=0.70, yr=1.80),
        dict(z=1.95, ysh=0.95, wsh=0.86, yd=1.00, wg=0.78, wr=0.70, yr=1.00),
        dict(z=2.40, yb=0.34, wb=0.80, ys=0.55, ws=0.86, ysh=0.86, wsh=0.84, yd=0.92, wg=0.60, wr=0.50, yr=0.92),
    ]
    exhausts = ((0.50, 0.30, -2.41),)
    lamps = ((-0.80, 0.80, -2.40), (0.80, 0.80, -2.40))

    def rims_style(self):
        return ("steel", (0.40, 0.40, 0.44))

    def extra_parts(self):
        return exhaust_parts(self.exhausts, 0.03)

    def rear(self, ax, y, p, n):
        if y < 0.40:
            return (M_TRIM, 0.9)
        if 0.44 < y < 0.56:
            pl = plate(p[0], y, -0.26, 0.44, 0.52, 0.115, "88-UG")
            if pl:
                return pl
        if 0.66 < y < 1.10 and 0.74 < ax < 0.88:
            if y < 0.76:
                return (M_AMBER, 1.0)
            if y < 0.82:
                return (M_REVERSE, 1.0)
            return (M_LENS, 0.95)
        if self.gap(p[0], 0.0, 0.006) and y > 0.42:
            return (M_PAINT, 0.30)                   # the split rear doors
        if 1.20 < y < 1.70 and 0.06 < ax < 0.62:
            return (M_GLASS, 0.7) if y > 1.38 else None
        if ax < 0.06 and 0.95 < y < 1.0:
            return (M_CHROME,)
        return None

    def side(self, ax, y, z, p, n, pr):
        if 0.95 < y < 1.40 and -2.0 < z < 0.6:
            return (M_PAINT, 1.0) if not self.gap(y, 1.18, 0.05) else (M_PAINT, 0.75)
        return None

    def cabin_glass(self, p, n, pr):
        return (M_GLASS,) if p[2] > 1.30 else None


TRAFFIC = {"sedan": Sedan, "van": Van, "taxi": Taxi}
