"""
Pocket Underground - a small software 3D renderer for pre-rendered sprites

Cars are modelled once in 3D so every view (rear, steering, side, three
quarter) and every layer (spoilers, kits, rims, damage, lights) shares one
shape and one lighting. The output is not shown as 3D: the sprite tools
downsample it, band the paint into a ramp and add outlines, the way 16-bit
games turned pre-rendered models into pixel art.

Conventions: x is the car's right as seen from behind, y is up, z is the
car's forward direction; metres. The renderer is a z-buffer rasteriser
that writes a G-buffer (face id and barycentrics per sample); shading is a
separate pass, so a layer can re-raster a few parts into a copy of the
base buffer and re-shade only the samples that changed.
"""
import math


# ---- vectors ------------------------------------------------------------------------------

def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def mul(a, k): return (a[0] * k, a[1] * k, a[2] * k)
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def norm(a):
    L = math.sqrt(dot(a, a))
    return (a[0] / L, a[1] / L, a[2] / L) if L > 1e-12 else (0.0, 1.0, 0.0)


def rot_y(p, ang):
    c, s = math.cos(ang), math.sin(ang)
    return (p[0] * c + p[2] * s, p[1], -p[0] * s + p[2] * c)


# ---- monotone cubic interpolation (no overshoot between keyframes) ------------------------

def pchip(xs, ys):
    n = len(xs)
    if n == 1:
        return lambda x: ys[0]
    h = [xs[i + 1] - xs[i] for i in range(n - 1)]
    d = [(ys[i + 1] - ys[i]) / h[i] for i in range(n - 1)]
    m = [0.0] * n
    m[0], m[-1] = d[0], d[-1]
    for i in range(1, n - 1):
        if d[i - 1] * d[i] <= 0:
            m[i] = 0.0
        else:
            w1, w2 = 2 * h[i] + h[i - 1], h[i] + 2 * h[i - 1]
            m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i])

    def f(x):
        if x <= xs[0]:
            return ys[0]
        if x >= xs[-1]:
            return ys[-1]
        lo, hi = 0, n - 1
        while hi - lo > 1:
            mid = (lo + hi) // 2
            if xs[mid] <= x:
                lo = mid
            else:
                hi = mid
        i = lo
        t = (x - xs[i]) / h[i]
        t2, t3 = t * t, t * t * t
        return ((2 * t3 - 3 * t2 + 1) * ys[i] + (t3 - 2 * t2 + t) * h[i] * m[i]
                + (-2 * t3 + 3 * t2) * ys[i + 1] + (t3 - t2) * h[i] * m[i + 1])
    return f


class Profile:
    """Named parameters keyed along z; each parameter is a monotone spline."""

    def __init__(self, keys):
        keys = sorted(keys, key=lambda k: k["z"])
        self.z0, self.z1 = keys[0]["z"], keys[-1]["z"]
        names = set()
        for k in keys:
            names.update(k.keys())
        names.discard("z")
        self.f = {}
        for nme in names:
            pts = [(k["z"], k[nme]) for k in keys if nme in k]
            self.f[nme] = pchip([p[0] for p in pts], [p[1] for p in pts])

    def at(self, z):
        return {k: f(z) for k, f in self.f.items()}


# ---- meshes ----------------------------------------------------------------------------------

class Mesh:
    def __init__(self):
        self.v = []          # vertex positions
        self.n = []          # vertex normals
        self.f = []          # (i0, i1, i2)
        self.fn = []         # face normals (outward)
        self.tag = []        # per face: (part, band)
        self.cut = []        # per face: run the discard hook on its samples

    def extend(self, o):
        base = len(self.v)
        self.v += o.v
        self.n += o.n
        self.f += [(a + base, b + base, c + base) for (a, b, c) in o.f]
        self.fn += o.fn
        self.tag += o.tag
        self.cut += o.cut
        return self

    def transformed(self, fn_pos, fn_dir):
        o = Mesh()
        o.v = [fn_pos(p) for p in self.v]
        o.n = [norm(fn_dir(n)) for n in self.n]
        o.f = self.f[:]
        o.fn = [norm(fn_dir(n)) for n in self.fn]
        o.tag = self.tag[:]
        o.cut = self.cut[:]
        return o


