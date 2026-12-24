"""
Pocket Underground - from a master render to the game's pixel art

The master is a smooth render at twice the PocketOS size. The game wants
crisp sprites at its own size, so this step:

  1. halves the master (coverage-aware: a pixel is body or not, never mush),
  2. sharpens the paint's shade and the colours a little,
  3. adds a dark one-pixel outline around the body,
  4. keeps the ground shadow as real alpha,
  5. stores the paint as a shade byte and a sheen colour, so the game can
     repaint the car with any colour through a ramp.

compose() is the reference for main/pu_pack.c's composer: the same ramp,
the same steps, the same rounding.
"""
import carlib

SHADE_LEVELS = 16
SHADOW_RGB = (0.020, 0.016, 0.030)
OUTLINE_K = 0.30


class Sprite:
    """Runtime planes: a (0..255; 255 body, below that shadow), p (0 or paint shade
    1..255), rgb (0..1 floats; the sheen when painted), e (lit-lamp light)."""

    def __init__(self, w, h):
        self.w, self.h = w, h
        n = w * h
        self.a = [0] * n
        self.p = [0] * n
        self.rgb = [(0.0, 0.0, 0.0)] * n
        self.e = [(0.0, 0.0, 0.0)] * n
        self.u = [0] * n            # underglow on the ground (0..255)
        self.anchor = (0, 0)
        self.points = {}

    def bbox(self):
        x0, y0, x1, y1 = self.w, self.h, -1, -1
        for i, a in enumerate(self.a):
            if a > 0:
                x, y = i % self.w, i // self.w
                x0, x1 = min(x0, x), max(x1, x)
                y0, y1 = min(y0, y), max(y1, y)
        return (x0, y0, x1 + 1, y1 + 1) if x1 >= 0 else None

    def crop(self, x0, y0, x1, y1):
        o = Sprite(x1 - x0, y1 - y0)
        for y in range(o.h):
            for x in range(o.w):
                i = (y + y0) * self.w + x + x0
                j = y * o.w + x
                o.a[j], o.p[j], o.rgb[j], o.e[j], o.u[j] = self.a[i], self.p[i], self.rgb[i], self.e[i], self.u[i]
        o.anchor = (self.anchor[0] - x0, self.anchor[1] - y0)
        o.points = {k: (v[0] - x0, v[1] - y0) + tuple(v[2:]) for k, v in self.points.items()}
        return o


def s_to_byte(s):
    b = 1 + int(s / 2.0 * 254.0 + 0.5)
    return 1 if b < 1 else (255 if b > 255 else b)


def byte_to_s(b):
    """The stepped shade the game uses for byte b (1..255)."""
    lvl = ((b - 1) * SHADE_LEVELS) // 255
    return (lvl + 0.5) / SHADE_LEVELS * 2.0


def lum(c):
    return c[0] * 0.30 + c[1] * 0.59 + c[2] * 0.11


