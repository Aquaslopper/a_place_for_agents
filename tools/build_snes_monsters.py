#!/usr/bin/env python3
"""
Build all 40 unified CC0 OpenRTP SNES monster sprites for A Place for Agents.

Every monster exports two crisp nearest-neighbor RGBA sprites:
  - assets/sprites/<name>_battle.png  (side-view facing RIGHT, exact integer pixel scale)
  - assets/sprites/<name>.png         (front-facing field/dungeon patrol sprite)

All silhouettes derive from the vendored CC0 OpenRTP sheets
(assets/source/openrtp/CharSet/Monster1..3.png, Animal.png, Actor3.png,
and assets/source/openrtp/Monster/Hornet.png) with unified dark SNES outlines
(#0d0c16) and consistent texel density so every foe looks drawn by the same artist.
"""
from __future__ import annotations

import colorsys
import os
from pathlib import Path
from typing import Callable, Tuple
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
CHAR_DIR = ROOT / "assets" / "source" / "openrtp" / "CharSet"
MON_DIR = ROOT / "assets" / "source" / "openrtp" / "Monster"
OUT_DIR = ROOT / "assets" / "sprites"

RGB = Tuple[int, int, int]
OUTLINE_RGBA = (13, 12, 22, 255)

_SHEET_CACHE: dict[str, Image.Image] = {}


def load_charset(filename: str) -> Image.Image:
    if filename in _SHEET_CACHE:
        return _SHEET_CACHE[filename]
    im = Image.open(CHAR_DIR / filename).convert("RGBA")
    arr = np.array(im)
    bg = arr[0, 0, :3]
    mask = (arr[:, :, 0] == bg[0]) & (arr[:, :, 1] == bg[1]) & (arr[:, :, 2] == bg[2])
    arr[mask] = (0, 0, 0, 0)
    out = Image.fromarray(arr, "RGBA")
    _SHEET_CACHE[filename] = out
    return out


def extract_cell(sheet_name: str, col: int, row: int, direction: int, frame: int = 1) -> Image.Image:
    """Extract one 24x32 RM2K CharSet frame (dir: 0=up, 1=right, 2=down, 3=left)."""
    im = load_charset(sheet_name)
    x0 = col * 72 + frame * 24
    y0 = row * 128 + direction * 32
    return im.crop((x0, y0, x0 + 24, y0 + 32)).copy()


def ensure_dark_outline(im: Image.Image, outline: Tuple[int, int, int, int] = OUTLINE_RGBA) -> Image.Image:
    """Add a 1px crisp dark outline around alpha edges where not already dark."""
    w, h = im.size
    pad = Image.new("RGBA", (w + 2, h + 2), (0, 0, 0, 0))
    pad.paste(im, (1, 1))
    arr = np.array(pad)
    alpha = arr[:, :, 3] > 128
    # 4-connected neighbors of opaque pixels
    dil = np.zeros_like(alpha)
    dil[1:, :] |= alpha[:-1, :]
    dil[:-1, :] |= alpha[1:, :]
    dil[:, 1:] |= alpha[:, :-1]
    dil[:, :-1] |= alpha[:, 1:]
    edge = dil & (~alpha)
    # Only place outline next to non-black edges? No, uniform crisp outer border looks ultra-clean
    # only if the sprite lacks one; check whether border opaque pixels are already dark first.
    inner_edge = alpha & (
        (~np.pad(alpha[:-1, :], ((1, 0), (0, 0)), constant_values=False))
        | (~np.pad(alpha[1:, :], ((0, 1), (0, 0)), constant_values=False))
        | (~np.pad(alpha[:, :-1], ((0, 0), (1, 0)), constant_values=False))
        | (~np.pad(alpha[:, 1:], ((0, 0), (0, 1)), constant_values=False))
    )
    lum = (0.299 * arr[:, :, 0] + 0.587 * arr[:, :, 1] + 0.114 * arr[:, :, 2])
    bright_border = inner_edge & (lum > 72)
    need_out = np.zeros_like(alpha)
    need_out[1:, :] |= bright_border[:-1, :]
    need_out[:-1, :] |= bright_border[1:, :]
    need_out[:, 1:] |= bright_border[:, :-1]
    need_out[:, :-1] |= bright_border[:, 1:]
    arr[need_out & (~alpha)] = outline
    return Image.fromarray(arr, "RGBA")


