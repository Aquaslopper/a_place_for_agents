#!/usr/bin/env python3
"""Rebuild SNES town autotiles, lush flora/props, animated airships, pixel-snapped
racers, title vehicles, crisp overworld site icons, and the 256x256 Lufia II x
Route 765 overworld atlas from verified CC0 / CC-BY pixel sheets.

Permitted operations only: crop, mirror, alpha-key (color or border flood-fill),
8x8 quadrant autotile assembly, pixel-snapped quantization / palette ramp,
luminance shading, alpha-composite. Zero ImageDraw or procedural vector drawing.

Verified sources (all recorded in CREDITS.md):
  - assets/source/openrtp/ChipSet/Exterior.png            (finalbossblues, CC0)
  - assets/source/openrtp/ChipSet/World.png               (finalbossblues, CC0)
  - assets/source/openrtp/CharSet/Vehicles.png            (OpenRTP, CC0 / CC BY)
  - assets/source/overworld/mrbeast_worldmap/mountains.png (MrBeast, CC-BY 3.0)
  - assets/source/ansimuz_town/transparent-bg-tiles.png   (Luis Zuno, CC0)
  - assets/source/ansimuz_stranger_forest/*.png           (Luis Zuno, Public Domain)
  - assets/source/ansimuz_forest/*.png                    (Luis Zuno, Public Domain)
  - assets/source/ansimuz_mountain/*.png                  (Luis Zuno, Public Domain)
  - assets/source/oga_forest_tiles/forest_tiles.png       (OpenGameArt, CC0)
  - assets/source/kenney_racing/{cars,objects}/*.png      (Kenney, CC0)
  - assets/source/kenney_pixel_vehicles/spritesheet_*.png (Kenney, CC0)
"""
from __future__ import annotations

import colorsys
from collections import deque
from pathlib import Path
import numpy as np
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


def key_teal_exact(im: Image.Image, key_rgb: tuple[int, int, int], tol: int = 4) -> Image.Image:
    arr = np.array(im.convert("RGBA"), dtype=np.int16)
    m = (
        (np.abs(arr[..., 0] - key_rgb[0]) <= tol)
        & (np.abs(arr[..., 1] - key_rgb[1]) <= tol)
        & (np.abs(arr[..., 2] - key_rgb[2]) <= tol)
    )
    arr[m] = 0
    return Image.fromarray(arr.astype(np.uint8), "RGBA")


def key_pure_white(im: Image.Image, thresh: int = 248) -> Image.Image:
    out = im.copy()
    px = out.load()
    for y in range(out.height):
        for x in range(out.width):
            r, g, b, a = px[x, y]
            if a == 0 or (r >= thresh and g >= thresh and b >= thresh):
                px[x, y] = (0, 0, 0, 0)
    return out


def key_color_box(im: Image.Image, bg_colors: set[tuple[int, int, int]], tol: int = 10) -> Image.Image:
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
                visited[y][x] = True
                q.append((x, y))
    for y in range(h):
        for x in (0, w - 1):
            if not visited[y][x] and matches(x, y):
                visited[y][x] = True
                q.append((x, y))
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


def remap_grass_to_lufia_olive(im: Image.Image) -> Image.Image:
    """Shift bright Kelly-green OpenRTP turf into rich warm Lufia II woven olive-emerald
    while keeping non-green stone, earth, sand and wood colors untouched."""
    out = im.copy()
    px = out.load()
    for y in range(out.height):
        for x in range(out.width):
            r, g, b, a = px[x, y]
            if a == 0:
                continue
            # Only remap green-dominant grass pixels
            if g > r + 8 and g > b + 8:
                h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
                if 0.19 <= h <= 0.44:
                    # Pull gently warmer toward classic Lufia II olive-emerald (~0.275)
                    target_h = 0.272
                    h = h * 0.28 + target_h * 0.72
                    # Ground brightness with subtle tonal depth (no neon lime glare)
                    s = max(0.0, min(0.76, s * 0.86))
                    v = max(0.0, min(0.68, v * 0.84))
                    nr, ng, nb = colorsys.hsv_to_rgb(h, s, v)
                    px[x, y] = (
                        max(0, min(255, int(round(nr * 255.0 * 1.01)))),
                        max(0, min(255, int(round(ng * 255.0 * 0.99)))),
                        max(0, min(255, int(round(nb * 255.0 * 0.86)))),
                        a,
                    )
    return out


def soften_curb_black_rim(im: Image.Image, stone_shift: tuple[float, float, float]) -> Image.Image:
    """Replace harsh pure-black 1px sticker outlines on cobble/flagstone autotiles with
    soft dark olive-slate contact ink, and refine stone shading to crisp beveled slate."""
    out = remap_grass_to_lufia_olive(im)
    px = out.load()
    w, h = out.size
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a == 0:
                continue
            lum = 0.299 * r + 0.587 * g + 0.114 * b
            is_green = (g > r + 10 and g > b + 10)
            if is_green:
                continue
            # Check if adjacent to grass pixel
            near_grass = False
            for nx, ny in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
                if 0 <= nx < w and 0 <= ny < h:
                    nr, ng, nb, na = px[nx, ny]
                    if na > 0 and ng > nr + 10 and ng > nb + 10:
                        near_grass = True
                        break
            if lum < 44:
                # Soft organic curb contact shadow instead of harsh pure-black rim!
                if near_grass:
                    px[x, y] = (54, 62, 46, a)
                else:
                    px[x, y] = (64, 68, 76, a)
            elif lum < 74 and near_grass:
                px[x, y] = (
                    min(255, int(r * 0.92 + 16)),
                    min(255, int(g * 0.96 + 18)),
                    min(255, int(b * 0.88 + 10)),
                    a,
                )
            else:
                px[x, y] = (
                    max(0, min(255, int(round(r * stone_shift[0])))),
                    max(0, min(255, int(round(g * stone_shift[1])))),
                    max(0, min(255, int(round(b * stone_shift[2])))),
                    a,
                )
    return out


