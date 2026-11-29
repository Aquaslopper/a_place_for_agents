#!/usr/bin/env python3
"""Assemble town building sprites from the vendored OpenRTP exterior tiles."""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'assets/source/openrtp'
OUT = ROOT / 'assets/sprites'
PINKS = {(255, 103, 139), (254, 103, 138)}


def crop(sheet, box, keyed=False):
    image = Image.open(SOURCE / sheet).convert('RGBA').crop(box)
    if keyed:
        image.putdata([(0, 0, 0, 0) if p[:3] in PINKS else p for p in image.getdata()])
    return image


def make(name, wall, roof, window, style=0):
    # 80px wide fits the existing 4–5 tile lots with the same visual overhang
    # as the old assets. The center door sits at the footprint's south anchor.
    out = Image.new('RGBA', (80, 96))
    face = crop('ChipSet/Exterior.png', wall)
    for x in (0, 40):
        out.alpha_composite(face, (x, 42))
    # A second row extends the facade down to the threshold, rather than
    # stretching its pixels. The edge columns are left and right timber posts.
    lower = face.crop((0, 16, 40, 48))
    for x in (0, 40):
        out.alpha_composite(lower, (x, 64))
    shingle = crop('ChipSet/Exterior.png', roof, True)
    if style == 0:
        # Ridge with a central gable, backed by a tiled roof plane.
        tile_x = 224 if roof[0] == 384 else 256
        tile_y = 192 if roof[0] == 384 else 224
        tile = crop('ChipSet/Exterior.png', (tile_x, tile_y, tile_x + 16, tile_y + 16))
        for y in (16, 32):
            for x in range(0, 80, 16):
                out.alpha_composite(tile, (x, y))
        for y in (0, 8, 16):
            out.alpha_composite(shingle, (24, y))
    else:
        for y in (0, 8, 16, 24):
            for x in (0, 24, 48):
                out.alpha_composite(shingle, (x, y))
    pane = crop('ChipSet/Exterior.png', window, True)
    windows = (4, 22, 45, 62) if name in ('inn', 'manor') else (12, 52)
    for x in windows:
        out.alpha_composite(pane, (x, 51 if len(windows) == 4 else 58))
    door = crop('CharSet/Object1.png', (0, 64, 24, 96), True)
    out.alpha_composite(door, (28, 64))
    out.save(OUT / (name + '.png'))


def main():
    plaster = (240, 0, 280, 48)
    stone = (192, 0, 232, 48)
    wood = (192, 48, 232, 96)
    red = (384, 176, 416, 208)
    blue = (416, 176, 448, 208)
    window = (432, 32, 448, 48)
    for name, wall, roof in [
        ('house_0', plaster, red), ('house_1', wood, blue),
        ('house_2', stone, red), ('house_3', plaster, blue),
        ('house_4', wood, red), ('shop', plaster, red),
        ('inn', wood, blue), ('smithy', stone, red),
        ('temple', stone, blue), ('manor', plaster, blue),
    ]:
        make(name, wall, roof, window, 1 if name in ('inn', 'house_1', 'house_4', 'shop', 'smithy') else 0)


if __name__ == '__main__':
    main()
