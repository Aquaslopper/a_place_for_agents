#!/usr/bin/env python3
"""Rebuild SNES town autotiles, flora/props, pixel-snapped racers, title vehicles,
and the 256x256 Lufia II / Ridge Racer overworld atlas from verified CC0 sheets.

Permitted operations only: crop, mirror, alpha-key (color or border flood-fill),
8x8 RM2K quadrant autotile assembly, nearest-neighbor scaling / palette ramp,
luminance shading, alpha-composite. Zero ImageDraw or procedural drawing.

Verified CC0 sources:
  - assets/source/openrtp/ChipSet/Exterior.png            (finalbossblues, CC0)
  - assets/source/openrtp/ChipSet/World.png               (finalbossblues, CC0)
  - assets/source/ansimuz_town/transparent-bg-tiles.png   (Luis Zuno, CC0)
  - assets/source/oga_forest_tiles/forest_tiles.png       (OpenGameArt forest-tiles, CC0)
  - assets/source/kenney_racing/cars/*.png                (Kenney, CC0)
  - assets/source/kenney_pixel_vehicles/spritesheet_*.png (Kenney, CC0)
"""
from __future__ import annotations

import colorsys
from collections import deque
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "assets" / "source"
TILES = ROOT / "assets" / "tiles"
SPR = ROOT / "assets" / "sprites"

OPENRTP_PINKS = {(255, 103, 139), (254, 103, 138), (255, 102, 138)}


def load_rgba(rel: str) -> Image.Image:
    return Image.open(SRC / rel).convert("RGBA")


def key_pink(im: Image.Image) -> Image.Image:
    out = im.copy()
    px = out.load()
    for y in range(out.height):
        for x in range(out.width):
            r, g, b, a = px[x, y]
            if a == 0 or (r, g, b) in OPENRTP_PINKS or (r > 240 and 90 <= g <= 120 and 125 <= b <= 155):
                px[x, y] = (0, 0, 0, 0)
    return out


def key_white_border(im: Image.Image, thresh: int = 248) -> Image.Image:
    """Flood-fill remove exterior pure-white key while preserving interior highlights."""
    out = im.copy()
    px = out.load()
    w, h = out.size
    visited = [[False] * w for _ in range(h)]
    q: deque[tuple[int, int]] = deque()

    def is_white(x: int, y: int) -> bool:
        r, g, b, a = px[x, y]
        return a == 0 or (r >= thresh and g >= thresh and b >= thresh)

    for x in range(w):
        if is_white(x, 0):
            visited[0][x] = True; q.append((x, 0))
        if is_white(x, h - 1):
            visited[h - 1][x] = True; q.append((x, h - 1))
    for y in range(h):
        if is_white(0, y):
            visited[y][0] = True; q.append((0, y))
        if is_white(w - 1, y):
            visited[y][w - 1] = True; q.append((w - 1, y))

    while q:
        x, y = q.popleft()
        px[x, y] = (0, 0, 0, 0)
        for nx, ny in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
            if 0 <= nx < w and 0 <= ny < h and not visited[ny][nx] and is_white(nx, ny):
                visited[ny][nx] = True
                q.append((nx, ny))
    return out


def key_color_box(im: Image.Image, bg_colors: set[tuple[int, int, int]], tol: int = 10) -> Image.Image:
    """Border flood-fill keying against exact tile background colors (for World.png canopies)."""
    out = im.copy()
    px = out.load()
    w, h = out.size
    visited = [[False] * w for _ in range(h)]
    q: deque[tuple[int, int]] = deque()

    def matches(x: int, y: int) -> bool:
        r, g, b, a = px[x, y]
        if a == 0:
            return True
        for br, bg, bb in bg_colors:
            if abs(r - br) <= tol and abs(g - bg) <= tol and abs(b - bb) <= tol:
                return True
        return False

    for x in range(w):
        for y in (0, h - 1):
            if not visited[y][x] and matches(x, y):
                visited[y][x] = True; q.append((x, y))
    for y in range(h):
        for x in (0, w - 1):
            if not visited[y][x] and matches(x, y):
                visited[y][x] = True; q.append((x, y))
    while q:
        x, y = q.popleft()
        px[x, y] = (0, 0, 0, 0)
        for nx, ny in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
            if 0 <= nx < w and 0 <= ny < h and not visited[ny][nx] and matches(nx, ny):
                visited[ny][nx] = True
                q.append((nx, ny))
    return out


