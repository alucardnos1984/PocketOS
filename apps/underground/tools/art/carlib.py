"""
Pocket Underground - the car modeller and its night-street shading

A car is a loft: cross-sections along z built from a handful of named
parameters (sill, side, shoulder, deck, glasshouse, roof), interpolated by
monotone splines between keyframes. Wheels, mirrors, wings and exhausts are
separate parts. Details that make each car recognisable (lamps, grilles,
louvres, panel gaps, badges) are decals evaluated per sample in world space,
so they stay sharp at any view and cost no geometry.

Shading is split for the paint shop: a paint sample stores a shade (how lit
it is, independent of colour) and a sheen (coloured reflections and rim
light added on top). Any paint colour is then a ramp lookup plus the sheen,
the same at pack time (tools) and at run time (main/pu_pack.c).
"""
import math

import r3d
from r3d import add, sub, mul, dot, norm, cross
from pxl import hash2, vnoise, clamp01, smooth

# ---- materials -------------------------------------------------------------------------------

M_PAINT, M_TRIM, M_GLASS, M_CHROME, M_RUBBER, M_RIM, M_LENS, M_HEAD, M_PLATE, M_GRILLE, \
    M_INTERIOR, M_SHADOW, M_EXHAUST, M_CARBON, M_METAL, M_AMBER, M_REVERSE, M_HOLE = range(18)

# ---- the street at night: lights and the reflected environment ------------------------------

KEY = (norm((0.20, 1.0, 0.30)), (0.95, 0.93, 1.00), 0.80)      # overhead lamps
RIM_L = (norm((-1.0, 0.30, -0.45)), (1.00, 0.22, 0.70), 0.40)   # magenta neon, left
RIM_R = (norm((1.0, 0.25, -0.30)), (0.20, 0.80, 1.00), 0.36)    # cyan neon, right
AMBIENT = 0.16
FILL = (norm((0.0, 0.6, -1.0)), 0.30)                           # lamps behind the car (the camera side)

# The rigs: the street at night (races), Grandpa's workshop (the side view) and
# the dealer's showroom (the three-quarter view).
RIGS = {
    "street": ((0.20, 1.0, 0.30), 0.80, (-1.0, 0.30, -0.45), (1.00, 0.22, 0.70), 0.40,
               (1.0, 0.25, -0.30), (0.20, 0.80, 1.00), 0.36, 0.16, (0.0, 0.6, -1.0), 0.34),
    "garage": ((0.35, 1.0, 0.15), 0.85, (-0.6, 0.4, 1.0), (1.00, 0.62, 0.30), 0.30,
               (1.0, 0.30, -0.6), (0.45, 0.65, 1.00), 0.22, 0.17, (1.0, 0.5, 0.0), 0.22),
    "showroom": ((-0.30, 1.0, 0.45), 0.85, (-1.0, 0.25, -0.6), (1.00, 0.25, 0.75), 0.30,
                 (1.0, 0.4, 0.3), (0.55, 0.85, 1.00), 0.30, 0.17, (0.6, 0.5, 1.0), 0.25),
}


def set_rig(name):
    global KEY, RIM_L, RIM_R, AMBIENT, FILL
    k = RIGS[name]
    FILL = (norm(k[9]), k[10])
    KEY = (norm(k[0]), (0.95, 0.93, 1.00), k[1])
    RIM_L = (norm(k[2]), k[3], k[4])
    RIM_R = (norm(k[5]), k[6], k[7])
    AMBIENT = k[8]


