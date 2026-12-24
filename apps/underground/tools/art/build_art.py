#!/usr/bin/env python3
"""
Pocket Underground - renders the master artwork into assets_src/

    python tools/art/build_art.py [--only cars|env|ui|fx] [--car NAME] [--jobs N]

Masters are twice the PocketOS size (for Android and for editing) and are
deterministic: the same code gives the same files. tools/pack_assets.py turns
them into the game's packed files. See docs/ASSET_PIPELINE.md.

Car masters, per car and view group (race, side, front), are three sheets on
one grid (rows = layers, columns = frames) and a JSON description:

    <group>_color.png   RGB: colour, or the paint's sheen; A: body coverage
    <group>_data.png    R: paint shade (0 = not paint, 1..255 = shade 0..2)
                        G: ground shadow, B: underglow, A: 255
    <group>_light.png   RGB: the light the lamps add when lit
    <group>.json        cell size, frames, layers, anchors, attachment points
"""
import argparse
import json
import os
import sys
import time
from multiprocessing import Pool

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
ROOT = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(ROOT, "assets_src")

import pxl          # noqa: E402
import carrender    # noqa: E402
import cars         # noqa: E402
import pixelize     # noqa: E402

PLAYER = ("chronos", "kairo", "mizuno", "shinobi", "tora")
TRAFFIC = ("sedan", "van", "taxi")

# layer name -> car options
LAYERS = {
    "base": {},
    "sp1": {"spoiler": 1}, "sp2": {"spoiler": 2}, "sp3": {"spoiler": 3},
    "kit1": {"kit": 1}, "kit2": {"kit": 2},
    "rim1": {"rims": 1}, "rim2": {"rims": 2}, "rim3": {"rims": 3},
    "dmg1": {"damage": 1}, "dmg2": {"damage": 2},
}
GROUP_LAYERS = {
    "race": ("base", "sp1", "sp2", "sp3", "kit1", "kit2", "rim1", "rim2", "rim3", "dmg1", "dmg2"),
    "side": ("base", "sp1", "sp2", "sp3", "kit1", "kit2", "rim1", "rim2", "rim3", "dmg1", "dmg2"),
    "front": ("base", "sp1", "sp2", "sp3", "kit1", "kit2", "rim1", "rim2", "rim3"),
}


def car_class(name):
    return cars.CARS.get(name) or cars.TRAFFIC[name]


def canvases(name, group):
    """One canvas per frame, big enough for every layer."""
    C = car_class(name)
    variants = [C(), C(kit=2, spoiler=3)] if name in PLAYER else [C()]
    n = len(carrender.VIEWS[group]["yaws"])
    return [carrender.extents(variants, group, i) for i in range(n)]


def job(args):
    name, group, fi, layer, canvas = args
    car = car_class(name)(**LAYERS[layer])
    fr = carrender.render(car, group, fi, canvas)
    return (name, group, fi, layer, fr)


def save_group(name, group, frames, layers, results, canvas_list, out_dir):
    cw = max(c[0] for c in canvas_list)
    ch = max(c[1] for c in canvas_list)
    W, H = cw * len(frames), ch * len(layers)
    col = bytearray(W * H * 4)
    dat = bytearray(W * H * 4)
    lit = bytearray(W * H * 3)
    for i in range(W * H):
        dat[i * 4 + 3] = 255
    anchors, points = [], []
    for fi in range(len(frames)):
        for li, layer in enumerate(layers):
            fr = results[(fi, layer)]
            ox, oy = fi * cw, li * ch
            for y in range(fr.h):
                for x in range(fr.w):
                    j = y * fr.w + x
                    k = (oy + y) * W + ox + x
                    c = fr.rgb[j]
                    col[k * 4:k * 4 + 4] = bytes((pxl.to8(c[0]), pxl.to8(c[1]), pxl.to8(c[2]), pxl.to8(fr.a[j])))
                    dat[k * 4] = pixelize.s_to_byte(fr.s[j]) if fr.paint[j] else 0
                    dat[k * 4 + 1] = pxl.to8(fr.sh[j])
                    dat[k * 4 + 2] = pxl.to8(fr.u[j])
                    e = fr.e[j]
                    lit[k * 3:k * 3 + 3] = bytes((pxl.to8(e[0]), pxl.to8(e[1]), pxl.to8(e[2])))
            if layer == "base":
                anchors.append([round(fr.anchor[0], 2), round(fr.anchor[1], 2)])
                points.append({k: [round(v[0], 2), round(v[1], 2)] for k, v in sorted(fr.points.items())})
    rows = lambda buf, ch_: [bytes(buf[y * W * ch_:(y + 1) * W * ch_]) for y in range(H)]
    os.makedirs(out_dir, exist_ok=True)
    pxl.png_write(os.path.join(out_dir, group + "_color.png"), W, H, rows(col, 4), 4)
    pxl.png_write(os.path.join(out_dir, group + "_data.png"), W, H, rows(dat, 4), 4)
    pxl.png_write(os.path.join(out_dir, group + "_light.png"), W, H, rows(lit, 3), 3)
    C = car_class(name)
    meta = {
        "car": name, "group": group, "cell": [cw, ch], "frames": list(frames), "layers": list(layers),
        "canvas": [list(c) for c in canvas_list], "anchor": anchors, "points": points,
        "paint": [round(v, 4) for v in C.paint], "finish": C.finish,
        "scale": "2x PocketOS", "origin": "original artwork for Pocket Underground, rendered by tools/art",
    }
    with open(os.path.join(out_dir, group + ".json"), "w") as f:
        json.dump(meta, f, indent=1, sort_keys=True)
        f.write("\n")


def build_cars(names, jobs):
    work = []
    plan = {}
    for name in names:
        groups = ("race", "side", "front") if name in PLAYER else ("race",)
        for group in groups:
            cv = canvases(name, group)
            frames = carrender.VIEWS[group]["names"]
            fis = range(len(frames)) if name in PLAYER else [2]
            layers = GROUP_LAYERS[group] if name in PLAYER else ("base",)
            plan[(name, group)] = ([frames[i] for i in fis], layers, [cv[i] for i in fis], list(fis))
            for fi in fis:
                for layer in layers:
                    work.append((name, group, fi, layer, cv[fi]))
    t = time.time()
    print("cars: %d renders on %d processes" % (len(work), jobs))
    res = {}
    with Pool(jobs) as pool:
        for (name, group, fi, layer, fr) in pool.imap_unordered(job, work, chunksize=1):
            res[(name, group, fi, layer)] = fr
    print("cars: rendered in %.0f s" % (time.time() - t))
    for (name, group), (frames, layers, cvs, fis) in plan.items():
        r = {(k, layer): res[(name, group, fi, layer)] for k, fi in enumerate(fis) for layer in layers}
        save_group(name, group, frames, layers, r, cvs, os.path.join(SRC, "cars", name))
        print("  %s/%s: %d frames x %d layers" % (name, group, len(frames), len(layers)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", choices=("cars", "env", "ui", "fx"))
    ap.add_argument("--car", action="append")
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 1))
    a = ap.parse_args()
    if a.only in (None, "cars"):
        build_cars(a.car or (PLAYER + TRAFFIC), a.jobs)
    if a.only in (None, "env"):
        import envart
        envart.build(SRC, a.jobs)
    if a.only in (None, "ui"):
        import uiart
        uiart.build(SRC, a.jobs)
    if a.only in (None, "fx"):
        import fxart
        fxart.build(SRC)


if __name__ == "__main__":
    main()
