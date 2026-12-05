#!/usr/bin/env python3
"""
Extract canonical EasyRPG OpenRTP prop sprites and castle battlement/masonry
tiles from assets/source/openrtp/ChipSet/{Exterior,Interior,Dungeon}.png into
assets/sprites/ and assets/tiles/.

CI strips build/bin/assets/source from packaged release zips, so runtime assets
must live directly inside assets/sprites/ and assets/tiles/.

Zero external dependencies (uses tools/build_monster_sheets.py PNG I/O).
License: CC-BY 4.0 / CC0 / OGA-BY 3.0 per assets/source/openrtp/AUTHORS.md.
"""

import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from build_monster_sheets import read_png_rgba, write_png_rgba  # noqa: E402


def crop_tiles(sw: int, sr: bytes, col: int, row: int, cw: int = 1, ch: int = 1):
    w, h = cw * 16, ch * 16
    out = bytearray(w * h * 4)
    for y in range(h):
        so = ((row * 16 + y) * sw + col * 16) * 4
        out[y * w * 4 : (y + 1) * w * 4] = sr[so : so + w * 4]
    return w, h, bytes(out)


def trim_bottom_transparent(w: int, h: int, rgba: bytes, keep_pad: int = 0):
    """Trim empty bottom rows so bottom-anchored sprites sit flush on the ground."""
    maxy = -1
    for y in range(h - 1, -1, -1):
        row_off = y * w * 4
        if any(rgba[row_off + x * 4 + 3] > 0 for x in range(w)):
            maxy = y
            break
    if maxy < 0:
        return w, h, rgba
    nh = min(h, maxy + 1 + keep_pad)
    if nh == h:
        return w, h, rgba
    return w, nh, rgba[: nh * w * 4]


def warm_terracotta_remap(w: int, h: int, rgba: bytes) -> bytes:
    """
    Create a warm terracotta-sandstone variant of OpenRTP Exterior.png's
    canonical 6x4 castle battlement/masonry block (cols 18..23, rows 0..3) so
    warm-stone cities match castle_royal.png and town_{round,spire}_turret.png
    while preserving 100% of OpenRTP's original shading, bevels & dark ink lines.
    """
    out = bytearray(len(rgba))
    for i in range(0, len(rgba), 4):
        r, g, b, a = rgba[i], rgba[i + 1], rgba[i + 2], rgba[i + 3]
        if a == 0:
            continue
        # Luminance of cool purple-slate OpenRTP stone
        lum = (0.299 * r + 0.587 * g + 0.114 * b) / 255.0
        if lum < 0.14:
            # Deep ink contour — warm dark umber matching castle_royal.png
            nr = int(min(255, r * 1.05 + 6))
            ng = int(min(255, g * 0.72 + 2))
            nb = int(min(255, b * 0.52))
        else:
            # Map neutral stone luminance onto warm terracotta-ashlar ramp:
            # dark mortar ~(58,36,26) -> mid brick ~(150,108,82) -> cap hi ~(218,176,138)
            nr = int(min(255, max(0, 26 + lum * 224)))
            ng = int(min(255, max(0, 14 + lum * 174)))
            nb = int(min(255, max(0, 10 + lum * 132)))
        out[i] = nr
        out[i + 1] = ng
        out[i + 2] = nb
        out[i + 3] = a
    return bytes(out)