def remap_pixels(im: Image.Image, fn: Callable[[int, int, int], RGB]) -> Image.Image:
    arr = np.array(im.copy())
    h, w, _ = arr.shape
    for y in range(h):
        for x in range(w):
            if arr[y, x, 3] > 128:
                r, g, b = int(arr[y, x, 0]), int(arr[y, x, 1]), int(arr[y, x, 2])
                nr, ng, nb = fn(r, g, b)
                arr[y, x, 0] = max(0, min(255, nr))
                arr[y, x, 1] = max(0, min(255, ng))
                arr[y, x, 2] = max(0, min(255, nb))
    return Image.fromarray(arr, "RGBA")


def hsv_shift(r: int, g: int, b: int, target_h: float, sat_mul: float = 1.0, val_mul: float = 1.0,
              min_s_shift: float = 0.12) -> RGB:
    h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
    if v < 0.16:
        return (r, g, b)  # preserve dark pixel outlines!
    if s >= min_s_shift:
        h = target_h % 1.0
        s = max(0.0, min(1.0, s * sat_mul))
    v = max(0.0, min(1.0, v * val_mul))
    nr, ng, nb = colorsys.hsv_to_rgb(h, s, v)
    return (int(nr * 255), int(ng * 255), int(nb * 255))


def lerp_ramp(t: float, ramp: list[RGB]) -> RGB:
    t = max(0.0, min(1.0, t))
    pos = t * (len(ramp) - 1)
    i = int(pos)
    if i >= len(ramp) - 1:
        return ramp[-1]
    f = pos - i
    a, b = ramp[i], ramp[i + 1]
    return (int(a[0] + (b[0] - a[0]) * f),
            int(a[1] + (b[1] - a[1]) * f),
            int(a[2] + (b[2] - a[2]) * f))


def recolor_frost_slime(r: int, g: int, b: int) -> RGB:
    h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
    if v < 0.16:
        return (12, 22, 46)
    ramp = [(24, 58, 128), (44, 122, 208), (108, 206, 248), (222, 248, 255)]
    return lerp_ramp(min(1.0, (v - 0.15) / 0.85), ramp)


def recolor_gold_slime(r: int, g: int, b: int) -> RGB:
    h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
    if v < 0.16:
        return (36, 22, 8)
    ramp = [(118, 74, 16), (206, 146, 24), (252, 214, 68), (255, 252, 212)]
    return lerp_ramp(min(1.0, (v - 0.14) / 0.86), ramp)


def recolor_wisp(r: int, g: int, b: int) -> RGB:
    h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
    if v < 0.18:
        return (12, 28, 48)
    if s > 0.35 and r > b:  # mouth/red accent -> glowing gold core
        return (255, 244, 150)
    ramp = [(22, 74, 134), (38, 168, 214), (116, 238, 244), (235, 255, 255)]
    return lerp_ramp(min(1.0, (v - 0.18) / 0.82), ramp)


def recolor_timber_wolf(r: int, g: int, b: int) -> RGB:
    h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
    if v < 0.17:
        return (16, 18, 26)
    # Amber eyes? Keep tiny warm highlights cool-amber, map orange tiger fur to silver-grey wolf
    if s < 0.18:  # white belly/face -> pale silver-cream
        return (min(255, int(v * 238)), min(255, int(v * 242)), min(255, int(v * 250)))
    ramp = [(42, 46, 58), (88, 96, 114), (144, 154, 174), (210, 218, 230)]
    return lerp_ramp(min(1.0, (v - 0.16) / 0.80), ramp)


