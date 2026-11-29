#!/usr/bin/env python3
"""Extract complete town buildings from the vendored CC0 ArMM1998 Zelda-like
sheet (assets/source/overworld/armm1998_zelda_like/Overworld.png) and write the
runtime sprites. Real pre-made pixels only: crop, horizontal flip, alpha-key,
and HSV palette ramps on the roof/awning band. No drawing, no scaling, no
compose-from-cells, no whole-sprite tint.

The ArMM1998 buildings are complete SNES-style sprites (timber lodges, chapel,
conical tower, stone gatehouse, market stall). Roof hues are ramped toward the
Lufia II clay-red / blue-gray / green shingle palette for per-seed variety.

Outputs (assets/sprites/):
  house_<k>_<r>.png  k=0..4 house kind, r=0 red /1 blue-gray /2 green roof
  shop_<v>.png       v=0..3 market-stall awning variants
  inn.png manor.png smithy.png temple.png castle.png tower.png gate.png
"""
import colorsys
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "assets/source/overworld/armm1998_zelda_like/Overworld.png"
OUT = ROOT / "assets/sprites"

# Tight native-source boxes (x0,y0,x1,y1), chosen to exclude neighbouring tiles.
BOX = {
    "lodgeA": (100, 0, 173, 79),
    "lodgeB": (180, 0, 253, 79),
    "shrine": (211, 84, 239, 128),
    "tower": (49, 354, 96, 431),
    "gatehouse": (408, 358, 471, 452),
    "stall": (289, 356, 368, 440),
    "gate_doors": (60, 494, 128, 552),
}


def load(key, flip=False):
    im = Image.open(SRC).convert("RGBA").crop(BOX[key])
    d = im.load()
    minX, minY, maxX, maxY = im.width, im.height, -1, -1
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = d[x, y]
            if a > 0 and not (r > 240 and g > 240 and b > 240):
                minX, maxX = min(minX, x), max(maxX, x)
                minY, maxY = min(minY, y), max(maxY, y)
    im = im.crop((minX, minY, maxX + 1, maxY + 1))
    if flip:
        im = im.transpose(Image.FLIP_LEFT_RIGHT)
    return im


def ramp(im, target_h, top_frac, sat_mul=1.0, val_mul=1.0, hue_lo=0.02, hue_hi=0.16):
    """Re-hue the roof/awning band (top `top_frac` of the sprite, warm-hue pixels)
    toward target_h (0..1). Walls below the band are untouched."""
    im = im.copy()
    d = im.load()
    h_band = int(im.height * top_frac)
    for y in range(h_band):
        for x in range(im.width):
            r, g, b, a = d[x, y]
            if a == 0:
                continue
            h, s, v = colorsys.rgb_to_hsv(r / 255, g / 255, b / 255)
            if hue_lo <= h <= hue_hi and s > 0.15:
                s = min(1.0, s * sat_mul)
                v = min(1.0, v * val_mul)
                nr, ng, nb = colorsys.hsv_to_rgb(target_h, s, v)
                d[x, y] = (int(nr * 255), int(ng * 255), int(nb * 255), a)
    return im


def save(im, name):
    OUT.mkdir(parents=True, exist_ok=True)
    im.save(OUT / name)


# Roof palette targets (hue 0..1): clay red, blue-gray, green.
RED, BLUE, GREEN = 0.02, 0.60, 0.33

houses = {0: ("lodgeA", False), 1: ("lodgeB", False), 2: ("lodgeA", True),
          3: ("lodgeB", True), 4: ("lodgeA", False)}
roofs = {0: (RED, 1.25, 0.92), 1: (BLUE, 0.55, 0.95), 2: (GREEN, 0.8, 0.9)}
for k, (key, flip) in houses.items():
    base = load(key, flip)
    for r, (hue, sm, vm) in roofs.items():
        save(ramp(base, hue, 0.55, sm, vm), f"house_{k}_{r}.png")

# Shops: market stall, awning band ramped to four hues.
stall = load("stall")
for v, (hue, sm, vm) in enumerate([(RED, 1.2, 1.0), (GREEN, 1.0, 0.95),
                                   (BLUE, 1.0, 1.0), (0.11, 1.1, 1.0)]):
    save(ramp(stall, hue, 0.45, sm, vm, hue_lo=0.45, hue_hi=0.70), f"shop_{v}.png")

# Civic roles: complete sprites, roof-ramped for a Lufia-leaning palette.
save(ramp(load("lodgeB"), RED, 0.55, 1.25, 0.92), "inn.png")
save(ramp(load("lodgeA"), BLUE, 0.55, 0.55, 0.95), "manor.png")
save(ramp(load("lodgeA", True), 0.07, 0.55, 0.35, 0.8), "smithy.png")
save(load("shrine"), "temple.png")
save(load("gatehouse"), "castle.png")
save(load("tower"), "tower.png")
save(load("gate_doors"), "gate.png")
print("wrote town buildings from ArMM1998 (CC0)")