def env(d):
    """The colour reflected in direction d (a unit vector)."""
    x, y, z = d
    if y >= 0.0:
        t = math.sqrt(y)
        r = 0.30 + (0.03 - 0.30) * t
        g = 0.11 + (0.03 - 0.11) * t
        b = 0.34 + (0.08 - 0.34) * t
        az = math.atan2(x, z)
        # the skyline: blocks with lit windows just above the horizon
        if y < 0.16:
            blk = hash2(int(az * 9.0), 3, 7)
            top = 0.05 + 0.10 * blk
            if y < top:
                r, g, b = 0.05, 0.04, 0.09
                wx = hash2(int(az * 70.0), int(y * 90.0), 11)
                if wx > 0.80:
                    if wx > 0.93:
                        r, g, b = 0.30, 0.75, 0.95
                    else:
                        r, g, b = 1.00, 0.70, 0.35
        # rows of street lamps along the road, ahead and behind
        for lz in (1.0, -1.0):
            for lx in (-0.55, 0.55):
                dd = (x - lx) ** 2 * 3.0 + (y - 0.50) ** 2 * 6.0 + (z - lz * 0.65) ** 2 * 3.0
                if dd < 0.08:
                    k = (1.0 - dd / 0.08) ** 2 * 2.2
                    r += k * 1.0
                    g += k * 0.92
                    b += k * 0.85
        # the overhead line of lights: long streaks along the roof and bonnet
        if y > 0.55 and abs(x) < 0.10:
            k = (1.0 - abs(x) / 0.10) ** 2 * 1.4
            r += k * 0.85
            g += k * 0.90
            b += k * 1.00
        # neon signs at either side
        if 0.10 < y < 0.32:
            if x < -0.75:
                k = smooth(0.75, 0.95, -x) * 0.9
                r += k * 1.0
                g += k * 0.20
                b += k * 0.65
            elif x > 0.75:
                k = smooth(0.75, 0.95, x) * 0.8
                r += k * 0.20
                g += k * 0.80
                b += k * 1.00
        return (r, g, b)
    # the wet road: dark, with a faint mirror of the horizon
    t = min(1.0, -y * 4.0)
    m = env((x, -y * 0.15, z))
    k = 0.30 * (1.0 - t) + 0.05
    return (0.015 + m[0] * k, 0.015 + m[1] * k, 0.025 + m[2] * k)


def reflect(v, n):
    k = 2.0 * dot(v, n)
    return (k * n[0] - v[0], k * n[1] - v[1], k * n[2] - v[2])


def fresnel(cosv, f0):
    c = 1.0 - max(0.0, min(1.0, cosv))
    return f0 + (1.0 - f0) * c * c * c * c * c


def lights(n, v, gloss=60.0, spec=1.0):
    """(white diffuse, coloured rim (r, g, b), white specular)."""
    d = AMBIENT + 0.08 * max(0.0, n[1]) + FILL[1] * max(0.0, dot(n, FILL[0]))
    rim = [0.0, 0.0, 0.0]
    sp = 0.0
    for (L, col, k) in (KEY, RIM_L, RIM_R):
        nl = dot(n, L)
        if nl > 0:
            if L is KEY[0]:
                d += nl * k
            else:
                rim[0] += col[0] * k * nl
                rim[1] += col[1] * k * nl
                rim[2] += col[2] * k * nl
            h = norm(add(L, v))
            nh = dot(n, h)
            if nh > 0:
                s = nh ** gloss * spec * k
                if L is KEY[0]:
                    sp += s
                else:
                    rim[0] += col[0] * s
                    rim[1] += col[1] * s
                    rim[2] += col[2] * s
    return d, rim, sp


# ---- paint ramps (mirrored in C by pu_paint_ramp) --------------------------------------------

def ramp(base, s):
    """Colour of paint 'base' (r, g, b in 0..1) at shade s (0..2): shadows lean
    to violet, highlights lift to white."""
    br, bg, bb = base
    if s <= 1.0:
        t = s ** 0.85 if s > 0 else 0.0
        dr, dg, db = br * 0.10 + 0.020, bg * 0.10 + 0.012, bb * 0.12 + 0.045
        return (dr + (br - dr) * t, dg + (bg - dg) * t, db + (bb - db) * t)
    t = min(1.0, (s - 1.0))
    lr, lg, lb = br + (1.0 - br) * 0.62, bg + (1.0 - bg) * 0.60, bb + (1.0 - bb) * 0.55
    return (br + (lr - br) * t, bg + (lg - bg) * t, bb + (lb - bb) * t)