def recolor_shadow_wolf(r: int, g: int, b: int) -> RGB:
    h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
    if v < 0.18:
        return (12, 10, 24)
    if s < 0.18 and v > 0.72:
        return (180, 216, 255)  # moonlit silver mane / fangs
    ramp = [(28, 20, 56), (56, 38, 108), (104, 76, 168), (176, 152, 230)]
    return lerp_ramp(min(1.0, (v - 0.16) / 0.80), ramp)


def recolor_serpent_emerald(r: int, g: int, b: int) -> RGB:
    h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
    if v < 0.17:
        return (12, 22, 14)
    # Turquoise scales -> rich forest emerald; orange trim -> venomous chartreuse/amber
    if 0.40 <= h <= 0.65:
        ramp = [(22, 68, 34), (42, 132, 58), (94, 196, 86), (178, 240, 138)]
        return lerp_ramp(min(1.0, (v - 0.16) / 0.82), ramp)
    if s >= 0.25 and (h < 0.18 or h > 0.88):
        ramp = [(66, 78, 22), (138, 168, 42), (212, 226, 88), (248, 250, 172)]
        return lerp_ramp(min(1.0, (v - 0.16) / 0.82), ramp)
    return (r, g, b)


def recolor_cinder_imp(r: int, g: int, b: int) -> RGB:
    h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
    if v < 0.16:
        return (16, 10, 14)
    if 0.20 <= h <= 0.50 and s > 0.35:
        return (255, 232, 76)
    # Dark obsidian-crimson volcanic skin with bright ember highlights at peak value
    if v > 0.80:
        return (255, 138, 36)
    if v > 0.66:
        return (184, 52, 24)
    ramp = [(28, 22, 28), (52, 34, 40), (96, 42, 36), (146, 48, 28)]
    return lerp_ramp(min(1.0, (v - 0.15) / 0.52), ramp)


def recolor_bone_knight(r: int, g: int, b: int) -> RGB:
    h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
    if v < 0.15:
        return (14, 12, 24)
    # Red armor streaks -> royal amethyst-violet trim
    if s > 0.38 and (h < 0.12 or h > 0.88):
        ramp = [(54, 24, 96), (118, 54, 186), (178, 108, 242), (236, 198, 255)]
        return lerp_ramp(min(1.0, (v - 0.15) / 0.82), ramp)
    # Dark steel plate -> bleached bone-ivory & antique slate
    ramp = [(54, 54, 66), (124, 122, 114), (198, 192, 174), (242, 238, 220)]
    return lerp_ramp(min(1.0, (v - 0.12) / 0.72), ramp)


def recolor_frost_golem(r: int, g: int, b: int) -> RGB:
    h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
    if v < 0.18:
        return (10, 18, 38)
    if s > 0.55 and (h < 0.08 or h > 0.92):  # glowing icy-white eyes
        return (240, 255, 255)
    # Deep cobalt crevices with crisp cyan-sapphire plates so stone muscles pop
    ramp = [(18, 42, 92), (38, 92, 166), (82, 168, 224), (178, 236, 255)]
    return lerp_ramp(min(1.0, max(0.0, (v - 0.22) / 0.72)), ramp)


def recolor_magma_golem(r: int, g: int, b: int) -> RGB:
    h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
    if v < 0.18:
        return (18, 10, 12)
    if s > 0.55 and (h < 0.08 or h > 0.92):  # glowing molten eyes
        return (255, 238, 86)
    # Inner crevices burn vivid lava-orange; heavy rock plates are dark obsidian basalt!
    if 0.20 <= v <= 0.36:
        return (242, 82, 22)
    if 0.36 < v <= 0.44:
        return (255, 152, 38)
    ramp = [(36, 28, 34), (58, 46, 52), (92, 68, 66), (138, 94, 78)]
    return lerp_ramp(min(1.0, max(0.0, (v - 0.44) / 0.52)), ramp)