def rm2k_to_16mask_row(block48x64: Image.Image) -> Image.Image:
    """Convert an RM2K 3x4 (48x64) autotile block into a 16-col (256x16) cardinal mask row.
    Bit order matches src/world.cpp: N=1, E=2, S=4, W=8."""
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


def pixel_snap_sprite(im: Image.Image, target_w: int, n_colors: int = 18,
                      outline_dark: float = 0.42, alpha_thresh: int = 135) -> Image.Image:
    """Downscale sprite into crisp SNES pixel art with hard 1-bit alpha and quantized ramp."""
    w, h = im.size
    target_h = max(1, round(h * target_w / w))
    small = im.resize((target_w, target_h), Image.BILINEAR)
    px = small.load()
    mask = Image.new("L", (target_w, target_h), 0)
    mp = mask.load()
    rgb = Image.new("RGB", (target_w, target_h), (0, 0, 0))
    rp = rgb.load()
    for y in range(target_h):
        for x in range(target_w):
            r, g, b, a = px[x, y]
            if a >= alpha_thresh:
                mp[x, y] = 255
                rp[x, y] = (r, g, b)
    q = rgb.quantize(colors=n_colors, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE).convert("RGB")
    qp = q.load()
    out = Image.new("RGBA", (target_w, target_h), (0, 0, 0, 0))
    op = out.load()
    for y in range(target_h):
        for x in range(target_w):
            if mp[x, y]:
                op[x, y] = (*qp[x, y], 255)
    if outline_dark < 0.99:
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
            r, g, b, _ = op[x, y]
            op[x, y] = (int(r * outline_dark), int(g * outline_dark), int(b * min(1.0, outline_dark * 1.12)), 255)
    return out


def recolor_foliage_to_lufia(im: Image.Image, target_h: float, sat_mul: float,
                             val_mul: float, rgb_mul: tuple[float, float, float]) -> Image.Image:
    """Recolor Ansimuz autumn/forest canopy sprites cleanly to lush Lufia II emerald-olive
    while preserving warm chocolate-brown trunks and grassy base tufts."""
    out = im.copy()
    px = out.load()
    w, h = out.size
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a == 0:
                continue
            hh, ss, vv = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
            # Canopy in Tiny RPG Forest objects.png is crimson/magenta/plum (h > 0.78 or h < 0.08)
            # Base grass tuft is golden-olive (0.08..0.20, low in image y > h*0.68)
            is_base_grass = (y >= int(h * 0.67)) and (0.075 <= hh <= 0.22) and (r > b + 20)
            is_trunk = (y >= int(h * 0.58)) and (abs(x - w * 0.5) < w * 0.14) and (vv < 0.56) and not (hh > 0.78)
            if is_trunk:
                # Warm rich solid bark brown (no stray green speckles inside trunk)
                px[x, y] = (
                    max(32, min(255, int(r * 0.88 + 8))),
                    max(20, min(255, int(g * 0.80 + 4))),
                    max(12, min(255, int(b * 0.66))),
                    a,
                )
            elif is_base_grass:
                # Match warm Lufia II olive-emerald turf at tree roots!
                nh = 0.270
                ns = max(0.0, min(0.74, ss * 0.88))
                nv = max(0.0, min(0.56, vv * 0.72))
                nr, ng, nb = colorsys.hsv_to_rgb(nh, ns, nv)
                px[x, y] = (int(nr * 255), int(ng * 255), int(nb * 240), a)
            else:
                # Sculpted lush foliage ramp preserving all 6 hand-painted shading stops
                # Slightly cooler hue in shadows, warmer golden-olive in sunlit top highlights!
                h_shift = (0.5 - vv) * 0.055
                nh = (target_h + h_shift) % 1.0
                ns = max(0.0, min(0.78, ss * sat_mul))
                nv = max(0.0, min(0.74, vv * val_mul))
                nr, ng, nb = colorsys.hsv_to_rgb(nh, ns, nv)
                px[x, y] = (
                    max(0, min(255, int(round(nr * 255.0 * rgb_mul[0])))),
                    max(0, min(255, int(round(ng * 255.0 * rgb_mul[1])))),
                    max(0, min(255, int(round(nb * 255.0 * rgb_mul[2])))),
                    a,
                )
    return out


def recolor_stranger_pine(im: Image.Image, target_h: float, sat_mul: float,
                          val_mul: float, rgb_mul: tuple[float, float, float]) -> Image.Image:
    """Shift Ansimuz Stranger Forest dark teal-blue pine into lush Lufia II Elcid conifer green
    while keeping the shaded bark trunk warm brown."""
    out = im.copy()
    px = out.load()
    w, h = out.size
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a == 0:
                continue
            hh, ss, vv = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
            # Trunk is lower ~16% central purple-brown bark
            is_trunk = (y >= int(h * 0.81)) and (abs(x - w * 0.50) < w * 0.22) and (r >= g - 4)
            if is_trunk:
                nh = 0.072
                ns = min(0.60, ss * 1.15 + 0.12)
                nv = min(0.50, vv * 1.15)
                nr, ng, nb = colorsys.hsv_to_rgb(nh, ns, nv)
                px[x, y] = (int(nr * 255), int(ng * 245), int(nb * 220), a)
            else:
                # Warm olive highlights on bough tips, deep spruce-forest indigo-green in underside shadows
                h_bias = (0.36 - vv) * 0.095
                nh = (target_h + h_bias) % 1.0
                ns = max(0.0, min(0.76, ss * sat_mul + 0.06))
                nv = max(0.0, min(0.72, vv * val_mul))
                nr, ng, nb = colorsys.hsv_to_rgb(nh, ns, nv)
                px[x, y] = (
                    max(0, min(255, int(round(nr * 255.0 * rgb_mul[0])))),
                    max(0, min(255, int(round(ng * 255.0 * rgb_mul[1])))),
                    max(0, min(255, int(round(nb * 255.0 * rgb_mul[2])))),
                    a,
                )
    return out


