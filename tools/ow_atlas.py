#!/usr/bin/env python3
"""Rebuild assets/tiles/ow_atlas.png from vendored real-pixel sources.

Every cell is derived from real, pre-made pixels in licensed packs by crop,
alpha-key and palette/HSV ramp only (LUFIA2_OPERATION rules 1/4):

  grass fill   assets/source/openrtp/ChipSet/World.png        (2,14)         CC0
  grass vars   assets/source/openrtp/ChipSet/World.png        (0,12)-(2,15)  CC0  (row 12)
  canopy fill  assets/source/openrtp/ChipSet/retro_World.png  dark foliage  CC0
  snow fill    assets/source/openrtp/ChipSet/retro_World.png  white foliage CC0
  rock fill    assets/source/overworld/mrbeast_worldmap/mountains.png       CC-BY
  water frames assets/source/openrtp/ChipSet/World.png        (0,0)-(5,5)   CC0

Mask geometry (which pixels are opaque / rim-dark / keyed out) is taken from
the existing shipped ow_atlas.png; only the pixel values are replaced with
ramped real-source texture. Target palette sampled from reference/lufia2
frames 17/19 (grass (37,100,30), water (23,49,146)).

    python3 tools/ow_atlas.py            # writes assets/tiles/ow_atlas.png
"""
from __future__ import annotations

import pathlib
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parents[1]
OUT = ROOT / "assets" / "tiles" / "ow_atlas.png"
RW = ROOT / "assets" / "source" / "openrtp" / "ChipSet" / "retro_World.png"
WLD = ROOT / "assets" / "source" / "openrtp" / "ChipSet" / "World.png"
MBM = ROOT / "assets" / "source" / "overworld" / "mrbeast_worldmap" / "mountains.png"

REF_GRASS = (37, 100, 30)
REF_FOREST = (56, 120, 28)      # lit canopy green sampled from ref 17 forest
REF_WATER = (23, 49, 146)
REF_DEEP = (13, 27, 104)
REF_ROCK = (148, 140, 126)      # warm gray boulder (ref 17/19 clusters)


def ramp_to(img: Image.Image, target: tuple[int, int, int]) -> Image.Image:
    """Linear per-channel palette ramp: map the crop's mean colour onto target."""
    px = img.load()
    n = 0
    sr = sg = sb = 0
    for y in range(img.height):
        for x in range(img.width):
            r, g, b, a = px[x, y]
            if a:
                sr += r
                sg += g
                sb += b
                n += 1
    if not n:
        return img
    mr, mg, mb = sr / n, sg / n, sb / n
    kr = target[0] / max(mr, 1.0)
    kg = target[1] / max(mg, 1.0)
    kb = target[2] / max(mb, 1.0)
    out = Image.new("RGBA", img.size)
    po = out.load()
    for y in range(img.height):
        for x in range(img.width):
            r, g, b, a = px[x, y]
            po[x, y] = (min(255, int(r * kr)), min(255, int(g * kg)),
                        min(255, int(b * kb)), a)
    return out


def lift_to(img: Image.Image, target: tuple[int, int, int]) -> Image.Image:
    """Additive palette ramp: shift every channel by (target - source mean).

    Unlike ramp_to (pure scale) this lifts near-black shadows, so a very dark
    source keeps its relative contrast without ending up red-less."""
    px = img.load()
    n = 0
    sr = sg = sb = 0
    for y in range(img.height):
        for x in range(img.width):
            r, g, b, a = px[x, y]
            if a:
                sr += r
                sg += g
                sb += b
                n += 1
    if not n:
        return img
    dr, dg, db = target[0] - sr / n, target[1] - sg / n, target[2] - sb / n
    out = Image.new("RGBA", img.size)
    po = out.load()
    for y in range(img.height):
        for x in range(img.width):
            r, g, b, a = px[x, y]
            po[x, y] = (max(0, min(255, int(r + dr))), max(0, min(255, int(g + dg))),
                        max(0, min(255, int(b + db))), a)
    return out


def crop(path: pathlib.Path, cx: int, cy: int) -> Image.Image:
    im = Image.open(path).convert("RGBA")
    return im.crop((cx * 16, cy * 16, cx * 16 + 16, cy * 16 + 16))


def find_block(path: pathlib.Path, pred, min_px: int = 600) -> tuple[int, int]:
    """Locate the top-left cell of the densest 3x3-cell region matching pred."""
    im = Image.open(path).convert("RGBA")
    px = im.load()
    W, H = im.width // 16, im.height // 16
    best, bx, by = 0, 0, 0
    for cy in range(H - 2):
        for cx in range(W - 2):
            n = 0
            for y in range(cy * 16, (cy + 3) * 16):
                for x in range(cx * 16, (cx + 3) * 16):
                    if pred(px[x, y]):
                        n += 1
            if n > best:
                best, bx, by = n, cx, cy
    if best < min_px:
        raise SystemExit(f"block not found in {path} (best {best})")
    return bx, by


