"""
Pocket Underground - rendering a car's views and layers into master planes

render(car_factory, view, frame) rasterises the car into a supersampled
G-buffer, shades every sample (carlib.shade) and resolves the samples into
master pixels (2x the PocketOS size). A master pixel carries:

    a        coverage, 0..1 (the soft ground shadow is part of it)
    paint    True when the pixel is body paint
    s        the paint's shade (0..2), when paint
    rgb      the colour, or for paint the sheen added over the ramp
    e        the extra light when the lamps are on (brake lights, headlamps)

Layers (spoilers, kits, rims, damage) are other cars from the same factory;
the packer diffs them against the stock render.
"""
import math

import r3d
import carlib
from carlib import shade, M_PAINT

# Views: camera yaw (0 = from behind; + swings to the car's right), pitch, distance,
# master pixels per metre (at the target), supersampling.
# pu_render draws the player's car at F / CAM_BACK pixels per metre times PU_CAR_VIS;
# the model is seen in perspective, so the scale is set at the middle of the car and
# the rear ends up close to that (the near end is bigger).
RACE_PX_M = 2 * 536 * 0.43 / 6.5 * 1.35 * 0.86
VIEWS = {
    "race": dict(yaws=(14.0, 6.0, 0.0, -6.0, -14.0), names=("l2", "l1", "c", "r1", "r2"),
                 pitch=7.0, dist=10.0, px_m=RACE_PX_M, ss=3, rig="street"),
    "side": dict(yaws=(90.0,), names=("side",), pitch=2.5, dist=18.0, px_m=124.0, ss=2, rig="garage"),
    "front": dict(yaws=(142.0,), names=("front",), pitch=10.0, dist=12.0, px_m=104.0, ss=2, rig="showroom"),
}


class Frame:
    def __init__(self, w, h):
        self.w, self.h = w, h
        n = w * h
        self.a = [0.0] * n          # body coverage
        self.sh = [0.0] * n         # ground shadow opacity (under and around the body)
        self.u = [0.0] * n          # underglow intensity on the ground we can see
        self.paint = [False] * n
        self.s = [0.0] * n
        self.rgb = [(0.0, 0.0, 0.0)] * n
        self.e = [(0.0, 0.0, 0.0)] * n
        self.anchor = (0, 0)
        self.points = {}


def build(car):
    """The car's mesh, its part table and the face id where each part starts."""
    mesh = r3d.Mesh()
    table = []
    for name, m in car.parts():
        table.append((name, len(mesh.f), len(m.f)))
        mesh.extend(m)
    return mesh, table


def camera_for(view, frame_i, car, ss, box=None):
    v = VIEWS[view]
    yaw = v["yaws"][frame_i]
    zc = (car.zf + car.zr) / 2
    target = (0.0, 0.55, zc)
    cam = r3d.orbit_camera(yaw, v["pitch"], v["dist"], target, v["px_m"] * ss, 0.0, 0.0)
    return cam


def extents(cars, view, frame_i, margin_px=6):
    """The master canvas that holds every variant in this view: (w, h, ox, oy) where
    ox, oy is the screen position of the camera's centre in master pixels."""
    v = VIEWS[view]
    xs, ys = [], []
    for car in cars:
        cam = camera_for(view, frame_i, car, 1)
        mesh, _ = build(car)
        for p in mesh.v:
            if p[1] < 0.002 and abs(p[0]) > car.track:     # the ground quad: only the shadow's reach
                continue
            q = cam.project(p)
            xs.append(q[0])
            ys.append(q[1])
        # the shadow's reach on the ground
        hw = car.track / 2 + car.wheel_w * 0.5 + 0.45
        for gx in (-hw, hw):
            for gz in (car.zr - 0.45, car.zf + 0.45):
                q = cam.project((gx, 0.0, gz))
                xs.append(q[0])
                ys.append(q[1])
    x0, x1 = math.floor(min(xs)) - margin_px, math.ceil(max(xs)) + margin_px
    y0, y1 = math.floor(min(ys)) - margin_px, math.ceil(max(ys)) + margin_px
    w, h = x1 - x0, y1 - y0
    # even sizes: the PocketOS image is half of it
    w += w & 1
    h += h & 1
    return w, h, -x0, -y0


