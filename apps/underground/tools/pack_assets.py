#!/usr/bin/env python3
"""
Pocket Underground - packs the masters of assets_src/ into the game's files

    python tools/pack_assets.py [--out DIR] [--check] [--preview DIR]

Reads assets_src/ (written by tools/art/build_art.py or edited by hand) and
writes, into card/games/pocket_underground/assets/:

    car_<name>.pua      one per player car: race frames, garage and dealer views, layers
    traffic.pua         the traffic models
    env.pua             backgrounds and roadside scenery
    ui.pua              menus, garage, dealer, logo, icons, badges
    fx.pua              flames, smoke, sparks, glows
    manifest.json       every pack and entry, with sizes and CRCs

Python 3 standard library only; deterministic (same masters, same bytes).
--check validates existing packs against the manifest instead of writing.
The format is documented in docs/ASSET_PIPELINE.md and read by main/pu_pack.c.
"""
import argparse
import json
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(HERE, "art"))
SRC = os.path.join(ROOT, "assets_src")
OUT = os.path.join(ROOT, "card", "games", "pocket_underground", "assets")

import pxl          # noqa: E402
import carrender    # noqa: E402
import pixelize     # noqa: E402

MAGIC = b"PUA1"
VERSION = 1
HEADER = struct.Struct("<4sHHII")             # magic, version, count, data size, TOC CRC
ENTRY = struct.Struct("<20sBBHHhhHIII4x")    # id, fmt, flags, w, h, x, y, extra, offset, size, crc
assert ENTRY.size == 48 and HEADER.size == 16

# entry formats (main/pu_pack.h)
F_RGB565, F_RGB565A8, F_IDX8, F_CAR, F_CAROV, F_ADD565, F_A8, F_META, F_IDX8MIP = 1, 2, 3, 4, 5, 6, 7, 8, 9
FL_KEY = 1
FMT_NAMES = {1: "rgb565", 2: "rgb565a8", 3: "idx8", 4: "car", 5: "carov", 6: "add565", 7: "a8", 8: "meta",
             9: "idx8mip"}


def rgb565(c):
    r, g, b = (pxl.to8(c[0]), pxl.to8(c[1]), pxl.to8(c[2]))
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


class Pack:
    def __init__(self, name):
        self.name = name
        self.entries = []          # (id, fmt, flags, w, h, x, y, extra, data)

    def add(self, eid, fmt, w, h, data, x=0, y=0, extra=0, flags=0):
        if len(eid) > 19:
            raise ValueError("entry id too long: " + eid)
        if any(e[0] == eid for e in self.entries):
            raise ValueError("duplicate entry: " + eid)
        self.entries.append((eid, fmt, flags, w, h, int(round(x)), int(round(y)), extra, bytes(data)))

    def bytes(self):
        toc = bytearray()
        data = bytearray()
        for (eid, fmt, flags, w, h, x, y, extra, blob) in self.entries:
            off = len(data)
            toc += ENTRY.pack(eid.encode("ascii"), fmt, flags, w, h, x, y, extra, off, len(blob),
                              zlib.crc32(blob) & 0xFFFFFFFF)
            data += blob
            while len(data) & 3:
                data.append(0)
        head = HEADER.pack(MAGIC, VERSION, len(self.entries), len(data), zlib.crc32(bytes(toc)) & 0xFFFFFFFF)
        return head + bytes(toc) + bytes(data)

    def manifest(self, blob):
        return {
            "file": self.name, "bytes": len(blob), "crc32": "%08x" % (zlib.crc32(blob) & 0xFFFFFFFF),
            "entries": [{"id": e[0], "format": FMT_NAMES[e[1]], "w": e[3], "h": e[4], "x": e[5], "y": e[6],
                         "bytes": len(e[8])} for e in self.entries],
        }


# ---- reading the car masters ------------------------------------------------------------------

def load_png(path):
    w, h, ch, px = pxl.png_read(path)
    return w, h, ch, px


