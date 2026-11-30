#!/usr/bin/env python3
"""Build assets/tiles/ow_world.png  (the overworld terrain atlas).

Every pixel is a crop of a real, licensed source sheet.  Nothing is drawn:

  terrain   assets/source/openrtp/ChipSet/World.png          (CC0, OpenRTP)
  canopy    assets/source/openrtp/ChipSet/World.png          (CC0, OpenRTP)
  peaks     assets/source/openrtp/ChipSet/World.png          (CC0, OpenRTP)

The only operations are: crop, alpha-key by palette index, per-group palette
ramp toward colours sampled from reference/lufia2 frames 17/19, and packing.
The alpha key is exact -- it removes the six palette indices that make up the
chipset's flat meadow background, so tree and peak tiles become overlays that
sit on the graded grass instead of carrying their own square of grass.

The atlas is a fixed 16x8 grid of 16x16 cells.  Cell coordinates are exported
to src/ow_slots.hpp so the C++ renderer and this builder cannot drift apart.

    python3 tools/ow_tiles_build.py          # rebuild the atlas + slot header
"""

from __future__ import annotations

import pathlib

import numpy as np
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parents[1]
WORLD = ROOT / "assets" / "source" / "openrtp" / "ChipSet" / "World.png"
EXTERIOR = ROOT / "assets" / "source" / "openrtp" / "ChipSet" / "Exterior.png"
OUT_PNG = ROOT / "assets" / "tiles" / "ow_world.png"
OUT_HPP = ROOT / "src" / "ow_slots.hpp"

COLS, ROWS = 16, 8

# ------------------------------------------------------------------ palette
# Targets sampled from the reference frames: deep meadow, dark canopy, deep
# water, warm sand, warm grey rock.
TARGET = {
    "grass":  (52, 112, 46),
    "canopy": (34, 84, 36),
    "water":  (20, 46, 122),
    "deep":   (26, 54, 116),
    "sand":   (206, 182, 134),
    "dirt":   (150, 122, 84),
    "road":   (122, 98, 68),
    "snow":   (226, 232, 238),
    "rock":   (118, 112, 104),
    "peak":   (132, 100, 66),
    "snowpeak": (208, 214, 224),
}

# The flat meadow background indices of World.png: the three dither greens of
# the grass plus its highlight.  Deliberately NOT 99/105, which are the dark
# green outline and shadow colours -- keying those punched holes through tree
# crowns and hill rims, which is what made the woods look sliced.
MEADOW_INDICES = {113, 122, 124, 125}

# ------------------------------------------------------------------ layout
# name -> (col, row).  Blocks (canopy/peak/boulder) are 3x3; their top-left
# cell is recorded and the renderer addresses them as base + row*COLS + col.
SLOTS = {
    "GRASS_A": (0, 0),
    "GRASS_B": (1, 0),
    "GRASS_C": (2, 0),
    "GRASS_D": (3, 0),
    "SAND":    (4, 0),
    "DIRT":    (5, 0),
    "ROAD":    (6, 0),
    "SNOW":    (7, 0),
    "SWAMP":   (8, 0),
    "ROCK":    (9, 0),
    "SAVANNA": (10, 0),
    "RIVERBED": (11, 0),

    "WATER_A": (0, 1),
    "WATER_B": (1, 1),
    "WATER_C": (2, 1),
    "WATER_D": (3, 1),
    "DEEP":    (4, 1),
    "SHORE_N": (5, 1),
    "SHORE_E": (6, 1),
    "SHORE_S": (7, 1),
    "SHORE_W": (8, 1),
    "SNOWROCK": (13, 1),

    "BANK_N":  (9, 1),
    "BANK_E":  (10, 1),
    "BANK_S":  (11, 1),
    "BANK_W":  (12, 1),

    "BUSH":    (3, 2),
    "TUFT":    (3, 3),
    "FLOWER":  (3, 4),

    "CANOPY_IN0": (0, 5),
    "CANOPY_IN1": (1, 5),
    "CANOPY_IN2": (2, 5),
    "CANOPY_IN3": (3, 5),
    "PEAK_IN0":   (4, 5),
    "PEAK_IN1":   (5, 5),
    "PEAK_IN2":   (6, 5),
    "PEAK_IN3":   (7, 5),
    "HILL_TOP":   (7, 2),

    "TREE_ROUND":  (0, 6),
    "TREE_PINE":   (1, 6),
    "BUSH_FLOWER": (2, 6),
    "ROCK_SMALL":  (3, 6),

    "CANOPY":  (0, 2),   # 3x3 block, top-left cell
    "PEAK":    (4, 2),   # 3x3 block, top-left cell
}

BLOCK_W = {"CANOPY": 3, "PEAK": 3}


def cell(img: Image.Image, cx: int, cy: int) -> Image.Image:
    return img.crop((cx * 16, cy * 16, cx * 16 + 16, cy * 16 + 16))


