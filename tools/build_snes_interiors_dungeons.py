#!/usr/bin/env python3
"""
Build chroma-keyed CC0 SNES Interior & Dungeon runtime tilesheets directly from
OpenRTP / EasyRPG (finalbossblues, CC0) ChipSets — zero procedural drawing.

Outputs:
  assets/tiles/snes_interior.png  (480x256 RGBA, palette-index-0 transparent)
  assets/tiles/snes_dungeon.png   (480x256 RGBA, palette-index-0 transparent)
"""
from pathlib import Path
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
CHIP = ROOT / "assets" / "source" / "openrtp" / "ChipSet"
OUT = ROOT / "assets" / "tiles"

VOID_RGB = (8, 9, 13)


def load_keyed_rm2k(src_path: Path, key_rgb=(255, 103, 139)) -> np.ndarray:
    im = Image.open(src_path)
    rgba = np.array(im.convert("RGBA"), dtype=np.uint8)
    if im.mode == "P":
        idx = np.array(im, dtype=np.uint8)
        pal = im.getpalette()
        p0 = tuple(pal[0:3]) if pal else key_rgb
        mask = (idx == 0) if p0 == key_rgb else (
            (rgba[..., 0] == key_rgb[0]) &
            (rgba[..., 1] == key_rgb[1]) &
            (rgba[..., 2] == key_rgb[2])
        )
    else:
        mask = (
            (rgba[..., 0] == key_rgb[0]) &
            (rgba[..., 1] == key_rgb[1]) &
            (rgba[..., 2] == key_rgb[2])
        )
    rgba[mask, 3] = 0
    rgba[mask, 0:3] = 0
    return rgba


def harmonize_void_block(rgba: np.ndarray, bx: int, by: int, target_rgb=VOID_RGB) -> None:
    """Replace the solid ceiling-void fill inside a 48x64 RM2K rim autotile block
    with uniform deep SNES void black so beveled rims merge seamlessly into void."""
    x0, y0 = bx * 16, by * 16
    sub = rgba[y0:y0 + 64, x0:x0 + 48]
    # Sample interior void color from center of the solid center tile (16..32, 32..48)
    sample = sub[36:44, 20:28, :3].reshape(-1, 3)
    uniq, counts = np.unique(sample, axis=0, return_counts=True)
    # Replace top 1-2 dark interior colors (handling subtle checker/dithered slate fill)
    for col in uniq[np.argsort(-counts)[:2]]:
        if int(col[0]) + int(col[1]) + int(col[2]) <= 135:
            m = (sub[..., 0] == col[0]) & (sub[..., 1] == col[1]) & (sub[..., 2] == col[2])
            sub[m, 0] = target_rgb[0]
            sub[m, 1] = target_rgb[1]
            sub[m, 2] = target_rgb[2]


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)

    # --- Interior.png ---
    inter = load_keyed_rm2k(CHIP / "Interior.png")
    # Make dark background around the animated fireplace flames (col 4, rows 4..7) transparent
    fl = inter[4 * 16:8 * 16, 4 * 16:5 * 16]
    black_m = (fl[..., 0].astype(int) + fl[..., 1].astype(int) + fl[..., 2].astype(int)) <= 24
    fl[black_m, 3] = 0
    fl[black_m, 0:3] = 0
    # Seamless pure-void fill inside the two interior ceiling-rim autotile blocks
    harmonize_void_block(inter, 6, 12)
    harmonize_void_block(inter, 9, 12)
    dst_i = OUT / "snes_interior.png"
    Image.fromarray(inter, "RGBA").save(dst_i, optimize=True)
    print(f"Wrote {dst_i.relative_to(ROOT)} ({inter.shape[1]}x{inter.shape[0]})")

    # --- Dungeon.png ---
    dung = load_keyed_rm2k(CHIP / "Dungeon.png")
    # Seamless pure-void fill inside all 4 dungeon ceiling-rim autotile blocks
    harmonize_void_block(dung, 6, 8)   # brown rocky cavern ceiling rim
    harmonize_void_block(dung, 9, 8)   # warm earth-brick ceiling rim
    harmonize_void_block(dung, 6, 12)  # deep ice-crystal cave ceiling rim
    harmonize_void_block(dung, 9, 12)  # cool slate crypt masonry ceiling rim
    dst_d = OUT / "snes_dungeon.png"
    Image.fromarray(dung, "RGBA").save(dst_d, optimize=True)
    print(f"Wrote {dst_d.relative_to(ROOT)} ({dung.shape[1]}x{dung.shape[0]})")


if __name__ == "__main__":
    main()