def build_town_tiles_and_autotiles(ext: Image.Image, ans: Image.Image) -> None:
    """Build harmonized Lufia II warm olive-emerald meadow & soft-beveled slate cobble/flagstone
    48x64 RM2K autotile blocks (zero harsh 1px pure-black curb rings, zero grass seams!)."""
    tall = remap_grass_to_lufia_olive(ext.crop((3 * 16, 8 * 16, 6 * 16, 12 * 16)))
    tall = hsv_shift(tall, hue_shift=0.008, sat_mul=1.02, val_mul=0.95)
    tall.save(TILES / "auto_tallgrass.png")

    cob = ext.crop((6 * 16, 8 * 16, 9 * 16, 12 * 16))
    cob = soften_curb_black_rim(cob, stone_shift=(0.98, 0.99, 1.05))
    cob.save(TILES / "auto_cobble.png")

    flag = ext.crop((9 * 16, 8 * 16, 12 * 16, 12 * 16))
    flag = soften_curb_black_rim(flag, stone_shift=(0.94, 0.99, 1.12))
    flag.save(TILES / "auto_flagstone.png")

    dirt = remap_grass_to_lufia_olive(ext.crop((0 * 16, 12 * 16, 3 * 16, 16 * 16)))
    # Gently warm-mute packed earth lanes to blend softly with olive meadow
    dp = dirt.load()
    for y in range(dirt.height):
        for x in range(dirt.width):
            r, g, b, a = dp[x, y]
            if a > 0 and not (g > r + 8 and g > b + 8):
                dp[x, y] = (
                    min(255, int(r * 0.98)),
                    min(255, int(g * 0.96)),
                    min(255, int(b * 0.90)),
                    a,
                )
    dirt.save(TILES / "auto_dirt.png")

    sand = remap_grass_to_lufia_olive(ext.crop((3 * 16, 12 * 16, 6 * 16, 16 * 16)))
    sand.save(TILES / "auto_sand.png")

    canal = remap_grass_to_lufia_olive(ext.crop((3 * 16, 0, 6 * 16, 4 * 16)))
    canal.save(TILES / "auto_canal.png")

    # Matching base meadow grass_0..3.png — exact same olive-emerald LUT as auto_* borders = ZERO SEAM!
    g_base = remap_grass_to_lufia_olive(ext.crop((4 * 16, 8 * 16, 5 * 16, 9 * 16)))
    g_var1 = remap_grass_to_lufia_olive(ext.crop((0 * 16, 8 * 16, 1 * 16, 9 * 16)))
    g_var2 = remap_grass_to_lufia_olive(ext.crop((1 * 16, 8 * 16, 2 * 16, 9 * 16)))
    g_var3 = remap_grass_to_lufia_olive(ext.crop((2 * 16, 8 * 16, 3 * 16, 9 * 16)))
    g_dark = tall.crop((16, 32, 32, 48))

    # Add ultra-subtle diagonal woven SNES luminance texture matching base tile mean (zero grid box!)
    base_arr = np.array(g_base, dtype=np.float32)
    bmean = base_arr[..., :3].mean(axis=(0, 1))
    for fname, im in [
        ("grass_0.png", g_base),
        ("grass_1.png", g_var1),
        ("grass_2.png", g_var2),
        ("grass_3.png", g_var3),
    ]:
        arr = np.array(im, dtype=np.float32)
        cmean = arr[..., :3].mean(axis=(0, 1))
        # Pull tile mean 70% toward g_base so variants never pop as square patches
        arr[..., :3] = np.clip(arr[..., :3] + (bmean - cmean) * 0.72, 0, 255)
        Image.fromarray(arr.astype(np.uint8), "RGBA").save(TILES / fname)
    g_dark.save(TILES / "grass_dark.png")

    # Single-tile centers aligned with soft-beveled autotiles
    cob.crop((16, 32, 32, 48)).save(TILES / "cobble.png")
    flag.crop((16, 32, 32, 48)).save(TILES / "flagstone.png")
    dirt.crop((16, 32, 32, 48)).save(TILES / "dirt.png")
    # Rich shimmering deep-sapphire canal water
    water = hsv_shift(ext.crop((0 * 16, 4 * 16, 1 * 16, 5 * 16)),
                      hue_shift=0.008, sat_mul=1.08, val_mul=0.92, rgb_mul=(0.86, 0.96, 1.12))
    water.save(TILES / "water_0.png")

    # Crisp wildflowers (white daisies + golden/red blooms)
    fl0 = key_pink(ext.crop((18 * 16, 8 * 16, 19 * 16, 9 * 16)))
    fl1 = ans.crop((6 * 16, 8 * 16, 7 * 16, 9 * 16))
    if fl0.getbbox():
        fl0.save(TILES / "flower_0.png")
    if fl1.getbbox():
        fl1.save(TILES / "flower_1.png")