# ---- the body ---------------------------------------------------------------------------------

BANDS = ("under", "side", "deck", "glass", "roof")


def section(p):
    """Right half of a cross-section from the parameters at one station.
    Returns {band: [(x, y), ...]}."""
    yb, wb = p["yb"], p["wb"]
    ys, ws = p["ys"], p["ws"]
    ysh, wsh = p["ysh"], p["wsh"]
    yd, crown, rc = p["yd"], p["crown"], max(0.005, p["rc"])
    wg, wr, yr, rcrown = p["wg"], p["wr"], p["yr"], p["rcrown"]
    bulge = p.get("gbulge", 0.0)
    tuck = p.get("tuck", 0.6)

    def deck(x):
        k = x / max(wsh, 1e-3)
        return yd - crown * k * k

    out = {}
    out["under"] = [(0.0, yb + 0.01), (wb * 0.6, yb + 0.003), (wb, yb)]
    side = []
    # sill to the widest line: a quarter curve; widest line to the shoulder: a gentle return
    for i in range(5):
        t = i / 4.0
        ang = t * math.pi / 2
        x = wb + (ws - wb) * math.sin(ang) ** tuck
        y = yb + (ys - yb) * (1.0 - math.cos(ang))
        side.append((x, y))
    for i in range(1, 4):
        t = i / 3.0
        x = ws + (wsh - ws) * t * t
        y = ys + (ysh - ys) * t
        side.append((x, y))
    out["side"] = side
    xe = max(wsh - rc, wg + 0.01)
    ye = deck(xe)
    dk = [(wsh, ysh), (wsh - rc * 0.30, ysh + (ye - ysh) * 0.72), (xe, ye)]
    for i in range(1, 3):
        x = xe + (wg - xe) * i / 2.0
        dk.append((x, deck(x)))
    out["deck"] = dk
    yg = deck(wg)
    ry = yr - rcrown
    gl = []
    for i in range(4):
        t = i / 3.0
        x = wg + (wr - wg) * t + bulge * math.sin(t * math.pi) * (ry - yg)
        y = yg + (ry - yg) * t
        gl.append((x, y))
    out["glass"] = gl
    rf = []
    for i in range(5):
        t = i / 4.0
        x = wr * (1.0 - t)
        y = ry + rcrown * (1.0 - (1.0 - t) ** 2)
        rf.append((x, y))
    out["roof"] = rf
    return out