def grid_mesh(rows, part, band, outward, cut=False, closed=False):
    """rows: list of point lists (each row the same length). Faces join row r to
    r + 1; normals are smoothed over the grid and oriented by outward(p, n)."""
    m = Mesh()
    R, C = len(rows), len(rows[0])
    for row in rows:
        m.v += row
    acc = [(0.0, 0.0, 0.0)] * (R * C)
    cols = C if closed else C - 1
    for r in range(R - 1):
        for c in range(cols):
            c2 = (c + 1) % C
            a, b, d, e = r * C + c, r * C + c2, (r + 1) * C + c, (r + 1) * C + c2
            for tri in ((a, b, e), (a, e, d)):
                p0, p1, p2 = m.v[tri[0]], m.v[tri[1]], m.v[tri[2]]
                n = cross(sub(p1, p0), sub(p2, p0))
                L = math.sqrt(dot(n, n))
                if L < 1e-12:
                    continue
                cen = mul(add(add(p0, p1), p2), 1.0 / 3.0)
                if dot(n, outward(cen)) < 0:
                    n = mul(n, -1.0)
                for i in tri:
                    acc[i] = add(acc[i], n)
                m.f.append(tri)
                m.fn.append(mul(n, 1.0 / L))
                m.tag.append((part, band))
                m.cut.append(cut)
    m.n = [norm(a) for a in acc]
    return m


def fan_mesh(loop, center, normal, part, band):
    m = Mesh()
    m.v = [center] + list(loop)
    m.n = [normal] * len(m.v)
    n = len(loop)
    for i in range(n):
        j = (i + 1) % n
        p0, p1, p2 = center, loop[i], loop[j]
        if math.sqrt(dot(cross(sub(p1, p0), sub(p2, p0)), cross(sub(p1, p0), sub(p2, p0)))) < 1e-12:
            continue
        m.f.append((0, 1 + i, 1 + j))
        m.fn.append(normal)
        m.tag.append((part, band))
        m.cut.append(False)
    return m


def box_mesh(x0, y0, z0, x1, y1, z1, part, band="box"):
    """An axis-aligned box with flat faces."""
    m = Mesh()
    faces = [
        ((1, 0, 0), [(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)]),
        ((-1, 0, 0), [(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)]),
        ((0, 1, 0), [(x0, y1, z0), (x0, y1, z1), (x1, y1, z1), (x1, y1, z0)]),
        ((0, -1, 0), [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)]),
        ((0, 0, 1), [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]),
        ((0, 0, -1), [(x0, y0, z0), (x0, y1, z0), (x1, y1, z0), (x1, y0, z0)]),
    ]
    for nrm, q in faces:
        b = len(m.v)
        m.v += q
        m.n += [nrm] * 4
        for tri in ((b, b + 1, b + 2), (b, b + 2, b + 3)):
            m.f.append(tri)
            m.fn.append(nrm)
            m.tag.append((part, band))
            m.cut.append(False)
    return m


def quad_strip_mesh(pts_a, pts_b, part, band, outward):
    return grid_mesh([pts_a, pts_b], part, band, outward)


def airfoil_mesh(x0, x1, z_le, chord, y, thick, part, band="wing", pitch=0.0, sweep=0.0):
    """A wing element spanning x0..x1: a rounded leading edge, thin tail."""
    prof = []
    N = 10
    for i in range(N + 1):
        t = i / N
        # upper surface from the trailing edge to the leading edge and back under
        prof.append(t)
    rows = []
    span = 6
    for s in range(span + 1):
        x = x0 + (x1 - x0) * s / span
        row = []
        # around the section: upper (te -> le) then lower (le -> te)
        for k in range(2 * N + 1):
            if k <= N:
                t = 1.0 - k / N
                yy = thick * 0.5 * (1.4 * math.sqrt(max(t, 0.0)) * (1 - t) + 0.12 * (1 - t))
                u = t
                hy = yy
            else:
                t = (k - N) / N
                yy = -thick * 0.5 * (0.9 * math.sqrt(max(t, 0.0)) * (1 - t) + 0.05 * (1 - t))
                u = t
                hy = yy
            zz = z_le - u * chord
            # pitch: the trailing edge rises
            dy = (z_le - zz) * math.sin(pitch)
            row.append((x, y + hy + dy, zz - abs(x) * sweep))
        rows.append(row)
    cy = y

    def out(p):
        return (0.0, p[1] - cy, 0.0)
    return grid_mesh(rows, part, band, lambda p: (0.0, p[1] - cy + 1e-3, (p[2] - (z_le - chord * 0.5)) * 0.2))