def pixelize(fr, f=2, outline=True, sharpen=0.45):
    w, h = fr.w // f, fr.h // f
    sp = Sprite(w, h)
    inv = 1.0 / (f * f)
    body = [False] * (w * h)
    s_val = [0.0] * (w * h)
    for y in range(h):
        for x in range(w):
            ab = sh = ug = 0.0
            pa = ps = 0.0
            pr = pg = pb = 0.0
            na = nr = ng = nb = 0.0
            er = eg = eb = 0.0
            for yy in range(f):
                for xx in range(f):
                    i = (y * f + yy) * fr.w + x * f + xx
                    a = fr.a[i]
                    sh += fr.sh[i]
                    ug += fr.u[i]
                    if a <= 0:
                        continue
                    ab += a
                    e = fr.e[i]
                    er += e[0] * a
                    eg += e[1] * a
                    eb += e[2] * a
                    c = fr.rgb[i]
                    if fr.paint[i]:
                        pa += a
                        ps += fr.s[i] * a
                        pr += c[0] * a
                        pg += c[1] * a
                        pb += c[2] * a
                    else:
                        na += a
                        nr += c[0] * a
                        ng += c[1] * a
                        nb += c[2] * a
            j = y * w + x
            ab *= inv
            sh *= inv
            if ab >= 0.5:
                body[j] = True
                sp.a[j] = 255
                tot = pa + na
                if pa >= tot * 0.5:
                    s_val[j] = ps / pa
                    sp.p[j] = 1
                    k = pa / tot
                    sp.rgb[j] = (pr / pa * k, pg / pa * k, pb / pa * k)
                else:
                    sp.rgb[j] = (nr / na, ng / na, nb / na)
                sp.e[j] = (er / tot, eg / tot, eb / tot)
            else:
                sp.u[j] = min(255, int(ug * inv * 255 + 0.5))
                # the shadow takes what the body leaves
                a = min(0.95, sh + ab * 0.6)
                if a > 0.02:
                    sp.a[j] = max(1, min(254, int(a * 255 + 0.5)))
                    sp.rgb[j] = SHADOW_RGB
    # sharpen: push each pixel away from its body neighbours' mean
    if sharpen > 0:
        s2 = s_val[:]
        rgb2 = sp.rgb[:]
        for y in range(h):
            for x in range(w):
                j = y * w + x
                if not body[j]:
                    continue
                ns, nl, nc = 0.0, 0.0, 0
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    xx, yy = x + dx, y + dy
                    if 0 <= xx < w and 0 <= yy < h:
                        k = yy * w + xx
                        if body[k] and (sp.p[k] > 0) == (sp.p[j] > 0):
                            ns += s_val[k]
                            nl += lum(sp.rgb[k])
                            nc += 1
                if nc == 0:
                    continue
                if sp.p[j]:
                    s2[j] = max(0.0, s_val[j] + sharpen * (s_val[j] - ns / nc))
                else:
                    L = lum(sp.rgb[j])
                    d = sharpen * (L - nl / nc)
                    c = sp.rgb[j]
                    rgb2[j] = (max(0.0, c[0] + d), max(0.0, c[1] + d), max(0.0, c[2] + d))
        s_val = s2
        sp.rgb = rgb2
    for j in range(w * h):
        if sp.p[j]:
            sp.p[j] = s_to_byte(s_val[j])
    if outline:
        add = []
        for y in range(h):
            for x in range(w):
                j = y * w + x
                if body[j]:
                    continue
                best = None
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    xx, yy = x + dx, y + dy
                    if 0 <= xx < w and 0 <= yy < h and body[yy * w + xx]:
                        best = yy * w + xx
                        break
                if best is not None:
                    add.append((j, best))
        for j, k in add:
            c = sp.rgb[k]
            if sp.p[k]:
                c = (0.10, 0.09, 0.13)
            sp.a[j] = 255
            sp.p[j] = 0
            sp.rgb[j] = (c[0] * OUTLINE_K + 0.018, c[1] * OUTLINE_K + 0.014, c[2] * OUTLINE_K + 0.028)
            sp.e[j] = (0.0, 0.0, 0.0)
    sp.anchor = (fr.anchor[0] / f, fr.anchor[1] / f)
    sp.points = {k: (v[0] / f, v[1] / f) + tuple(v[2:]) for k, v in fr.points.items()}
    return sp


def compose(sp, paint, lit=False, bg=None):
    """What the game draws, as a pxl.Image (alpha kept unless bg is given)."""
    import pxl
    im = pxl.Image(sp.w, sp.h)
    lut = {}
    for j in range(sp.w * sp.h):
        a = sp.a[j]
        if a == 0:
            continue
        if sp.p[j]:
            b = sp.p[j]
            if b not in lut:
                lut[b] = carlib.ramp(paint, byte_to_s(b))
            c = lut[b]
            sh = sp.rgb[j]
            c = (c[0] + sh[0], c[1] + sh[1], c[2] + sh[2])
        else:
            c = sp.rgb[j]
        if lit:
            e = sp.e[j]
            c = (c[0] + e[0], c[1] + e[1], c[2] + e[2])
        im.r[j], im.g[j], im.b[j] = min(1.0, c[0]), min(1.0, c[1]), min(1.0, c[2])
        im.a[j] = a / 255.0
    return im