class Car:
    """Subclasses fill in the keys, the wheels and the decals."""
    name = "car"
    length = 4.3
    keys = []
    wheelbase = 2.5
    wheel_z = 0.0             # the midpoint between the axles, from the body's middle
    track = 1.5               # wheel centre to wheel centre, across
    wheel_r = (0.30, 0.30)    # front, rear
    wheel_w = 0.205
    arch_gap = 0.035
    paint = (0.8, 0.1, 0.1)
    finish = "gloss"          # gloss, metallic, brushed, matte
    stations = 64
    sharp = []                # z values where the body creases across

    def __init__(self, kit=0, spoiler=0, rims=0, damage=0):
        self.kit, self.spoiler, self.rims, self.damage = kit, spoiler, rims, damage
        if kit == 2:
            self.track = self.track + 0.07          # the wide kit sets the wheels out
        self.prof = r3d.Profile(self.keys)
        self.zf, self.zr = self.prof.z1, self.prof.z0
        self.wheels = []
        zf_w = self.wheel_z + self.wheelbase / 2
        zr_w = self.wheel_z - self.wheelbase / 2
        self.axles = ((zf_w, self.wheel_r[0]), (zr_w, self.wheel_r[1]))
        self.interior = []        # boxes the glass shows (headrests), (x0,y0,z0,x1,y1,z1)

    # -- geometry
    def params(self, z):
        p = self.prof.at(z)
        return self.adjust(z, p)

    def adjust(self, z, p):
        """Body kits change the parameters here: 1 lowers the sills and lips (skirts),
        2 adds flared arches on top of that."""
        if self.kit >= 1 and self.zr + 0.06 < z < self.zf - 0.06:
            p["yb"] = p["yb"] - 0.035
            p["wb"] = p["wb"] + 0.015
        if self.kit == 2:
            k = 0.0
            for (zw, r) in self.axles:
                d = abs(z - zw)
                k = max(k, 1.0 - smooth(0.30, 0.72, d))
            p["ws"] = p["ws"] + 0.07 * k
            p["wsh"] = p["wsh"] + 0.045 * k
            p["wb"] = p["wb"] + 0.05 * k
        return p

    def body_parts(self):
        """[(name, mesh)], the body first."""
        zs = []
        n = self.stations
        for i in range(n + 1):
            # a little denser towards the ends, where the shape changes fastest
            zs.append(self.zr + (self.zf - self.zr) * (0.5 - 0.5 * math.cos(i / n * math.pi)) * 0.35
                      + (self.zf - self.zr) * (i / n) * 0.65)
        for s in self.sharp:
            zs.append(s)
        zs = sorted(set(round(z, 5) for z in zs))
        # pieces split at the sharp stations
        pieces = [[]]
        for z in zs:
            pieces[-1].append(z)
            if any(abs(z - s) < 1e-6 for s in self.sharp):
                pieces.append([z])
        pieces = [pc for pc in pieces if len(pc) >= 2]
        secs = {z: section(self.params(z)) for z in zs}
        zmid = (self.zf + self.zr) / 2

        def outward_for(cy):
            def f(p):
                return (p[0], p[1] - cy, (p[2] - zmid) * 0.4)
            return f
        body = r3d.Mesh()
        cy = 0.6
        for pc in pieces:
            for band in BANDS:
                rows_r, rows_l, rows_full = [], [], []
                for z in pc:
                    pts = secs[z][band]
                    if band in ("under", "roof"):
                        if band == "under":
                            full = [(-x, y) for (x, y) in reversed(pts)] + pts[1:]
                        else:
                            full = pts[:-1] + [(-x, y) for (x, y) in reversed(pts)]
                        rows_full.append([(x, y, z) for (x, y) in full])
                    else:
                        rows_r.append([(x, y, z) for (x, y) in pts])
                        rows_l.append([(-x, y, z) for (x, y) in pts])
                cut = band in ("side", "under", "deck")
                if rows_full:
                    body.extend(r3d.grid_mesh(rows_full, "body", band, outward_for(cy), cut=cut))
                else:
                    body.extend(r3d.grid_mesh(rows_r, "body", band, outward_for(cy), cut=cut))
                    body.extend(r3d.grid_mesh(rows_l, "body", band, outward_for(cy), cut=cut))
        # the end caps
        for z, nz, band in ((self.zr, -1.0, "tail"), (self.zf, 1.0, "nose")):
            s = secs[round(z, 5)] if round(z, 5) in secs else section(self.params(z))
            right = []
            for b in BANDS:
                pts = s[b]
                if b == "under":
                    pts = pts
                right += pts if not right else pts[1:]
            loop = [(x, y, z) for (x, y) in right] + [(-x, y, z) for (x, y) in reversed(right[1:-1])]
            yc = sum(p[1] for p in loop) / len(loop)
            body.extend(r3d.fan_mesh(loop, (0.0, yc, z), (0.0, 0.0, nz), "body", band))
        return [("body", body)]

    def wheel_parts(self):
        out = []
        for (zw, r) in self.axles:
            for side in (1, -1):
                x = side * (self.track / 2)
                out.append(("wheel", r3d.wheel_mesh(x, r, zw, r, self.wheel_w, side, "wheel")))
        return out

    def extra_parts(self):
        return []

    def ground_part(self):
        m = 1.1
        x0, x1 = -self.track / 2 - self.wheel_w - m, self.track / 2 + self.wheel_w + m
        z0, z1 = self.zr - m, self.zf + m
        g = r3d.Mesh()
        g.v = [(x0, 0.001, z0), (x1, 0.001, z0), (x1, 0.001, z1), (x0, 0.001, z1)]
        g.n = [(0.0, 1.0, 0.0)] * 4
        g.f = [(0, 1, 2), (0, 2, 3)]
        g.fn = [(0.0, 1.0, 0.0)] * 2
        g.tag = [("ground", "ground")] * 2
        g.cut = [False, False]
        return [("ground", g)]

    exhausts = ()             # tip positions (x, y, z)
    lamps = ()                # tail lamp centres (x, y, z), for the glows

    def attach(self):
        pts = {}
        for i, e in enumerate(self.exhausts):
            pts["exh%d" % i] = e
        zr_w, rr = self.axles[1]
        pts["tyre_l"] = (-self.track / 2, 0.02, zr_w - rr * 0.6)
        pts["tyre_r"] = (self.track / 2, 0.02, zr_w - rr * 0.6)
        for i, l in enumerate(self.lamps):
            pts["lamp%d" % i] = l
        pts["glow"] = (0.0, 0.0, (self.zf + self.zr) / 2)
        pts["mount"] = (0.0, self.params(self.zr + 0.25)["yd"], self.zr + 0.25)
        return pts

    def parts(self):
        return self.body_parts() + self.wheel_parts() + self.extra_parts() + self.ground_part()

    # -- arches
    def discard(self, p, tag):
        if tag[0] != "body":
            return False
        x, y, z = p
        if abs(x) < self.track / 2 - self.wheel_w * 0.6:
            return False
        for (zw, r) in self.axles:
            R = r + self.arch_gap + self.arch_extra(zw)
            dz = z - zw
            if abs(dz) < R:
                dy = y - r
                if dy < 0 or dz * dz + dy * dy < R * R:
                    return True
        return False

    def arch_extra(self, zw):
        return 0.0

    # -- the ground shadow and what the glass lets through
    def shadow_alpha(self, p):
        x, _, z = p
        hw = self.track / 2 + self.wheel_w * 0.5
        dx = max(0.0, abs(x) - hw + 0.10)
        dz = max(0.0, max(z - self.zf + 0.15, self.zr + 0.15 - z))
        d = math.sqrt(dx * dx + dz * dz)
        a = 0.78 * (1.0 - smooth(0.0, 0.42, d))
        # darker right under the tyres
        for (zw, r) in self.axles:
            for sx in (-1, 1):
                ex = abs(x - sx * self.track / 2) / (self.wheel_w * 0.9)
                ez = abs(z - zw) / (r * 0.9)
                e = ex * ex + ez * ez
                if e < 1.0:
                    a = max(a, 0.92 * (1.0 - e) + a * e)
        return a

    def glow_alpha(self, p):
        """Underglow on the ground: full under the body, fading 0.9 m outside it."""
        x, _, z = p
        hw = self.track / 2 + self.wheel_w * 0.3
        dx = max(0.0, abs(x) - hw)
        dz = max(0.0, max(z - self.zf + 0.3, self.zr + 0.3 - z))
        d = math.sqrt(dx * dx + dz * dz)
        return (1.0 - smooth(0.0, 0.95, d)) ** 1.5

    def see_inside(self, p, v):
        if not self.interior:
            return False
        d = (-v[0], -v[1], -v[2])
        for (x0, y0, z0, x1, y1, z1) in self.interior:
            t0, t1 = 0.0, 6.0
            ok = True
            for o, dd, a, b in ((p[0], d[0], x0, x1), (p[1], d[1], y0, y1), (p[2], d[2], z0, z1)):
                if abs(dd) < 1e-9:
                    if o < a or o > b:
                        ok = False
                        break
                    continue
                ta, tb = (a - o) / dd, (b - o) / dd
                if ta > tb:
                    ta, tb = tb, ta
                t0, t1 = max(t0, ta), min(t1, tb)
                if t0 > t1:
                    ok = False
                    break
            if ok:
                return True
        return False

    # -- surfaces (subclasses add their details through rear(), front(), side(), top())
    def surface(self, p, n, fn, tag):
        part, band = tag
        if part == "ground":
            return (M_SHADOW,)
        if part == "wheel":
            return self.wheel_surface(p, n, band)
        if part == "body":
            return self.body_surface(p, n, fn, band)
        return self.extra_surface(p, n, fn, tag)

    def extra_surface(self, p, n, fn, tag):
        return (M_TRIM,)

    def wheel_surface(self, p, n, band):
        if band == "tyre":
            return (M_RUBBER,)
        # find the hub
        best = None
        for (zw, r) in self.axles:
            d = abs(p[2] - zw) + abs(p[1] - r)
            if best is None or d < best[0]:
                best = (d, zw, r)
        _, zw, r = best
        dz, dy = p[2] - zw, p[1] - r
        rad = math.sqrt(dz * dz + dy * dy) / (r * 0.66)
        ang = math.atan2(dy, dz)
        return self.rim(rad, ang, p)

    def rim(self, rad, ang, p):
        """rad 0..1 across the rim face. Stock: a five-spoke alloy."""
        return rim_style(self.rims_style(), rad, ang)

    def rims_style(self):
        return ("5spoke", (0.75, 0.76, 0.80))

    def body_surface(self, p, n, fn, band):
        x, y, z = p
        ax = abs(x)
        pr = self.params(z)
        # the cabin: glass and pillars
        if band in ("glass", "roof"):
            gh = pr["yr"] - pr["yd"]
            if band == "glass" and gh > 0.06:
                return self.side_glass(p, n, pr)
            if band == "roof" and gh > 0.06:
                r = self.cabin_glass(p, n, pr)
                if r is not None:
                    return r
        if band == "tail":
            r = self.rear(ax, y, p, n)
            if r is not None:
                return r
        if band == "nose":
            r = self.front(ax, y, p, n)
            if r is not None:
                return r
        if fn[2] < -0.55:
            r = self.rear(ax, y, p, n)
            if r is not None:
                return r
        if fn[2] > 0.55:
            r = self.front(ax, y, p, n)
            if r is not None:
                return r
        if band in ("side", "under"):
            r = self.side(ax, y, z, p, n, pr)
            if r is not None:
                return r
        if band in ("deck", "roof", "glass"):
            r = self.top(ax, y, z, p, n, pr)
            if r is not None:
                return r
        return (M_PAINT, 1.0)

    def side_glass(self, p, n, pr):
        return (M_GLASS,)

    def cabin_glass(self, p, n, pr):
        return None

    def rear(self, ax, y, p, n):
        return None

    def front(self, ax, y, p, n):
        return None

    def side(self, ax, y, z, p, n, pr):
        return None

    def top(self, ax, y, z, p, n, pr):
        return None

    # -- helpers for the decals
    @staticmethod
    def gap(v, at, w=0.006):
        return abs(v - at) < w


