#!/usr/bin/env python3
"""Build cohesive CC0 OpenRTP-matched SNES town centerpiece & border sprites.

Replaces the mismatched grey castle battlement turret (`well.png`), repairs the
floating orphan pixel artifact in `tidewell.png`, and crafts matching *Lufia II*
style plaza centerpieces and organic village edge sprites:
  - assets/sprites/well.png          (24x34) roofed timber & warm-stone wishing well
  - assets/sprites/fountain.png      (34x34) tiered carved limestone plaza fountain
  - assets/sprites/tidewell.png      (40x30) cleaned sunlit spring basin
  - assets/sprites/hedge.png         (16x16) trimmed village garden hedge
  - assets/sprites/hedge_flower.png  (16x16) flowering trimmed village hedge
  - assets/sprites/gate_post.png     (14x26) warm stone & timber exit lantern post

Palette and base stone/foliage derive directly from CC0 OpenRTP
(`assets/source/openrtp/ChipSet/Exterior.png`) so every pixel sits natively
alongside our OpenRTP town houses and flora.
"""
from __future__ import annotations
import os
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXT_PATH = os.path.join(ROOT, "assets/source/openrtp/ChipSet/Exterior.png")
SPR = os.path.join(ROOT, "assets/sprites")


def remove_pink(img: Image.Image) -> Image.Image:
    im = img.convert("RGBA")
    px = im.load()
    w, h = im.size
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if r > 220 and g < 130 and b > 120:
                px[x, y] = (0, 0, 0, 0)
    return im


def warm_stone_remap(img: Image.Image, warm_shift=(18, 12, -8)) -> Image.Image:
    """Shift cool grey-blue stone gently toward warm Lufia II village sandstone."""
    im = img.copy().convert("RGBA")
    px = im.load()
    w, h = im.size
    dr, dg, db = warm_shift
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a < 10:
                continue
            lum = (r + g + b) / 3.0
            if lum < 45:
                # Keep crisp warm-charcoal SNES outline
                px[x, y] = (min(255, r + 8), min(255, g + 4), max(0, b - 2), a)
            else:
                k = min(1.0, (lum - 40.0) / 140.0)
                nr = max(0, min(255, int(r + dr * k)))
                ng = max(0, min(255, int(g + dg * k)))
                nb = max(0, min(255, int(b + db * k)))
                px[x, y] = (nr, ng, nb, a)
    return im


def px_put(px, w, h, x, y, col):
    if 0 <= x < w and 0 <= y < h:
        px[x, y] = col