def main():
    cs = os.path.join(ROOT, "assets", "source", "openrtp", "ChipSet")
    ew, eh, er = read_png_rgba(os.path.join(cs, "Exterior.png"))
    iw, ih, ir = read_png_rgba(os.path.join(cs, "Interior.png"))
    dw, dh, dr = read_png_rgba(os.path.join(cs, "Dungeon.png"))

    exports = []

    def emit(rel_path: str, w: int, h: int, data: bytes, trim_bot: bool = False):
        if trim_bot:
            w, h, data = trim_bottom_transparent(w, h, data, keep_pad=0)
        full = os.path.join(ROOT, rel_path)
        os.makedirs(os.path.dirname(full), exist_ok=True)
        write_png_rgba(full, w, h, data)
        exports.append((rel_path, w, h, os.path.getsize(full)))

    # 1. Standing 3-legged floor torch brazier (Dungeon.png col 23, rows 8..9)
    #    Replaces the loose 4x10 wall sconce when placed on open ground in towns.
    emit("assets/sprites/town_brazier.png", *crop_tiles(dw, dr, 23, 8, 1, 2), trim_bot=True)

    # 2. Crisp wall-mounted iron sconce torch (Exterior.png col 18, row 10)
    #    Replaces the tiny 4x10 smudge used on battle dungeon walls.
    emit("assets/sprites/torch.png", *crop_tiles(ew, er, 18, 10, 1, 1), trim_bot=True)

    # 3. Authentic OpenRTP market flower boxes (Exterior.png cols 22..23, row 6)
    emit("assets/sprites/town_market_flowers_orange.png", *crop_tiles(ew, er, 22, 6, 1, 1), trim_bot=True)
    emit("assets/sprites/town_market_flowers_red.png", *crop_tiles(ew, er, 23, 6, 1, 1), trim_bot=True)

    # 4. Real tied burlap grain sack (Interior.png col 21, row 15)
    #    Fixes previous accidental slice of Exterior.png (28,2) broken wood boards.
    emit("assets/sprites/town_market_sacks.png", *crop_tiles(iw, ir, 21, 15, 1, 1), trim_bot=True)

    # 5. Standing wooden town signboard on timber post (Exterior.png col 20, row 14)
    #    Fixes previous flat yellow wall flyer lying on cobblestone.
    emit("assets/sprites/noticeboard.png", *crop_tiles(ew, er, 20, 14, 1, 1), trim_bot=True)

    # 6. Authentic wooden shipping crate & iron-banded barrel
    emit("assets/sprites/crate.png", *crop_tiles(iw, ir, 25, 9, 1, 1), trim_bot=True)
    emit("assets/sprites/barrel.png", *crop_tiles(ew, er, 27, 5, 1, 1), trim_bot=True)

    # 7. Crisp single-tile terracotta potted flowers (Exterior.png col 21, row 11)
    #    Used for both potted_plant.png and single-tile grounded flowerbed.png
    #    so flower props fit neatly inside 16x16 tiles without overhanging curbs.
    emit("assets/sprites/potted_plant.png", *crop_tiles(ew, er, 21, 11, 1, 1), trim_bot=True)
    emit("assets/sprites/flowerbed.png", *crop_tiles(ew, er, 21, 11, 1, 1), trim_bot=True)

    # 8. Vibrant crimson & gold heraldic banners (Exterior.png 29,5..6 & 28,6)
    emit("assets/sprites/town_banner_vert.png", *crop_tiles(ew, er, 29, 5, 1, 2), trim_bot=True)
    emit("assets/sprites/town_banner_short.png", *crop_tiles(ew, er, 28, 6, 1, 1), trim_bot=True)

    # 9. Clean vertical fence post (Exterior.png col 18, row 13)
    emit("assets/sprites/fence_post.png", *crop_tiles(ew, er, 18, 13, 1, 1), trim_bot=True)

    # 10. Canonical 6x4 (96x64) OpenRTP Castle Battlement & Masonry Atlases
    #     Layout from Exterior.png cols 18..23, rows 0..3:
    #       (0..2, 0..3) = 3x4 crenellated parapet rim (NW/N/NE, W/E side rims!, SW/S/SE)
    #       (3..4, 0)    = crenellated parapet north cap
    #       (3..4, 1..2) = 2-row-tall ashlar castle masonry wall face
    #       (5,    0..2) = 1-tile narrow masonry column
    #       (3..5, 3)    = wide chiseled castle stone staircase
    cw, ch, cr = crop_tiles(ew, er, 18, 0, 6, 4)
    emit("assets/tiles/castle_wall_slate.png", cw, ch, cr, trim_bot=False)
    emit("assets/tiles/castle_wall_warm.png", cw, ch, warm_terracotta_remap(cw, ch, cr), trim_bot=False)

    print(f"Exported {len(exports)} OpenRTP assets:")
    for rel, w, h, sz in exports:
        print(f"  {rel:52s} {w:3d}x{h:<3d} ({sz:5d} B)")


if __name__ == "__main__":
    main()