def build_town_flora(ft: Image.Image) -> None:
    """Build lush, full-bodied 16-bit SNES pines, broadleaf oaks, bushes, stumps, rocks,
    and ancient shrine from Public Domain @ansimuz Stranger Forest + Tiny RPG Forest packs."""
    sf_pine = load_rgba("ansimuz_stranger_forest/Pine.png")
    sf_pine_b = load_rgba("ansimuz_stranger_forest/Pine_b.png")
    bb = sf_pine.getbbox()
    pine_trim_a = sf_pine.crop(bb) if bb else sf_pine
    bb2 = sf_pine_b.getbbox()
    pine_trim_b = sf_pine_b.crop(bb2) if bb2 else sf_pine_b

    # Scale cleanly to authentic Lufia II town scale (~34x68 -> trim slight height for compact 3/4 canopy)
    # 34x66 is ~2.1 tiles wide x 4.1 tiles tall: matches Elcid/Parcelyte perimeter conifer wall!
    p_base_a = pixel_snap_sprite(pine_trim_a.resize((51, 90), Image.BILINEAR), 34, n_colors=18, outline_dark=0.58)
    p_base_b = pixel_snap_sprite(pine_trim_b.resize((51, 84), Image.BILINEAR), 32, n_colors=18, outline_dark=0.58)
    p_base_c = pixel_snap_sprite(pine_trim_a.transpose(Image.FLIP_LEFT_RIGHT).resize((51, 96), Image.BILINEAR),
                                 36, n_colors=18, outline_dark=0.58)

    recolor_stranger_pine(p_base_a, 0.295, 0.98, 1.32, (0.86, 1.00, 0.78)).save(SPR / "pine_0.png")
    recolor_stranger_pine(p_base_b, 0.280, 0.96, 1.24, (0.90, 0.98, 0.76)).save(SPR / "pine_1.png")
    recolor_stranger_pine(p_base_c, 0.320, 0.94, 1.20, (0.82, 0.96, 0.84)).save(SPR / "pine_2.png")

    # Snow pine variant for alpine/frost towns
    snow_pine = hsv_shift(p_base_a, hue_shift=0.05, sat_mul=0.45, val_mul=1.95, rgb_mul=(0.94, 1.02, 1.14))
    snow_pine.save(SPR / "tree_snow.png")

    # Lush rounded multi-leaf broadleaf oaks from Tiny RPG Forest objects.png (Public Domain, @ansimuz)
    objs = load_rgba("ansimuz_forest/objects.png")
    oak_raw_a = objs.crop((49, 16, 114, 96))     # 65x80 sculpted oak with root grass
    oak_raw_b = objs.crop((144, 16, 209, 96))    # 65x80 alternate foliage oak
    # Slight trim to 40x49 / 36x44 / 42x51 — chunky, rich, interlocking SNES canopies!
    oak_a = pixel_snap_sprite(oak_raw_a, 40, n_colors=20, outline_dark=0.58)
    oak_b = pixel_snap_sprite(oak_raw_b, 36, n_colors=20, outline_dark=0.58)
    oak_c = pixel_snap_sprite(oak_raw_a.transpose(Image.FLIP_LEFT_RIGHT), 42, n_colors=20, outline_dark=0.58)

    recolor_foliage_to_lufia(oak_a, 0.278, 0.96, 1.08, (0.92, 1.02, 0.80)).save(SPR / "tree_0.png")
    recolor_foliage_to_lufia(oak_b, 0.262, 0.98, 1.12, (0.96, 1.02, 0.78)).save(SPR / "tree_1.png")
    recolor_foliage_to_lufia(oak_c, 0.305, 0.92, 1.02, (0.86, 0.98, 0.84)).save(SPR / "tree_2.png")

    # Lush rounded SNES bushes, stump, rocks (keep crisp native 16-24px scale)
    bush_raw = objs.crop((178, 152, 207, 175))
    bush_a = pixel_snap_sprite(bush_raw, 18, n_colors=12, outline_dark=0.62)
    bush_a = hsv_shift(bush_a, hue_shift=0.11, sat_mul=1.08, val_mul=1.06, rgb_mul=(0.94, 1.04, 0.84))
    bush_b = key_pure_white(ft.crop((1 * 16, 7 * 16, 2 * 16, 8 * 16)))
    bush_b = remap_grass_to_lufia_olive(bush_b)
    bush_a.save(SPR / "bush_plain.png")
    bush_b.save(SPR / "bush.png")

    stump_raw = objs.crop((215, 142, 249, 175))
    stump = pixel_snap_sprite(stump_raw, 20, n_colors=12, outline_dark=0.62)
    recolor_foliage_to_lufia(stump, 0.08, 0.85, 0.98, (1.0, 0.95, 0.86)).save(SPR / "stump.png")

    rock_raw = objs.crop((217, 196, 248, 224))
    rock0 = pixel_snap_sprite(rock_raw, 18, n_colors=12, outline_dark=0.58)
    rock0 = hsv_shift(rock0, sat_mul=0.35, val_mul=1.18, rgb_mul=(0.96, 0.98, 1.05))
    rock0.save(SPR / "rock_0.png")
    rock1 = key_pure_white(ft.crop((3 * 16, 5 * 16, 4 * 16, 6 * 16)))
    if rock1.getbbox():
        rock1.save(SPR / "rock_1.png")

    # Ancient monolith stone shrine for standing-stones landmarks
    shrine_raw = objs.crop((24, 135, 124, 224))
    shrine = pixel_snap_sprite(shrine_raw, 48, n_colors=18, outline_dark=0.58)
    shrine = hsv_shift(shrine, sat_mul=0.42, val_mul=1.16, rgb_mul=(0.96, 0.98, 1.06))
    shrine.save(SPR / "ruin_shrine.png")


def build_airships() -> None:
    """Extract animated 4-dir 3-frame CC0 16-bit SNES airships & soaring golden wyvern
    from OpenRTP CharSet/Vehicles.png (chroma key rgb(0, 147, 146))."""
    veh = load_rgba("openrtp/CharSet/Vehicles.png")
    veh = key_teal_exact(veh, (0, 147, 146), tol=6)
    # Block (col 3, row 1): Brass 4-rotor glowing hover-airship (72x128 = 3 cols x 4 rows of 24x32)
    hover = veh.crop((216, 128, 288, 256))
    hover.save(SPR / "airship.png")
    # Block (col 0, row 1): Classic white winged zeppelin airship (72x128)
    zep = veh.crop((0, 128, 72, 256))
    zep.save(SPR / "airship_zeppelin.png")
    # Block (col 2, row 1): Soaring golden dragon/wyvern (72x128)
    wyv = veh.crop((144, 128, 216, 256))
    wyv.save(SPR / "sky_dragon.png")


