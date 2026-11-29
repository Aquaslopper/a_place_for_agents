#!/usr/bin/env python3
"""Source complete town buildings from the vendored CC0 JaiGod RPG Pixel Pack.

Real pre-made pixels only: crop to the sprite's opaque bounds (foot-anchored,
native size) and HSV palette ramps on the roof hue family. No drawing, no
whole-sprite tint, no scaling. The roof ramp recolors only the roof's own hue
band (red / blue-gray / green) while preserving the shingle value shading.

    python3 tools/town_buildings.py

Reads  assets/source/jaigod_rpg_pixel_pack/buildings/...
Writes assets/sprites/house_<kind>_<roof>.png  (kind 0..4, roof 0..2)
       assets/sprites/shop_<v>.png             (v 0..3)
"""
from __future__ import annotations

import colorsys
import pathlib

import numpy as np
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parents[1]
SRC = ROOT / "assets" / "source" / "jaigod_rpg_pixel_pack" / "buildings"
OUT = ROOT / "assets" / "sprites"

# Roof hue families (degrees) and saturation scale for the ramp targets.
# Lufia II roofs: dusty red, muted blue-gray, moss green.
ROOF_TARGETS = [
    (6.0, 1.00),    # 0 red
    (224.0, 0.52),  # 1 blue-gray
    (128.0, 0.80),  # 2 green
]

# kind -> source small house (complete 96px sprite, 88px opaque content)
HOUSE_SOURCES = [
    "small_houses/house_small_cottage.png",
    "small_houses/house_small_stone.png",
    "small_houses/house_small_thatch.png",
    "small_houses/house_small_log.png",
    "small_houses/house_small_cottage.png",
]
SHOP_SOURCES = [
    "shops/shop_general.png",
    "shops/shop_potion.png",
    "shops/shop_armory.png",
    "shops/shop_bakery.png",
]


def load_crop(rel: str) -> np.ndarray:
    im = Image.open(SRC / rel).convert("RGBA")
    a = np.array(im)
    ys, xs = np.where(a[:, :, 3] > 0)
    x0, x1, y0, y1 = xs.min(), xs.max(), ys.min(), ys.max()
    return a[y0:y1 + 1, x0:x1 + 1].copy()


def base_roof_hue(px: np.ndarray) -> float:
    """Median hue of the saturated pixels in the top roof band."""
    h, w = px.shape[:2]
    band = px[:int(h * 0.40), w // 2 - 16:w // 2 + 16].astype(float) / 255.0
    hues = []
    for row in band:
        for r, g, b, a in row:
            if a < 0.5:
                continue
            hh, ss, vv = colorsys.rgb_to_hsv(r, g, b)
            if ss > 0.30 and vv > 0.18:
                hues.append(hh * 360.0)
    return float(np.median(hues)) if hues else 0.0


def ramp_roof(px: np.ndarray, target_hue: float, sat_scale: float) -> np.ndarray:
    """Recolor only the roof hue band; keep value shading and everything else."""
    out = px.copy()
    h, w = px.shape[:2]
    src_hue = base_roof_hue(px)
    roof_bottom = int(h * 0.55)
    for y in range(roof_bottom):
        for x in range(w):
            r, g, b, a = px[y, x]
            if a == 0:
                continue
            hh, ss, vv = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
            hd = hh * 360.0
            dh = (hd - src_hue + 180.0) % 360.0 - 180.0
            if abs(dh) > 24.0 or ss < 0.28 or vv < 0.15:
                continue
            nh = ((target_hue + dh) % 360.0) / 360.0
            ns = min(1.0, ss * sat_scale)
            nr, ng, nb = colorsys.hsv_to_rgb(nh, ns, vv)
            out[y, x, 0] = int(round(nr * 255))
            out[y, x, 1] = int(round(ng * 255))
            out[y, x, 2] = int(round(nb * 255))
    return out


def save(px: np.ndarray, name: str) -> None:
    Image.fromarray(px, "RGBA").save(OUT / name)
    print(f"wrote assets/sprites/{name}  {px.shape[1]}x{px.shape[0]}")


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    for kind, rel in enumerate(HOUSE_SOURCES):
        base = load_crop(rel)
        for roof, (hue, sat) in enumerate(ROOF_TARGETS):
            save(ramp_roof(base, hue, sat), f"house_{kind}_{roof}.png")
    for v, rel in enumerate(SHOP_SOURCES):
        save(load_crop(rel), f"shop_{v}.png")


if __name__ == "__main__":
    main()