def rim_style(style, rad, ang):
    kind, col = style
    if rad > 1.0:
        return (M_RUBBER,)
    if rad > 0.92:
        return (M_RIM, col, 1.15)                    # the lip
    if rad < 0.16:
        return (M_RIM, col, 0.9) if rad > 0.10 else (M_TRIM,)
    if kind == "5spoke":
        k = (ang * 5.0 / (2 * math.pi)) % 1.0
        w = 0.20 + 0.10 * (1.0 - rad)
        if abs(k - 0.5) < w:
            return (M_RIM, col, 1.0)
        return (M_HOLE,)
    if kind == "turbine":
        k = (ang * 12.0 / (2 * math.pi) + rad * 0.6) % 1.0
        if k < 0.38:
            return (M_RIM, col, 1.05)
        return (M_HOLE,) if rad > 0.35 else (M_RIM, col, 0.8)
    if kind == "mesh":
        a1 = (ang * 10.0 / (2 * math.pi) + rad * 1.2) % 1.0
        a2 = (ang * 10.0 / (2 * math.pi) - rad * 1.2) % 1.0
        if a1 < 0.22 or a2 < 0.22 or rad < 0.3:
            return (M_RIM, col, 1.0)
        return (M_HOLE,)
    if kind == "steel":
        if rad > 0.55 and rad < 0.70:
            k = (ang * 8.0 / (2 * math.pi)) % 1.0
            if abs(k - 0.5) < 0.18:
                return (M_HOLE,)
        return (M_RIM, col, 0.85)
    if kind == "dish":
        if rad > 0.70:
            return (M_RIM, col, 1.25)                # the polished dish
        k = (ang * 6.0 / (2 * math.pi)) % 1.0
        if abs(k - 0.5) < 0.16:
            return (M_RIM, col, 0.95)
        return (M_HOLE,)
    if kind == "6spoke":
        k = (ang * 6.0 / (2 * math.pi)) % 1.0
        if abs(k - 0.5) < 0.15 + 0.08 * (1.0 - rad):
            return (M_RIM, col, 1.0)
        return (M_HOLE,)
    return (M_RIM, col, 1.0)