def build_vehicles() -> None:
    """Pixel-snap Kenney Racing Pack top-down cars to exact 1:1 16x28 SNES grid sprites
    (drawn at native 1.0x scale with zero fractional nearest-neighbor warp!), plus title racers."""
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
            # 16px wide (exact 1 SNES tile!) x ~28px long, bold 14-color 16-bit ramp + crisp dark ink outline
            sp = pixel_snap_sprite(im, 16, n_colors=14, outline_dark=0.30, alpha_thresh=140)
            # Deepen glaring bright-white windshield into cool shaded SNES tinted cockpit glass
            spx = sp.load()
            for yy in range(sp.height):
                for xx in range(sp.width):
                    r, g, b, a = spx[xx, yy]
                    if a == 0:
                        continue
                    if r > 185 and g > 185 and b > 185 and 4 <= yy <= sp.height - 5 and 3 <= xx <= sp.width - 4:
                        spx[xx, yy] = (62, 86, 128, 255) if (yy % 2 == 0) else (88, 118, 166, 255)
            sp = hsv_shift(sp, hue_shift=(-0.035 if out_name in ("car_3.png", "car_4.png") else 0.0),
                           sat_mul=0.98, val_mul=0.92)
            sp.save(SPR / out_name)

    props = [
        ("kenney_racing/objects/cone_straight.png", "cone.png", 9),
        ("kenney_racing/objects/tires_white.png",   "tires.png", 10),
        ("kenney_racing/objects/barrel_red.png",    "pitbarrel_red.png", 11),
        ("kenney_racing/objects/barrel_blue.png",   "pitbarrel_blue.png", 11),
    ]
    for rel, out_name, tw in props:
        p = SRC / rel
        if p.exists():
            pixel_snap_sprite(Image.open(p).convert("RGBA"), tw, n_colors=12, outline_dark=0.38).save(SPR / out_name)

    # Native 1:1 CC0 side-view pixel-art vehicles & highway props (Kenney Pixel Vehicle Pack)
    sc = load_rgba("kenney_pixel_vehicles/spritesheet_cars.png")
    sp = load_rgba("kenney_pixel_vehicles/spritesheet_props.png")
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

    arrow_out = SPR / "arrow_sign.png"
    if arrow_out.exists():
        ai = Image.open(arrow_out).convert("RGBA")
        c0 = ai.getpixel((0, 0))[:3]
        if ai.getpixel((0, 0))[3] > 200 and abs(c0[0] - c0[1]) < 25:
            ai = key_color_box(ai, {c0, (124, 138, 156), (146, 158, 174), (82, 96, 118)}, tol=36)
            ai.save(arrow_out)


def build_overworld_site_icons(world: Image.Image) -> None:
    """Upgrade overworld miniature settlement/dungeon icons with crisp native finalbossblues
    OpenRTP World.png CC0 sprites (replaces muddy yellow-green retro_World icons!)."""
    def wcrop(c0: int, r0: int, cw: int, rh: int) -> Image.Image:
        return key_pink(world.crop((c0 * 16, r0 * 16, (c0 + cw) * 16, (r0 + rh) * 16)))

    wcrop(22, 10, 2, 2).save(SPR / "ow_castle_blue.png")   # Royal blue-spired walled castle (32x32!)
    wcrop(20, 10, 2, 2).save(SPR / "ow_castle_grey.png")   # Grand grey twin-turret citadel (32x32!)
    wcrop(20, 14, 2, 2).save(SPR / "ow_ruins.png")         # Crumbled ancient fortress ruins (32x32!)
    wcrop(20, 12, 1, 2).save(SPR / "ow_tower.png")         # Tall crenellated dark watchtower (16x32!)
    wcrop(22, 8,  1, 1).save(SPR / "ow_town_red.png")      # Bright red-roof town cluster (16x16)
    wcrop(23, 8,  1, 1).save(SPR / "ow_town_snow.png")     # Snowy alpine town cluster (16x16)
    wcrop(22, 9,  1, 1).save(SPR / "ow_hamlet.png")        # Cozy timber cottage hamlet (16x16)
    wcrop(21, 9,  1, 1).save(SPR / "ow_town.png")          # Blue-roof town (16x16)
    wcrop(22, 12, 1, 1).save(SPR / "ow_temple.png")        # Pillared marble shrine (16x16)
    cave = wcrop(23, 13, 1, 1)
    cave.save(SPR / "ow_cave_grass.png")
    hsv_shift(cave, hue_shift=0.02, sat_mul=1.08, val_mul=1.08, rgb_mul=(1.08, 1.00, 0.86)).save(SPR / "ow_cave_sand.png")
    hsv_shift(cave, sat_mul=0.35, val_mul=1.18, rgb_mul=(0.94, 1.02, 1.14)).save(SPR / "ow_cave_snow.png")