def wheel_mesh(cx, cy, cz, radius, width, side, part="wheel", segs=28):
    """A tyre with rounded shoulders and an inset rim face. side = +1 on the
    car's right (the rim faces +x), -1 on the left."""
    m = Mesh()
    out_x = side
    # the tyre's cross-section, from the inner sidewall round to the outer one
    prof = [
        (-0.50, 0.66), (-0.50, 0.84), (-0.44, 0.96), (-0.30, 1.00), (0.30, 1.00),
        (0.44, 0.96), (0.50, 0.84), (0.50, 0.66),
    ]
    rows = []
    for k in range(segs + 1):
        a = 2 * math.pi * k / segs
        ca, sa = math.cos(a), math.sin(a)
        rows.append([(cx + out_x * px * width, cy + py * radius * sa, cz + py * radius * ca) for (px, py) in prof])
    # transpose so the grid runs around the profile per angle
    cols = len(prof)
    grid = [[rows[k][c] for k in range(segs + 1)] for c in range(cols)]

    def outward(p):
        return (0.0, p[1] - cy, p[2] - cz)
    t = grid_mesh(grid, part, "tyre", outward)
    m.extend(t)
    # the rim face: a disc set into the outer sidewall
    rim_x = cx + out_x * width * 0.40
    loop = [(rim_x, cy + radius * 0.66 * math.sin(2 * math.pi * k / segs),
             cz + radius * 0.66 * math.cos(2 * math.pi * k / segs)) for k in range(segs)]
    m.extend(fan_mesh(loop, (rim_x, cy, cz), (out_x, 0.0, 0.0), part, "rim"))
    return m


def cylinder_mesh(c0, c1, r, part, band, segs=12, cap=True):
    """A cylinder from c0 to c1 (along z or any axis) with an open or capped end at c1."""
    ax = norm(sub(c1, c0))
    up = (0.0, 1.0, 0.0) if abs(ax[1]) < 0.9 else (1.0, 0.0, 0.0)
    u = norm(cross(ax, up))
    v = cross(u, ax)
    rows = []
    for c in (c0, c1):
        rows.append([add(c, add(mul(u, r * math.cos(2 * math.pi * k / segs)),
                                mul(v, r * math.sin(2 * math.pi * k / segs)))) for k in range(segs)])

    def outward(p):
        d = sub(p, c0)
        along = dot(d, ax)
        return sub(d, mul(ax, along))
    m = grid_mesh(rows, part, band, outward, closed=True)
    if cap:
        m.extend(fan_mesh(rows[1], c1, ax, part, band + "_cap"))
    return m


# ---- the camera ------------------------------------------------------------------------------

class Camera:
    def __init__(self, eye, target, f_px, cx, cy):
        self.eye = eye
        fw = norm(sub(target, eye))
        rt = norm(cross((0.0, 1.0, 0.0), fw))
        up = cross(fw, rt)
        self.fw, self.rt, self.up = fw, rt, up
        self.f, self.cx, self.cy = f_px, cx, cy

    def project(self, p):
        d = sub(p, self.eye)
        z = dot(d, self.fw)
        if z < 1e-4:
            return (0.0, 0.0, -1.0)
        return (self.cx + self.f * dot(d, self.rt) / z, self.cy - self.f * dot(d, self.up) / z, z)


def orbit_camera(yaw_deg, pitch_deg, dist, target, px_per_m, cx, cy):
    """A camera looking at target from dist metres; yaw 0 = from behind the car,
    positive yaw = the camera swings to the car's right."""
    yaw, pitch = math.radians(yaw_deg), math.radians(pitch_deg)
    off = (math.sin(yaw) * math.cos(pitch) * dist, math.sin(pitch) * dist, -math.cos(yaw) * math.cos(pitch) * dist)
    eye = add(target, off)
    return Camera(eye, target, px_per_m * dist, cx, cy)


# ---- rasterising into a G-buffer ----------------------------------------------------------

class GBuffer:
    def __init__(self, w, h):
        self.w, self.h = w, h
        n = w * h
        self.iz = [0.0] * n      # 1 / depth; 0 = empty
        self.fid = [-1] * n
        self.l1 = [0.0] * n
        self.l2 = [0.0] * n

    def copy(self):
        o = GBuffer(1, 1)
        o.w, o.h = self.w, self.h
        o.iz, o.fid, o.l1, o.l2 = self.iz[:], self.fid[:], self.l1[:], self.l2[:]
        return o