def build_wisp_orb(side_view: bool) -> Image.Image:
    """Crisp 1px-outlined 16-bit arcane floating flame spirit (distinct from ghost)."""
    grid = [
        "........OO........",
        ".......OCCO.......",
        "......OCWWCO......",
        ".....OCBWWBCO.....",
        "....OCBBWWBBCO....",
        "...OOBBWWWWBBOO...",
        "..OCBBWWYYWWBBCO..",
        "..OBBWWYYYYWWBBO..",
        "..OBBWOKWWKOWBBO..",
        "..OBBWWYYYYWWBBO..",
        "..ODBBWWWWWWBBDO..",
        "...ODBBBBBBBBDO...",
        "....OODBBBBDOO....",
        ".....O.ODDO.O.....",
        "........OO........",
        ".......O..O.......",
    ] if not side_view else [
        "......OO..........",
        ".....OCCO.........",
        "....OCWWCOO.......",
        "...OCBWWBCCO......",
        "..OCBBWWBBBCO.....",
        "..OBBWWWWWWBBO....",
        ".OCBWWYYYYWWBCO...",
        ".OBBWYYWWKOWBBO...",
        ".OBBWYYWWKOWBBO...",
        ".OBBWWYYYYWWBBO...",
        ".ODBBWWWWWWBBDO...",
        "..ODBBBBBBBBDO....",
        "...OODBBBBDOO.....",
        "....O.ODDO........",
        ".......OO.........",
        "......O...........",
    ]
    pal = {
        "O": (12, 22, 42, 255),
        "D": (24, 68, 128, 255),
        "B": (42, 138, 212, 255),
        "C": (98, 218, 246, 255),
        "W": (212, 252, 255, 255),
        "Y": (255, 246, 178, 255),
        "K": (18, 28, 56, 255),
    }
    h, w = len(grid), max(len(r) for r in grid)
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    px = im.load()
    for y, row in enumerate(grid):
        for x, ch in enumerate(row):
            if ch in pal:
                px[x, y] = pal[ch]
    return im


def add_gold_crown(slime_24x32: Image.Image) -> Image.Image:
    """Place a crisp pixel-art golden ruby crown atop the 24x32 OpenRTP slime."""
    im = slime_24x32.copy()
    px = im.load()
    # Find top non-transparent pixel of slime
    arr = np.array(im)
    ys, xs = np.where(arr[:, :, 3] > 128)
    top_y = int(ys.min())
    cx = int(round((xs.min() + xs.max()) * 0.5))
    # 11x7 pixel crown (O=outline, G=gold, H=highlight, S=shadow, R=ruby, B=sapphire)
    crown = [
        "..O..O..O..",
        ".OHOOHHOHO.",
        ".OGHOGHOGO.",
        ".OGGRGRGGO.",
        ".OSGSBGSGO.",
        ".OOOOOOOOO.",
    ]
    pal = {
        "O": (26, 16, 12, 255),
        "G": (240, 186, 40, 255),
        "H": (255, 242, 134, 255),
        "S": (166, 104, 18, 255),
        "R": (228, 44, 58, 255),
        "B": (64, 168, 248, 255),
    }
    ox = cx - len(crown[0]) // 2
    oy = top_y - len(crown) + 2
    for dy, line in enumerate(crown):
        for dx, ch in enumerate(line):
            if ch != ".":
                tx, ty = ox + dx, oy + dy
                if 0 <= tx < im.width and 0 <= ty < im.height:
                    px[tx, ty] = pal[ch]
    # Add two fierce golden-white royal eyes inside the emerald slime body
    ey = top_y + 5
    if 0 <= ey < im.height:
        for ex in (cx - 2, cx + 2):
            if 1 <= ex < im.width - 1:
                px[ex, ey] = (20, 16, 20, 255)
                px[ex, ey - 1] = (255, 242, 140, 255)
    return im


