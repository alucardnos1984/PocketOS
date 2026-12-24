# Pocket Underground: asset pipeline

**State: planned (Phase 3).** Phase 1 has no runtime assets: its screens are
drawn by code with development artwork, and the developer font is string art
in `main/pu_gfx.c`.

## Plan

```text
assets_src/            editable masters (PNG, 2x the runtime size for Android)
    cars/<car>/        rear, rear_l, rear_r, side, front34, thumb, + layers
    ...
tools/
    pack_assets.py     masters -> runtime files + manifest (Python 3, stdlib only)
card/games/pocket_underground/assets/
    *.pua              packed runtime files
    manifest.json      one entry per asset
```

- **Formats**: RGB565 (little-endian in the file, the core's order), with a
  1-bit mask or 4-bit alpha; indexed bodies (region id + shade) coloured
  through a palette LUT per paint; pre-scaled mip levels for distance;
  RLE for sprites with large transparent areas.
- **Manifest fields**: asset id, source path, runtime path, width, height,
  pixel format, transparency, frames, attachment points, mip levels, origin
  ("original, made for Pocket Underground" + author/tool), licence.
- **Reproducible**: the packer is deterministic (same inputs, same bytes);
  a test checks every manifest entry exists, has the stated size and format,
  and that no asset is unreferenced.
- **No third-party packages**: PNG decode/encode with `zlib` from the
  standard library, as the host PNG writer in `platform/host/pu_host.c`
  already does.
- **Originality**: every asset is drawn or generated for this game; nothing
  is traced from a real car's badge, a film or another game.
