#!/usr/bin/env python3
"""Build docs/gap_overworld.png: previous renderer | current frame | Lufia II.

The current frame is the native 256x224 canvas written by tools/ow_shot.py
(--raw).  It is presented at 4:3 like the game: SNES pixels are 8:7, so the
image is stretched horizontally rather than padded.

    python3 tools/ow_shot.py --out docs/overworld_frame.png \
        --raw docs/overworld_frame_native.png
    python3 tools/overworld_compare.py
"""

from __future__ import annotations

import pathlib

from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parents[1]
AFTER = ROOT / "docs" / "overworld_frame_native.png"
BEFORE = ROOT / "docs" / "overworld_before.png"
LUFIA = ROOT / "reference" / "lufia2" / "17_overworld_walk_grass.png"
OUT = ROOT / "docs" / "gap_overworld.png"

HEIGHT = 432
LABEL_H = 22
BG = (14, 18, 26)


def fit(img: Image.Image, height: int, stretch43: bool = False) -> Image.Image:
    w = round(img.width * height / img.height)
    out = img.resize((w, height), Image.NEAREST)
    if stretch43:
        out = out.resize((round(height * 4 / 3), height), Image.NEAREST)
    return out


def main() -> int:
    before = fit(Image.open(BEFORE).convert("RGB"), HEIGHT)
    after = fit(Image.open(AFTER).convert("RGB"), HEIGHT, stretch43=True)
    lufia = fit(Image.open(LUFIA).convert("RGB"), HEIGHT)

    panels = [
        (before, "BEFORE  previous renderer"),
        (after, "AFTER  chipset tilemap (seed 20261128)"),
        (lufia, "REFERENCE  Lufia II"),
    ]
    gap = 6
    width = sum(p.width for p, _ in panels) + gap * (len(panels) - 1)
    canvas = Image.new("RGB", (width, HEIGHT + LABEL_H), BG)
    draw = ImageDraw.Draw(canvas)
    try:
        font = ImageFont.truetype("DejaVuSans-Bold.ttf", 14)
    except OSError:
        font = ImageFont.load_default()

    x = 0
    for img, label in panels:
        canvas.paste(img, (x, LABEL_H))
        draw.text((x + 6, 4), label, fill=(236, 232, 214), font=font)
        x += img.width + gap
    canvas.save(OUT)
    print(f"wrote {OUT} ({canvas.width}x{canvas.height})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
