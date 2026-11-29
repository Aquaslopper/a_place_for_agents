#!/usr/bin/env python3
"""Adapt the vendored Kenney Racing Pack (CC0) to runtime sprites.

Source: assets/source/kenney_racing/ (see its README for provenance).
Only resizing (and the alpha already present in the source) is applied;
no pixels are drawn. Cars keep their aspect and nose-up orientation; the
game rotates them in code to the facing direction.

    python3 tools/build_kenney_cars.py
"""
from __future__ import annotations

import pathlib

from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parents[1]
SRC = ROOT / "assets" / "source" / "kenney_racing"
OUT = ROOT / "assets" / "sprites"

# (source, output, target width) — height follows the source aspect.
JOBS = [
    ("cars/car_black_5.png", "car_0.png", 32),
    ("cars/car_blue_3.png", "car_1.png", 32),
    ("cars/car_green_1.png", "car_2.png", 32),
    ("cars/car_red_1.png", "car_3.png", 32),
    ("cars/car_red_2.png", "car_4.png", 32),
    ("cars/car_yellow_2.png", "car_5.png", 32),
    ("objects/cone_straight.png", "cone.png", 16),
    ("objects/barrier_red.png", "barrier.png", 48),
    ("objects/tires_white.png", "tires.png", 16),
    ("objects/barrel_red.png", "pitbarrel_red.png", 16),
    ("objects/barrel_blue.png", "pitbarrel_blue.png", 16),
]


def main() -> None:
    for rel, name, width in JOBS:
        src = SRC / rel
        if not src.exists():
            print(f"missing source: {src}")
            continue
        im = Image.open(src).convert("RGBA")
        w, h = im.size
        height = max(1, round(h * width / w))
        resized = im.resize((width, height), Image.LANCZOS)
        out = OUT / name
        resized.save(out)
        print(f"{rel} {w}x{h} -> {name} {width}x{height}")


if __name__ == "__main__":
    main()