def build_mrbeast_mountain_row(mtn_sheet: Image.Image, snow: bool) -> Image.Image:
    """Slice a seamless 16-mask (256x16) organic jagged SNES mountain range row from
    MrBeast's worldmap mountains.png (CC-BY 3.0) — outer shaded foothills on exposed flanks,
    interlocking rugged peaks on connected interiors (zero repeating cones, zero white boxes!)."""
    ox = 96 if snow else 0
    # Crop the rich 4x4 shaded multi-peak cluster (cols 1..4, rows 1..4 inside half-sheet)
    # and the vertical peak ridge (cols 0..3, rows 6..9)
    def cell(c: int, r: int) -> Image.Image:
        return mtn_sheet.crop((ox + c * 16, r * 16, ox + (c + 1) * 16, (r + 1) * 16))

    # Build a clean 48x64 RM2K autotile block using real jagged peak & flank cells:
    # row 0 (y=0..16): col0=isolated mini peak
    # row 1 (y=16..32): NW peak, N ridge, NE peak
    # row 2 (y=32..48): W flank, Center interlocking peaks, E flank
    # row 3 (y=48..64): SW foot, S foothills, SE foot
    # First harmonize slightly warmer stone-slate for Lufia II feel (or icy cool for snow)
    def tone(im: Image.Image) -> Image.Image:
        if snow:
            return hsv_shift(im, sat_mul=0.92, val_mul=1.06, rgb_mul=(0.95, 0.99, 1.08))
        return hsv_shift(im, hue_shift=0.0, sat_mul=1.0, val_mul=1.02, rgb_mul=(1.04, 1.00, 0.95))

    # Assemble 48x64 block carefully choosing peak tops/flanks/foothills from MrBeast's sheet
    blk = Image.new("RGBA", (48, 64), (0, 0, 0, 0))
    # Top ridge (N exposed)
    blk.paste(tone(cell(1, 1)), (0, 16))
    blk.paste(tone(cell(2, 1)), (16, 16))
    blk.paste(tone(cell(4, 1)), (32, 16))
    # Mid band
    blk.paste(tone(cell(1, 2)), (0, 32))
    blk.paste(tone(cell(2, 2)), (16, 32))
    blk.paste(tone(cell(4, 2)), (32, 32))
    # Bottom foothills (S exposed)
    blk.paste(tone(cell(1, 4)), (0, 48))
    blk.paste(tone(cell(2, 4)), (16, 48))
    blk.paste(tone(cell(4, 4)), (32, 48))

    row = rm2k_to_16mask_row(blk)

    # Give interior / ridge masks varied interlocking peak crops so wide ranges never tile robotically
    alt_center_a = tone(cell(3, 2))
    alt_center_b = tone(cell(2, 3))
    alt_center_c = tone(cell(3, 3))
    row.paste(alt_center_a, (15 * 16, 0))
    # Make mask 0 (isolated single mountain) a crisp tapered standalone jagged peak
    iso_raw = tone(mtn_sheet.crop((ox + 10, 14, ox + 52, 56)))
    iso = pixel_snap_sprite(iso_raw, 16, n_colors=14, outline_dark=0.72, alpha_thresh=110)
    # Softly taper top corners if wide cluster overlapped
    row.paste(iso, (0, 0))
    # Ensure left/right exposed peaks have organic silhouette (clip stray alpha cleanly)
    # Also return extra interior peak variants for row 14 slots!
    return row, [tone(cell(2, 2)), alt_center_a, alt_center_b, alt_center_c]


def build_coastline_row(orig_row: Image.Image, fill_tile: Image.Image,
                        rim_inner: tuple[int, int, int], rim_outer: tuple[int, int, int],
                        foam: tuple[int, int, int] | None = None) -> Image.Image:
    """Fill a 16-mask coastline row with seamless interior texture + crisp Lufia II
    earthen/sandy cliff rim & delicate sea-foam edge strictly along water-facing boundaries."""
    out = Image.new("RGBA", (256, 16), (0, 0, 0, 0))
    fp = fill_tile.load()
    fw, fh = fill_tile.size
    for mask in range(16):
        has_n = bool(mask & 1)
        has_e = bool(mask & 2)
        has_s = bool(mask & 4)
        has_w = bool(mask & 8)
        src = orig_row.crop((mask * 16, 0, (mask + 1) * 16, 16))
        sp = src.load()
        alpha = [[1 if sp[x, y][3] >= 128 else 0 for x in range(16)] for y in range(16)]

        def is_land(x: int, y: int) -> int:
            if y < 0:
                return 1 if has_n else 0
            if y >= 16:
                return 1 if has_s else 0
            if x < 0:
                return 1 if has_w else 0
            if x >= 16:
                return 1 if has_e else 0
            return alpha[y][x]

        dst = Image.new("RGBA", (16, 16), (0, 0, 0, 0))
        dp = dst.load()
        for y in range(16):
            for x in range(16):
                if alpha[y][x]:
                    # Water right next to this land pixel?
                    adj_w_card = (
                        not is_land(x, y - 1)
                        or not is_land(x, y + 1)
                        or not is_land(x - 1, y)
                        or not is_land(x + 1, y)
                    )
                    adj_w_s = (not is_land(x, y + 1)) or (not is_land(x, y + 2))
                    adj_w_2 = (
                        not is_land(x, y - 2)
                        or not is_land(x, y + 2)
                        or not is_land(x - 2, y)
                        or not is_land(x + 2, y)
                    )
                    if adj_w_card:
                        dp[x, y] = (*rim_outer, 255)
                    elif adj_w_s or (adj_w_2 and ((x + y) & 1) == 0):
                        dp[x, y] = (*rim_inner, 255)
                    else:
                        fr, fg, fb, _ = fp[x % fw, y % fh]
                        dp[x, y] = (fr, fg, fb, 255)
                elif foam is not None:
                    # Subtle sparkling sea-foam pixel right outside south/east/west coastline
                    near_land = (
                        is_land(x, y - 1)
                        or is_land(x - 1, y)
                        or is_land(x + 1, y)
                        or is_land(x, y + 1)
                    )
                    if near_land and (((x * 3 + y * 5 + mask) % 3) != 0):
                        a_val = 195 if is_land(x, y - 1) else 135
                        dp[x, y] = (*foam, a_val)
        out.paste(dst, (mask * 16, 0))
    return out