def build_cave_bat(side_view: bool) -> Image.Image:
    """Crisp 1px-outlined 16-bit OpenRTP-style Cave Bat (native ~22x15)."""
    if side_view:
        grid = [
            "....OO................",
            "...OLLO......OOO......",
            "..OLMMLO...OOMMMOO....",
            ".OLMMMMOO.OMMLLMMMO...",
            ".OMDMMMDOMMMLMMMDDMO..",
            "..OMDDDMOMMOOOOOMDMO..",
            "...OODDOOOKKKKO.ODMO..",
            "....O.OOKPMMMKOO.OO...",
            "......OKPMRWMKPO......",
            ".....OKKPMMMWKPO......",
            "......OOKWMMKOO.......",
            ".......OOKKKOO........",
            "......OOD.O.DOO.......",
            ".......O.....O........",
        ]
    else:
        grid = [
            "..OOO............OOO..",
            ".OMMMOO..O..O..OOMMMO.",
            "OMLLMMMO.OKKO.OMMLLMMO",
            "OMMMMMMOKKMMKKOMMMMMMO",
            "OMDDMMMOKRMMRKOMMMMDDMO"[:22],
            ".OMDDDMOKMMMMKOMMDDMO.",
            "..OODDOOOKWWKOOODDOO..",
            "...O..OOOKMMKOOO..O...",
            ".........O..O.........",
        ]
    pal = {
        "O": (13, 12, 22, 255),
        "K": (28, 22, 46, 255),
        "D": (56, 38, 92, 255),
        "M": (94, 62, 146, 255),
        "L": (146, 108, 204, 255),
        "P": (122, 86, 174, 255),
        "R": (246, 68, 86, 255),
        "W": (248, 246, 255, 255),
    }
    h = len(grid)
    w = max(len(r) for r in grid)
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    px = im.load()
    for y, row in enumerate(grid):
        for x, ch in enumerate(row):
            if ch in pal:
                px[x, y] = pal[ch]
    return im


def build_hornet_from_openrtp(side_view: bool) -> Image.Image:
    """Remap OpenRTP CC0 Monster/Hornet.png (64x64) to match 24x24 OpenRTP CharSet texel density."""
    src = Image.open(MON_DIR / "Hornet.png").convert("RGBA")
    arr = np.array(src)
    bg = arr[0, 0, :3]
    mask = (arr[:, :, 0] == bg[0]) & (arr[:, :, 1] == bg[1]) & (arr[:, :, 2] == bg[2])
    arr[mask] = (0, 0, 0, 0)
    clean = Image.fromarray(arr, "RGBA")
    bbox = clean.getbbox()
    if bbox:
        clean = clean.crop(bbox)
    # Downscale to ~22px tall with NEAREST-like crisp alpha preservation (BOX for color, threshold alpha)
    tw = 22 if side_view else 20
    th = max(14, int(round(clean.height * tw / clean.width)))
    rgb = clean.convert("RGB").resize((tw, th), Image.BILINEAR)
    a = clean.split()[3].resize((tw, th), Image.BILINEAR)
    a_arr = np.where(np.array(a) >= 120, 255, 0).astype(np.uint8)
    out = Image.merge("RGBA", (*rgb.split(), Image.fromarray(a_arr, "L")))
    # OpenRTP Hornet faces left originally -> flip right for battle side-view!
    if side_view:
        out = out.transpose(Image.FLIP_LEFT_RIGHT)
    # Crisp 16-bit saturation & gold/obsidian contrast boost to match OpenRTP CharSets
    def sharpen_hornet(r: int, g: int, b: int) -> RGB:
        h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
        if v < 0.24:
            return (16, 14, 24)
        if s < 0.22:  # translucent icy wings
            return (min(255, int(v * 238)), min(255, int(v * 246)), min(255, int(v * 255)))
        if h < 0.16 and v > 0.42:  # bright golden-amber stripes
            return lerp_ramp(min(1.0, (v - 0.40) / 0.55), [(198, 118, 22), (246, 192, 46), (255, 242, 138)])
        nr, ng, nb = colorsys.hsv_to_rgb(h, min(1.0, s * 1.35), min(1.0, v * 1.12))
        return (int(nr * 255), int(ng * 255), int(nb * 255))
    out = remap_pixels(out, sharpen_hornet)
    return ensure_dark_outline(out)