def ramp_mean(rgba: np.ndarray, target: tuple[int, int, int]) -> np.ndarray:
    """Scale each channel so the visible mean lands on `target`.

    Relative contrast is preserved; only the palette moves.  Fully transparent
    pixels are left alone.
    """
    out = rgba.astype(np.float32)
    mask = out[..., 3] > 0
    if not mask.any():
        return rgba
    mean = out[..., :3][mask].mean(axis=0)
    factor = np.array(target, dtype=np.float32) / np.maximum(mean, 1.0)
    out[..., :3] = np.clip(out[..., :3] * factor, 0, 255)
    return out.astype(np.uint8)


def clamp_lum(rgba: np.ndarray, ceiling: float) -> np.ndarray:
    """Pull highlights below `ceiling` luminance, keeping their hue.

    The OpenRTP rock and water cards carry a few near-white dither pixels that
    read as snow at 1x; scaling them down keeps the texture and drops the pop.
    """
    out = rgba.astype(np.float32)
    rgb = out[..., :3]
    lum = 0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2]
    over = (lum > ceiling) & (out[..., 3] > 0)
    if over.any():
        scale = np.ones_like(lum)
        scale[over] = ceiling / lum[over]
        rgb *= scale[..., None]
        out[..., :3] = np.clip(rgb, 0, 255)
    return out.astype(np.uint8)


def desaturate(rgba: np.ndarray, amount: float) -> np.ndarray:
    out = rgba.astype(np.float32)
    rgb = out[..., :3]
    lum = (0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2])[..., None]
    out[..., :3] = np.clip(rgb * (1.0 - amount) + lum * amount, 0, 255)
    return out.astype(np.uint8)


def shore_band(strip: np.ndarray) -> np.ndarray:
    """Grade a real shore strip into dark wet rim + pale surf.

    Shape (the chipset's dithered waterline) is untouched; only the palette
    moves, which keeps the foam ragged instead of a drawn straight line.
    """
    out = strip.astype(np.float32)
    rgb = out[..., :3]
    lum = 0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2]
    rim = lum < 70.0
    surf = lum > 150.0
    mid = ~(rim | surf)
    out[..., :3][rim] = np.array([9.0, 22.0, 48.0])
    out[..., :3][mid] = np.array([26.0, 68.0, 132.0])
    t = np.clip((lum[surf] - 150.0) / 105.0, 0.0, 1.0)[:, None]
    low = np.array([86.0, 132.0, 176.0])
    high = np.array([166.0, 202.0, 226.0])
    out[..., :3][surf] = low + (high - low) * t
    return out.astype(np.uint8)


def alpha_key(img: Image.Image, indices: set[int]) -> Image.Image:
    """Make every pixel whose palette index is in `indices` transparent."""
    pal = img.convert("P")
    idx = np.array(pal, dtype=np.uint8)
    rgba = np.array(pal.convert("RGBA"), dtype=np.uint8)
    rgba[idx == 255] = (0, 0, 0, 0)
    for i in indices:
        rgba[idx == i] = (0, 0, 0, 0)
    return Image.fromarray(rgba, "RGBA")


def src_cell(cx: int, cy: int, key: bool = False) -> Image.Image:
    img = Image.open(WORLD)
    tile = cell(img, cx, cy)
    if key:
        tile = alpha_key(tile, MEADOW_INDICES)
    return tile


def exterior_cell(cx: int, cy: int) -> Image.Image:
    img = Image.open(EXTERIOR)
    pal = img.convert("P")
    idx = np.array(pal, dtype=np.uint8)
    rgba = np.array(pal.convert("RGBA"), dtype=np.uint8)
    # Exterior objects are drawn on palette index 0, its transparency colour.
    rgba[idx == 0] = (0, 0, 0, 0)
    tile = Image.fromarray(rgba, "RGBA").crop((cx * 16, cy * 16, cx * 16 + 16, cy * 16 + 16))
    return tile