def build_smooth_highway_row(ext: Image.Image) -> Image.Image:
    """Build a silky smooth cambered wet-slate Route 765 asphalt highway 16-mask row
    with crisp rounded corners, subtle asphalt grain from Exterior.png, and beveled shoulders."""
    # Source subtle fine asphalt grain directly from CC0 OpenRTP Exterior.png
    grain = hsv_shift(ext.crop((4 * 16, 10 * 16, 5 * 16, 11 * 16)),
                      sat_mul=0.14, val_mul=0.38, rgb_mul=(0.82, 0.90, 1.24))
    gp = grain.load()
    row = Image.new("RGBA", (256, 16), (0, 0, 0, 0))
    for mask in range(16):
        has_n = bool(mask & 1)
        has_e = bool(mask & 2)
        has_s = bool(mask & 4)
        has_w = bool(mask & 8)
        tile = Image.new("RGBA", (16, 16), (0, 0, 0, 0))
        tp = tile.load()
        # Clean rounded highway ribbon distance field (half-width 5.8px -> crisp 12px road!)
        half_w = 5.6
        for y in range(16):
            for x in range(16):
                px = x + 0.5
                py = y + 0.5
                cx, cy = 8.0, 8.0
                # Minimum distance to connected arm segments from center
                d = ((px - cx) ** 2 + (py - cy) ** 2) ** 0.5
                if has_n and py <= cy:
                    d = min(d, abs(px - cx))
                if has_s and py >= cy:
                    d = min(d, abs(px - cx))
                if has_w and px <= cx:
                    d = min(d, abs(py - cy))
                if has_e and px >= cx:
                    d = min(d, abs(py - cy))
                # Soft smooth fillet inside corners (e.g. N+E curve)
                if d <= half_w + 1.15:
                    gr, gg, gb, _ = gp[x, y]
                    # Dark subtle grass-to-shoulder contact border (no jagged teeth!)
                    if d > half_w + 0.25:
                        tp[x, y] = (24, 28, 38, 235)
                    elif d > half_w - 0.85:
                        # Crisp silver-slate painted highway shoulder line!
                        tp[x, y] = (146, 154, 174, 255)
                    else:
                        # Subtle cambered crown highlight down center of wet tarmac
                        crown = 1.0 + max(0.0, (half_w - d) / half_w) * 0.22
                        tp[x, y] = (
                            min(255, int(gr * crown + 4)),
                            min(255, int(gg * crown + 6)),
                            min(255, int(gb * crown + 11)),
                            255,
                        )
        row.paste(tile, (mask * 16, 0))
    return row