def crop_and_scale(im: Image.Image, scale: int, pad_native: int = 1) -> Image.Image:
    bbox = im.getbbox()
    if bbox:
        im = im.crop(bbox)
    w, h = im.size
    canvas = Image.new("RGBA", (w + pad_native * 2, h + pad_native * 2), (0, 0, 0, 0))
    canvas.paste(im, (pad_native, pad_native))
    return canvas.resize((canvas.width * scale, canvas.height * scale), Image.NEAREST)


def save_monster(name: str, battle_native: Image.Image, field_native: Image.Image,
                 battle_scale: int = 2, field_scale: int = 2, outline: bool = False) -> None:
    if outline:
        battle_native = ensure_dark_outline(battle_native)
        field_native = ensure_dark_outline(field_native)
    b_im = crop_and_scale(battle_native, battle_scale, pad_native=1)
    f_im = crop_and_scale(field_native, field_scale, pad_native=1)
    b_im.save(OUT_DIR / f"{name}_battle.png")
    f_im.save(OUT_DIR / f"{name}.png")


def build_all() -> list[str]:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    built: list[str] = []

    def from_slot(name: str, sheet: str, col: int, row: int,
                  fn: Callable[[int, int, int], RGB] | None = None,
                  b_scale: int = 2, f_scale: int = 2,
                  post: Callable[[Image.Image], Image.Image] | None = None,
                  b_dir: int = 1, f_dir: int = 2, outline: bool = False) -> None:
        bn = extract_cell(sheet, col, row, b_dir, frame=1)
        fn_im = extract_cell(sheet, col, row, f_dir, frame=1)
        if fn is not None:
            bn = remap_pixels(bn, fn)
            fn_im = remap_pixels(fn_im, fn)
        if post is not None:
            bn = post(bn)
            fn_im = post(fn_im)
        save_monster(name, bn, fn_im, b_scale, f_scale, outline=outline)
        built.append(name)

    # --- Original 24 monsters (indices 0..23) — ALL unified to crisp OpenRTP pixel art ---
    from_slot("slime",        "Monster1.png", 0, 0, b_scale=2, f_scale=2)
    from_slot("imp",          "Monster1.png", 1, 0, b_scale=2, f_scale=2)
    save_monster("bat", build_cave_bat(True), build_cave_bat(False), battle_scale=2, field_scale=2)
    built.append("bat")
    save_monster("hornet", build_hornet_from_openrtp(True), build_hornet_from_openrtp(False), battle_scale=2, field_scale=2)
    built.append("hornet")
    save_monster("wisp", build_wisp_orb(True), build_wisp_orb(False), battle_scale=2, field_scale=2)
    built.append("wisp")
    from_slot("wolf",         "Animal.png",   2, 1, fn=recolor_timber_wolf, b_scale=2, f_scale=2)
    from_slot("skeleton",     "Monster1.png", 0, 1, b_scale=2, f_scale=2)
    from_slot("ghost",        "Monster1.png", 3, 0, b_scale=2, f_scale=2)
    from_slot("orc",          "Monster1.png", 3, 1, b_scale=2, f_scale=2)
    from_slot("serpent",      "Monster3.png", 1, 0, fn=recolor_serpent_emerald, b_scale=2, f_scale=2)
    from_slot("golem",        "Monster2.png", 0, 1, b_scale=2, f_scale=2)
    from_slot("night_rider",  "Monster3.png", 3, 0, b_scale=2, f_scale=2)
    from_slot("slime_king",   "Monster1.png", 0, 0, post=add_gold_crown, b_scale=3, f_scale=2, b_dir=2)
    from_slot("bandit",       "Actor3.png",   2, 0, b_scale=2, f_scale=2)
    from_slot("goblin",       "Monster1.png", 2, 0, b_scale=2, f_scale=2)
    from_slot("reaper",       "Monster1.png", 2, 1, b_scale=2, f_scale=2)
    from_slot("faerie",       "Monster2.png", 0, 0, b_scale=2, f_scale=2)
    from_slot("drake",        "Monster2.png", 1, 0, b_scale=2, f_scale=2)
    from_slot("naga",         "Monster3.png", 1, 0, b_scale=2, f_scale=2)
    from_slot("shade",        "Monster3.png", 2, 0, b_scale=2, f_scale=2)
    from_slot("dread_knight", "Monster2.png", 3, 0, b_scale=2, f_scale=2)
    from_slot("archfiend",    "Monster2.png", 3, 1, b_scale=2, f_scale=2)
    from_slot("tiger",        "Animal.png",   2, 1, b_scale=2, f_scale=2)
    from_slot("porcupine",    "Animal.png",   3, 1, b_scale=2, f_scale=2)  # displayed as "Dire Lion"

    # --- 9 Brand-New Previously Unused OpenRTP CC0 Monsters (indices 24..32) ---
    from_slot("zombie",       "Monster1.png", 1, 1, b_scale=2, f_scale=2)
    from_slot("blood_ooze",   "Monster3.png", 2, 1, b_scale=2, f_scale=2)
    from_slot("burrower",     "Monster3.png", 0, 1, b_scale=2, f_scale=2)
    from_slot("harpy",        "Monster3.png", 0, 0, b_scale=2, f_scale=2)
    from_slot("vampire",      "Monster2.png", 2, 0, b_scale=2, f_scale=2)
    from_slot("wyvern",       "Monster2.png", 1, 1, b_scale=2, f_scale=2)
    from_slot("death_fiend",  "Monster2.png", 2, 1, b_scale=2, f_scale=2)
    from_slot("flame_dragon", "Monster3.png", 1, 1, b_scale=2, f_scale=2)
    from_slot("demon_lord",   "Monster3.png", 3, 1, b_scale=2, f_scale=2)

    # --- 7 Classic SNES Elemental & Regional Species (indices 33..39) ---
    from_slot("frost_slime",  "Monster1.png", 0, 0, fn=recolor_frost_slime, b_scale=2, f_scale=2)
    from_slot("gold_slime",   "Monster1.png", 0, 0, fn=recolor_gold_slime,  b_scale=2, f_scale=2)
    from_slot("cinder_imp",   "Monster1.png", 1, 0, fn=recolor_cinder_imp,  b_scale=2, f_scale=2)
    from_slot("shadow_wolf",  "Animal.png",   2, 1, fn=recolor_shadow_wolf, b_scale=2, f_scale=2)
    from_slot("bone_knight",  "Monster2.png", 3, 0, fn=recolor_bone_knight, b_scale=2, f_scale=2)
    from_slot("frost_golem",  "Monster2.png", 0, 1, fn=recolor_frost_golem, b_scale=2, f_scale=2)
    from_slot("magma_golem",  "Monster2.png", 0, 1, fn=recolor_magma_golem, b_scale=2, f_scale=2)

    return built