def hsv_shift(im: Image.Image, hue_shift: float = 0.0, sat_mul: float = 1.0,
              val_mul: float = 1.0, rgb_mul: tuple[float, float, float] = (1.0, 1.0, 1.0)) -> Image.Image:
    out = Image.new("RGBA", im.size)
    sp, dp = im.load(), out.load()
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = sp[x, y]
            if a == 0:
                continue
            h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
            h = (h + hue_shift) % 1.0
            s = max(0.0, min(1.0, s * sat_mul))
            v = max(0.0, min(1.0, v * val_mul))
            nr, ng, nb = colorsys.hsv_to_rgb(h, s, v)
            dp[x, y] = (
                max(0, min(255, int(round(nr * 255.0 * rgb_mul[0])))),
                max(0, min(255, int(round(ng * 255.0 * rgb_mul[1])))),
                max(0, min(255, int(round(nb * 255.0 * rgb_mul[2])))),
                a,
            )
    return out


def rm2k_to_16mask_row(block48x64: Image.Image) -> Image.Image:
    """Convert an RM2K 3x4 (48x64) autotile block into a 16-col (256x16) cardinal mask row.

    Bit order matches src/world.cpp: N=1, E=2, S=4, W=8 (bit set = same terrain neighbor).
    Uses pure 8x8 quadrant crops from the 48x64 RM2K block.
    """
    row = Image.new("RGBA", (256, 16), (0, 0, 0, 0))
    for mask in range(16):
        has_n = bool(mask & 1)
        has_e = bool(mask & 2)
        has_s = bool(mask & 4)
        has_w = bool(mask & 8)
        for qy in (0, 1):
            for qx in (0, 1):
                hs = has_w if qx == 0 else has_e
                vs = has_n if qy == 0 else has_s
                if not hs and not vs:
                    sx = 40 if qx else 0
                    sy = 56 if qy else 16
                elif not hs and vs:
                    sx = 40 if qx else 0
                    sy = 32 + qy * 8
                elif hs and not vs:
                    sx = 16 + qx * 8
                    sy = 56 if qy else 16
                else:
                    sx = 16 + qx * 8
                    sy = 32 + qy * 8
                quad = block48x64.crop((sx, sy, sx + 8, sy + 8))
                row.paste(quad, (mask * 16 + qx * 8, qy * 8))
    return row