def lum(c) -> float:
    return 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2]


def rebuild() -> None:
    atlas = Image.open(OUT).convert("RGBA")
    ap = atlas.load()

    # ---- fill textures (ramped to the reference palette) ----------------
    # World.png (2,14) is dappled RPG grass: twelve colours with light and
    # dark speckle. retro_World (1,11) is a three-colour flat field — at
    # screen scale it reads as an empty lawn no matter what hue it is ramped
    # to, which is how the first overworld pass shipped a "correctly coloured"
    # meadow with no texture at all.
    grass = ramp_to(crop(WLD, 2, 14), REF_GRASS)                # textured grass
    water = ramp_to(crop(WLD, 1, 1), REF_WATER)
    deep = ramp_to(crop(WLD, 2, 2), REF_DEEP)
    rock = ramp_to(crop(MBM, 2, 2), REF_ROCK)                   # mountain interior
    snowrock = ramp_to(crop(MBM, 8, 2), REF_ROCK)

    fb = find_block(RW, lambda c: c[3] > 0 and c[1] < 90 and c[1] > c[0] and c[1] > c[2])
    canopy = lift_to(crop(RW, fb[0] + 1, fb[1] + 1), REF_FOREST)  # foliage fill
    snowfill = crop(RW, fb[0] + 2, fb[1] + 1)                    # white foliage (right of canopy)

    gp, cp, sp, rp, srp = grass.load(), canopy.load(), snowfill.load(), rock.load(), snowrock.load()
    wp, dp = water.load(), deep.load()

    def fill_tile(fp, x, y):
        return fp[x % 16, y % 16][:3]

    rim_rows = {1: 0.45, 9: 0.55, 10: 0.6}   # darken factor for rim/shadow px
    for row in range(16):
        for col in range(16):
            # Rim/shadow pixels are found relative to the cell's median
            # luminance, so re-running on an already-rebuilt atlas is a no-op.
            thr = None
            if row in rim_rows:
                lums = sorted(lum(ap[col * 16 + x, row * 16 + y])
                              for y in range(16) for x in range(16)
                              if ap[col * 16 + x, row * 16 + y][3] > 0)
                if lums:
                    thr = lums[len(lums) // 2] * 0.72
            for y in range(16):
                for x in range(16):
                    ox, oy = col * 16 + x, row * 16 + y
                    old = ap[ox, oy]
                    if old[3] == 0:
                        continue
                    if row == 0:
                        if col < 4:
                            ap[ox, oy] = (*fill_tile(wp, x, y), 255)
                        elif col < 8:
                            ap[ox, oy] = (*fill_tile(dp, x, y), 255)
                        continue
                    if row == 1:                               # grass coasts
                        f = fill_tile(gp, x, y)
                        if thr is not None and lum(old) < thr:
                            f = tuple(int(v * rim_rows[row]) for v in f)
                        ap[ox, oy] = (*f, 255)
                    elif row in (6, 7):                        # canopy forests
                        ap[ox, oy] = (*fill_tile(cp, x, y), 255)
                    elif row == 8:                             # snow forest
                        ap[ox, oy] = (*fill_tile(sp, x, y), 255)
                    elif row in (9, 10):                       # mountains
                        f = fill_tile(rp if row == 9 else srp, x, y)
                        if thr is not None and lum(old) < thr:
                            f = tuple(int(v * rim_rows[row]) for v in f)
                        ap[ox, oy] = (*f, 255)

    # Row 12: eight interior-grass variants. The renderer picks one per tile
    # by hash (world.cpp, lmask==15), so the vale is dappled meadow instead
    # of a single 16x16 colour field repeated five hundred times.
    # Row 12 was never read by the runtime (drawAtlasCell uses rows 0-11,13).
    grass_vars = [
        (2, 12), (2, 13), (2, 14), (2, 15),
        (0, 12), (0, 13), (0, 14), (0, 15),
    ]
    for i, (cx, cy) in enumerate(grass_vars):
        tile = ramp_to(crop(WLD, cx, cy), REF_GRASS)
        tp = tile.load()
        for y in range(16):
            for x in range(16):
                ap[i * 16 + x, 12 * 16 + y] = (*tp[x, y][:3], 255)

    atlas.save(OUT)
    print(f"wrote {OUT}  canopy block @ {fb}  grass vars @ row 12")


if __name__ == "__main__":
    rebuild()