# ---- shading a sample ------------------------------------------------------------------------

def shade(car, mat, p, n, fn, v, back, ground_extent=None):
    """Returns (alpha, is_paint, shade, (r, g, b), (er, eg, eb))
    is_paint: rgb is the sheen; emission: the extra light when the lamps are lit."""
    E = (0.0, 0.0, 0.0)
    kind = mat[0]
    if kind == M_SHADOW:
        a = car.shadow_alpha(p)
        return (a, False, 0.0, (0.0, 0.0, 0.0), E) if a > 0.003 else (0.0, False, 0.0, (0.0, 0.0, 0.0), E)
    if back:
        return (1.0, False, 0.0, (0.010, 0.010, 0.014), E)
    nv = max(0.0, dot(n, v))
    R = reflect(v, n)
    if kind == M_PAINT:
        mul_ = mat[1] if len(mat) > 1 else 1.0
        d, rim, sp = lights(n, v, 90.0, 0.9)
        fin = car.finish
        f0 = 0.05
        refl_k = 0.55
        if fin == "metallic":
            refl_k = 0.70
        elif fin == "brushed":
            refl_k = 0.45
            rim = [rim[0] * 0.55, rim[1] * 0.75, rim[2] * 0.75]
            d *= 0.95 + 0.10 * vnoise(p[2] * 2.0 + p[0] * 2.0, p[1] * 40.0 + p[0] * 30.0, 5)
        elif fin == "matte":
            refl_k = 0.10
        F = fresnel(nv, f0)
        e = env(R)
        k = (F * 0.9 + 0.10) * refl_k
        s = d * 1.05 * mul_
        sheen = (e[0] * k + rim[0] * 0.45 + sp * 0.9, e[1] * k + rim[1] * 0.45 + sp * 0.9,
                 e[2] * k + rim[2] * 0.45 + sp * 0.9)
        if mul_ < 0.6:
            sheen = mul(sheen, mul_)
        return (1.0, True, s, sheen, E)
    if kind == M_GLASS:
        tint = mat[1] if len(mat) > 1 else 1.0
        F = fresnel(nv, 0.04)
        e = env(R)
        d, rim, sp = lights(n, v, 200.0, 1.6)
        k = 0.18 + 0.82 * F
        inner = car.see_inside(p, v)
        base = (0.010, 0.014, 0.024) if not inner else (0.004, 0.004, 0.006)
        if inner:
            k *= 0.75
        return (1.0, False, 0.0, (base[0] + e[0] * k * tint + sp, base[1] + e[1] * k * tint + sp,
                                  base[2] + e[2] * k * tint + sp), E)
    if kind == M_CHROME:
        e = env(R)
        d, rim, sp = lights(n, v, 120.0, 1.5)
        return (1.0, False, 0.0, (0.05 + e[0] * 0.95 + sp + rim[0] * 0.3, 0.05 + e[1] * 0.95 + sp + rim[1] * 0.3,
                                  0.06 + e[2] * 0.95 + sp + rim[2] * 0.3), E)
    if kind in (M_TRIM, M_CARBON, M_GRILLE, M_EXHAUST, M_INTERIOR, M_HOLE, M_RUBBER):
        base = {M_TRIM: 0.040, M_CARBON: 0.045, M_GRILLE: 0.020, M_EXHAUST: 0.06, M_INTERIOR: 0.012,
                M_HOLE: 0.008, M_RUBBER: 0.075}[kind]
        if len(mat) > 1 and kind in (M_TRIM, M_GRILLE):
            base *= mat[1]
        d, rim, sp = lights(n, v, 30.0, 0.35 if kind != M_RUBBER else 0.15)
        F = fresnel(nv, 0.04)
        e = env(R)
        kr = {M_TRIM: 0.22, M_CARBON: 0.35, M_GRILLE: 0.05, M_EXHAUST: 0.6, M_INTERIOR: 0.0, M_HOLE: 0.0,
              M_RUBBER: 0.10}[kind] * (0.3 + F)
        if kind == M_CARBON:
            weave = 0.8 + 0.4 * (((int(p[0] * 300) + int(p[2] * 300)) & 1))
            base *= weave
        c = (base * d * 3.0 + e[0] * kr + rim[0] * base * 2 + sp * 0.3,
             base * d * 3.0 + e[1] * kr + rim[1] * base * 2 + sp * 0.3,
             base * d * 3.2 + e[2] * kr + rim[2] * base * 2 + sp * 0.3)
        return (1.0, False, 0.0, c, E)
    if kind == M_RIM:
        col = mat[1]
        bright = mat[2] if len(mat) > 2 else 1.0
        d, rim, sp = lights(n, v, 60.0, 1.2)
        e = env(R)
        c = tuple(col[i] * (d * 0.7 * bright) + e[i] * 0.45 * bright + rim[i] * 0.35 + sp * 0.6 for i in range(3))
        return (1.0, False, 0.0, c, E)
    if kind in (M_LENS, M_AMBER, M_REVERSE, M_HEAD):
        cell = mat[1] if len(mat) > 1 else 1.0
        F = fresnel(nv, 0.05)
        e = env(R)
        d, rim, sp = lights(n, v, 150.0, 1.3)
        if kind == M_LENS:
            base = (0.30 * cell, 0.015, 0.025)
            lit = (1.00, 0.10 + 0.25 * (cell - 0.8), 0.06) if cell > 0.6 else (0.30, 0.02, 0.02)
        elif kind == M_AMBER:
            base, lit = (0.45 * cell, 0.20 * cell, 0.02), (0.0, 0.0, 0.0)
        elif kind == M_REVERSE:
            base, lit = (0.30 * cell, 0.30 * cell, 0.32 * cell), (0.0, 0.0, 0.0)
        else:
            base, lit = (0.20 * cell, 0.22 * cell, 0.26 * cell), (0.95, 0.95, 0.85)
        c = (base[0] * (0.5 + d) + e[0] * F * 0.7 + sp, base[1] * (0.5 + d) + e[1] * F * 0.7 + sp,
             base[2] * (0.5 + d) + e[2] * F * 0.7 + sp)
        return (1.0, False, 0.0, c, lit)
    if kind == M_PLATE:
        ink = mat[1] if len(mat) > 1 else False
        d, rim, sp = lights(n, v, 40.0, 0.4)
        if ink:
            c = (0.05 * d, 0.06 * d, 0.12 * d)
        else:
            c = (0.78 * d, 0.77 * d, 0.68 * d)
        return (1.0, False, 0.0, (c[0] + rim[0] * 0.2, c[1] + rim[1] * 0.2, c[2] + rim[2] * 0.2), E)
    if kind == M_METAL:
        col = mat[1]
        d, rim, sp = lights(n, v, 50.0, 0.8)
        e = env(R)
        c = tuple(col[i] * d + e[i] * 0.25 + rim[i] * 0.3 + sp * 0.4 for i in range(3))
        return (1.0, False, 0.0, c, E)
    return (1.0, False, 0.0, (1.0, 0.0, 1.0), E)