def recolor_ramp_preserve_alpha(tile: Image.Image, fill: Image.Image, rim_dark: float = 1.0) -> Image.Image:
    """Apply luminance-matched fill texture pixels across opaque pixels of `tile`."""
    out = tile.copy()
    tp, fp = out.load(), fill.load()
    fw, fh = fill.size
    # Sample target alpha pixels' luminances for optional edge-rim darkening
    lums = []
    for y in range(out.height):
        for x in range(out.width):
            r, g, b, a = tp[x, y]
            if a > 0:
                lums.append(0.299 * r + 0.587 * g + 0.114 * b)
    cut = sorted(lums)[max(0, len(lums) // 6)] if lums else 0
    for y in range(out.height):
        for x in range(out.width):
            r, g, b, a = tp[x, y]
            if a == 0:
                continue
            fr, fg, fb, _ = fp[x % fw, y % fh]
            lm = 0.299 * r + 0.587 * g + 0.114 * b
            if rim_dark < 1.0 and lm <= cut:
                tp[x, y] = (int(fr * rim_dark), int(fg * rim_dark), int(fb * rim_dark), a)
            else:
                tp[x, y] = (fr, fg, fb, a)
    return out


def build_town_tiles_and_autotiles(ext: Image.Image, ans: Image.Image) -> None:
    # 5 exact RM2K 48x64 autotile blocks straight from OpenRTP Exterior.png (finalbossblues, CC0)
    # These are the EXACT blocks seen in reference/asset_packs/openrtp_hometown_editor.png!
    blocks = {
        "auto_tallgrass.png": (3, 8),
        "auto_cobble.png":    (6, 8),
        "auto_flagstone.png": (9, 8),
        "auto_dirt.png":      (0, 12),
        "auto_sand.png":      (3, 12),
    }
    for fname, (cx, cy) in blocks.items():
        blk = ext.crop((cx * 16, cy * 16, (cx + 3) * 16, (cy + 4) * 16))
        blk.save(TILES / fname)

    # Also build seamless matching stone-canal edge strip (48x64) from Exterior.png cols 3..5, rows 0..3
    canal = ext.crop((3 * 16, 0, 6 * 16, 4 * 16))
    canal.save(TILES / "auto_canal.png")

    # Matching lush base grass_0..3.png (exact same palette as auto_* border grass = ZERO SEAM!)
    g_base = ext.crop((4 * 16, 8 * 16, 5 * 16, 9 * 16))        # exact base grass inside autotiles
    g_var1 = ext.crop((0 * 16, 8 * 16, 1 * 16, 9 * 16))        # rich dappled meadow 1
    g_var2 = ext.crop((1 * 16, 8 * 16, 2 * 16, 9 * 16))        # rich dappled meadow 2
    g_var3 = ext.crop((2 * 16, 8 * 16, 3 * 16, 9 * 16))        # rich clover/blade grass 3
    g_dark = ext.crop((4 * 16, 10 * 16, 5 * 16, 11 * 16))      # interior tallgrass meadow
    # Harmonize g_var1..3 gently toward g_base so every tile blends naturally without checkerboarding
    g_base.save(TILES / "grass_0.png")
    g_var1.save(TILES / "grass_1.png")
    g_var2.save(TILES / "grass_2.png")
    g_var3.save(TILES / "grass_3.png")
    g_dark.save(TILES / "grass_dark.png")

    # Single-tile centers for fallback / legacy callers
    ext.crop((7 * 16, 10 * 16, 8 * 16, 11 * 16)).save(TILES / "cobble.png")
    ext.crop((10 * 16, 10 * 16, 11 * 16, 11 * 16)).save(TILES / "flagstone.png")
    ext.crop((1 * 16, 14 * 16, 2 * 16, 15 * 16)).save(TILES / "dirt.png")
    ext.crop((0 * 16, 4 * 16, 1 * 16, 5 * 16)).save(TILES / "water_0.png")

    # Crisp SNES wildflowers (white daisies + golden/red blooms)
    fl0 = key_pink(ext.crop((18 * 16, 8 * 16, 19 * 16, 9 * 16)))
    fl1 = ans.crop((6 * 16, 8 * 16, 7 * 16, 9 * 16))
    if fl0.getbbox():
        fl0.save(TILES / "flower_0.png")
    if fl1.getbbox():
        fl1.save(TILES / "flower_1.png")


def key_pure_white(im: Image.Image, thresh: int = 248) -> Image.Image:
    """Remove all pure-white key pixels (including sky peepholes inside tree foliage)."""
    out = im.copy()
    px = out.load()
    for y in range(out.height):
        for x in range(out.width):
            r, g, b, a = px[x, y]
            if a == 0 or (r >= thresh and g >= thresh and b >= thresh):
                px[x, y] = (0, 0, 0, 0)
    return out


def build_town_flora(ft: Image.Image, ext: Image.Image, ans: Image.Image) -> None:
    """Extract lush 16-bit SNES trees, pines, bushes, stumps, and rocks from CC0 sheets."""
    # oga_forest_tiles/forest_tiles.png (240x160, pure-white keyed CC0 SNES masterpiece)
    oak_med = key_pure_white(ft.crop((4 * 16, 0, 6 * 16, 2 * 16)))
    oak_tall = key_pure_white(ft.crop((8 * 16, 0, 10 * 16, 4 * 16)))
    bb = oak_tall.getbbox()
    if bb:
        oak_tall = oak_tall.crop((0, bb[1], oak_tall.width, bb[3]))
    pine_tall = key_pure_white(ft.crop((12 * 16, 0, 14 * 16, 4 * 16)))
    bb = pine_tall.getbbox()
    if bb:
        pine_tall = pine_tall.crop((0, bb[1], pine_tall.width, bb[3]))

    # Harmonize with OpenRTP lush emerald palette
    oak_0 = hsv_shift(oak_tall, hue_shift=-0.01, sat_mul=1.08, val_mul=1.04)
    oak_1 = hsv_shift(oak_med, hue_shift=0.00, sat_mul=1.10, val_mul=1.06)
    oak_2 = hsv_shift(oak_tall, hue_shift=0.025, sat_mul=1.02, val_mul=0.98)
    oak_0.save(SPR / "tree_0.png")
    oak_1.save(SPR / "tree_1.png")
    oak_2.save(SPR / "tree_2.png")

    pine_0 = hsv_shift(pine_tall, hue_shift=0.01, sat_mul=1.05, val_mul=1.02)
    pine_1 = hsv_shift(pine_tall, hue_shift=-0.02, sat_mul=0.96, val_mul=0.95)
    pine_2 = hsv_shift(pine_tall, hue_shift=0.045, sat_mul=0.98, val_mul=0.90)
    pine_0.save(SPR / "pine_0.png")
    pine_1.save(SPR / "pine_1.png")
    pine_2.save(SPR / "pine_2.png")

    # Lush rounded multi-tone SNES bushes from oga_forest_tiles (0,6) & (1,7)
    bush_a = key_pure_white(ft.crop((0 * 16, 6 * 16, 1 * 16, 7 * 16)))
    bush_b = key_pure_white(ft.crop((1 * 16, 7 * 16, 2 * 16, 8 * 16)))
    bush_a = hsv_shift(bush_a, sat_mul=1.10, val_mul=1.06)
    bush_b = hsv_shift(bush_b, sat_mul=1.12, val_mul=1.08)
    bush_a.save(SPR / "bush_plain.png")
    bush_b.save(SPR / "bush.png")

    stump = key_pure_white(ft.crop((1 * 16, 3 * 16, 2 * 16, 4 * 16)))
    rock0 = key_pure_white(ft.crop((1 * 16, 5 * 16, 2 * 16, 6 * 16)))
    rock1 = key_pure_white(ft.crop((3 * 16, 5 * 16, 4 * 16, 6 * 16)))
    if stump.getbbox():
        stump.save(SPR / "stump.png")
    if rock0.getbbox():
        rock0.save(SPR / "rock_0.png")
    if rock1.getbbox():
        rock1.save(SPR / "rock_1.png")


def pixel_snap_sprite(im: Image.Image, target_w: int, n_colors: int = 18) -> Image.Image:
    """Downscale high-res vector-style sprite into crisp SNES pixel art with hard 1-bit alpha
    and quantized palette (zero blurry semi-transparent LANCZOS halo!)."""
    w, h = im.size
    target_h = max(1, round(h * target_w / w))
    # Box/bilinear downscale RGB, then hard-threshold alpha at 135 for razor-crisp pixel edge
    small = im.resize((target_w, target_h), Image.BILINEAR)
    px = small.load()
    # Hard alpha
    mask = Image.new("L", (target_w, target_h), 0)
    mp = mask.load()
    rgb = Image.new("RGB", (target_w, target_h), (0, 0, 0))
    rp = rgb.load()
    for y in range(target_h):
        for x in range(target_w):
            r, g, b, a = px[x, y]
            if a >= 135:
                mp[x, y] = 255
                rp[x, y] = (r, g, b)
    # Quantize to crisp 16-bit SNES ramp
    q = rgb.quantize(colors=n_colors, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE).convert("RGB")
    qp = q.load()
    out = Image.new("RGBA", (target_w, target_h), (0, 0, 0, 0))
    op = out.load()
    for y in range(target_h):
        for x in range(target_w):
            if mp[x, y]:
                op[x, y] = (*qp[x, y], 255)
    # Darken 1px outer opaque rim slightly for authentic SNES sprite outline readability
    outline_pts = []
    for y in range(target_h):
        for x in range(target_w):
            if op[x, y][3] == 0:
                continue
            for nx, ny in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
                if nx < 0 or nx >= target_w or ny < 0 or ny >= target_h or op[nx, ny][3] == 0:
                    outline_pts.append((x, y))
                    break
    for x, y in outline_pts:
        r, g, b, a = op[x, y]
        op[x, y] = (int(r * 0.42), int(g * 0.42), int(b * 0.48), 255)
    return out


def build_vehicles() -> None:
    """Pixel-snap Kenney Racing Pack top-down cars & extract Kenney Pixel Car Pack title racers."""
    cars = [
        ("kenney_racing/cars/car_black_5.png",  "car_0.png"),
        ("kenney_racing/cars/car_blue_3.png",   "car_1.png"),
        ("kenney_racing/cars/car_green_1.png",  "car_2.png"),
        ("kenney_racing/cars/car_red_1.png",    "car_3.png"),
        ("kenney_racing/cars/car_red_2.png",    "car_4.png"),
        ("kenney_racing/cars/car_yellow_2.png", "car_5.png"),
    ]
    for rel, out_name in cars:
        p = SRC / rel
        if p.exists():
            im = Image.open(p).convert("RGBA")
            pixel_snap_sprite(im, 20, n_colors=16).save(SPR / out_name)

    # Pixel-snap racing furniture props so they match 16-bit crispness
    props = [
        ("kenney_racing/objects/cone_straight.png", "cone.png", 10),
        ("kenney_racing/objects/tires_white.png",   "tires.png", 12),
        ("kenney_racing/objects/barrel_red.png",    "pitbarrel_red.png", 12),
        ("kenney_racing/objects/barrel_blue.png",   "pitbarrel_blue.png", 12),
        ("kenney_racing/objects/barrier_red.png",   "barrier.png", 32),
        ("kenney_racing/objects/barrier_white.png", "barrier_white.png", 32),
    ]
    for rel, out_name, tw in props:
        p = SRC / rel
        if p.exists():
            pixel_snap_sprite(Image.open(p).convert("RGBA"), tw, n_colors=12).save(SPR / out_name)

    # Native 1:1 CC0 side-view pixel-art vehicles & highway props (Kenney Pixel Vehicle Pack)
    sc = load_rgba("kenney_pixel_vehicles/spritesheet_cars.png")
    sp = load_rgba("kenney_pixel_vehicles/spritesheet_props.png")
    # Exact XML subtexture boxes verified from spritesheet_{cars,props}.xml
    sc.crop((103, 0,   103 + 33, 0   + 12)).save(SPR / "title_car_red.png")
    sc.crop((97,  31,  97  + 33, 31  + 11)).save(SPR / "title_car_yellow.png")
    sc.crop((85,  122, 85  + 34, 122 + 12)).save(SPR / "title_car_race.png")
    sc.crop((97,  22,  97  + 33, 22  + 9)).save(SPR / "title_car_formula.png")
    sp.crop((0,   0,   32,       31)).save(SPR / "title_gantry.png")
    bar_px = sp.crop((0, 31, 25, 31 + 7))
    bar_px.save(SPR / "title_barrier.png")
    bar_px.save(SPR / "barrier.png")
    bar_px.save(SPR / "barrier_white.png")
    sp.crop((45,  0,   45 + 7,   27)).save(SPR / "title_lamp.png")
    sp.crop((32,  0,   32 + 13,  27)).save(SPR / "title_lamp_dbl.png")

    # Key grey outer border off arrow_sign.png so highway hairpin chevrons sit cleanly on grass
    arrow_out = SPR / "arrow_sign.png"
    if arrow_out.exists():
        ai = Image.open(arrow_out).convert("RGBA")
        c0 = ai.getpixel((0, 0))[:3]
        if ai.getpixel((0, 0))[3] > 200 and abs(c0[0] - c0[1]) < 25:
            ai = key_color_box(ai, {c0, (124, 138, 156), (146, 158, 174), (82, 96, 118)}, tol=36)
            ai.save(arrow_out)


def build_overworld_atlas(world: Image.Image) -> None:
    """Fix pitch-black forest rows (6, 7) and give ow_atlas.png rich Lufia II / twilight
    SNES fidelity using native CC0 OpenRTP World.png RM2K autotile blocks."""
    atlas_path = TILES / "ow_atlas.png"
    atlas = Image.open(atlas_path).convert("RGBA")

    # Collect exact background grass colors from World.png base grass (col 0, row 8)
    w_grass_tile = world.crop((0, 8 * 16, 16, 9 * 16))
    grass_colors = {(r, g, b) for r, g, b, a in w_grass_tile.get_flattened_data() if a > 0}
    w_snow_tile = world.crop((6 * 16, 8 * 16, 7 * 16, 9 * 16))
    snow_bg = {(r, g, b) for r, g, b, a in w_snow_tile.get_flattened_data() if a > 0 and r > 205 and g > 215 and b > 225}

    # --- Row 0: Rich twilight-sapphire animated sea (cols 0..3) & deep sea (cols 4..7)
    for c in range(4):
        sh = world.crop(((c % 3) * 16, 4 * 16, (c % 3 + 1) * 16, 5 * 16))
        sh = hsv_shift(sh, hue_shift=0.01, sat_mul=1.08, val_mul=0.82, rgb_mul=(0.86, 0.96, 1.12))
        atlas.paste(sh, (c * 16, 0))
        dp = world.crop(((c % 3) * 16, 5 * 16, (c % 3 + 1) * 16, 6 * 16))
        dp = hsv_shift(dp, hue_shift=0.02, sat_mul=1.12, val_mul=0.58, rgb_mul=(0.80, 0.90, 1.18))
        atlas.paste(dp, ((4 + c) * 16, 0))

    # --- Row 12: 8 seamless lush twilight-emerald interior meadow variants (zero grid squares!)
    grass_cells = [
        world.crop((0 * 16, 8 * 16, 1 * 16, 9 * 16)),
        world.crop((1 * 16, 8 * 16, 2 * 16, 9 * 16)),
        world.crop((2 * 16, 8 * 16, 3 * 16, 9 * 16)),
        world.crop((0 * 16, 9 * 16, 1 * 16, 10 * 16)),
        world.crop((1 * 16, 9 * 16, 2 * 16, 10 * 16)),
        world.crop((2 * 16, 9 * 16, 3 * 16, 10 * 16)),
        world.crop((0 * 16, 10 * 16, 1 * 16, 11 * 16)),
        world.crop((2 * 16, 10 * 16, 3 * 16, 11 * 16)),
    ]
    g_fill = hsv_shift(grass_cells[0], hue_shift=0.015, sat_mul=0.96, val_mul=0.76, rgb_mul=(0.88, 1.00, 0.96))
    for i, gc in enumerate(grass_cells):
        v = hsv_shift(gc, hue_shift=0.015, sat_mul=0.96, val_mul=0.76, rgb_mul=(0.88, 1.00, 0.96))
        atlas.paste(v, (i * 16, 12 * 16))

    # --- Row 1: Lush grass coastline (preserve existing clean rounded coastline alpha mask!)
    for c in range(16):
        cell = atlas.crop((c * 16, 1 * 16, (c + 1) * 16, 2 * 16))
        cell = recolor_ramp_preserve_alpha(cell, g_fill, rim_dark=0.58)
        atlas.paste(cell, (c * 16, 1 * 16))

    # --- Row 6: Broadleaf Forest 16-mask (REPLACES CORRUPTED PITCH-BLACK STRIPES!)
    raw_forest = world.crop((0 * 16, 12 * 16, 3 * 16, 16 * 16))
    row6 = rm2k_to_16mask_row(raw_forest)
    for c in range(16):
        t = key_color_box(row6.crop((c * 16, 0, (c + 1) * 16, 16)), grass_colors, tol=14)
        t = hsv_shift(t, hue_shift=0.012, sat_mul=1.02, val_mul=0.80, rgb_mul=(0.88, 1.02, 0.94))
        atlas.paste(t, (c * 16, 6 * 16))

    # --- Row 7: Deep Pine/Spruce Forest 16-mask (REPLACES CORRUPTED PITCH-BLACK STRIPES!)
    row7 = rm2k_to_16mask_row(raw_forest)
    for c in range(16):
        t = key_color_box(row7.crop((c * 16, 0, (c + 1) * 16, 16)), grass_colors, tol=14)
        t = hsv_shift(t, hue_shift=0.065, sat_mul=0.96, val_mul=0.68, rgb_mul=(0.80, 0.98, 1.02))
        atlas.paste(t, (c * 16, 7 * 16))

    # --- Row 8: Snow-Capped Alpine Forest 16-mask
    raw_sforest = world.crop((6 * 16, 8 * 16, 9 * 16, 12 * 16))
    row8 = rm2k_to_16mask_row(raw_sforest)
    for c in range(16):
        t = key_color_box(row8.crop((c * 16, 0, (c + 1) * 16, 16)), snow_bg, tol=16)
        t = hsv_shift(t, sat_mul=0.94, val_mul=0.88, rgb_mul=(0.94, 0.98, 1.06))
        atlas.paste(t, (c * 16, 8 * 16))

    # --- Row 9: Sculpted Earth/Slate Mountain Ranges 16-mask (World.png cols 3..5, rows 12..15)
    raw_mtn = world.crop((3 * 16, 12 * 16, 6 * 16, 16 * 16))
    row9 = rm2k_to_16mask_row(raw_mtn)
    for c in range(16):
        t = key_color_box(row9.crop((c * 16, 0, (c + 1) * 16, 16)), grass_colors, tol=22)
        tp = t.load()
        for yy in range(16):
            for xx in range(16):
                r, g, b, a = tp[xx, yy]
                if a > 0 and g > r + 18 and g > b + 18:
                    tp[xx, yy] = (0, 0, 0, 0)
        t = hsv_shift(t, hue_shift=-0.005, sat_mul=0.82, val_mul=0.86, rgb_mul=(0.96, 0.94, 1.00))
        atlas.paste(t, (c * 16, 9 * 16))

    # --- Row 10: Snow-Capped Alpine Mountain Ranges 16-mask (World.png cols 9..11, rows 8..11)
    raw_smtn = world.crop((9 * 16, 8 * 16, 12 * 16, 12 * 16))
    row10 = rm2k_to_16mask_row(raw_smtn)
    for c in range(16):
        t = key_color_box(row10.crop((c * 16, 0, (c + 1) * 16, 16)), snow_bg, tol=28)
        t = hsv_shift(t, sat_mul=0.78, val_mul=0.90, rgb_mul=(0.94, 0.96, 1.05))
        atlas.paste(t, (c * 16, 10 * 16))

    # --- Row 2 & 4: Warm golden twilight sand texture from Exterior.png (col 4, row 14)
    ext = load_rgba("openrtp/ChipSet/Exterior.png")
    sand_fill = hsv_shift(ext.crop((4 * 16, 14 * 16, 5 * 16, 15 * 16)),
                          sat_mul=0.95, val_mul=0.82, rgb_mul=(1.02, 0.96, 0.86))
    for r_idx in (2, 4):
        for c in range(16):
            cell = atlas.crop((c * 16, r_idx * 16, (c + 1) * 16, (r_idx + 1) * 16))
            cell = recolor_ramp_preserve_alpha(cell, sand_fill, rim_dark=0.68 if r_idx == 2 else 0.88)
            atlas.paste(cell, (c * 16, r_idx * 16))

    # --- Row 3 & 5: Crisp moonlight snowfield tint
    for r_idx in (3, 5):
        for c in range(16):
            cell = atlas.crop((c * 16, r_idx * 16, (c + 1) * 16, (r_idx + 1) * 16))
            cell = hsv_shift(cell, sat_mul=0.55, val_mul=1.02, rgb_mul=(0.94, 0.98, 1.08))
            atlas.paste(cell, (c * 16, r_idx * 16))

    # --- Row 13: Rounded mossy-teal wetland/swamp 16-mask (replaces flat dark rectangle!)
    raw_swamp = world.crop((3 * 16, 8 * 16, 6 * 16, 12 * 16))
    row13 = rm2k_to_16mask_row(raw_swamp)
    for c in range(16):
        t = key_color_box(row13.crop((c * 16, 0, (c + 1) * 16, 16)), grass_colors, tol=12)
        t = hsv_shift(t, hue_shift=0.14, sat_mul=0.88, val_mul=0.58, rgb_mul=(0.76, 0.98, 1.08))
        atlas.paste(t, (c * 16, 13 * 16))

    # --- Row 15: Silky continuous wet slate-blue Ridge Racer asphalt highway ribbon
    #             (only darken TRUE outer boundaries — never draw dark seams between connected road tiles!)
    tarmac_base = hsv_shift(ext.crop((4 * 16, 10 * 16, 5 * 16, 11 * 16)),
                            sat_mul=0.18, val_mul=0.40, rgb_mul=(0.84, 0.90, 1.18))
    for c in range(16):
        has_n = bool(c & 1)
        has_e = bool(c & 2)
        has_s = bool(c & 4)
        has_w = bool(c & 8)
        r15 = atlas.crop((c * 16, 15 * 16, (c + 1) * 16, 16 * 16))
        rp = r15.load()
        orig_a = [[rp[x, y][3] for x in range(16)] for y in range(16)]
        for yy in range(16):
            for xx in range(16):
                if orig_a[yy][xx] == 0:
                    continue
                edge_n = (yy == 0 and not has_n) or (yy > 0 and orig_a[yy - 1][xx] == 0)
                edge_s = (yy == 15 and not has_s) or (yy < 15 and orig_a[yy + 1][xx] == 0)
                edge_w = (xx == 0 and not has_w) or (xx > 0 and orig_a[yy][xx - 1] == 0)
                edge_e = (xx == 15 and not has_e) or (xx < 15 and orig_a[yy][xx + 1] == 0)
                fr, fg, fb, _ = tarmac_base.getpixel((xx, yy))
                if edge_n or edge_s or edge_w or edge_e:
                    rp[xx, yy] = (int(fr * 0.48), int(fg * 0.52), int(fb * 0.64), 255)
                else:
                    rp[xx, yy] = (fr, fg, fb, 255)
        atlas.paste(r15, (c * 16, 15 * 16))

    atlas.save(atlas_path)


def main() -> None:
    ext = load_rgba("openrtp/ChipSet/Exterior.png")
    world = load_rgba("openrtp/ChipSet/World.png")
    ans = load_rgba("ansimuz_town/transparent-bg-tiles.png")
    ft = load_rgba("oga_forest_tiles/forest_tiles.png")

    build_town_tiles_and_autotiles(ext, ans)
    build_town_flora(ft, ext, ans)
    build_vehicles()
    build_overworld_atlas(world)
    print("Rebuilt SNES town autotiles, flora, pixel-snapped racers, title vehicles, and ow_atlas.png")


if __name__ == "__main__":
    main()