def raster(mesh, cam, gb, faces=None, discard=None, fid_base=0, write=True):
    """Draws mesh's faces into gb. Sample (x, y) is the centre of pixel (x, y).
    discard(p, tag) -> True drops a sample of a face whose cut flag is set.
    Face ids in gb are fid_base + index."""
    W, H = gb.w, gb.h
    P = [cam.project(v) for v in mesh.v]
    iz_buf, fid_buf, l1_buf, l2_buf = gb.iz, gb.fid, gb.l1, gb.l2
    rng = range(len(mesh.f)) if faces is None else faces
    for fi in rng:
        i0, i1, i2 = mesh.f[fi]
        x0, y0, z0 = P[i0]
        x1, y1, z1 = P[i1]
        x2, y2, z2 = P[i2]
        if z0 <= 0 or z1 <= 0 or z2 <= 0:
            continue
        area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
        if abs(area) < 1e-9:
            continue
        ia = 1.0 / area
        A1, B1 = (y2 - y0) * ia, -(x2 - x0) * ia
        C1 = (-x0 * (y2 - y0) + (x2 - x0) * y0) * ia
        A2, B2 = -(y1 - y0) * ia, (x1 - x0) * ia
        C2 = (x0 * (y1 - y0) - (x1 - x0) * y0) * ia
        q0, q1, q2 = 1.0 / z0, 1.0 / z1, 1.0 / z2
        Az = A1 * (q1 - q0) + A2 * (q2 - q0)
        Bz = B1 * (q1 - q0) + B2 * (q2 - q0)
        Cz = q0 + C1 * (q1 - q0) + C2 * (q2 - q0)
        ymin = max(0, int(math.ceil(min(y0, y1, y2) - 0.5)))
        ymax = min(H - 1, int(math.floor(max(y0, y1, y2) - 0.5)))
        if ymin > ymax:
            continue
        xlo = max(0, int(math.ceil(min(x0, x1, x2) - 0.5)))
        xhi = min(W - 1, int(math.floor(max(x0, x1, x2) - 0.5)))
        if xlo > xhi:
            continue
        cut = discard is not None and mesh.cut[fi]
        if cut:
            v0, v1, v2 = mesh.v[i0], mesh.v[i1], mesh.v[i2]
            tag = mesh.tag[fi]
        fid = fid_base + fi
        A0, B0, C0 = -(A1 + A2), -(B1 + B2), 1.0 - (C1 + C2)
        for y in range(ymin, ymax + 1):
            yc = y + 0.5
            lo, hi = xlo - 0.0, xhi + 1.0
            ok = True
            for (A, K) in ((A0, B0 * yc + C0), (A1, B1 * yc + C1), (A2, B2 * yc + C2)):
                if A > 1e-12:
                    t = -K / A
                    if t > lo:
                        lo = t
                elif A < -1e-12:
                    t = -K / A
                    if t < hi:
                        hi = t
                elif K < -1e-9:
                    ok = False
                    break
            if not ok:
                continue
            xa = max(xlo, int(math.ceil(lo - 0.5 - 1e-9)))
            xb = min(xhi, int(math.floor(hi - 0.5 + 1e-9)))
            if xa > xb:
                continue
            xc = xa + 0.5
            l1 = A1 * xc + B1 * yc + C1
            l2 = A2 * xc + B2 * yc + C2
            iz = Az * xc + Bz * yc + Cz
            row = y * W
            for x in range(xa, xb + 1):
                i = row + x
                if iz > iz_buf[i]:
                    if cut:
                        w1, w2 = l1 * q1, l2 * q2
                        w0 = (1.0 - l1 - l2) * q0
                        s = 1.0 / (w0 + w1 + w2)
                        w0, w1, w2 = w0 * s, w1 * s, w2 * s
                        p = (v0[0] * w0 + v1[0] * w1 + v2[0] * w2,
                             v0[1] * w0 + v1[1] * w1 + v2[1] * w2,
                             v0[2] * w0 + v1[2] * w1 + v2[2] * w2)
                        if discard(p, tag):
                            l1 += A1
                            l2 += A2
                            iz += Az
                            continue
                    iz_buf[i] = iz
                    if write:
                        fid_buf[i] = fid
                        l1_buf[i] = l1
                        l2_buf[i] = l2
                l1 += A1
                l2 += A2
                iz += Az


def sample(mesh, cam, gb, i, fid_base=0):
    """The surface under sample i: (position, smooth normal, face normal, tag)."""
    fi = gb.fid[i] - fid_base
    i0, i1, i2 = mesh.f[fi]
    v0, v1, v2 = mesh.v[i0], mesh.v[i1], mesh.v[i2]
    e = cam.eye
    z0 = dot(sub(v0, e), cam.fw)
    z1 = dot(sub(v1, e), cam.fw)
    z2 = dot(sub(v2, e), cam.fw)
    l1, l2 = gb.l1[i], gb.l2[i]
    w0, w1, w2 = (1.0 - l1 - l2) / z0, l1 / z1, l2 / z2
    s = 1.0 / (w0 + w1 + w2)
    w0, w1, w2 = w0 * s, w1 * s, w2 * s
    p = (v0[0] * w0 + v1[0] * w1 + v2[0] * w2, v0[1] * w0 + v1[1] * w1 + v2[1] * w2,
         v0[2] * w0 + v1[2] * w1 + v2[2] * w2)
    n0, n1, n2 = mesh.n[i0], mesh.n[i1], mesh.n[i2]
    n = norm((n0[0] * w0 + n1[0] * w1 + n2[0] * w2, n0[1] * w0 + n1[1] * w1 + n2[1] * w2,
              n0[2] * w0 + n1[2] * w1 + n2[2] * w2))
    return p, n, mesh.fn[fi], mesh.tag[fi]