def load_car_group(cdir, group):
    with open(os.path.join(cdir, group + ".json")) as f:
        meta = json.load(f)
    W, H, _, col = load_png(os.path.join(cdir, group + "_color.png"))
    _, _, _, dat = load_png(os.path.join(cdir, group + "_data.png"))
    _, _, _, lit = load_png(os.path.join(cdir, group + "_light.png"))
    cw, ch = meta["cell"]
    frames = {}
    for fi, fname in enumerate(meta["frames"]):
        cv = meta["canvas"][fi]
        for li, layer in enumerate(meta["layers"]):
            fr = carrender.Frame(cv[0], cv[1])
            ox, oy = fi * cw, li * ch
            for y in range(cv[1]):
                for x in range(cv[0]):
                    k = (oy + y) * W + ox + x
                    j = y * cv[0] + x
                    fr.rgb[j] = (col[k * 4] / 255.0, col[k * 4 + 1] / 255.0, col[k * 4 + 2] / 255.0)
                    fr.a[j] = col[k * 4 + 3] / 255.0
                    pb = dat[k * 4]
                    if pb:
                        fr.paint[j] = True
                        fr.s[j] = (pb - 1) / 254.0 * 2.0
                    fr.sh[j] = dat[k * 4 + 1] / 255.0
                    fr.u[j] = dat[k * 4 + 2] / 255.0
                    fr.e[j] = (lit[k * 3] / 255.0, lit[k * 3 + 1] / 255.0, lit[k * 3 + 2] / 255.0)
            fr.anchor = tuple(meta["anchor"][fi])
            fr.points = {k: tuple(v) for k, v in meta["points"][fi].items()}
            frames[(fname, layer)] = fr
    return meta, frames


# ---- car entries ------------------------------------------------------------------------------------

def car_planes(sp, x0, y0, x1, y1):
    rgb = bytearray()
    a = bytearray()
    p = bytearray()
    for y in range(y0, y1):
        for x in range(x0, x1):
            j = y * sp.w + x
            rgb += struct.pack("<H", rgb565(sp.rgb[j]))
            a.append(sp.a[j])
            p.append(sp.p[j])
    return rgb + a + p


def same(a, b, j):
    return a.a[j] == b.a[j] and a.p[j] == b.p[j] and rgb565(a.rgb[j]) == rgb565(b.rgb[j])