def build_roofed_well(ext: Image.Image) -> Image.Image:
    """24x34 classic SNES shingled-roof wishing well on real OpenRTP stone base."""
    W, H = 24, 34
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    px = im.load()

    # Palette matched directly to OpenRTP house_0..3 terracotta shingles & oak timber
    OUT = (38, 24, 18, 255)
    WOOD_DK = (78, 46, 26, 255)
    WOOD_MD = (122, 76, 42, 255)
    WOOD_LT = (164, 110, 62, 255)
    WOOD_HI = (196, 144, 86, 255)

    ROOF_OUT = (52, 20, 18, 255)
    ROOF_DK = (118, 42, 32, 255)
    ROOF_MD = (164, 64, 44, 255)
    ROOF_LT = (202, 92, 58, 255)
    ROOF_HI = (232, 132, 82, 255)
    RIDGE = (242, 198, 128, 255)

    ROPE_DK = (146, 118, 72, 255)
    ROPE_LT = (204, 174, 112, 255)

    WATER_DK = (28, 78, 134, 255)
    WATER_MD = (48, 122, 188, 255)
    WATER_HI = (148, 224, 252, 255)

    # 1. Cobble footing ring beneath the well (subtle warm ground skirt)
    ST_FOOT_DK = (104, 92, 78, 255)
    ST_FOOT_LT = (158, 144, 122, 255)
    for x in range(4, 20):
        px_put(px, W, H, x, 31, ST_FOOT_DK)
        px_put(px, W, H, x, 32, (62, 50, 42, 190))
    for x in range(5, 19):
        if x % 3 != 0:
            px_put(px, W, H, x, 31, ST_FOOT_LT)

    # 2. Extract real CC0 OpenRTP stone well at tile (22, 12) = (352, 192, 368, 208)
    raw_well = remove_pink(ext.crop((22 * 16, 12 * 16, 23 * 16, 13 * 16)))
    warm_well = warm_stone_remap(raw_well, warm_shift=(28, 18, -14))
    # Slightly widen from 16px to 18px cleanly by repeating center column pair -> 18x16
    w18 = Image.new("RGBA", (18, 16), (0, 0, 0, 0))
    w18.paste(warm_well.crop((0, 0, 8, 16)), (0, 0))
    w18.paste(warm_well.crop((6, 0, 10, 16)), (7, 0))
    w18.paste(warm_well.crop((8, 0, 16, 16)), (10, 0))
    im.paste(w18, (3, 17), w18)

    # Replace dark hole pixels inside the stone well rim with clear sparkling spring water
    for y in range(19, 23):
        for x in range(7, 17):
            if (x == 7 or x == 16) and (y == 19 or y == 22):
                continue
            r, g, b, a = px[x, y]
            if a > 0 and (r + g + b) < 165:
                if y == 19:
                    px[x, y] = (20, 48, 86, 255)
                elif y == 20:
                    px[x, y] = WATER_DK
                else:
                    px[x, y] = WATER_MD
    # Water glint sparkles
    px_put(px, W, H, 9, 21, WATER_HI)
    px_put(px, W, H, 10, 21, (98, 186, 236, 255))
    px_put(px, W, H, 14, 20, WATER_HI)

    # Clean mossy accent pixel on lower stone course for cozy village charm
    px_put(px, W, H, 5, 29, (68, 118, 52, 255))
    px_put(px, W, H, 6, 30, (86, 142, 62, 255))
    px_put(px, W, H, 18, 29, (68, 118, 52, 255))

    # 3. Oak support posts flanking the stone basin (x=4..6 left, x=17..19 right)
    for post_x in (4, 18):
        for y in range(10, 24):
            px_put(px, W, H, post_x - 1 if post_x == 4 else post_x + 2, y, OUT)
            px_put(px, W, H, post_x, y, WOOD_LT if post_x == 4 else WOOD_MD)
            px_put(px, W, H, post_x + 1, y, WOOD_DK)
        # Inner dark outline edge
        inner_x = post_x + 2 if post_x == 4 else post_x - 1
        for y in range(11, 20):
            px_put(px, W, H, inner_x, y, OUT)
        # Diagonal knee brace near roof eaves
        if post_x == 4:
            px_put(px, W, H, 6, 12, WOOD_MD)
            px_put(px, W, H, 7, 11, WOOD_LT)
        else:
            px_put(px, W, H, 17, 12, WOOD_DK)
            px_put(px, W, H, 16, 11, WOOD_MD)

    # 4. Horizontal windlass axle + crank handle + coiled rope + hanging wooden bucket
    for x in range(6, 18):
        px_put(px, W, H, x, 13, OUT)
        px_put(px, W, H, x, 14, WOOD_HI if (x < 10 or x > 14) else ROPE_LT)
        px_put(px, W, H, x, 15, WOOD_DK if (x < 10 or x > 14) else ROPE_DK)
        px_put(px, W, H, x, 16, OUT if (10 <= x <= 14) else px[x, 16])
    # Iron/wood crank handle on right post
    px_put(px, W, H, 20, 14, WOOD_HI)
    px_put(px, W, H, 21, 14, OUT)
    px_put(px, W, H, 21, 13, WOOD_LT)
    px_put(px, W, H, 21, 12, WOOD_HI)
    # Rope drop down to bucket
    for y in range(16, 19):
        px_put(px, W, H, 12, y, ROPE_LT if y % 2 == 0 else ROPE_DK)
        px_put(px, W, H, 11, y, OUT if y == 18 else px[11, y])
    # Tiny charming oak bucket perched hovering just above the water rim
    for x in range(10, 15):
        px_put(px, W, H, x, 18, (112, 116, 126, 255))  # iron hoop rim
        px_put(px, W, H, x, 19, WOOD_LT if x in (11, 12) else WOOD_MD)
        px_put(px, W, H, x, 20, WOOD_MD if x in (11, 12) else WOOD_DK)
        px_put(px, W, H, x, 21, (82, 86, 96, 255))
    px_put(px, W, H, 10, 19, OUT)
    px_put(px, W, H, 14, 19, OUT)
    px_put(px, W, H, 10, 20, OUT)
    px_put(px, W, H, 14, 20, OUT)

    # 5. Shingled pitched gable roof canopy (y=1..11, width expands from 14 to 22)
    # Shadow strip tucked directly under eaves
    for x in range(2, 22):
        px_put(px, W, H, x, 11, ROOF_OUT)
    for row in range(9):
        y = 2 + row
        inset = max(0, (8 - row) // 2)
        x0 = 1 + inset
        x1 = W - 2 - inset
        px_put(px, W, H, x0 - 1, y, ROOF_OUT)
        px_put(px, W, H, x1 + 1, y, ROOF_OUT)
        for x in range(x0, x1 + 1):
            if row == 0:
                px_put(px, W, H, x, y, RIDGE if x % 2 == 0 else ROOF_HI)
            elif row == 8:
                # Warm timber fascia trim at roof edge
                px_put(px, W, H, x, y, WOOD_LT if x % 3 != 0 else WOOD_MD)
            else:
                # Staggered terracotta shingle courses with sunlit top-left highlight
                course = row // 2
                stagger = (course % 2) * 2
                is_seam_y = (row % 2 == 1)
                is_seam_x = ((x + stagger) % 4 == 0)
                if is_seam_y and is_seam_x:
                    col = ROOF_DK
                elif is_seam_y:
                    col = ROOF_MD if row < 5 else ROOF_DK
                elif is_seam_x:
                    col = ROOF_DK
                elif row <= 2:
                    col = ROOF_HI if x < W - 6 else ROOF_LT
                elif row <= 5:
                    col = ROOF_LT if (x + stagger) % 4 == 1 else ROOF_MD
                else:
                    col = ROOF_MD
                px_put(px, W, H, x, y, col)
    # Top roof ridge outline
    for x in range(4, W - 4):
        px_put(px, W, H, x, 1, ROOF_OUT)
    # Decorative finial notches on roof ridge ends
    px_put(px, W, H, 5, 1, RIDGE)
    px_put(px, W, H, W - 6, 1, RIDGE)

    # Crisp dark fascia underline below eaves overhanging posts
    for x in range(1, W - 1):
        px_put(px, W, H, x, 11, ROOF_OUT)

    return im


def build_plaza_fountain() -> Image.Image:
    """34x34 Lufia II-style carved warm-limestone tiered plaza fountain."""
    W, H = 34, 34
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    px = im.load()

    OUT = (46, 38, 34, 255)
    ST_DK = (108, 98, 86, 255)
    ST_MD = (154, 144, 128, 255)
    ST_LT = (198, 190, 172, 255)
    ST_HI = (236, 230, 214, 255)

    WT_DP = (24, 86, 152, 255)
    WT_MD = (44, 134, 206, 255)
    WT_LT = (96, 188, 240, 255)
    WT_FM = (224, 248, 255, 255)

    cx, cy = 16.5, 21.5

    # Soft ground shadow halo
    for y in range(24, 33):
        for x in range(2, 32):
            dx = (x - cx) / 14.8
            dy = (y - 26.8) / 5.4
            if dx * dx + dy * dy <= 1.0:
                px_put(px, W, H, x, y, (24, 26, 34, 92))

    # Lower stone basin wall (extruded oval cylinder, y=19..30)
    for y in range(16, 31):
        for x in range(1, 33):
            dx = (x - cx) / 14.6
            dy_bot = (y - 24.4) / 6.2
            dy_top = (y - 19.6) / 6.0
            in_bot = (dx * dx + dy_bot * dy_bot) <= 1.0
            in_top = (dx * dx + dy_top * dy_top) <= 1.0
            if in_bot and y >= 20:
                if (dx * dx + ((y + 1 - 24.4) / 6.2) ** 2) > 1.0 or abs(x - cx) > 13.7:
                    px_put(px, W, H, x, y, OUT)
                else:
                    # Fluted stone blocks along front face
                    seam = ((x - 2) % 5 == 0)
                    if y >= 28 or (y >= 26 and abs(x - cx) > 9):
                        col = ST_DK
                    elif seam:
                        col = ST_DK
                    elif x < 14:
                        col = ST_LT
                    elif x < 23:
                        col = ST_MD
                    else:
                        col = ST_DK
                    px_put(px, W, H, x, y, col)
            if in_top:
                # Rim stone vs inner water ellipse
                r_out = dx * dx + dy_top * dy_top
                r_in = ((x - cx) / 11.4) ** 2 + ((y - 19.8) / 4.2) ** 2
                if r_out > 0.87:
                    px_put(px, W, H, x, y, OUT)
                elif r_in > 1.0:
                    # Top beveled stone ledge
                    if y < 19.2:
                        col = ST_HI if x < 21 else ST_LT
                    elif r_in < 1.18:
                        col = ST_DK
                    else:
                        col = ST_HI if x < 16 else (ST_LT if x < 25 else ST_MD)
                    # Subtle stone joint lines on rim
                    if (x in (9, 17, 25) and (y < 16 or y > 23)) or (y == 20 and (x < 5 or x > 28)):
                        col = ST_MD if y < 19 else ST_DK
                    px_put(px, W, H, x, y, col)
                else:
                    # Sparkling pool water
                    if y <= 17:
                        col = WT_DP
                    elif r_in < 0.42:
                        col = WT_MD
                    elif r_in < 0.72:
                        col = WT_LT if (x + y) % 3 == 0 else WT_MD
                    else:
                        col = WT_DP if y < 20 else WT_MD
                    px_put(px, W, H, x, y, col)

    # Ripples & splash foam rings in lower basin
    for (fx, fy, c) in [
        (9, 20, WT_FM), (10, 21, WT_LT), (11, 21, WT_FM),
        (22, 21, WT_FM), (23, 21, WT_LT), (24, 20, WT_FM),
        (13, 22, WT_LT), (14, 22, WT_FM), (19, 22, WT_FM), (20, 22, WT_LT),
        (16, 23, WT_LT), (17, 23, WT_LT), (8, 19, WT_LT), (25, 19, WT_LT),
    ]:
        px_put(px, W, H, fx, fy, c)

    # Central fluted stone pedestal column (x=14..19, y=12..21)
    for y in range(12, 21):
        hw = 3 if y in (12, 19, 20) else 2
        for x in range(17 - hw - 1, 17 + hw + 1):
            if x == 17 - hw - 1 or x == 17 + hw:
                px_put(px, W, H, x, y, OUT)
            elif x <= 15:
                px_put(px, W, H, x, y, ST_HI if y < 18 else ST_LT)
            elif x <= 17:
                px_put(px, W, H, x, y, ST_LT if y < 19 else ST_MD)
            else:
                px_put(px, W, H, x, y, ST_DK)
    # Wet foam ring at pedestal base
    for x in range(13, 21):
        px_put(px, W, H, x, 21, WT_FM if x in (14, 16, 19) else WT_LT)

    # Upper scalloped bowl (y=8..13, width 16px)
    for y in range(8, 14):
        hw = 7 if y in (9, 10) else (6 if y in (8, 11) else (4 if y == 12 else 3))
        for x in range(17 - hw - 1, 17 + hw + 1):
            if x == 17 - hw - 1 or x == 17 + hw or (y == 13 and hw == 3):
                px_put(px, W, H, x, y, OUT)
            elif y == 8:
                px_put(px, W, H, x, y, OUT if abs(x - 16.5) > 5.5 else ST_HI)
            elif y == 9:
                if abs(x - 16.5) <= 4.5:
                    px_put(px, W, H, x, y, WT_LT if x % 2 == 0 else WT_MD)
                else:
                    px_put(px, W, H, x, y, ST_HI if x < 17 else ST_LT)
            elif y == 10:
                px_put(px, W, H, x, y, ST_HI if x < 15 else (ST_LT if x < 20 else ST_MD))
            elif y == 11:
                px_put(px, W, H, x, y, ST_LT if x < 15 else (ST_MD if x < 19 else ST_DK))
            else:
                px_put(px, W, H, x, y, ST_MD if x < 16 else ST_DK)

    # Top spout finial (x=15..18, y=5..9)
    for y in range(5, 9):
        px_put(px, W, H, 15, y, OUT)
        px_put(px, W, H, 16, y, ST_HI)
        px_put(px, W, H, 17, y, ST_MD)
        px_put(px, W, H, 18, y, OUT)
    px_put(px, W, H, 16, 4, WT_FM)
    px_put(px, W, H, 17, 4, WT_FM)

    # Graceful arcing sparkling water jets (top finial -> upper bowl -> lower pool!)
    top_arcs = [
        (16, 2, WT_FM), (17, 2, WT_FM),
        (15, 3, WT_FM), (16, 3, WT_LT), (17, 3, WT_LT), (18, 3, WT_FM),
        (14, 4, WT_LT), (19, 4, WT_LT),
        (13, 5, WT_FM), (20, 5, WT_FM),
        (13, 6, WT_LT), (20, 6, WT_LT),
        (12, 7, WT_LT), (21, 7, WT_LT),
        (12, 8, WT_FM), (21, 8, WT_FM),
    ]
    for fx, fy, c in top_arcs:
        px_put(px, W, H, fx, fy, c)

    # 4 cascading streams pouring over upper bowl rim down into lower pool
    for stream_x, drift in ((10, -1), (13, 0), (20, 0), (23, 1)):
        for i, y in enumerate(range(10, 21)):
            sx = stream_x + (drift if i >= 5 else 0)
            col = WT_FM if (i % 3 == 0 or y in (10, 20)) else WT_LT
            px_put(px, W, H, sx, y, col)
            if y == 20:
                px_put(px, W, H, sx - 1, y, WT_FM)
                px_put(px, W, H, sx + 1, y, WT_FM)

    return im


def clean_tidewell() -> Image.Image:
    """Repair detached stone slab under tidewell.png, shift to warm sandstone & add sparkle."""
    p = os.path.join(SPR, "tidewell.png")
    im = Image.open(p).convert("RGBA")
    px = im.load()
    w, h = im.size
    # Connected-component filter: keep ONLY the main spring basin (drop orphan bottom slab!)
    visited = [[False] * w for _ in range(h)]
    comps = []
    for y in range(h):
        for x in range(w):
            if px[x, y][3] > 20 and not visited[y][x]:
                stack = [(x, y)]
                visited[y][x] = True
                pts = []
                while stack:
                    cx, cy = stack.pop()
                    pts.append((cx, cy))
                    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                        nx, ny = cx + dx, cy + dy
                        if 0 <= nx < w and 0 <= ny < h and not visited[ny][nx] and px[nx, ny][3] > 20:
                            visited[ny][nx] = True
                            stack.append((nx, ny))
                comps.append(pts)
    if comps:
        biggest = max(len(c) for c in comps)
        for c in comps:
            if len(c) < biggest:
                for cx, cy in c:
                    px[cx, cy] = (0, 0, 0, 0)
    # Crop tightly around the basin and center at bottom of a crisp 36x24 sprite
    bbox = im.getbbox()
    if bbox:
        im = im.crop(bbox)
    bw, bh = im.size
    out = Image.new("RGBA", (bw + 2, bh + 2), (0, 0, 0, 0))
    out.paste(im, (1, 1), im)
    opx = out.load()
    ow, oh = out.size
    # Warm cool grey-blue stone rim toward sunlit village sandstone; keep center cyan pool vibrant
    for y in range(oh):
        for x in range(ow):
            r, g, b, a = opx[x, y]
            if a < 10:
                continue
            is_pool = (b >= 220 and g >= 195 and r >= 140) or (b >= 180 and g >= 165 and r < 145)
            if is_pool:
                # Deeper richer SNES spring blue gradient with subtle top shadow
                if y <= 6:
                    opx[x, y] = (52, 138, 206, 255)
                elif y <= 10:
                    opx[x, y] = (86, 178, 234, 255)
                else:
                    opx[x, y] = (128, 210, 248, 255)
            else:
                opx[x, y] = (min(255, r + 32), min(255, g + 18), max(0, b - 24), a)
    # Add crisp 1px warm-charcoal SNES exterior outline so it sits sharply beside well/fountain
    orig = out.copy()
    spx = orig.load()
    for y in range(oh):
        for x in range(ow):
            if spx[x, y][3] == 0:
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < ow and 0 <= ny < oh and spx[nx, ny][3] > 200:
                        opx[x, y] = (46, 38, 34, 255)
                        break
    # Subtle water sparkle glints
    for (sx, sy, sc) in [
        (ow // 2 - 5, 9, (228, 250, 255, 255)),
        (ow // 2 - 4, 9, (228, 250, 255, 255)),
        (ow // 2 + 4, 7, (228, 250, 255, 255)),
        (ow // 2 + 1, 12, (206, 242, 255, 255)),
    ]:
        if 0 <= sx < ow and 0 <= sy < oh:
            opx[sx, sy] = sc
    return out


def build_hedges(ext: Image.Image) -> tuple[Image.Image, Image.Image]:
    """16x16 cohesive CC0 OpenRTP trimmed garden hedge & flowering hedge."""
    plain = remove_pink(ext.crop((19 * 16, 9 * 16, 20 * 16, 10 * 16)))
    flower = remove_pink(ext.crop((18 * 16, 9 * 16, 19 * 16, 10 * 16)))

    def make_square_hedge(src: Image.Image, flowers: bool) -> Image.Image:
        out = Image.new("RGBA", (16, 16), (0, 0, 0, 0))
        # Tile lush bush crown slightly wider so adjacent hedges interlock cleanly
        out.paste(src, (-1, 0), src)
        out.paste(src, (1, 0), src)
        out.paste(src, (0, -1), src)
        out.paste(src, (0, 0), src)
        px = out.load()
        # Clean top sunlit hedge line & subtle dark leaf base for crisp Lufia II feel
        for x in range(16):
            px[x, 0] = (0, 0, 0, 0)
            px[x, 1] = (24, 58, 22, 255)
            if px[x, 2][3] == 0:
                px[x, 2] = (74, 164, 48, 255)
            if px[x, 14][3] == 0:
                px[x, 14] = (20, 52, 22, 255)
            px[x, 15] = (14, 34, 16, 210)
        if flowers:
            for (fx, fy, c) in [
                (3, 5, (255, 226, 86, 255)), (4, 5, (255, 248, 178, 255)),
                (11, 4, (248, 128, 162, 255)), (12, 4, (255, 196, 212, 255)),
                (7, 9, (255, 226, 86, 255)), (13, 10, (248, 128, 162, 255)),
                (2, 11, (248, 192, 224, 255)),
            ]:
                px[fx, fy] = c
        return out

    return make_square_hedge(plain, False), make_square_hedge(flower, True)


def build_gate_post() -> Image.Image:
    """14x26 warm stone plinth + oak lantern post for organic town exit gates."""
    W, H = 14, 26
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    px = im.load()

    OUT = (38, 26, 20, 255)
    ST_DK = (104, 94, 82, 255)
    ST_MD = (156, 146, 128, 255)
    ST_LT = (204, 196, 176, 255)
    ST_HI = (234, 228, 210, 255)

    WD_DK = (76, 46, 26, 255)
    WD_MD = (126, 78, 42, 255)
    WD_LT = (172, 118, 68, 255)

    IR_DK = (48, 52, 62, 255)
    IR_LT = (94, 100, 114, 255)

    GL_HI = (255, 252, 214, 255)
    GL_MD = (255, 212, 108, 255)
    GL_DK = (224, 142, 48, 255)

    # Ground shadow
    for x in range(2, 12):
        px_put(px, W, H, x, 25, (20, 24, 30, 110))

    # Stone plinth base (x=3..10, y=18..24)
    for y in range(18, 25):
        x0, x1 = (2, 11) if y in (18, 23, 24) else (3, 10)
        for x in range(x0, x1 + 1):
            if x == x0 or x == x1 or y in (18, 24):
                px_put(px, W, H, x, y, OUT)
            elif y == 19:
                px_put(px, W, H, x, y, ST_HI if x < 8 else ST_LT)
            elif x <= 5:
                px_put(px, W, H, x, y, ST_LT)
            elif x <= 8:
                px_put(px, W, H, x, y, ST_MD)
            else:
                px_put(px, W, H, x, y, ST_DK)

    # Warm oak post shaft (x=5..8, y=9..18)
    for y in range(9, 18):
        px_put(px, W, H, 4, y, OUT)
        px_put(px, W, H, 5, y, WD_LT)
        px_put(px, W, H, 6, y, WD_MD)
        px_put(px, W, H, 7, y, WD_MD)
        px_put(px, W, H, 8, y, WD_DK)
        px_put(px, W, H, 9, y, OUT)
    # Iron collar band
    for x in range(4, 10):
        px_put(px, W, H, x, 10, IR_DK if x in (4, 8, 9) else IR_LT)

    # Warm glowing glass lantern box (x=4..9, y=4..9)
    for y in range(4, 9):
        px_put(px, W, H, 3, y, IR_DK)
        px_put(px, W, H, 10, y, IR_DK)
        for x in range(4, 10):
            if y in (4, 8):
                px_put(px, W, H, x, y, GL_DK if x in (4, 9) else GL_MD)
            elif x in (6, 7) and y in (5, 6):
                px_put(px, W, H, x, y, GL_HI)
            elif x in (4, 9):
                px_put(px, W, H, x, y, GL_DK)
            else:
                px_put(px, W, H, x, y, GL_MD)
    # Base iron tray under lantern
    for x in range(3, 11):
        px_put(px, W, H, x, 9, IR_DK if x in (3, 10) else IR_LT)

    # Little peaked wrought-iron lantern cap (y=1..3)
    for x in range(2, 12):
        px_put(px, W, H, x, 3, IR_DK if x in (2, 11) else IR_LT)
    for x in range(4, 10):
        px_put(px, W, H, x, 2, IR_DK if x in (4, 9) else IR_LT)
    px_put(px, W, H, 6, 1, IR_LT)
    px_put(px, W, H, 7, 1, IR_DK)

    return im


def main():
    ext = Image.open(EXT_PATH).convert("RGBA")

    well = build_roofed_well(ext)
    well.save(os.path.join(SPR, "well.png"))

    fountain = build_plaza_fountain()
    fountain.save(os.path.join(SPR, "fountain.png"))

    tide = clean_tidewell()
    tide.save(os.path.join(SPR, "tidewell.png"))

    hedge, hedge_fl = build_hedges(ext)
    hedge.save(os.path.join(SPR, "hedge.png"))
    hedge_fl.save(os.path.join(SPR, "hedge_flower.png"))

    gpost = build_gate_post()
    gpost.save(os.path.join(SPR, "gate_post.png"))

    # Save 4x visual inspection montage comparing directly beside a town house!
    os.makedirs("/tmp/eval_p5", exist_ok=True)
    house = Image.open(os.path.join(SPR, "house_0.png")).convert("RGBA")
    tree = Image.open(os.path.join(SPR, "tree_0.png")).convert("RGBA")
    sheet = Image.new("RGBA", (620, 210), (96, 148, 72, 255))
    dr = ImageDraw.Draw(sheet)
    # Draw subtle grass stripes
    for y in range(0, 210, 16):
        dr.rectangle([0, y, 620, y + 7], fill=(90, 142, 68, 255))
    items = [
        ("well.png (NEW)", well, 3),
        ("fountain.png (NEW)", fountain, 3),
        ("tidewell.png (FIX)", tide, 3),
        ("hedge", hedge, 3),
        ("hedge_fl", hedge_fl, 3),
        ("gate_post", gpost, 3),
        ("house_0 ref", house, 2),
        ("tree_0 ref", tree, 2),
    ]
    x = 12
    for lbl, im, sc in items:
        up = im.resize((im.width * sc, im.height * sc), Image.NEAREST)
        y = 186 - up.height
        sheet.paste(up, (x, y), up)
        dr.text((x, 8), lbl[:14], fill=(255, 250, 220, 255))
        dr.text((x, 20), f"{im.width}x{im.height}", fill=(220, 240, 200, 255))
        x += max(56, up.width + 12)
    sheet.save("/tmp/eval_p5/new_centerpieces_sheet.png")
    print("Built all 6 town centerpiece/border sprites OK!")


if __name__ == "__main__":
    main()