def render(car, view, frame_i, canvas, base=None):
    """Renders car into master pixels on canvas (w, h, ox, oy)."""
    v = VIEWS[view]
    ss = v["ss"]
    carlib.set_rig(v["rig"])
    w, h, ox, oy = canvas
    cam = camera_for(view, frame_i, car, ss)
    cam.cx, cam.cy = ox * ss, oy * ss
    W, H = w * ss, h * ss
    mesh, table = build(car)
    gb = r3d.GBuffer(W, H)
    r3d.raster(mesh, cam, gb, discard=car.discard)
    out = Frame(w, h)
    ns = ss * ss
    inv = 1.0 / ns
    eye = cam.eye
    for my in range(h):
        for mx in range(w):
            nb_ = 0             # body samples
            sh = 0.0            # shadow alpha summed over the ground samples
            ug = 0.0            # underglow on the visible ground
            pn = 0
            ps = 0.0
            pr = pg = pb = 0.0
            nr = ng = nb = 0.0
            nn = 0
            er = eg = eb = 0.0
            for sy in range(ss):
                row = (my * ss + sy) * W + mx * ss
                for sx in range(ss):
                    i = row + sx
                    if gb.fid[i] < 0:
                        continue
                    p, n, fn, tag = r3d.sample(mesh, cam, gb, i)
                    vv = r3d.norm(r3d.sub(eye, p))
                    if tag[0] == "ground":
                        sh += car.shadow_alpha(p)
                        ug += car.glow_alpha(p)
                        continue
                    back = r3d.dot(fn, vv) < -0.02
                    if back:
                        n = (-n[0], -n[1], -n[2])
                    mat = car.surface(p, n, fn, tag)
                    a, isp, s_, rgb, e = shade(car, mat, p, n, fn, vv, back)
                    nb_ += 1
                    er += e[0]
                    eg += e[1]
                    eb += e[2]
                    if isp:
                        pn += 1
                        ps += s_
                        pr += rgb[0]
                        pg += rgb[1]
                        pb += rgb[2]
                    else:
                        nn += 1
                        nr += rgb[0]
                        ng += rgb[1]
                        nb += rgb[2]
            j = my * w + mx
            out.sh[j] = sh * inv
            out.u[j] = ug * inv
            if nb_ == 0:
                continue
            out.a[j] = nb_ * inv
            if pn > 0 and pn >= nb_ * 0.5:
                out.paint[j] = True
                out.s[j] = ps / pn
                # the non-paint share darkens the sheen a little (a gap, a trim edge)
                k = pn / nb_
                out.rgb[j] = (pr / pn * k, pg / pn * k, pb / pn * k)
            else:
                out.rgb[j] = (nr / nn, ng / nn, nb / nn) if nn else (0.0, 0.0, 0.0)
            out.e[j] = (er / nb_, eg / nb_, eb / nb_)
    out.anchor = (ox, oy)
    out.points = car_points(car, cam, ss)
    return out


def car_points(car, cam, ss):
    """Attachment points in master pixels: exhaust tips, rear tyres, lamps."""
    pts = {}
    for name, p in car.attach().items():
        q = cam.project(p)
        pts[name] = (q[0] / ss, q[1] / ss, q[2])
    return pts


def compose(fr, paint, lit=False):
    """A preview (what the game shows): ramp + sheen, or the plain colour."""
    import pxl
    im = pxl.Image(fr.w, fr.h)
    for j in range(fr.w * fr.h):
        a = fr.a[j]
        if a <= 0:
            continue
        if fr.paint[j]:
            c = carlib.ramp(paint, fr.s[j])
            c = (c[0] + fr.rgb[j][0], c[1] + fr.rgb[j][1], c[2] + fr.rgb[j][2])
        else:
            c = fr.rgb[j]
        if lit:
            e = fr.e[j]
            c = (c[0] + e[0], c[1] + e[1], c[2] + e[2])
        im.r[j], im.g[j], im.b[j], im.a[j] = min(1, c[0]), min(1, c[1]), min(1, c[2]), a
    return im