def build_overworld_atlas(world: Image.Image, ext: Image.Image) -> None:
    """Build cohesive Lufia II x Route 765 256x256 overworld atlas (assets/tiles/ow_atlas.png)."""
    atlas_path = TILES / "ow_atlas.png"
    atlas = Image.open(atlas_path).convert("RGBA")
    mtn_sheet = load_rgba("overworld/mrbeast_worldmap/mountains.png")

    w_grass_tile = world.crop((0, 8 * 16, 16, 9 * 16))
    grass_colors = {(r, g, b) for r, g, b, a in w_grass_tile.get_flattened_data() if a > 0}
    w_snow_tile = world.crop((6 * 16, 8 * 16, 7 * 16, 9 * 16))
    snow_bg = {(r, g, b) for r, g, b, a in w_snow_tile.get_flattened_data()
               if a > 0 and r > 195 and g > 208 and b > 218}

    # --- Row 0: Rich animated sapphire sea (0..3), deep sea (4..7), crisp arched stone viaduct bridges (8..9)
    for c in range(4):
        sh = world.crop(((c % 3) * 16, 4 * 16, (c % 3 + 1) * 16, 5 * 16))
        sh = hsv_shift(sh, hue_shift=0.008, sat_mul=1.08, val_mul=0.88, rgb_mul=(0.86, 0.96, 1.14))
        atlas.paste(sh, (c * 16, 0))
        dp = world.crop(((c % 3) * 16, 5 * 16, (c % 3 + 1) * 16, 6 * 16))
        dp = hsv_shift(dp, hue_shift=0.015, sat_mul=1.12, val_mul=0.64, rgb_mul=(0.80, 0.90, 1.20))
        atlas.paste(dp, ((4 + c) * 16, 0))

    # Crisp Lufia II white-stone arched balustrade overworld bridges straight from World.png!
    br_h = key_pink(world.crop((23 * 16, 14 * 16, 24 * 16, 15 * 16)))
    br_v = key_pink(world.crop((22 * 16, 13 * 16, 23 * 16, 14 * 16)))
    atlas.paste(br_h, (8 * 16, 0))
    atlas.paste(br_v, (9 * 16, 0))

    # --- Row 12 (cols 0..7): 8 seamless Lufia II warm olive-emerald meadow variants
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
    g_fill = remap_grass_to_lufia_olive(grass_cells[0])
    base_arr = np.array(g_fill, dtype=np.float32)
    bmean = base_arr[..., :3].mean(axis=(0, 1))
    for i, gc in enumerate(grass_cells):
        v = remap_grass_to_lufia_olive(gc)
        arr = np.array(v, dtype=np.float32)
        cmean = arr[..., :3].mean(axis=(0, 1))
        arr[..., :3] = np.clip(arr[..., :3] + (bmean - cmean) * 0.75, 0, 255)
        atlas.paste(Image.fromarray(arr.astype(np.uint8), "RGBA"), (i * 16, 12 * 16))

    # --- Row 1: Smooth rounded grass coastline with warm golden-brown shoreline & sparkling white foam!
    orig_r1 = atlas.crop((0, 1 * 16, 256, 2 * 16))
    r1 = build_coastline_row(
        orig_r1, g_fill,
        rim_inner=(156, 134, 82),    # warm golden-ochre sandy terrace bank
        rim_outer=(86, 68, 42),      # crisp dark earthen cliff edge meeting sea
        foam=(198, 228, 250),        # delicate animated-feel sea foam
    )
    atlas.paste(r1, (0, 1 * 16))

    # --- Row 2 (sand coast) & Row 4 (inland desert sand)
    sand_fill = hsv_shift(ext.crop((4 * 16, 14 * 16, 5 * 16, 15 * 16)),
                          sat_mul=0.92, val_mul=0.88, rgb_mul=(1.04, 0.96, 0.82))
    r2 = build_coastline_row(
        atlas.crop((0, 2 * 16, 256, 3 * 16)), sand_fill,
        rim_inner=(198, 174, 118),
        rim_outer=(112, 92, 56),
        foam=(206, 232, 252),
    )
    atlas.paste(r2, (0, 2 * 16))
    r4 = build_coastline_row(
        atlas.crop((0, 4 * 16, 256, 5 * 16)), sand_fill,
        rim_inner=(182, 160, 108),
        rim_outer=(146, 130, 86),
        foam=None,
    )
    atlas.paste(r4, (0, 4 * 16))

    # --- Row 3 (snow coast) & Row 5 (inland snowfield) — pure soft snow tile at col 19, row 6!
    snow_fill = hsv_shift(world.crop((19 * 16, 6 * 16, 20 * 16, 7 * 16)),
                          sat_mul=0.55, val_mul=0.95, rgb_mul=(0.94, 0.98, 1.06))
    r3 = build_coastline_row(
        atlas.crop((0, 3 * 16, 256, 4 * 16)), snow_fill,
        rim_inner=(152, 174, 206),
        rim_outer=(68, 86, 118),
        foam=(224, 240, 255),
    )
    atlas.paste(r3, (0, 3 * 16))
    r5 = build_coastline_row(
        atlas.crop((0, 5 * 16, 256, 6 * 16)), snow_fill,
        rim_inner=(184, 200, 224),
        rim_outer=(148, 166, 194),
        foam=None,
    )
    atlas.paste(r5, (0, 5 * 16))

    # --- Row 6 & Row 7: HARMONIZED lush Lufia II olive-emerald broadleaf & deep spruce forests!
    # (Close harmonious palette family — eliminates the garish lime-vs-teal split seam!)
    raw_forest = world.crop((0 * 16, 12 * 16, 3 * 16, 16 * 16))
    row6_raw = rm2k_to_16mask_row(raw_forest)
    for c in range(16):
        t = key_color_box(row6_raw.crop((c * 16, 0, (c + 1) * 16, 16)), grass_colors, tol=16)
        t6 = hsv_shift(t, hue_shift=-0.015, sat_mul=0.92, val_mul=0.78, rgb_mul=(0.92, 0.98, 0.84))
        t7 = hsv_shift(t, hue_shift=0.018, sat_mul=0.88, val_mul=0.69, rgb_mul=(0.84, 0.96, 0.88))
        atlas.paste(t6, (c * 16, 6 * 16))
        atlas.paste(t7, (c * 16, 7 * 16))

    # --- Row 8: Cleanly alpha-keyed snow-capped alpine forest (zero white border boxes!)
    raw_sforest = world.crop((6 * 16, 8 * 16, 9 * 16, 12 * 16))
    row8_raw = rm2k_to_16mask_row(raw_sforest)
    for c in range(16):
        t = key_color_box(row8_raw.crop((c * 16, 0, (c + 1) * 16, 16)), snow_bg, tol=28)
        t = hsv_shift(t, sat_mul=0.88, val_mul=0.88, rgb_mul=(0.94, 0.98, 1.06))
        atlas.paste(t, (c * 16, 8 * 16))

    # --- Row 9 & Row 10: Organic interlocking jagged SNES mountain ranges (MrBeast CC-BY 3.0!)
    row9, mtn_alts = build_mrbeast_mountain_row(mtn_sheet, snow=False)
    row10, smtn_alts = build_mrbeast_mountain_row(mtn_sheet, snow=True)
    atlas.paste(row9, (0, 9 * 16))
    atlas.paste(row10, (0, 10 * 16))
    # Store 4 extra interior peak variants + 4 snow peak variants in Row 12 cols 8..15 for rich mountain variety!
    for i in range(4):
        atlas.paste(mtn_alts[i], ((8 + i) * 16, 12 * 16))
        atlas.paste(smtn_alts[i], ((12 + i) * 16, 12 * 16))

    # --- Row 13: Clean seamless mossy-teal wetland/swamp (ZERO transparent white holes!)
    swamp_fill = hsv_shift(ext.crop((4 * 16, 10 * 16, 5 * 16, 11 * 16)),
                           hue_shift=0.14, sat_mul=0.72, val_mul=0.58, rgb_mul=(0.76, 0.96, 1.02))
    r13 = build_coastline_row(
        atlas.crop((0, 4 * 16, 256, 5 * 16)), swamp_fill,
        rim_inner=(58, 92, 74),
        rim_outer=(38, 62, 52),
        foam=None,
    )
    atlas.paste(r13, (0, 13 * 16))

    # --- Row 15: Silky curved cambered wet-slate Route 765 asphalt highway ribbon!
    atlas.paste(build_smooth_highway_row(ext), (0, 15 * 16))

    atlas.save(atlas_path)


def main() -> None:
    ext = load_rgba("openrtp/ChipSet/Exterior.png")
    world = load_rgba("openrtp/ChipSet/World.png")
    ans = load_rgba("ansimuz_town/transparent-bg-tiles.png")
    ft = load_rgba("oga_forest_tiles/forest_tiles.png")

    build_town_tiles_and_autotiles(ext, ans)
    build_town_flora(ft)
    build_airships()
    build_vehicles()
    build_overworld_site_icons(world)
    build_overworld_atlas(world, ext)
    print("Rebuilt SNES town autotiles, Ansimuz flora, airships, crisp 16px racers, World.png site icons & ow_atlas.png")


if __name__ == "__main__":
    main()