def overlay(base, sp):
    """The pixels where sp differs from base: (x0, y0, w, h, data) or None."""
    w = base.w
    diff = [not same(base, sp, j) for j in range(w * base.h)]
    xs = [j % w for j, d in enumerate(diff) if d]
    if not xs:
        return None
    ys = [j // w for j, d in enumerate(diff) if d]
    x0, x1, y0, y1 = min(xs), max(xs) + 1, min(ys), max(ys) + 1
    m = bytearray()
    for y in range(y0, y1):
        for x in range(x0, x1):
            m.append(1 if diff[y * w + x] else 0)
    return x0, y0, x1 - x0, y1 - y0, m + car_planes(sp, x0, y0, x1, y1)


def lit_layer(sp, glow=3, strength=0.55):
    """The lamps' light: their own pixels plus a soft halo, as additive RGB565."""
    w, h = sp.w, sp.h
    er = [sp.e[j][0] for j in range(w * h)]
    eg = [sp.e[j][1] for j in range(w * h)]
    eb = [sp.e[j][2] for j in range(w * h)]
    if max(er + eg + eb) <= 0.0:
        return None
    br = pxl.blur(er, w, h, glow, 2)
    bg = pxl.blur(eg, w, h, glow, 2)
    bb = pxl.blur(eb, w, h, glow, 2)
    tot = [(er[j] + br[j] * strength, eg[j] + bg[j] * strength, eb[j] + bb[j] * strength) for j in range(w * h)]
    on = [rgb565(c) for c in tot]
    xs = [j % w for j, v in enumerate(on) if v]
    if not xs:
        return None
    ys = [j // w for j, v in enumerate(on) if v]
    x0, x1, y0, y1 = min(xs), max(xs) + 1, min(ys), max(ys) + 1
    data = bytearray()
    for y in range(y0, y1):
        for x in range(x0, x1):
            data += struct.pack("<H", on[y * w + x])
    return x0, y0, x1 - x0, y1 - y0, data


def a8_layer(sp, plane):
    w = sp.w
    xs = [j % w for j, v in enumerate(plane) if v]
    if not xs:
        return None
    ys = [j // w for j, v in enumerate(plane) if v]
    x0, x1, y0, y1 = min(xs), max(xs) + 1, min(ys), max(ys) + 1
    data = bytearray()
    for y in range(y0, y1):
        for x in range(x0, x1):
            data.append(plane[y * w + x])
    return x0, y0, x1 - x0, y1 - y0, data


def meta_blob(points, anchor):
    out = bytearray(struct.pack("<H", len(points) + 1))
    out += struct.pack("<8shh", b"anchor", int(round(anchor[0])), int(round(anchor[1])))
    for k in sorted(points):
        v = points[k]
        out += struct.pack("<8shh", k.encode("ascii")[:8], int(round(v[0])), int(round(v[1])))
    return out


FRAME_IDS = {"l2": "l2", "l1": "l1", "c": "c", "r1": "r1", "r2": "r2", "side": "side", "front": "front"}


FINISHES = {"gloss": 0, "metallic": 1, "brushed": 2, "matte": 3}


def info_blob(meta):
    r, g, b = (pxl.to8(v) for v in meta["paint"])
    return meta_blob({"rg": (r, g), "bf": (b, FINISHES.get(meta.get("finish"), 0))}, (0, 0))


def pack_car_group(pack, meta, frames, previews=None, paint=None):
    group = meta["group"]
    if group == "race":
        pack.add("info", F_META, 0, 0, info_blob(meta))
    for fname in meta["frames"]:
        sprites = {layer: pixelize.pixelize(frames[(fname, layer)]) for layer in meta["layers"]}
        # one canvas for every layer of the frame: the union of their boxes
        bx = [s.bbox() for s in sprites.values() if s.bbox()]
        x0, y0 = min(b[0] for b in bx), min(b[1] for b in bx)
        x1, y1 = max(b[2] for b in bx), max(b[3] for b in bx)
        # the underglow reaches past the body and its shadow
        ug = a8_layer(sprites["base"], sprites["base"].u)
        if ug:
            x0, y0 = min(x0, ug[0]), min(y0, ug[1])
            x1, y1 = max(x1, ug[0] + ug[2]), max(y1, ug[1] + ug[3])
        sprites = {k: s.crop(x0, y0, x1, y1) for k, s in sprites.items()}
        base = sprites["base"]
        fid = group if group in ("side", "front") else "race/" + fname
        pack.add(fid, F_CAR, base.w, base.h, car_planes(base, 0, 0, base.w, base.h), base.anchor[0], base.anchor[1])
        pack.add(fid + "/pt", F_META, 0, 0, meta_blob(base.points, base.anchor))
        lit = lit_layer(base)
        if lit:
            pack.add(fid + "/lit", F_ADD565, lit[2], lit[3], lit[4], lit[0], lit[1])
        ug = a8_layer(base, base.u)
        if ug:
            pack.add(fid + "/ug", F_A8, ug[2], ug[3], ug[4], ug[0], ug[1])
        for layer in meta["layers"]:
            if layer == "base":
                continue
            ov = overlay(base, sprites[layer])
            if ov:
                pack.add(fid + "/" + layer, F_CAROV, ov[2], ov[3], ov[4], ov[0], ov[1])
            if layer.startswith("dmg"):
                lt = lit_layer(sprites[layer])
                if lt and lit and lt[4] != lit[4]:
                    pack.add(fid + "/" + layer + "l", F_ADD565, lt[2], lt[3], lt[4], lt[0], lt[1])
        if previews is not None:
            previews.append((fid, sprites))


# ---- environment, interface and effects ------------------------------------------------------------

def quantize(pixels, max_colors=255):
    """Median cut on RGB565 values -> (palette list, index list). Index 0 stays for 'transparent'."""
    vals = sorted(set(p for p in pixels if p is not None))
    if len(vals) <= max_colors:
        pal = vals
        look = {v: i + 1 for i, v in enumerate(pal)}
        return pal, [0 if p is None else look[p] for p in pixels]
    counts = {}
    for p in pixels:
        if p is not None:
            counts[p] = counts.get(p, 0) + 1

    def comp(v):
        return ((v >> 11) & 31) * 8, ((v >> 5) & 63) * 4, (v & 31) * 8
    boxes = [list(counts.items())]
    while len(boxes) < max_colors:
        # split the box with the widest channel range (weighted by its pixel count)
        best, bi, bc = -1, -1, 0
        for i, b in enumerate(boxes):
            if len(b) < 2:
                continue
            for c in range(3):
                vs = [comp(v)[c] for v, _ in b]
                r = (max(vs) - min(vs)) * (sum(n for _, n in b) ** 0.5)
                if r > best:
                    best, bi, bc = r, i, c
        if bi < 0:
            break
        b = sorted(boxes[bi], key=lambda t: comp(t[0])[bc])
        tot = sum(n for _, n in b)
        acc, cut = 0, 1
        for k, (_, n) in enumerate(b):
            acc += n
            if acc >= tot / 2:
                cut = max(1, min(len(b) - 1, k + 1))
                break
        boxes[bi:bi + 1] = [b[:cut], b[cut:]]
    pal = []
    look = {}
    for b in boxes:
        tot = sum(n for _, n in b)
        r = sum(comp(v)[0] * n for v, n in b) / tot
        g = sum(comp(v)[1] * n for v, n in b) / tot
        bl = sum(comp(v)[2] * n for v, n in b) / tot
        c = rgb565((r / 255.0, g / 255.0, bl / 255.0))
        idx = len(pal) + 1
        pal.append(c)
        for v, _ in b:
            look[v] = idx
    return pal, [0 if p is None else look[p] for p in pixels]


def image_pixels(im, key_alpha=0.5):
    out = []
    for j in range(im.w * im.h):
        if im.a[j] < key_alpha:
            out.append(None)
        else:
            out.append(rgb565((im.r[j], im.g[j], im.b[j])))
    return out


def idx8_blob(im, keyed=True, max_colors=255):
    px = image_pixels(im) if keyed else [rgb565((im.r[j], im.g[j], im.b[j])) for j in range(im.w * im.h)]
    pal, idx = quantize(px, max_colors)
    pal_b = bytearray(512)
    for i, c in enumerate(pal):
        struct.pack_into("<H", pal_b, (i + 1) * 2, c)
    return pal_b + bytes(idx), len(pal)


def half(im):
    return pxl.downsample(im, 2)


def idx8_mips(im, levels, keyed=True):
    """One palette for a chain of halvings (the far versions of a sprite)."""
    chain = [im]
    for _ in range(levels - 1):
        prev = chain[-1]
        if prev.w < 4 or prev.h < 4:
            break
        nxt = half(prev)
        # keep the key hard at every level
        for j in range(nxt.w * nxt.h):
            nxt.a[j] = 1.0 if nxt.a[j] >= 0.5 else 0.0
        chain.append(nxt)
    allpx = []
    for c in chain:
        allpx += image_pixels(c) if keyed else [rgb565((c.r[j], c.g[j], c.b[j])) for j in range(c.w * c.h)]
    pal, idx = quantize(allpx, 255)
    pal_b = bytearray(512)
    for i, c in enumerate(pal):
        struct.pack_into("<H", pal_b, (i + 1) * 2, c)
    return pal_b + bytes(idx), len(chain)


def rgb565a8_blob(im):
    rgb = bytearray()
    a = bytearray()
    for j in range(im.w * im.h):
        rgb += struct.pack("<H", rgb565((im.r[j], im.g[j], im.b[j])))
        a.append(pxl.to8(im.a[j]))
    return rgb + a


def add565_blob(im):
    out = bytearray()
    for j in range(im.w * im.h):
        k = im.a[j]
        out += struct.pack("<H", rgb565((im.r[j] * k, im.g[j] * k, im.b[j] * k)))
    return out


def a8_blob(im):
    return bytes(pxl.to8(im.a[j]) for j in range(im.w * im.h))


def pack_images(pack, folder):
    """Every PNG in folder with a sidecar JSON {"format": ..., "x": .., "y": .., "mips": n}."""
    with open(os.path.join(folder, "index.json")) as f:
        index = json.load(f)
    for item in index["images"]:
        im = pxl.Image.load(os.path.join(folder, item["file"]))
        # the masters are drawn at twice the game's size (kept for larger screens)
        for _ in range({1: 0, 2: 1, 4: 2}[item.get("master", 2)]):
            im = half(im)
        if item.get("keyed", True):
            for j in range(im.w * im.h):
                im.a[j] = 1.0 if im.a[j] >= 0.5 else 0.0
        fmt = item["format"]
        eid = item["id"]
        x, y = item.get("x", 0), item.get("y", 0)
        if fmt == "idx8":
            blob, n = idx8_blob(im, keyed=item.get("keyed", True))
            pack.add(eid, F_IDX8, im.w, im.h, blob, x, y, extra=n, flags=FL_KEY if item.get("keyed", True) else 0)
        elif fmt == "idx8mip":
            blob, n = idx8_mips(im, item.get("mips", 3), keyed=item.get("keyed", True))
            pack.add(eid, F_IDX8MIP, im.w, im.h, blob, x, y, extra=n, flags=FL_KEY if item.get("keyed", True) else 0)
        elif fmt == "rgb565":
            data = bytearray()
            for p in image_pixels(im, 0.5 if item.get("keyed") else -1):
                data += struct.pack("<H", 0xF81F if p is None else (p if p != 0xF81F else 0xF81E))
            pack.add(eid, F_RGB565, im.w, im.h, data, x, y, flags=FL_KEY if item.get("keyed") else 0)
        elif fmt == "rgb565a8":
            pack.add(eid, F_RGB565A8, im.w, im.h, rgb565a8_blob(im), x, y)
        elif fmt == "add565":
            pack.add(eid, F_ADD565, im.w, im.h, add565_blob(im), x, y)
        elif fmt == "a8":
            pack.add(eid, F_A8, im.w, im.h, a8_blob(im), x, y)
        else:
            raise ValueError("%s: unknown format %s" % (eid, fmt))
    for item in index.get("meta", []):
        pts = {k: tuple(v) for k, v in item["points"].items()}
        pack.add(item["id"], F_META, 0, 0, meta_blob(pts, item.get("anchor", (0, 0))))


# ---- main --------------------------------------------------------------------------------------------

PLAYER = ("chronos", "kairo", "mizuno", "shinobi", "tora")
TRAFFIC = ("sedan", "van", "taxi")


def build(out_dir, preview_dir=None, only=None):
    packs = []
    previews = {}
    for name in PLAYER:
        if only and name not in only:
            continue
        pk = Pack("car_%s.pua" % name)
        pv = []
        for group in ("race", "side", "front"):
            meta, frames = load_car_group(os.path.join(SRC, "cars", name), group)
            pack_car_group(pk, meta, frames, pv)
        previews[name] = pv
        packs.append(pk)
        print("  %s: %d entries" % (pk.name, len(pk.entries)))
    if not only or "traffic" in only:
        pk = Pack("traffic.pua")
        for name in TRAFFIC:
            meta, frames = load_car_group(os.path.join(SRC, "cars", name), "race")
            sp = pixelize.pixelize(frames[("c", "base")])
            b = sp.bbox()
            sp = sp.crop(*b)
            pk.add(name, F_CAR, sp.w, sp.h, car_planes(sp, 0, 0, sp.w, sp.h), sp.anchor[0], sp.anchor[1])
            lit = lit_layer(sp)
            if lit:
                pk.add(name + "/lit", F_ADD565, lit[2], lit[3], lit[4], lit[0], lit[1])
            pk.add(name + "/pt", F_META, 0, 0, meta_blob(sp.points, sp.anchor))
            pk.add(name + "/info", F_META, 0, 0, info_blob(meta))
            previews[name] = [("race/c", {"base": sp})]
        packs.append(pk)
        print("  %s: %d entries" % (pk.name, len(pk.entries)))
    for nm in ("env", "ui", "fx"):
        if only and nm not in only:
            continue
        folder = os.path.join(SRC, nm)
        if os.path.exists(os.path.join(folder, "index.json")):
            pk = Pack(nm + ".pua")
            pack_images(pk, folder)
            packs.append(pk)
            print("  %s: %d entries" % (pk.name, len(pk.entries)))
    os.makedirs(out_dir, exist_ok=True)
    man_path = os.path.join(out_dir, "manifest.json")
    manifest = {"format": "PUA1", "version": VERSION, "packs": []}
    if only and os.path.exists(man_path):
        with open(man_path) as f:
            manifest = json.load(f)
    by_name = {p["file"]: p for p in manifest["packs"]}
    for pk in packs:
        blob = pk.bytes()
        with open(os.path.join(out_dir, pk.name), "wb") as f:
            f.write(blob)
        by_name[pk.name] = pk.manifest(blob)
    manifest["packs"] = [by_name[k] for k in sorted(by_name)]
    manifest["origin"] = "original artwork for Pocket Underground: tools/art renders assets_src, tools/pack_assets.py packs it"
    with open(man_path, "w") as f:
        json.dump(manifest, f, indent=1, sort_keys=True)
        f.write("\n")
    total = sum(p["bytes"] for p in manifest["packs"])
    print("packed %d files, %d bytes" % (len(manifest["packs"]), total))
    if preview_dir:
        write_previews(previews, preview_dir)


def write_previews(previews, d):
    os.makedirs(d, exist_ok=True)
    import cars
    for name, items in previews.items():
        paint = (cars.CARS.get(name) or cars.TRAFFIC[name]).paint
        for fid, sprites in items:
            for layer, sp in sprites.items():
                im = pixelize.compose(sp, paint, lit=False)
                im.save(os.path.join(d, "%s_%s_%s.png" % (name, fid.replace("/", "-"), layer)), 4)


def check(out_dir):
    """Validates every pack against the manifest: header, TOC CRC, entry CRCs and sizes."""
    with open(os.path.join(out_dir, "manifest.json")) as f:
        manifest = json.load(f)
    bad = 0
    for p in manifest["packs"]:
        path = os.path.join(out_dir, p["file"])
        try:
            blob = open(path, "rb").read()
        except OSError:
            print("MISSING", p["file"])
            bad += 1
            continue
        magic, ver, count, dsize, tcrc = HEADER.unpack_from(blob, 0)
        toc = blob[16:16 + count * ENTRY.size]
        ok = magic == MAGIC and ver == VERSION and zlib.crc32(toc) & 0xFFFFFFFF == tcrc
        ok = ok and len(blob) == 16 + len(toc) + dsize and count == len(p["entries"])
        data = blob[16 + len(toc):]
        for i in range(count):
            eid, fmt, fl, w, h, x, y, ex, off, size, crc = ENTRY.unpack_from(toc, i * ENTRY.size)
            if off + size > len(data) or zlib.crc32(data[off:off + size]) & 0xFFFFFFFF != crc:
                ok = False
        print(("ok     " if ok else "BAD    ") + p["file"])
        bad += 0 if ok else 1
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=OUT)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--preview")
    ap.add_argument("--only", action="append")
    a = ap.parse_args()
    if a.check:
        sys.exit(1 if check(a.out) else 0)
    build(a.out, a.preview, a.only)


if __name__ == "__main__":
    main()
