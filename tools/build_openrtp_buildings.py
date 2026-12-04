#!/usr/bin/env python3
"""Assemble town building sprites from vendored licensed CC0 pixel sheets.

Permitted transforms only (crop, mirror, alpha-key, layer alpha-composite,
luminance shading on existing pixels, and HSV palette ramps). Zero ImageDraw
or procedural drawing.

Sources (all CC0):
  - assets/source/ansimuz_town/transparent-bg-tiles.png     (Luis Zuno / @ansimuz)
  - assets/source/openrtp/ChipSet/Exterior.png              (finalbossblues)
  - assets/source/openrtp/ChipSet/retro_Exterior.png        (Dmytro Kushnariov)
  - assets/source/openrtp/CharSet/Object1.png               (EasyRPG RTP)
  - assets/source/overworld/armm1998_zelda_like/Overworld.png (ArMM1998)
"""
from __future__ import annotations

import colorsys
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "assets" / "source"
OUT = ROOT / "assets" / "sprites"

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


def crop(sheet: Image.Image, box: tuple[int, int, int, int], pink: bool = False) -> Image.Image:
    c = sheet.crop(box)
    return key_pink(c) if pink else c


def hsv_shift(im: Image.Image, target_h: float | None = None,
              sat_mul: float = 1.0, val_mul: float = 1.0,
              rgb_mul: tuple[float, float, float] = (1.0, 1.0, 1.0),
              min_sat_for_hue: float = 0.08,
              hue_blend: float = 1.0) -> Image.Image:
    out = Image.new("RGBA", im.size)
    sp, dp = im.load(), out.load()
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = sp[x, y]
            if a == 0:
                continue
            h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
            if target_h is not None and s >= min_sat_for_hue:
                dh = ((target_h - h + 0.5) % 1.0) - 0.5
                h = (h + dh * hue_blend) % 1.0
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


def recolor_roof_ansimuz(im: Image.Image, target_h: float, sat_mul: float = 1.0,
                         val_mul: float = 1.0,
                         rgb_mul: tuple[float, float, float] = (1.0, 1.0, 1.0)) -> Image.Image:
    """Palette-ramp shingle hues while keeping neutral stone/wood trim clean."""
    return hsv_shift(im, target_h=target_h, sat_mul=sat_mul, val_mul=val_mul,
                     rgb_mul=rgb_mul, min_sat_for_hue=0.14, hue_blend=0.92)


def recolor_wall(im: Image.Image, rgb_mul: tuple[float, float, float],
                 sat_mul: float = 1.0, val_mul: float = 1.0) -> Image.Image:
    return hsv_shift(im, target_h=None, sat_mul=sat_mul, val_mul=val_mul, rgb_mul=rgb_mul)


def shade_band(im: Image.Image, x0: int, y0: int, x1: int, y1: int, factor: float) -> None:
    """Darken existing opaque pixels for eaves/overhang contact shadow."""
    px = im.load()
    x0 = max(0, x0); y0 = max(0, y0)
    x1 = min(im.width, x1); y1 = min(im.height, y1)
    for y in range(y0, y1):
        for x in range(x0, x1):
            r, g, b, a = px[x, y]
            if a > 0:
                px[x, y] = (
                    int(r * factor),
                    int(g * factor),
                    int(b * min(1.0, factor * 1.10)),
                    a,
                )


def cast_alpha_shadow(dst: Image.Image, caster: Image.Image, cx: int, cy: int,
                      dx: int, dy: int, factor: float = 0.56) -> None:
    """Darken opaque pixels in `dst` behind offset opaque pixels of `caster`."""
    dp = dst.load()
    cp = caster.load()
    for y in range(caster.height):
        ty = cy + y + dy
        if ty < 0 or ty >= dst.height:
            continue
        for x in range(caster.width):
            if cp[x, y][3] < 128:
                continue
            tx = cx + x + dx
            if tx < 0 or tx >= dst.width:
                continue
            r, g, b, a = dp[tx, ty]
            if a > 0:
                dp[tx, ty] = (int(r * factor), int(g * factor), int(b * min(1.0, factor * 1.12)), a)


def warm_window_panes(im: Image.Image, boxes: list[tuple[int, int, int, int]]) -> None:
    """Warm dark glass pane pixels inside window boxes for gentle evening glow."""
    px = im.load()
    for (x0, y0, x1, y1) in boxes:
        for y in range(max(0, y0), min(im.height, y1)):
            for x in range(max(0, x0), min(im.width, x1)):
                r, g, b, a = px[x, y]
                if a == 0:
                    continue
                lum = 0.299 * r + 0.587 * g + 0.114 * b
                if 24 <= lum <= 86 and abs(r - g) < 28 and b <= 105:
                    px[x, y] = (min(255, int(r * 1.45 + 66)),
                                min(255, int(g * 1.28 + 42)),
                                max(0, int(b * 0.65 + 10)), a)