def make_contact_sheet(names: list[str], out_path: Path) -> None:
    from PIL import ImageDraw
    cols, rows = 8, 5
    cw, ch = 80, 84
    sheet = Image.new("RGBA", (cols * cw, rows * ch), (24, 28, 40, 255))
    dr = ImageDraw.Draw(sheet)
    for i, name in enumerate(names):
        c, r = i % cols, i // cols
        ox, oy = c * cw, r * ch
        dr.rectangle([ox + 2, oy + 2, ox + cw - 3, oy + ch - 3], outline=(48, 56, 78, 255))
        im = Image.open(OUT_DIR / f"{name}_battle.png").convert("RGBA")
        # Paste bottom-aligned on ground line oy + ch - 16
        px = ox + (cw - im.width) // 2
        py = oy + ch - 15 - im.height
        sheet.paste(im, (px, py), im)
        dr.line([ox + 10, oy + ch - 15, ox + cw - 10, oy + ch - 15], fill=(64, 72, 96, 255))
        dr.text((ox + 5, oy + ch - 13), f"{i:02d} {name[:10]}", fill=(235, 238, 250, 255))
    out_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_path)


if __name__ == "__main__":
    names = build_all()
    print(f"Built {len(names)} unified monster sprite pairs in {OUT_DIR}")
    make_contact_sheet(names, Path("/tmp/eval_art/all_40_monsters.png"))
    print("Wrote /tmp/eval_art/all_40_monsters.png")
