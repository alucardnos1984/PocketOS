"""Pocket Underground - the effects' art: exhaust flames, glows, smoke, reflections.

Writes assets_src/fx/*.png and index.json; tools/pack_assets.py packs them
into fx.pua. Like every master, these are drawn at twice the game's size.

  nos0..3     the NOS flame, four frames (ADD565: light added to the screen)
  turbo0..3   the turbo's pop on a gear change (ADD565)
  glow        a soft radial glow (A8): lamps, signs, sparks, brake lights
  puff        a smoke puff (A8): tyre smoke and dust, tinted by the game
  streak      a light's reflection on the wet road (A8)

The flames look straight down the pipe (the race camera is behind the car):
a white-hot core at the pipe, a plume spreading towards the camera, so
lower on screen. The game puts the image's quarter-height point on the pipe.
"""

import json
import math
import os

import pxl
from pxl import Image, fbm

S = 2  # masters are twice the game's size


def _ramp(stops, t):
    t = max(0.0, min(1.0, t))
    for i in range(len(stops) - 1):
        t0, c0 = stops[i]
        t1, c1 = stops[i + 1]
        if t <= t1:
            k = (t - t0) / (t1 - t0) if t1 > t0 else 0.0
            return tuple(c0[j] + (c1[j] - c0[j]) * k for j in range(3))
    return stops[-1][1]


NOS_RAMP = [(0.0, (0.05, 0.12, 0.55)), (0.35, (0.15, 0.40, 1.0)), (0.7, (0.55, 0.85, 1.0)), (1.0, (1.0, 1.0, 1.0))]
TURBO_RAMP = [(0.0, (0.45, 0.06, 0.0)), (0.35, (1.0, 0.35, 0.04)), (0.7, (1.0, 0.75, 0.25)), (1.0, (1.0, 1.0, 0.85))]


def flame(kind, frame):
    W, H = 24 * S, 36 * S
    im = Image(W, H)
    ox, oy = W / 2.0, H * 0.25
    ramp = NOS_RAMP if kind == "nos" else TURBO_RAMP
    reach = 1.0 if kind == "nos" else 0.62
    seed = 11 if kind == "nos" else 23
    for y in range(H):
        for x in range(W):
            dx = x + 0.5 - ox
            dy = y + 0.5 - oy
            # the core: a hot disc at the pipe
            core = math.exp(-((dx / (4.2 * S)) ** 2 + (dy / (4.6 * S)) ** 2))
            # the plume: widening towards the camera, ragged tongues that move frame by frame
            t = dy / ((H - oy) * reach)
            plume = 0.0
            if -0.15 < t < 1.0:
                tt = max(0.0, t)
                n = fbm(x * 0.13 / S, y * 0.075 / S - frame * 1.9, seed + frame, 3)
                # ragged tongues: the edge moves in and out with the noise
                hw = (3.0 + 8.0 * tt) * S * (0.65 + 0.75 * n)
                across = abs(dx) / hw
                along = (1.0 - tt) ** 0.8
                plume = max(0.0, 1.0 - across ** 1.4) * along * (0.75 + 0.8 * n) * 1.5
                # a hot inner cone
                inner = max(0.0, 1.0 - abs(dx) / (hw * 0.38)) * (1.0 - tt) ** 2.2
                plume += inner * 0.9
                if t < 0.0:
                    plume *= 1.0 + t / 0.15
            v = min(1.0, plume * 0.8 + core * 1.2)
            if v <= 0.06:
                continue
            # pixel-art bands, not a smooth gradient
            v = math.ceil(v * 5.0) / 5.0
            c = _ramp(ramp, v * 0.9 + core * 0.25)
            i = y * W + x
            im.r[i], im.g[i], im.b[i], im.a[i] = c[0], c[1], c[2], min(1.0, 0.35 + v * 0.75)
    return im


def glow():
    W = 32 * S
    im = Image(W, W)
    c = W / 2.0
    for y in range(W):
        for x in range(W):
            r = math.hypot(x + 0.5 - c, y + 0.5 - c) / c
            v = (1.0 - r) ** 2 if r < 1.0 else 0.0
            i = y * W + x
            im.r[i] = im.g[i] = im.b[i] = 1.0
            im.a[i] = v
    return im


def puff(seed=5):
    W = 32 * S
    im = Image(W, W)
    c = W / 2.0
    for y in range(W):
        for x in range(W):
            r = math.hypot(x + 0.5 - c, y + 0.5 - c) / c
            if r >= 1.0:
                continue
            n = fbm(x * 0.09 / S, y * 0.09 / S, seed, 4)
            v = (1.0 - r * r) ** 1.3 * (0.35 + 0.9 * n)
            v = math.ceil(v * 6.0) / 6.0 if v > 0.04 else 0.0      # soft, but in steps
            i = y * W + x
            im.r[i] = im.g[i] = im.b[i] = 1.0
            im.a[i] = max(0.0, min(1.0, v))
    return im


def streak():
    """A lamp's reflection on wet asphalt: a column that breaks up in ripples as it nears the camera."""
    W, H = 16 * S, 64 * S
    im = Image(W, H)
    for y in range(H):
        t = y / (H - 1.0)
        rip = 0.6 + 0.4 * math.sin(y * 0.9 / S + 1.3 * math.sin(y * 0.23 / S))
        wob = 1.0 + 1.6 * S * math.sin(y * 0.31 / S) / W
        for x in range(W):
            dx = abs(x + 0.5 - W / 2.0 * wob) / (W / 2.0)
            n = fbm(x * 0.2 / S, y * 0.05 / S, 9, 2)
            v = max(0.0, 1.0 - dx * dx) * (1.0 - t) ** 1.3 * rip * (0.6 + 0.6 * n)
            i = y * W + x
            im.r[i] = im.g[i] = im.b[i] = 1.0
            im.a[i] = max(0.0, min(1.0, v))
    return im


def build(src_root):
    folder = os.path.join(src_root, "fx")
    os.makedirs(folder, exist_ok=True)
    index = {"images": [], "meta": []}

    def add(eid, name, im, fmt):
        im.clamp()
        im.save(os.path.join(folder, name), 4)
        index["images"].append({"id": eid, "file": name, "format": fmt, "keyed": False})

    for f in range(4):
        add("nos%d" % f, "nos%d.png" % f, flame("nos", f), "add565")
        add("turbo%d" % f, "turbo%d.png" % f, flame("turbo", f), "add565")
    add("glow", "glow.png", glow(), "a8")
    add("puff", "puff.png", puff(), "a8")
    add("streak", "streak.png", streak(), "a8")
    with open(os.path.join(folder, "index.json"), "w") as f:
        json.dump(index, f, indent=1, sort_keys=True)
        f.write("\n")
    print("fx: %d images" % len(index["images"]))


if __name__ == "__main__":
    build(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets_src"))