def build() -> None:
    atlas = Image.new("RGBA", (COLS * 16, ROWS * 16), (0, 0, 0, 0))

    placed: set[tuple[int, int]] = set()

    def put(name: str, tile: Image.Image, target: str | None = None) -> None:
        col, row = SLOTS[name]
        if (col, row) in placed:
            raise SystemExit(f"slot collision at {col},{row} ({name})")
        placed.add((col, row))
        arr = np.array(tile.convert("RGBA"), dtype=np.uint8)
        if target:
            arr = ramp_mean(arr, TARGET[target])
        atlas.paste(Image.fromarray(arr, "RGBA"), (col * 16, row * 16))

    # ---- ground fills -----------------------------------------------------
    # Four meadow cells that read as the same field when interleaved.
    grass_factor = None
    grass_cells = [(0, 8), (1, 8), (0, 9), (2, 10)]
    for i, (cx, cy) in enumerate(grass_cells):
        t = src_cell(cx, cy)
        arr = np.array(t.convert("RGBA"), dtype=np.uint8).astype(np.float32)
        mean = arr[..., :3].reshape(-1, 3).mean(axis=0)
        factor = np.array(TARGET["grass"], np.float32) / np.maximum(mean, 1.0)
        if grass_factor is None:
            grass_factor = factor
        arr[..., :3] = np.clip(arr[..., :3] * grass_factor, 0, 255)
        atlas.alpha_composite(Image.fromarray(arr.astype(np.uint8), "RGBA"),
                              (SLOTS[f"GRASS_{'ABCD'[i]}"][0] * 16,
                               SLOTS[f"GRASS_{'ABCD'[i]}"][1] * 16))

    # Four meadow tones, selected by a low-frequency field, so open ground is
    # dappled rather than one flat green sheet.
    grass_tone = [(49, 106, 43), (52, 112, 46), (55, 118, 48), (58, 124, 51)]
    for i, tone in enumerate(grass_tone):
        col, row = SLOTS[f"GRASS_{'ABCD'[i]}"]
        arr = np.array(src_cell(*(grass_cells[i])).convert("RGBA"))
        atlas.alpha_composite(Image.fromarray(ramp_mean(arr, tone), "RGBA"),
                              (col * 16, row * 16))

    put("SAND", src_cell(10, 2), "sand")
    put("DIRT", src_cell(7, 2), "dirt")
    put("ROAD", src_cell(7, 2), "road")
    put("SNOW", src_cell(10, 6), "snow")
    put("SWAMP", src_cell(0, 9), "canopy")
    put("ROCK", src_cell(9, 10), "rock")
    put("SNOWROCK", src_cell(9, 11), "snowpeak")
    put("SAVANNA", src_cell(6, 9), "sand")
    put("RIVERBED", src_cell(1, 7), "dirt")

    # ---- water ------------------------------------------------------------
    for i, (cx, cy) in enumerate([(0, 4), (1, 4), (2, 4), (3, 4)]):
        t = src_cell(cx, cy)
        arr = ramp_mean(np.array(t.convert("RGBA")), TARGET["water"])
        arr = clamp_lum(arr, 168)
        atlas.alpha_composite(Image.fromarray(arr, "RGBA"),
                              (SLOTS[f"WATER_{'ABCD'[i]}"][0] * 16,
                               SLOTS[f"WATER_{'ABCD'[i]}"][1] * 16))
    deep = ramp_mean(np.array(src_cell(1, 7).convert("RGBA")), TARGET["deep"])
    put("DEEP", Image.fromarray(clamp_lum(deep, 120), "RGBA"))

    # Shore bands: the coast art of World.png cell (0,2) is a 16x4 strip of
    # dark wet rim + bright surf.  Crop exactly that strip and rotate it, so
    # every shore pixel is a real chipset pixel.
    strip = src_cell(0, 2).crop((0, 2, 16, 5))
    strip = shore_band(np.array(strip.convert("RGBA")))
    strip_img = Image.fromarray(strip, "RGBA")
    # North band: rim at the top edge.
    north = Image.new("RGBA", (16, 16), (0, 0, 0, 0))
    north.alpha_composite(strip_img, (0, 0))
    put("SHORE_N", north)
    # South band: flip so the rim is at the bottom edge.
    south = Image.new("RGBA", (16, 16), (0, 0, 0, 0))
    south.alpha_composite(strip_img.transpose(Image.FLIP_TOP_BOTTOM), (0, 13))
    put("SHORE_S", south)
    # East band: rim along the right edge.
    east = Image.new("RGBA", (16, 16), (0, 0, 0, 0))
    east.alpha_composite(strip_img.transpose(Image.ROTATE_270), (13, 0))
    put("SHORE_E", east)
    # West band: rim along the left edge.
    west = Image.new("RGBA", (16, 16), (0, 0, 0, 0))
    west.alpha_composite(strip_img.transpose(Image.ROTATE_90), (0, 0))
    put("SHORE_W", west)

    # Bank (river) bands: the same chipset rim row, with no surf, so a narrow
    # river gets a dark wet edge instead of a full ocean beach on both sides.
    rim = np.array(src_cell(0, 2).crop((0, 2, 16, 4)).convert("RGBA"))
    rim[..., :3] = np.array([10.0, 24.0, 52.0], dtype=np.float32)
    rim_img = Image.fromarray(rim, "RGBA")
    for name, mode, xy in (("BANK_N", None, (0, 0)),
                           ("BANK_S", Image.FLIP_TOP_BOTTOM, (0, 14)),
                           ("BANK_E", Image.ROTATE_270, (14, 0)),
                           ("BANK_W", Image.ROTATE_90, (0, 0))):
        band = Image.new("RGBA", (16, 16), (0, 0, 0, 0))
        tile = rim_img if mode is None else rim_img.transpose(mode)
        band.alpha_composite(tile, xy)
        put(name, band)

    # ---- canopy block (3x3, alpha-keyed meadow background) ----------------
    cx0, cy0 = SLOTS["CANOPY"]
    for r in range(3):
        for c in range(3):
            tile = src_cell(c, 13 + r, key=True)
            arr = ramp_mean(np.array(tile.convert("RGBA")), TARGET["canopy"])
            placed.add((cx0 + c, cy0 + r))
            atlas.paste(Image.fromarray(arr, "RGBA"),
                        ((cx0 + c) * 16, (cy0 + r) * 16))

    # ---- peak block (3x3, alpha-keyed) ------------------------------------
    # The sheet's brown mound autotile: cols 6-8, rows 1-3 are the rounded rim
    # and body of one hill, and row 0 is its overhang (the rim spilling one row
    # up into the tile above).  Tiling the isolated cones at cols 3-5 instead
    # gave a grid of identical cones with a cut-square edge, which is what the
    # first pass looked like.
    px0, py0 = SLOTS["PEAK"]
    for r in range(3):
        for c in range(3):
            tile = src_cell(6 + c, 1 + r, key=True)
            arr = ramp_mean(np.array(tile.convert("RGBA")), TARGET["peak"])
            placed.add((px0 + c, py0 + r))
            atlas.paste(Image.fromarray(arr, "RGBA"),
                        ((px0 + c) * 16, (py0 + r) * 16))

    # Interior tone variants: the middle cell of each block, lifted or dropped a
    # few percent, chosen by a slow field so a large wood or massif is mottled.
    canopy_center = atlas.crop((SLOTS["CANOPY"][0] * 16 + 16,
                                SLOTS["CANOPY"][1] * 16 + 16,
                                SLOTS["CANOPY"][0] * 16 + 32,
                                SLOTS["CANOPY"][1] * 16 + 32))
    peak_center = atlas.crop((SLOTS["PEAK"][0] * 16 + 16,
                              SLOTS["PEAK"][1] * 16 + 16,
                              SLOTS["PEAK"][0] * 16 + 32,
                              SLOTS["PEAK"][1] * 16 + 32))
    for i, gain in enumerate((0.94, 1.0, 1.06, 0.90)):
        for src_img, prefix in ((canopy_center, "CANOPY_IN"), (peak_center, "PEAK_IN")):
            arr = np.array(src_img.convert("RGBA")).astype(np.float32)
            arr[..., :3] = np.clip(arr[..., :3] * gain, 0, 255)
            col, row = SLOTS[f"{prefix}{i}"]
            atlas.alpha_composite(Image.fromarray(arr.astype(np.uint8), "RGBA"),
                                  (col * 16, row * 16))

    # ---- hill overhang (the rim spilling into the tile above) -------------
    put("HILL_TOP", src_cell(7, 0, key=True), "peak")

    # ---- standing detail (Exterior objects, keyed off index 0) -------------
    put("TREE_ROUND", exterior_cell(20, 9), "canopy")
    put("TREE_PINE", exterior_cell(20, 8), "canopy")
    put("ROCK_SMALL", exterior_cell(19, 8), "rock")
    put("BUSH_FLOWER", exterior_cell(18, 9))

    # ---- scatter details --------------------------------------------------
    put("BUSH", src_cell(0, 12, key=True), "canopy")
    put("TUFT", src_cell(2, 12, key=True), "canopy")
    put("FLOWER", src_cell(0, 12, key=True), "peak")

    atlas.save(OUT_PNG)

    lines = [
        "// ow_slots.hpp -- generated by tools/ow_tiles_build.py. Do not edit.",
        "//",
        "// Cell address of every terrain slot in assets/tiles/ow_world.png.",
        "// A slot index is row * OW_ATLAS_COLS + col.",
        "#pragma once",
        "",
        "namespace apfa {",
        "constexpr int OW_ATLAS_COLS = 16;",
        "constexpr int OW_SLOT(int col, int row) { return row * OW_ATLAS_COLS + col; }",
        "",
    ]
    for name, (col, row) in SLOTS.items():
        lines.append(f"constexpr int OWS_{name} = OW_SLOT({col}, {row});")
    lines.append("")
    for name, w in BLOCK_W.items():
        lines.append(f"constexpr int OWS_{name}_SPAN = {w};")
    lines.append("")
    lines.append("} // namespace apfa")
    lines.append("")
    OUT_HPP.write_text("\n".join(lines))
    print(f"wrote {OUT_PNG} ({atlas.width}x{atlas.height}) and {OUT_HPP}")


if __name__ == "__main__":
    build()