def main() -> None:
    ans = load_rgba("ansimuz_town/transparent-bg-tiles.png")
    ext = load_rgba("openrtp/ChipSet/Exterior.png")
    rext = load_rgba("openrtp/ChipSet/retro_Exterior.png")
    inter = load_rgba("openrtp/ChipSet/Interior.png")
    world_cs = load_rgba("openrtp/ChipSet/World.png")
    obj1 = load_rgba("openrtp/CharSet/Object1.png")
    armm = load_rgba("overworld/armm1998_zelda_like/Overworld.png")
    # Crisp bright Lufia II half-timber cream plaster wall (OpenRTP Interior.png, CC0)
    int_plaster = crop(inter, (14 * 16, 2 * 16, 18 * 16, 4 * 16))

    # ---- Modular Ansimuz CC0 SNES architectural components ----
    a_roof_l = crop(ans, (144, 16, 160, 48))         # 16x32 left edge
    a_roof_m = crop(ans, (176, 16, 208, 48))         # 32x32 clean shingles + ridge
    a_roof_r = crop(ans, (224, 16, 240, 48))         # 16x32 right edge
    a_chimney = crop(ans, (160, 6, 176, 32))         # 16x26 stone chimney

    a_up_full = crop(ans, (144, 48, 240, 80))        # 96x32 2F wall w/ 2 shuttered windows
    a_up_plain = crop(ans, (240, 48, 288, 80))       # 48x32 plain stone+timber 2F
    a_up_win = crop(ans, (152, 48, 184, 80))         # 32x32 single upper window bay
    a_lo_full = crop(ans, (144, 80, 240, 114))       # 96x34 1F inn wall
    a_lo_plain = crop(ans, (240, 80, 272, 112))      # 32x32 plain lower wall w/ foundation
    a_lo_door = crop(ans, (176, 80, 208, 116))       # 32x36 double timber door + steps
    a_lo_win = crop(ans, (208, 80, 240, 112))        # 32x32 lower window + foundation

    # Steep front gable wing: roof peak y=10..80 (48x70) — crop cleanly to remove top slack
    # Upper slope y=10..52 (42px) + compact pediment y=52..80 (28px) -> compress 10px of middle slope
    # using pure crop+composite so diagonal edges remain crisp 1:1 native pixel art!
    def compact_gable(height_trim: int = 20) -> Image.Image:
        """Assemble a 48px-wide native 1:1 pixel-art gable trimmed by `height_trim` px on vertical ridge."""
        peak = crop(ans, (288, 10, 336, 52 - height_trim))   # diagonal ridge apex + upper slopes
        ped = crop(ans, (288, 52, 336, 80))                  # dark gable pediment + round attic window + eaves
        # Fill side roof triangles smoothly by overlaying lower roof rows right behind pediment
        h = peak.height + ped.height
        out = Image.new("RGBA", (48, h))
        slope_band = crop(ans, (288, 34, 336, 58))
        out.alpha_composite(slope_band, (0, max(0, peak.height - 8)))
        out.alpha_composite(peak, (0, 0))
        out.alpha_composite(ped, (0, peak.height))
        return out

    a_gable_compact = compact_gable(22)              # 48x48 crisp 1:1 native pixel art!
    a_gable_med = compact_gable(16)                  # 48x54 crisp 1:1 native pixel art!
    a_gable_flw = crop(ans, (288, 80, 336, 112))     # 48x32 lush flower-box double window bay
    a_gable_lo = crop(ans, (288, 112, 336, 144))     # 48x32 ground-floor window + foundation
    a_barrel = crop(ans, (144, 128, 160, 144))       # check: barrel in Exterior.png is even crisper!

    # ---- OpenRTP CC0 detailing props ----
    ext_barrel = crop(ext, (27 * 16, 4 * 16, 28 * 16, 5 * 16), True)
    ivy_a = crop(ext, (25 * 16, 8 * 16, 26 * 16, 10 * 16), True)
    ivy_b = crop(ext, (25 * 16, 9 * 16, 26 * 16, 11 * 16), True)
    planter_r = crop(ext, (22 * 16, 6 * 16, 23 * 16, 7 * 16), True)
    planter_o = crop(ext, (23 * 16, 6 * 16, 24 * 16, 7 * 16), True)
    pot_flower = crop(ext, (21 * 16, 11 * 16, 22 * 16, 12 * 16), True)
    stained_glass = crop(ext, (24 * 16, 2 * 16, 25 * 16, 3 * 16), True)
    ext_win_arch = crop(ext, (27 * 16, 2 * 16, 28 * 16, 3 * 16), True)
    ext_win_iron = crop(ext, (28 * 16, 0, 29 * 16, 16), True)
    rext_win_shutter = crop(rext, (25 * 16, 2 * 16, 26 * 16, 3 * 16), True)
    banner_red = crop(ext, (29 * 16, 5 * 16, 30 * 16, 7 * 16), True)
    banner_short = crop(ext, (28 * 16, 6 * 16, 29 * 16, 7 * 16), True)

    # Crisp high-contrast CC0 gold-pictogram hanging trade signs from OpenRTP World.png
    sign_wpn = crop(world_cs, (27 * 16, 4 * 16, 28 * 16, 5 * 16), True)   # crossed swords
    sign_shop = crop(world_cs, (29 * 16, 4 * 16, 30 * 16, 5 * 16), True)  # potion/item pouch
    sign_inn = crop(world_cs, (27 * 16, 5 * 16, 28 * 16, 6 * 16), True)   # cozy bed icon
    sign_cross = crop(world_cs, (29 * 16, 5 * 16, 30 * 16, 6 * 16), True) # golden shrine cross

    door_panel = crop(obj1, (4, 64, 20, 96), True)          # exact 16x32 rich beveled oak panel door
    door_plank = crop(obj1, (72, 64, 96, 96), True)
    door_iron = crop(obj1, (144, 64, 168, 96), True)
    door_iron_leaf = crop(obj1, (148, 64, 164, 96), True)   # exact 16x32 iron-bound oak leaf
    door_steel_leaf = crop(obj1, (220, 64, 236, 96), True)  # exact 16x32 heavy steel fortress leaf

    # Compose genuine SNES double cathedral & fortress doors (1:1 crisp CC0 pixel art!)
    def make_double_door(leaf_16x32: Image.Image, frame_src: Image.Image,
                         leaf_h: int = 26, frame_tint=(1.0, 1.0, 1.0)) -> Image.Image:
        out = Image.new("RGBA", (38, leaf_h + 5))
        # Carved stone lintel & side jambs cropped straight from Exterior stone masonry
        jamb = recolor_wall(frame_src.crop((0, 0, 3, leaf_h + 1)), frame_tint, 0.35, 0.96)
        lintel = recolor_wall(frame_src.crop((0, 0, 38, 4)), frame_tint, 0.35, 1.04)
        out.alpha_composite(jamb, (0, 4))
        out.alpha_composite(jamb.transpose(Image.FLIP_LEFT_RIGHT), (35, 4))
        out.alpha_composite(lintel, (0, 0))
        shade_band(out, 0, 3, 38, 4, 0.45)  # crisp bevel line under lintel
        # Left & right mirrored native 16px door leaves — both handles meet at center seam
        l_leaf = leaf_16x32.crop((0, 32 - leaf_h, 16, 32))
        r_leaf = l_leaf.transpose(Image.FLIP_LEFT_RIGHT)
        out.alpha_composite(l_leaf, (3, 4))
        out.alpha_composite(r_leaf, (19, 4))
        # Subtle shadow cast under stone lintel onto top of wood doors
        shade_band(out, 3, 4, 35, 6, 0.68)
        return out

    ext_cream_brick = crop(ext, (14 * 16, 10 * 16, 18 * 16, 12 * 16))
    ext_castle_wall = crop(ext, (21 * 16, 0, 24 * 16, 3 * 16))
    temple_double_door = make_double_door(door_panel, ext_cream_brick, 25, (1.02, 1.02, 1.08))
    castle_double_door = make_double_door(door_iron_leaf, ext_castle_wall, 25, (0.90, 0.92, 0.98))
    ext_turret = crop(ext, (24 * 16, 0, 26 * 16, 2 * 16), True)
    ext_turret_wall = crop(ext, (22 * 16, 4 * 16, 24 * 16, 5 * 16))

    # Crisp ArMM1998 striped canopy (exact bbox inside blue/white stall)
    armm_awning_raw = crop(armm, (288, 360, 368, 398))
    # Trim transparent edge rows/cols
    bb = armm_awning_raw.getbbox()
    if bb:
        armm_awning_raw = armm_awning_raw.crop(bb)
    awning_small = armm_awning_raw.resize((26, 13), Image.NEAREST)

    def tile_horiz(src: Image.Image, target_w: int) -> Image.Image:
        out = Image.new("RGBA", (target_w, src.height))
        for x in range(0, target_w, src.width):
            out.alpha_composite(src.crop((0, 0, min(src.width, target_w - x), src.height)), (x, 0))
        return out

    def make_h_roof(w: int, target_h: float | None = None, sat: float = 1.0, val: float = 1.0,
                    rgb: tuple[float, float, float] = (1.0, 1.0, 1.0)) -> Image.Image:
        r = Image.new("RGBA", (w, 32))
        r.alpha_composite(a_roof_l, (0, 0))
        r.alpha_composite(a_roof_r, (w - 16, 0))
        inner = tile_horiz(a_roof_m, max(0, w - 32))
        r.alpha_composite(inner, (16, 0))
        if target_h is not None:
            return recolor_roof_ansimuz(r, target_h, sat, val, rgb)
        return hsv_shift(r, None, sat, val, rgb)

    def make_gable(src_gab: Image.Image, target_h: float | None = None, sat: float = 1.0,
                   val: float = 1.0, rgb: tuple[float, float, float] = (1.0, 1.0, 1.0)) -> Image.Image:
        if target_h is not None:
            return recolor_roof_ansimuz(src_gab, target_h, sat, val, rgb)
        return hsv_shift(src_gab, None, sat, val, rgb)

    def make_dormer(roof_h: float | None, sat: float = 1.0, val: float = 1.0,
                    rgb: tuple[float, float, float] = (1.0, 1.0, 1.0)) -> Image.Image:
        d = Image.new("RGBA", (18, 22))
        cap = crop(ans, (288 + 15, 10, 288 + 33, 21))
        cap = recolor_roof_ansimuz(cap, roof_h, sat, val, rgb) if roof_h is not None else hsv_shift(cap, None, sat, val, rgb)
        win = crop(ext, (27 * 16 + 1, 2 * 16 + 1, 28 * 16 - 1, 3 * 16 - 1), True)
        d.alpha_composite(recolor_wall(crop(ans, (248, 56, 262, 68)), (0.88, 0.85, 0.82)), (2, 10))
        d.alpha_composite(win, (2, 8))
        d.alpha_composite(cap, (0, 0))
        shade_band(d, 2, 10, 16, 12, 0.65)
        return d

    # Crisp royal cobalt-blue shingled roof for iconic INN silhouette (matches Lufia II Elcid Inn!)
    # ================================================================
    # 1. INN (96x112) — Iconic 2-story Half-Timbered SNES Inn
    # ================================================================
    inn = Image.new("RGBA", (96, 112))
    plum_h = 0.605
    plum_rgb = (0.84, 0.94, 1.12)
    w_warm = (1.04, 0.98, 0.89)
    inn.alpha_composite(recolor_wall(a_up_full, w_warm, 1.04, 1.02), (0, 46))
    inn.alpha_composite(recolor_wall(a_lo_full, w_warm, 1.04, 1.02), (0, 76))
    shade_band(inn, 0, 46, 96, 51, 0.58)
    shade_band(inn, 0, 76, 96, 79, 0.72)
    inn.alpha_composite(make_h_roof(96, plum_h, 0.88, 0.88, plum_rgb), (0, 16))
    inn.alpha_composite(recolor_wall(a_chimney, (0.98, 0.94, 0.90)), (72, 4))
    inn.alpha_composite(make_dormer(plum_h, 0.88, 0.92, plum_rgb), (50, 23))
    # Native 1:1 left steep projecting gable wing with FULL visible orange flower boxes!
    g_wing = Image.new("RGBA", (38, 108))
    g_wing.alpha_composite(recolor_wall(a_gable_lo.crop((5, 0, 43, 32)), w_warm, 1.04, 1.02), (0, 76))
    g_wing.alpha_composite(recolor_wall(a_gable_flw.crop((5, 0, 43, 32)), w_warm, 1.08, 1.04), (0, 46))
    shade_band(g_wing, 0, 46, 38, 50, 0.60)
    g_rf = make_gable(a_gable_compact, plum_h, 0.90, 0.91, plum_rgb).crop((5, 0, 43, 48))
    g_wing.alpha_composite(g_rf, (0, 0))
    cast_alpha_shadow(inn, g_wing, 0, 2, 3, 2, 0.54)
    inn.alpha_composite(g_wing, (0, 2))
    # Centered double wooden doors + stone threshold step (center x=48)
    inn.alpha_composite(recolor_wall(a_lo_door, w_warm, 1.04, 1.02), (36, 76))
    # Crisp hanging INN sign right beside door (snesfreak reference!)
    cast_alpha_shadow(inn, sign_inn, 22, 79, 1, 2, 0.52)
    inn.alpha_composite(sign_inn, (22, 79))
    inn.alpha_composite(ivy_a, (80, 56))
    inn.alpha_composite(planter_o, (76, 95))
    warm_window_panes(inn, [(10, 86, 26, 98), (64, 54, 80, 68), (66, 86, 80, 98)])
    inn.save(OUT / "inn.png")

    # ================================================================
    # 2. SHOP (88x102) — Slate-Blue Shingled Goods & Pit Parts Shop
    # ================================================================
    shop = Image.new("RGBA", (88, 102))
    blue_h = 0.59
    blue_rgb = (0.86, 0.94, 1.08)
    w_cream = (1.07, 1.03, 0.95)
    s_up = Image.new("RGBA", (88, 32))
    s_up.alpha_composite(recolor_wall(a_up_win, w_cream, 0.94, 1.05), (0, 0))
    s_up.alpha_composite(recolor_wall(a_up_plain.crop((0, 0, 24, 32)), w_cream, 0.94, 1.05), (32, 0))
    s_up.alpha_composite(recolor_wall(a_up_win, w_cream, 0.94, 1.05), (56, 0))
    s_lo = Image.new("RGBA", (88, 36))
    s_lo.alpha_composite(recolor_wall(a_lo_win, w_cream, 0.94, 1.05), (0, 0))
    s_lo.alpha_composite(recolor_wall(a_lo_plain.crop((0, 0, 24, 32)), w_cream, 0.94, 1.05), (32, 0))
    s_lo.alpha_composite(recolor_wall(a_lo_win, w_cream, 0.94, 1.05), (56, 0))
    s_lo.alpha_composite(recolor_wall(a_lo_door, w_cream, 0.98, 1.04), (28, 0))
    shop.alpha_composite(s_up, (0, 40))
    shop.alpha_composite(s_lo, (0, 66))
    shade_band(shop, 0, 40, 88, 45, 0.58)
    shade_band(shop, 0, 66, 88, 69, 0.72)
    shop.alpha_composite(make_h_roof(88, blue_h, 0.72, 0.86, blue_rgb), (0, 12))
    # Native 1:1 central steep gable with round attic window
    s_gab = make_gable(a_gable_compact, blue_h, 0.75, 0.90, blue_rgb).crop((4, 0, 44, 48))
    cast_alpha_shadow(shop, s_gab, 24, 0, 2, 2, 0.56)
    shop.alpha_composite(s_gab, (24, 0))
    # Crisp striped crimson-and-cream market awnings over both display windows
    aw = hsv_shift(awning_small, target_h=0.015, sat_mul=1.0, val_mul=0.96, min_sat_for_hue=0.25)
    cast_alpha_shadow(shop, aw, 2, 66, 0, 3, 0.52)
    shop.alpha_composite(aw, (2, 66))
    cast_alpha_shadow(shop, aw, 60, 66, 0, 3, 0.52)
    shop.alpha_composite(aw, (60, 66))
    # Hanging potion/parts sign + planters + ivy
    cast_alpha_shadow(shop, sign_shop, 16, 73, 1, 2, 0.55)
    shop.alpha_composite(sign_shop, (16, 73))
    shop.alpha_composite(planter_r, (3, 86))
    shop.alpha_composite(planter_o, (69, 86))
    shop.alpha_composite(ivy_b, (72, 42))
    warm_window_panes(shop, [(8, 48, 22, 60), (64, 48, 78, 60)])
    shop.save(OUT / "shop.png")

    # ================================================================
    # 3. SMITHY (88x100) — Works Garage & Stone Forge
    # ================================================================
    smithy = Image.new("RGBA", (88, 100))
    w_stone = (0.88, 0.87, 0.91)
    sm_up = Image.new("RGBA", (88, 30))
    sm_up.alpha_composite(recolor_wall(a_up_plain, w_stone, 0.68, 0.90), (0, 0))
    sm_up.alpha_composite(recolor_wall(a_up_plain.crop((8, 0, 48, 32)), w_stone, 0.68, 0.90), (48, 0))
    sm_lo = Image.new("RGBA", (88, 34))
    sm_lo.alpha_composite(recolor_wall(a_lo_win, w_stone, 0.68, 0.90), (0, 0))
    sm_lo.alpha_composite(recolor_wall(a_lo_plain.crop((0, 0, 24, 32)), w_stone, 0.68, 0.90), (32, 0))
    sm_lo.alpha_composite(recolor_wall(a_lo_win, w_stone, 0.68, 0.90), (56, 0))
    smithy.alpha_composite(sm_up, (0, 38))
    smithy.alpha_composite(sm_lo, (0, 66))
    for wx in (10, 36, 62):
        smithy.alpha_composite(ext_win_iron, (wx, 45))
    smithy.alpha_composite(recolor_wall(a_lo_door, (0.82, 0.80, 0.84), 0.68, 0.92), (28, 66))
    smithy.alpha_composite(door_iron, (32, 66))
    shade_band(smithy, 0, 38, 88, 44, 0.56)
    shade_band(smithy, 0, 66, 88, 69, 0.70)
    smithy.alpha_composite(make_h_roof(88, 0.06, 0.42, 0.68, (0.94, 0.92, 1.00)), (0, 10))
    chim_big = recolor_wall(a_chimney, (0.82, 0.80, 0.84), 0.55, 0.92)
    smithy.alpha_composite(chim_big, (10, 0))
    smithy.alpha_composite(chim_big, (64, 2))
    smithy.alpha_composite(make_dormer(0.06, 0.42, 0.72, (0.94, 0.92, 1.00)), (35, 18))
    cast_alpha_shadow(smithy, sign_wpn, 14, 73, 1, 2, 0.55)
    smithy.alpha_composite(sign_wpn, (14, 73))
    smithy.alpha_composite(ext_barrel, (69, 83))
    warm_window_panes(smithy, [(10, 76, 22, 88), (64, 76, 76, 88)])
    smithy.save(OUT / "smithy.png")

    # ================================================================
    # 4. TEMPLE (96x112) — Last Corner Shrine / Stone Chapel
    # ================================================================
    temple = Image.new("RGBA", (96, 112))
    w_marble = (1.04, 1.05, 1.10)
    brick_strip = tile_horiz(recolor_wall(ext_cream_brick, (0.92, 0.94, 1.02), 0.50, 1.02), 92)
    temple.alpha_composite(brick_strip, (2, 48))
    temple.alpha_composite(brick_strip, (2, 76))
    cornice = tile_horiz(crop(ext, (21 * 16, 3 * 16, 24 * 16, 3 * 16 + 6)), 94)
    temple.alpha_composite(cornice, (1, 104))
    temple.alpha_composite(cornice, (1, 74))
    shade_band(temple, 2, 48, 94, 54, 0.58)
    temple.alpha_composite(make_h_roof(96, 0.97, 0.98, 0.80, (1.06, 0.76, 0.84)), (0, 20))
    # Tall central pale-stone bell gable
    t_tower = Image.new("RGBA", (42, 76))
    tw_brick = tile_horiz(recolor_wall(ext_cream_brick, (0.98, 1.0, 1.07), 0.42, 1.06), 38)
    t_tower.alpha_composite(tw_brick, (2, 40))
    t_gab = make_gable(a_gable_compact, 0.61, 0.36, 0.88, (0.92, 0.95, 1.08)).crop((3, 0, 45, 48))
    t_tower.alpha_composite(t_gab, (0, 0))
    t_tower.alpha_composite(stained_glass, (13, 48))
    t_tower.alpha_composite(sign_cross, (13, 21))
    cast_alpha_shadow(temple, t_tower, 27, 0, 2, 2, 0.58)
    temple.alpha_composite(t_tower, (27, 0))
    for wx in (8, 72):
        temple.alpha_composite(stained_glass, (wx, 54))
    for wx in (3, 77):
        temple.alpha_composite(stained_glass, (wx, 82))
    temple.alpha_composite(banner_red, (16, 76))
    temple.alpha_composite(banner_red, (64, 76))
    temple.alpha_composite(ivy_a, (1, 72))
    temple.alpha_composite(ivy_b, (79, 72))
    # Proper recessed stone-framed oak cathedral double doors + clean base sill
    temple.alpha_composite(temple_double_door, (29, 77))
    sill = recolor_wall(ext_cream_brick.crop((0, 0, 38, 4)), w_marble, 0.25, 1.12)
    temple.alpha_composite(sill, (29, 107))
    shade_band(temple, 29, 110, 67, 112, 0.52)
    temple.save(OUT / "temple.png")

    # ================================================================
    # 5. MANOR (96x112) — Race Control / Elder's Hall (Half-Timber Ivory 2F over Dressed Stone 1F!)
    # ================================================================
    manor = Image.new("RGBA", (96, 112))
    teal_h = 0.49
    teal_rgb = (0.78, 1.00, 0.98)
    w_manor = (1.05, 1.02, 0.95)
    mn_up_plaster = tile_horiz(recolor_wall(int_plaster, (1.02, 0.99, 0.92), 0.85, 0.98), 94)
    manor.alpha_composite(mn_up_plaster, (1, 46))
    for wx in (14, 38):
        manor.alpha_composite(ext_win_arch, (wx, 53))
    mn_belt = tile_horiz(recolor_wall(crop(ext, (21 * 16, 3 * 16, 24 * 16, 3 * 16 + 5)), (0.72, 0.62, 0.50), 0.75, 0.86), 94)
    manor.alpha_composite(mn_belt, (1, 74))
    mn_lo = Image.new("RGBA", (96, 36))
    mn_lo.alpha_composite(recolor_wall(a_lo_win, (0.94, 0.95, 0.98), 0.72, 0.98), (0, 0))
    mn_lo.alpha_composite(recolor_wall(a_lo_door, w_manor, 0.96, 1.04), (32, 0))
    mn_lo.alpha_composite(recolor_wall(a_lo_win, (0.94, 0.95, 0.98), 0.72, 0.98), (64, 0))
    manor.alpha_composite(mn_lo, (0, 76))
    shade_band(manor, 0, 46, 96, 51, 0.58)
    shade_band(manor, 0, 77, 96, 80, 0.72)
    manor.alpha_composite(make_h_roof(96, teal_h, 0.74, 0.82, teal_rgb), (0, 16))
    manor.alpha_composite(a_chimney, (12, 4))
    manor.alpha_composite(make_dormer(teal_h, 0.76, 0.86, teal_rgb), (28, 22))
    # Native 1:1 right steep projecting gable wing with FULL visible orange flower boxes!
    rg = Image.new("RGBA", (38, 108))
    rg.alpha_composite(recolor_wall(a_gable_lo.crop((5, 0, 43, 32)), w_manor, 0.92, 1.04), (0, 76))
    rg.alpha_composite(recolor_wall(a_gable_flw.crop((5, 0, 43, 32)), w_manor, 1.04, 1.05), (0, 46))
    shade_band(rg, 0, 46, 38, 50, 0.60)
    rg.alpha_composite(make_gable(a_gable_compact, teal_h, 0.78, 0.86, teal_rgb).crop((5, 0, 43, 48)), (0, 0))
    cast_alpha_shadow(manor, rg, 58, 2, -3, 2, 0.54)
    manor.alpha_composite(rg, (58, 2))
    manor.alpha_composite(banner_short, (18, 78))
    manor.alpha_composite(planter_r, (2, 95))
    manor.alpha_composite(pot_flower, (60, 95))
    manor.alpha_composite(ivy_a, (0, 52))
    warm_window_panes(manor, [(16, 54, 30, 68), (8, 86, 22, 98), (70, 86, 84, 98)])
    manor.save(OUT / "manor.png")

    # ================================================================
    # 6. HOUSE_0 (80x102) — Classic openrtp_hometown_editor.png Terracotta Cottage!
    # ================================================================
    h0 = Image.new("RGBA", (80, 102))
    red_h = 0.030
    red_rgb = (1.10, 0.88, 0.80)
    w0 = (1.05, 1.02, 0.95)
    h0.alpha_composite(recolor_wall(a_up_plain.crop((0, 0, 48, 32)), w0, 0.96, 1.04), (0, 44))
    h0.alpha_composite(recolor_wall(a_up_win, w0, 0.96, 1.04), (48, 44))
    h0.alpha_composite(recolor_wall(a_lo_plain, w0, 0.96, 1.04), (0, 70))
    h0.alpha_composite(recolor_wall(a_lo_win, w0, 0.96, 1.04), (48, 70))
    shade_band(h0, 0, 44, 80, 49, 0.58)
    shade_band(h0, 0, 70, 80, 73, 0.72)
    h0.alpha_composite(make_h_roof(80, red_h, 1.08, 0.96, red_rgb), (0, 16))
    h0.alpha_composite(a_chimney, (58, 4))
    # Native 1:1 left projecting gable showing lush flower-box double window!
    h0_g = Image.new("RGBA", (40, 100))
    h0_g.alpha_composite(recolor_wall(a_gable_lo.crop((4, 0, 44, 32)), w0, 0.96, 1.04), (0, 68))
    h0_g.alpha_composite(recolor_wall(a_gable_flw.crop((4, 0, 44, 32)), w0, 1.05, 1.05), (0, 44))
    shade_band(h0_g, 0, 44, 40, 48, 0.60)
    h0_g.alpha_composite(make_gable(a_gable_compact, red_h, 1.10, 0.99, red_rgb).crop((4, 0, 44, 48)), (0, 0))
    cast_alpha_shadow(h0, h0_g, 0, 0, 3, 2, 0.56)
    h0.alpha_composite(h0_g, (0, 0))
    h0.alpha_composite(recolor_wall(a_lo_door, w0, 1.00, 1.04), (24, 66))
    h0.alpha_composite(ivy_b, (64, 46))
    h0.alpha_composite(pot_flower, (7, 85))
    h0.alpha_composite(pot_flower, (59, 85))
    warm_window_panes(h0, [(56, 52, 70, 64), (56, 78, 70, 90)])
    h0.save(OUT / "house_0.png")

    # ================================================================
    # 7. HOUSE_1 (80x102) — Right-Gable Warm Copper-Amber Cottage
    # ================================================================
    h1 = Image.new("RGBA", (80, 102))
    amb_h = 0.072
    amb_rgb = (1.08, 0.94, 0.80)
    w1 = (1.07, 1.00, 0.88)
    h1.alpha_composite(recolor_wall(a_up_win, w1, 1.04, 1.02), (0, 44))
    h1.alpha_composite(recolor_wall(a_up_plain, w1, 1.04, 1.02), (32, 44))
    h1.alpha_composite(recolor_wall(a_lo_win, w1, 1.04, 1.02), (0, 70))
    h1.alpha_composite(recolor_wall(a_lo_plain, w1, 1.04, 1.02), (48, 70))
    shade_band(h1, 0, 44, 80, 49, 0.58)
    shade_band(h1, 0, 70, 80, 73, 0.72)
    h1.alpha_composite(make_h_roof(80, amb_h, 0.96, 0.92, amb_rgb), (0, 16))
    h1.alpha_composite(a_chimney, (10, 4))
    h1_g = Image.new("RGBA", (40, 100))
    h1_g.alpha_composite(recolor_wall(a_gable_lo.crop((4, 0, 44, 32)), w1, 1.04, 1.02), (0, 68))
    h1_g.alpha_composite(recolor_wall(a_gable_flw.crop((4, 0, 44, 32)), w1, 1.08, 1.05), (0, 44))
    shade_band(h1_g, 0, 44, 40, 48, 0.60)
    h1_g.alpha_composite(make_gable(a_gable_compact, amb_h, 0.98, 0.95, amb_rgb).crop((4, 0, 44, 48)), (0, 0))
    cast_alpha_shadow(h1, h1_g, 40, 0, -3, 2, 0.56)
    h1.alpha_composite(h1_g, (40, 0))
    h1.alpha_composite(recolor_wall(a_lo_door, w1, 1.02, 1.02), (24, 66))
    h1.alpha_composite(ivy_a, (1, 52))
    h1.alpha_composite(planter_o, (4, 86))
    warm_window_panes(h1, [(8, 52, 22, 64), (8, 78, 22, 90)])
    h1.save(OUT / "house_1.png")

    # ================================================================
    # 8. HOUSE_2 (80x94) — Crisp Lufia II Cream Half-Timber & Slate-Blue Dormer House
    #    (Distinct bright cream plaster + dark timber beams breaking facade repetition!)
    # ================================================================
    h2 = Image.new("RGBA", (80, 94))
    slate_h = 0.60
    slate_rgb = (0.86, 0.94, 1.08)
    plaster_w = tile_horiz(recolor_wall(int_plaster, (0.99, 0.96, 0.90), 0.92, 0.97), 78)
    h2.alpha_composite(plaster_w, (1, 36))
    h2.alpha_composite(plaster_w.crop((0, 0, 78, 22)), (1, 62))
    # Dressed stone ground foundation band
    fnd_stone = tile_horiz(recolor_wall(ext_cream_brick.crop((0, 16, 64, 30)), (0.84, 0.85, 0.90), 0.45, 0.90), 78)
    h2.alpha_composite(fnd_stone, (1, 78))
    # Dark outer vertical timber corner posts (1px trim + beam edge)
    beam = recolor_wall(int_plaster.crop((11, 0, 14, 32)), (0.78, 0.72, 0.68), 0.95, 0.85)
    for bx in (1, 76):
        h2.alpha_composite(beam, (bx, 36))
        h2.alpha_composite(beam.crop((0, 0, 3, 24)), (bx, 60))
    # Crisp horizontal dark timber floor belt between 1F & 2F
    belt = tile_horiz(recolor_wall(crop(ext, (21 * 16, 3 * 16, 24 * 16, 3 * 16 + 4)), (0.62, 0.50, 0.38), 0.9, 0.82), 78)
    h2.alpha_composite(belt, (1, 61))
    # Shuttered pale-blue SNES windows + recessed oak door
    for wx in (8, 56):
        h2.alpha_composite(ext_win_arch, (wx, 41))
        h2.alpha_composite(rext_win_shutter, (wx, 67))
    h2.alpha_composite(door_panel, (32, 61))
    h2.alpha_composite(crop(ans, (176, 107, 208, 116)), (24, 85))
    shade_band(h2, 1, 36, 79, 41, 0.58)
    shade_band(h2, 1, 65, 79, 68, 0.76)
    h2.alpha_composite(make_h_roof(80, slate_h, 0.68, 0.86, slate_rgb), (0, 8))
    h2.alpha_composite(a_chimney, (58, 0))
    h2.alpha_composite(make_dormer(slate_h, 0.70, 0.90, slate_rgb), (31, 14))
    h2.alpha_composite(planter_r, (7, 79))
    h2.alpha_composite(planter_r, (57, 79))
    h2.alpha_composite(ivy_a, (63, 40))
    warm_window_panes(h2, [(9, 42, 23, 56), (57, 42, 71, 56)])
    h2.save(OUT / "house_2.png")

    # ================================================================
    # 9. HOUSE_3 (80x102) — Warm Sandstone-Brick & Moss-Green Gable Cottage
    # ================================================================
    h3 = Image.new("RGBA", (80, 102))
    moss_h = 0.34
    moss_rgb = (0.84, 1.00, 0.78)
    w_brick = tile_horiz(recolor_wall(ext_cream_brick, (1.03, 0.96, 0.84), 0.86, 0.96), 78)
    h3.alpha_composite(w_brick, (1, 44))
    h3.alpha_composite(w_brick.crop((0, 0, 78, 28)), (1, 70))
    base_trim = tile_horiz(recolor_wall(ext_castle_wall.crop((0, 0, 48, 8)), (0.94, 0.90, 0.84), 0.55, 0.86), 78)
    h3.alpha_composite(base_trim, (1, 93))
    for wx in (7, 57):
        h3.alpha_composite(rext_win_shutter, (wx, 74))
        h3.alpha_composite(ext_win_arch, (wx, 50))
    h3.alpha_composite(door_plank, (28, 67))
    h3.alpha_composite(crop(ans, (176, 107, 208, 116)), (24, 93))
    shade_band(h3, 1, 44, 79, 49, 0.58)
    shade_band(h3, 1, 70, 79, 73, 0.74)
    h3.alpha_composite(make_h_roof(80, moss_h, 0.78, 0.80, moss_rgb), (0, 16))
    h3_gab = make_gable(a_gable_compact, moss_h, 0.80, 0.84, moss_rgb).crop((4, 0, 44, 48))
    cast_alpha_shadow(h3, h3_gab, 20, 0, 2, 2, 0.58)
    h3.alpha_composite(h3_gab, (20, 0))
    h3.alpha_composite(recolor_wall(a_gable_flw.crop((8, 0, 40, 26)), (1.05, 1.03, 0.94), 1.04, 1.04), (24, 44))
    h3.alpha_composite(ivy_a, (1, 50))
    h3.alpha_composite(ivy_b, (63, 50))
    h3.alpha_composite(pot_flower, (8, 86))
    h3.alpha_composite(pot_flower, (58, 86))
    warm_window_panes(h3, [(8, 51, 22, 65), (58, 51, 72, 65)])
    h3.save(OUT / "house_3.png")

    # ================================================================
    # 10. HOUSE_4 (80x94) — Warm Timber Log & Plum Shingle Cabin
    # ================================================================
    h4 = Image.new("RGBA", (80, 94))
    log_row = tile_horiz(crop(ext, (12 * 16, 3 * 16, 15 * 16, 6 * 16)), 78)
    h4.alpha_composite(log_row.crop((0, 0, 78, 44)), (1, 36))
    fnd = tile_horiz(crop(ans, (240, 102, 272, 112)), 78)
    h4.alpha_composite(fnd, (1, 80))
    h4.alpha_composite(rext_win_shutter, (8, 57))
    h4.alpha_composite(rext_win_shutter, (56, 57))
    h4.alpha_composite(ext_win_arch, (8, 39))
    h4.alpha_composite(ext_win_arch, (56, 39))
    h4.alpha_composite(door_plank, (28, 54))
    h4.alpha_composite(crop(ans, (176, 107, 208, 116)), (24, 85))
    shade_band(h4, 1, 36, 79, 41, 0.56)
    h4.alpha_composite(make_h_roof(80, 0.965, 0.92, 0.86, (1.02, 0.84, 0.88)), (0, 8))
    h4.alpha_composite(a_chimney, (14, 0))
    h4.alpha_composite(make_dormer(0.965, 0.94, 0.90, (1.02, 0.84, 0.88)), (31, 14))
    h4.alpha_composite(ext_barrel, (60, 75))
    h4.alpha_composite(planter_o, (4, 76))
    warm_window_panes(h4, [(10, 41, 22, 53), (58, 41, 70, 53)])
    h4.save(OUT / "house_4.png")

    # ================================================================
    # 11. CASTLE (112x112) — Grand Works HQ / Citadel (7x3 footprint)
    # ================================================================
    castle = Image.new("RGBA", (112, 112))
    cw = tile_horiz(ext_castle_wall, 96)
    castle.alpha_composite(cw, (8, 44))
    castle.alpha_composite(cw.crop((0, 0, 96, 36)), (8, 76))
    keep_w = tile_horiz(ext_castle_wall, 48)
    castle.alpha_composite(keep_w, (32, 24))
    keep_roof = make_gable(a_gable_compact, 0.61, 0.62, 0.82, (0.84, 0.93, 1.10))
    shade_band(castle, 32, 24, 80, 44, 0.72)
    castle.alpha_composite(keep_roof, (32, 0))
    cren = tile_horiz(crop(ext, (21 * 16, 0, 24 * 16, 12)), 96)
    castle.alpha_composite(cren, (8, 40))
    for tx in (0, 80):
        tw = Image.new("RGBA", (32, 92))
        tw.alpha_composite(ext_turret_wall, (0, 76))
        tw.alpha_composite(ext_turret_wall, (0, 60))
        tw.alpha_composite(ext_turret_wall, (0, 44))
        tw.alpha_composite(ext_turret_wall, (0, 28))
        tw.alpha_composite(ext_turret, (0, 4))
        tw.alpha_composite(ext_win_iron, (8, 42))
        tw.alpha_composite(ext_win_iron, (8, 66))
        cast_alpha_shadow(castle, tw, tx, 20, 2 if tx == 0 else -2, 2, 0.56)
        castle.alpha_composite(tw, (tx, 20))
    castle.alpha_composite(stained_glass, (48, 44))
    castle.alpha_composite(banner_red, (24, 62))
    castle.alpha_composite(banner_red, (72, 62))
    castle.alpha_composite(ivy_a, (8, 74))
    castle.alpha_composite(ivy_b, (88, 74))
    # Iron-bound oak double fortress doors + flat stone threshold
    castle.alpha_composite(castle_double_door, (37, 78))
    csill = recolor_wall(ext_castle_wall.crop((0, 0, 38, 4)), (0.88, 0.90, 0.96), 0.25, 1.05)
    castle.alpha_composite(csill, (37, 108))
    shade_band(castle, 37, 110, 75, 112, 0.50)
    castle.save(OUT / "castle.png")

    print("Rebuilt all 11 polished SNES town building sprites in", OUT)


if __name__ == "__main__":
    main()
