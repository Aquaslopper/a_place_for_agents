#!/usr/bin/env python3
"""Build crisp 1:1 native 16-bit SNES RPG battle backdrops (272x168 RGBA).

Designed for a 256x158 battle stage at native 256x224 SNES resolution with
8px horizontal / 5px vertical bleed so screen shake (+/-3px) never reveals
empty borders and DrawTexturePro renders at exact 1.0f integer pixel density.

All landmarks, trees, rocks, bushes, flowers, and ground textures are sourced
from the repository's existing CC0 OpenRTP / Kenney / OGA sprites and tiles.

Outputs (assets/backdrops/*.png):
  meadow.png        -- Golden-morning emerald meadow, winding dirt road, creek & village cottage
  forest.png        -- Dappled sunbeam woodland glade, deep mossy oaks & pines
  amber.png         -- Warm golden-hour autumn grove, crimson/amber foliage & stone path
  dunes.png         -- Sun-baked sandstone desert, layered red mesas, oasis & temple ruin
  frost.png         -- Crisp twilight aurora sky, alpine snow peaks, frozen lake & snow pines
  fen.png           -- Eerie misty emerald bog, reflective marsh water, sunken ruins & reeds
  heath.png         -- Dramatic purple-gold highland moor, ancient temple arch & flagstones
  castle_field.png  -- Grand moonlit Elmswick Castle courtyard, starry sky, pillars & braziers
"""
from __future__ import annotations

import math
import pathlib
import random
import numpy as np
from PIL import Image, ImageDraw, ImageEnhance

ROOT = pathlib.Path(__file__).resolve().parents[1]
SPR = ROOT / "assets" / "sprites"
TIL = ROOT / "assets" / "tiles"
OUT = ROOT / "assets" / "backdrops"

W, H = 272, 168
# Stage is 256x158 offset by (-8, -4); horizon sits at stage y=64 -> canvas y=68
HORIZON_Y = 68

BAYER4 = np.array([
    [ 0,  8,  2, 10],
    [12,  4, 14,  6],
    [ 3, 11,  1,  9],
    [15,  7, 13,  5],
], dtype=np.float32) / 16.0 - 0.5


def load_rgba(p: pathlib.Path) -> Image.Image:
    return Image.open(p).convert("RGBA")


def tint_image(im: Image.Image, mul_rgb: tuple[float, float, float],
               add_rgb: tuple[float, float, float] = (0, 0, 0),
               sat: float = 1.0) -> Image.Image:
    if sat != 1.0:
        rgb = ImageEnhance.Color(im.convert("RGB")).enhance(sat)
        im = rgb.convert("RGBA")
        im.putalpha(im.getchannel("A"))
    arr = np.array(im, dtype=np.float32)
    for c in range(3):
        arr[..., c] = np.clip(arr[..., c] * mul_rgb[c] + add_rgb[c], 0, 255)
    return Image.fromarray(arr.astype(np.uint8), "RGBA")


def recolor_foliage_autumn(im: Image.Image, seed: int = 0) -> Image.Image:
    """Shift green foliage pixels to warm golden/amber/crimson autumn hues."""
    arr = np.array(im, dtype=np.float32)
    r, g, b, a = arr[..., 0], arr[..., 1], arr[..., 2], arr[..., 3]
    green_mask = (a > 0) & (g > r * 0.92) & (g > b * 1.08)
    lum = (0.299 * r + 0.587 * g + 0.114 * b) / 255.0
    if seed % 2 == 0:
        # Warm gold-amber
        nr = np.clip(lum * 315 + 32, 0, 255)
        ng = np.clip(lum * 210 + 12, 0, 255)
        nb = np.clip(lum * 76, 0, 255)
    else:
        # Rich rust-crimson
        nr = np.clip(lum * 295 + 36, 0, 255)
        ng = np.clip(lum * 138 + 8, 0, 255)
        nb = np.clip(lum * 68, 0, 255)
    arr[green_mask, 0] = nr[green_mask]
    arr[green_mask, 1] = ng[green_mask]
    arr[green_mask, 2] = nb[green_mask]
    return Image.fromarray(arr.astype(np.uint8), "RGBA")


def recolor_foliage_mist(im: Image.Image, target_rgb: tuple[float, float, float], strength: float = 0.45) -> Image.Image:
    """Apply atmospheric perspective haze toward sky/horizon color."""
    arr = np.array(im, dtype=np.float32)
    mask = arr[..., 3] > 0
    for c in range(3):
        arr[mask, c] = arr[mask, c] * (1.0 - strength) + target_rgb[c] * strength
    return Image.fromarray(arr.astype(np.uint8), "RGBA")


def dither_sky(stops: list[tuple[float, tuple[int, int, int]]], y0: int = 0, y1: int = HORIZON_Y) -> np.ndarray:
    """Produce a rich Bayer 4x4 ordered-dithered multi-stop SNES HDMA sky."""
    out = np.zeros((H, W, 4), dtype=np.uint8)
    out[..., 3] = 255
    bayer = np.tile(BAYER4, ((H + 3) // 4, (W + 3) // 4))[:H, :W]
    pal = np.array([c for _, c in stops], dtype=np.float32)
    pos = np.array([t for t, _ in stops], dtype=np.float32)
    for y in range(y0, y1):
        t = (y - y0) / max(1, (y1 - y0 - 1))
        # Find stop pair
        idx = int(np.searchsorted(pos, t, side="right")) - 1
        idx = max(0, min(len(stops) - 2, idx))
        local = (t - pos[idx]) / max(1e-5, pos[idx + 1] - pos[idx])
        # Quantize into crisp SNES steps using ordered Bayer dithering
        steps = 4.0
        q = local * steps + bayer[y] * 0.92
        qi = np.clip(np.floor(q + 0.5), 0, steps) / steps
        col = pal[idx][None, :] * (1.0 - qi[:, None]) + pal[idx + 1][None, :] * qi[:, None]
        out[y, :, :3] = np.clip(col, 0, 255).astype(np.uint8)
    return out


def draw_celestial(arr: np.ndarray, cx: int, cy: int, radius: int,
                   core: tuple[int, int, int], rim: tuple[int, int, int],
                   halo: tuple[int, int, int], halo_r: int) -> None:
    yy, xx = np.mgrid[0:H, 0:W]
    d = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2)
    bayer = np.tile(BAYER4, ((H + 3) // 4, (W + 3) // 4))[:H, :W]
    # Dithered atmospheric halo
    hm = (d < halo_r) & (d >= radius) & (yy < HORIZON_Y)
    if np.any(hm):
        ht = (1.0 - (d[hm] - radius) / max(1, halo_r - radius)) ** 1.7
        pick = (ht * 0.65 + bayer[hm] * 0.35) > 0.22
        ys, xs = np.where(hm)
        ys, xs = ys[pick], xs[pick]
        blend = np.clip(ht[pick] * 0.55, 0.12, 0.55)[:, None]
        arr[ys, xs, :3] = (arr[ys, xs, :3] * (1.0 - blend) + np.array(halo) * blend).astype(np.uint8)
    # Disc rim + lit core
    dm = d <= radius
    arr[dm, :3] = rim
    cm = np.sqrt((xx - cx + radius * 0.15) ** 2 + (yy - cy + radius * 0.15) ** 2) <= radius * 0.78
    arr[dm & cm, :3] = core


def draw_stars(arr: np.ndarray, seed: int, count: int, max_y: int,
               col_a=(245, 248, 255), col_b=(186, 204, 245)) -> None:
    rng = random.Random(seed)
    for i in range(count):
        x = rng.randint(1, W - 2)
        y = rng.randint(1, max_y)
        c = col_a if i % 3 == 0 else col_b
        arr[y, x, :3] = c
        if i % 9 == 0 and y > 2 and x > 2:
            # Tiny 1px twinkle cross
            dim = tuple(int(v * 0.65) for v in c)
            for dx, dy in [(-1, 0), (1, 0), (0, -1), (0, 1)]:
                arr[y + dy, x + dx, :3] = dim


def draw_aurora(arr: np.ndarray) -> None:
    """Pixel-dithered emerald-cyan-violet aurora borealis ribbon for frost backdrop."""
    bayer = np.tile(BAYER4, ((H + 3) // 4, (W + 3) // 4))[:H, :W]
    for x in range(W):
        wave = 16.0 + 7.5 * math.sin(x * 0.036 + 0.6) + 3.0 * math.sin(x * 0.085)
        band_h = 15.0 + 5.0 * math.cos(x * 0.025)
        for dy in range(int(band_h)):
            y = int(wave) - dy
            if y < 1 or y >= HORIZON_Y - 12:
                continue
            v = (1.0 - dy / band_h) ** 1.25
            shimmer = 0.6 + 0.4 * math.sin(x * 0.22 + dy * 0.18)
            a = v * shimmer * 0.62
            if a + bayer[y, x] * 0.30 > 0.20:
                if dy < 5:
                    col = np.array([104, 248, 198], dtype=np.float32)
                elif dy < 10:
                    col = np.array([86, 198, 242], dtype=np.float32)
                else:
                    col = np.array([154, 118, 224], dtype=np.float32)
                mix = min(0.68, a * 1.15)
                arr[y, x, :3] = (arr[y, x, :3] * (1.0 - mix) + col * mix).astype(np.uint8)


def draw_pixel_clouds(arr: np.ndarray, clouds: list[tuple[int, int, int, int]],
                      hi: tuple[int, int, int], mid: tuple[int, int, int],
                      sh: tuple[int, int, int], seed: int = 1) -> None:
    """Paint crisp 3-tone asymmetric sculpted SNES cumulus clouds."""
    rng = random.Random(seed)
    mask = np.zeros((H, W), dtype=np.int8)
    bayer = np.tile(BAYER4, ((H + 3) // 4, (W + 3) // 4))[:H, :W]
    for cx, cy, rx, ry in clouds:
        # Irregular towering cumulus puffs with flat sunlit tops and ruffled undersides
        puffs = [
            (cx - int(rx * 0.62), cy + int(ry * 0.25), int(rx * 0.36), int(ry * 0.56)),
            (cx - int(rx * 0.30), cy - int(ry * 0.12), int(rx * 0.42), int(ry * 0.88)),
            (cx + int(rx * 0.04), cy - int(ry * 0.30), int(rx * 0.40), int(ry * 0.98)),
            (cx + int(rx * 0.34), cy - int(ry * 0.04), int(rx * 0.38), int(ry * 0.78)),
            (cx + int(rx * 0.68), cy + int(ry * 0.28), int(rx * 0.32), int(ry * 0.48)),
            (cx - int(rx * 0.12), cy + int(ry * 0.20), int(rx * 0.58), int(ry * 0.52)),
            (cx + int(rx * 0.22), cy + int(ry * 0.24), int(rx * 0.48), int(ry * 0.46)),
        ]
        # Jitter puff positions slightly per cloud for organic hand-pixeled silhouettes
        puffs = [
            (px + rng.randint(-2, 2), py + rng.randint(-1, 1),
             max(3, prx + rng.randint(-2, 2)), max(2, pry + rng.randint(-1, 2)))
            for px, py, prx, pry in puffs
        ]
        flat_bot = cy + int(ry * 0.52)
        for px, py, prx, pry in puffs:
            for y in range(max(0, py - pry), min(HORIZON_Y, flat_bot + 1)):
                for x in range(max(0, px - prx), min(W, px + prx + 1)):
                    dx = (x - px) / prx
                    dy = (y - py) / pry
                    if dx * dx + dy * dy <= 1.0:
                        rel_y = (y - (cy - ry)) / max(1.0, (flat_bot - (cy - ry)))
                        # Sunlit top-left highlights with subtle Bayer dithering between tiers
                        v = rel_y + dx * 0.12 + bayer[y, x] * 0.18
                        if v < 0.42:
                            mask[y, x] = max(mask[y, x], 3)
                        elif v < 0.74:
                            mask[y, x] = max(mask[y, x], 2)
                        else:
                            mask[y, x] = max(mask[y, x], 1)
    for y in range(HORIZON_Y):
        for x in range(W):
            m = mask[y, x]
            if m == 3:
                arr[y, x, :3] = hi
            elif m == 2:
                arr[y, x, :3] = mid
            elif m == 1:
                arr[y, x, :3] = sh


def draw_mountain_ridge(arr: np.ndarray, base_y: int, height: float,
                        freq: float, phase: float, seed: int,
                        lit: tuple[int, int, int], mid: tuple[int, int, int],
                        sh: tuple[int, int, int], snow_cap: tuple[int, int, int] | None = None,
                        mesa: bool = False) -> None:
    """Paint shaded SNES mountain / mesa / hill silhouette with directional sun lighting."""
    rng = random.Random(seed)
    profile = np.zeros(W, dtype=np.float32)
    harm = [(freq, 1.0, phase), (freq * 2.13, 0.46, rng.uniform(0, 6.28)),
            (freq * 4.3, 0.20, rng.uniform(0, 6.28)), (freq * 8.7, 0.08, rng.uniform(0, 6.28))]
    for x in range(W):
        v = 0.0
        for f, amp, ph in harm:
            v += abs(math.sin(x * f + ph)) * amp if not mesa else math.sin(x * f + ph) * amp
        profile[x] = v
    profile = (profile - profile.min()) / max(1e-5, profile.max() - profile.min())
    if mesa:
        # Flatten top into stepped sandstone plateaus
        profile = np.where(profile > 0.62, 0.78 + (profile - 0.62) * 0.18,
                  np.where(profile > 0.35, 0.35 + (profile - 0.35) * 1.55, profile * 0.55))
    else:
        profile = profile ** 1.15
    ys = base_y - (profile * height).astype(np.int32)
    bayer = np.tile(BAYER4, ((H + 3) // 4, (W + 3) // 4))[:H, :W]

    # Precompute ridge spine x-offsets for sunlit left vs shadowed right facets
    slope = np.gradient(ys.astype(np.float32))
    for x in range(W):
        ty = max(4, int(ys[x]))
        peak_h = base_y - ty
        for y in range(ty, min(H, base_y + 1)):
            dy = y - ty
            # Facet lighting: rising slope faces left/sun -> lit; falling faces right -> shadow
            s = slope[x]
            facet_off = math.sin(x * 0.14 + dy * 0.11 + seed) * 0.35
            if snow_cap is not None and peak_h > height * 0.46 and dy < peak_h * 0.36 + 2.5 * math.sin(x * 0.27):
                c = snow_cap if (s + facet_off < 0.15) else tuple(max(0, v - 36) for v in snow_cap)
            elif mesa and (dy == 0 or dy == 1):
                c = lit
            elif mesa and (dy % 5 == 0):
                c = sh
            elif s + facet_off < -0.18:
                c = lit if dy < 4 + peak_h * 0.4 else mid
            elif s + facet_off > 0.16:
                c = sh
            else:
                c = mid
            # Subtle atmospheric fade near base
            base_t = max(0.0, (dy / max(1, peak_h)) - 0.55) / 0.45
            if base_t > 0 and base_t + bayer[y, x] * 0.5 > 0.65:
                c = tuple(int(c[k] * 0.84 + mid[k] * 0.16) for k in range(3))
            arr[y, x, :3] = c


def build_tile_strip(tile_paths: list[pathlib.Path], cols: int = 16, rows: int = 10, seed: int = 0) -> np.ndarray:
    rng = random.Random(seed)
    tiles = [np.array(load_rgba(p).resize((16, 16), Image.NEAREST)) for p in tile_paths if p.exists()]
    sheet = np.zeros((rows * 16, cols * 16, 3), dtype=np.float32)
    for r in range(rows):
        for c in range(cols):
            t = tiles[rng.randrange(len(tiles))][..., :3]
            if rng.random() < 0.4:
                t = t[:, ::-1, :]
            sheet[r * 16:(r + 1) * 16, c * 16:(c + 1) * 16] = t
    return sheet


def project_ground(arr: np.ndarray, tex: np.ndarray, y_start: int,
                   mul_rgb: tuple[float, float, float] = (1.0, 1.0, 1.0),
                   horizon_fog: tuple[int, int, int] = (0, 0, 0),
                   fog_strength: float = 0.28,
                   path_tex: np.ndarray | None = None,
                   path_center_fn=None, path_half_w: float = 0.0,
                   vignette_edge: float = 0.22) -> None:
    """True SNES Mode-7 style perspective scanline ground projection (nearest-neighbor crisp!)."""
    th, tw, _ = tex.shape
    span = H - y_start
    bayer = np.tile(BAYER4, ((H + 3) // 4, (W + 3) // 4))[:H, :W]
    for y in range(y_start, H):
        # Depth t in (0..1] from horizon to bottom of screen
        t = (y - y_start + 1.5) / (span + 1.5)
        # Perspective v coordinate compresses near horizon
        z = 1.0 / (0.19 + t * 0.81)
        v = int(z * 28.0) % th
        scale_x = 0.42 + (1.0 - t) * 1.18
        xs = np.arange(W, dtype=np.float32)
        u = (np.floor((xs - W * 0.5) * scale_x + tw * 0.5).astype(np.int32)) % tw
        row = tex[v, u].copy()

        # Optional curving dirt/cobble road band across arena
        if path_tex is not None and path_center_fn is not None and path_half_w > 0:
            pcx = path_center_fn(t)
            hw = path_half_w * (0.48 + t * 0.72)
            dist = np.abs(xs - pcx)
            pv = int(z * 28.0) % path_tex.shape[0]
            pu = (np.floor((xs - W * 0.5) * scale_x + path_tex.shape[1] * 0.5).astype(np.int32)) % path_tex.shape[1]
            prow = path_tex[pv, pu]
            # Crisp dithered feathered edge along road border
            edge = np.clip((hw - dist) / 6.0, 0.0, 1.0)
            use_p = (edge + bayer[y] * 0.48) > 0.48
            row[use_p] = prow[use_p]
            # Slight dark rim right at road border
            rim = (~use_p) & (dist < hw + 2.5)
            row[rim] *= 0.86

        # Apply biome color tuning
        row *= np.array(mul_rgb, dtype=np.float32)

        # Gentle atmospheric blend near horizon so ground meets skyline naturally
        ft = ((1.0 - t) ** 2.2) * fog_strength
        if ft > 0.01:
            row = row * (1.0 - ft) + np.array(horizon_fog, dtype=np.float32) * ft

        # Subtle depth darkening at extreme bottom & left/right frame corners
        ex = np.abs((xs - W * 0.5) / (W * 0.5))
        vig = 1.0 - vignette_edge * (ex ** 2.6) * (0.55 + 0.45 * t)
        if y == y_start:
            vig *= 0.72
        elif y == y_start + 1:
            vig *= 0.84
        row *= vig[:, None]
        arr[y, :, :3] = np.clip(row, 0, 255).astype(np.uint8)


def draw_water_band(arr: np.ndarray, y0: int, y1: int,
                    col_deep: tuple[int, int, int], col_mid: tuple[int, int, int],
                    col_glint: tuple[int, int, int], seed: int = 7,
                    moon_x: int | None = None) -> None:
    rng = random.Random(seed)
    for y in range(y0, y1):
        t = (y - y0) / max(1, y1 - y0 - 1)
        base = tuple(int(col_deep[k] * (1.0 - t) + col_mid[k] * t) for k in range(3))
        arr[y, :, :3] = base
        # Horizontal shimmer ripples
        for _ in range(9 + int(t * 10)):
            rx = rng.randint(0, W - 8)
            rw = rng.randint(3, 9 + int(t * 6))
            arr[y, rx:min(W, rx + rw), :3] = col_glint if rng.random() < 0.45 else col_mid
        if moon_x is not None:
            spread = int(5 + t * 14 + math.sin(y * 1.4) * 3)
            for rx in range(max(0, moon_x - spread), min(W, moon_x + spread), 2):
                if rng.random() < 0.75:
                    arr[y, rx:min(W, rx + 2), :3] = col_glint
    # Bank shadow edge
    arr[y0, :, :3] = (arr[y0, :, :3].astype(np.float32) * 0.65).astype(np.uint8)


def paste_sprite(canvas: Image.Image, spr: Image.Image, cx: int, bottom_y: int,
                 scale: float = 1.0, flip: bool = False, shadow: bool = True,
                 shadow_alpha: int = 88) -> None:
    s = spr.copy()
    if flip:
        s = s.transpose(Image.FLIP_LEFT_RIGHT)
    if abs(scale - 1.0) > 1e-3:
        nw = max(1, int(round(s.width * scale)))
        nh = max(1, int(round(s.height * scale)))
        s = s.resize((nw, nh), Image.NEAREST)
    x = cx - s.width // 2
    y = bottom_y - s.height
    if shadow:
        sh = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        dr = ImageDraw.Draw(sh)
        rx = max(3, int(s.width * 0.38))
        ry = max(2, int(rx * 0.25))
        dr.ellipse([cx - rx, bottom_y - ry, cx + rx, bottom_y + ry - 1],
                   fill=(6, 10, 20, shadow_alpha))
        canvas.alpha_composite(sh)
    canvas.alpha_composite(s, (x, y))


def add_dappled_sunbeams(canvas: Image.Image, beams: list[tuple[int, int, int]],
                         col=(255, 246, 198), alpha: int = 24) -> None:
    ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    dr = ImageDraw.Draw(ov)
    for x_top, w_top, dx_bot in beams:
        poly = [(x_top, 0), (x_top + w_top, 0),
                (x_top + w_top + dx_bot, H), (x_top + dx_bot - 6, H)]
        dr.polygon(poly, fill=(col[0], col[1], col[2], alpha))
    canvas.alpha_composite(ov)


def add_torch_glow(canvas: Image.Image, cx: int, cy: int, radius: int,
                   col=(255, 186, 84), max_alpha: int = 92) -> None:
    arr = np.array(canvas, dtype=np.float32)
    yy, xx = np.mgrid[0:H, 0:W]
    d = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2)
    m = d < radius
    t = ((1.0 - d[m] / radius) ** 2.0) * (max_alpha / 255.0)
    arr[m, :3] = np.clip(arr[m, :3] + np.array(col) * t[:, None], 0, 255)
    canvas.paste(Image.fromarray(arr.astype(np.uint8), "RGBA"))


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)

    # Load shared CC0 OpenRTP sprites
    tree0 = load_rgba(SPR / "tree_0.png")
    tree1 = load_rgba(SPR / "tree_1.png")
    tree2 = load_rgba(SPR / "tree_2.png")
    tree_snow = load_rgba(SPR / "tree_snow.png")
    pine0 = load_rgba(SPR / "pine_0.png")
    pine1 = load_rgba(SPR / "pine_1.png")
    bush = load_rgba(SPR / "bush.png")
    bush_plain = load_rgba(SPR / "bush_plain.png")
    rock0 = load_rgba(SPR / "rock_0.png")
    rock1 = load_rgba(SPR / "rock_1.png")
    rock2 = load_rgba(SPR / "rock_2.png")
    flowerbed = load_rgba(SPR / "flowerbed.png")
    crystal = load_rgba(SPR / "crystal.png")
    pillar = load_rgba(SPR / "pillar.png")
    ruin_arch = load_rgba(SPR / "ruin_arch.png")
    castle = load_rgba(SPR / "castle.png")
    temple = load_rgba(SPR / "temple.png")
    torch = load_rgba(SPR / "torch.png")
    house0 = load_rgba(SPR / "house_0.png")

    grass_tex = build_tile_strip([TIL / f"grass_{i}.png" for i in range(4)], seed=11)
    grass_dark_tex = build_tile_strip([TIL / "grass_dark.png", TIL / "grass_2.png", TIL / "grass_3.png"], seed=22)
    dirt_tex = build_tile_strip([TIL / "dirt.png"], seed=33)
    cobble_tex = build_tile_strip([TIL / "cobble.png"], seed=44)
    flag_tex = build_tile_strip([TIL / "flagstone.png"], seed=55)
    cave_tex = build_tile_strip([TIL / f"cave_floor_{i}.png" for i in range(4)], seed=66)
    sand_tile = load_rgba(TIL / "auto_sand.png").crop((0, 0, 16, 16))
    sand_tex = np.tile(np.array(sand_tile)[..., :3].astype(np.float32), (10, 16, 1))

    # Add subtle golden pixel variation to sand texture so ripples read crisply
    rng_s = np.random.default_rng(77)
    yy_s, xx_s = np.mgrid[0:sand_tex.shape[0], 0:sand_tex.shape[1]]
    ripple = np.sin(yy_s * 0.55 + np.sin(xx_s * 0.14) * 1.4) * 10.0
    sand_tex = np.clip(sand_tex + ripple[..., None] + rng_s.uniform(-4, 4, sand_tex.shape), 0, 255)

    # Snow ground texture (rich cool-blue shadowed snowdrifts, never flat white glare)
    snow_tex = np.zeros((160, 256, 3), dtype=np.float32)
    snow_tex[..., 0] = 176 + np.sin(yy_s * 0.4 + xx_s * 0.08) * 18
    snow_tex[..., 1] = 198 + np.sin(yy_s * 0.4 + xx_s * 0.08) * 17
    snow_tex[..., 2] = 228 + np.sin(yy_s * 0.4 + xx_s * 0.08) * 14
    snow_tex += rng_s.uniform(-6, 6, (160, 256, 1))
    snow_tex = np.clip(snow_tex, 0, 255)

    # ------------------------------------------------------------------ 1. MEADOW
    arr = dither_sky([
        (0.00, (46, 98, 178)),
        (0.42, (88, 152, 224)),
        (0.76, (158, 206, 240)),
        (1.00, (236, 232, 198)),
    ], 0, HORIZON_Y)
    draw_celestial(arr, 214, 21, 7, (255, 252, 224), (255, 236, 168), (255, 238, 186), 24)
    draw_pixel_clouds(arr, [(48, 18, 24, 9), (126, 14, 30, 10), (192, 28, 20, 7), (252, 19, 18, 7)],
                      (252, 252, 246), (218, 230, 244), (162, 186, 218), seed=1)
    draw_mountain_ridge(arr, HORIZON_Y - 8, 27, 0.022, 0.4, 101,
                        (138, 166, 202), (104, 134, 174), (78, 104, 146), snow_cap=(228, 238, 248))
    draw_mountain_ridge(arr, HORIZON_Y - 4, 15, 0.032, 1.8, 102,
                        (98, 154, 92), (72, 124, 72), (52, 96, 58))
    draw_water_band(arr, HORIZON_Y - 5, HORIZON_Y + 3, (56, 118, 182), (88, 158, 214), (210, 238, 252), seed=12, moon_x=214)
    project_ground(arr, grass_tex, HORIZON_Y + 2, mul_rgb=(0.94, 0.98, 0.88),
                   horizon_fog=(170, 204, 188), fog_strength=0.26,
                   path_tex=dirt_tex, path_center_fn=lambda t: 136 + math.sin(t * 2.4 - 0.5) * 28,
                   path_half_w=24, vignette_edge=0.22)
    im = Image.fromarray(arr, "RGBA")
    # Distant royal blue-spired fortress nestled cleanly on far hillside + lush Ansimuz treeline!
    ow_castle = load_rgba(SPR / "ow_castle_blue.png")
    paste_sprite(im, recolor_foliage_mist(ow_castle, (166, 198, 218), 0.24), 174, HORIZON_Y - 5, scale=1.0, shadow=False)
    for tx, sc, spr in [(18, 0.56, tree0), (42, 0.48, tree1), (66, 0.44, pine0), (96, 0.46, tree2),
                        (124, 0.55, bush), (198, 0.46, tree0), (224, 0.54, tree1), (250, 0.58, pine1)]:
        paste_sprite(im, recolor_foliage_mist(spr, (152, 188, 196), 0.28), tx, HORIZON_Y - 2, scale=sc, shadow=False)
    # Framing foreground oak/bushes/rocks (clean open combat lane, no floating planter boxes!)
    paste_sprite(im, tree0, 4, 96, scale=0.95)
    paste_sprite(im, tree1, 268, 98, scale=0.96, flip=True)
    paste_sprite(im, bush, 28, 79, scale=0.78)
    paste_sprite(im, bush_plain, 240, 81, scale=0.80)
    paste_sprite(im, rock1, 18, 152, scale=0.76)
    paste_sprite(im, rock0, 248, 154, scale=0.74)
    paste_sprite(im, bush, 6, 164, scale=0.88)
    im.save(OUT / "meadow.png")

    # ------------------------------------------------------------------ 2. FOREST
    arr = dither_sky([
        (0.00, (18, 46, 48)),
        (0.45, (34, 82, 74)),
        (0.82, (74, 134, 102)),
        (1.00, (142, 186, 132)),
    ], 0, HORIZON_Y)
    draw_mountain_ridge(arr, HORIZON_Y - 12, 32, 0.048, 0.3, 201,
                        (44, 88, 62), (28, 62, 46), (18, 42, 34))
    draw_mountain_ridge(arr, HORIZON_Y - 3, 22, 0.072, 2.1, 202,
                        (54, 108, 66), (34, 74, 48), (20, 48, 34))
    project_ground(arr, grass_dark_tex, HORIZON_Y, mul_rgb=(0.82, 0.92, 0.78),
                   horizon_fog=(46, 86, 62), fog_strength=0.40,
                   path_tex=dirt_tex, path_center_fn=lambda t: 132 + math.sin(t * 1.9 + 0.8) * 18,
                   path_half_w=20, vignette_edge=0.36)
    im = Image.fromarray(arr, "RGBA")
    # Dense layered deep woodland canopy wall
    for i, tx in enumerate(range(-4, W + 16, 18)):
        sp = [pine0, tree0, pine1, tree2, tree1][i % 5]
        mist_sp = recolor_foliage_mist(sp, (48, 92, 68), 0.42)
        paste_sprite(im, mist_sp, tx, HORIZON_Y - 1 + (i % 3) * 2, scale=0.68 + (i % 2) * 0.14, flip=(i % 2 == 1), shadow=False)
    for i, tx in enumerate([10, 34, 62, 104, 148, 188, 224, 256]):
        sp = [tree1, pine1, tree0, tree2][i % 4]
        paste_sprite(im, tint_image(sp, (0.84, 0.92, 0.80)), tx, HORIZON_Y + 7 + (i % 2) * 4,
                     scale=0.82 if (tx < 45 or tx > 220) else 0.64, flip=(i % 3 == 0))
    # Framing foreground massive trees, mossy stones & ferns
    paste_sprite(im, tint_image(tree0, (0.76, 0.86, 0.72)), -2, 114, scale=1.18)
    paste_sprite(im, tint_image(tree2, (0.76, 0.86, 0.72)), 272, 118, scale=1.20, flip=True)
    paste_sprite(im, bush, 26, 84, scale=0.82)
    paste_sprite(im, bush_plain, 244, 85, scale=0.82)
    paste_sprite(im, rock0, 14, 156, scale=0.85)
    paste_sprite(im, bush, 254, 162, scale=0.92)
    paste_sprite(im, bush_plain, 52, 79, scale=0.68)
    paste_sprite(im, bush, 208, 80, scale=0.68)
    add_dappled_sunbeams(im, [(38, 16, 36), (110, 22, 42), (184, 18, 34)], (240, 252, 186), alpha=20)
    im.save(OUT / "forest.png")

    # ------------------------------------------------------------------ 3. AMBER (Autumn Sunset)
    arr = dither_sky([
        (0.00, (76, 46, 98)),
        (0.32, (148, 74, 96)),
        (0.66, (218, 128, 86)),
        (1.00, (252, 202, 126)),
    ], 0, HORIZON_Y)
    draw_celestial(arr, 136, 44, 12, (255, 248, 208), (255, 206, 118), (255, 162, 92), 36)
    draw_pixel_clouds(arr, [(46, 22, 26, 7), (108, 14, 22, 6), (206, 20, 28, 8), (250, 32, 16, 5)],
                      (255, 214, 148), (222, 132, 104), (138, 72, 92), seed=3)
    draw_mountain_ridge(arr, HORIZON_Y - 5, 25, 0.025, 1.2, 301,
                        (182, 108, 92), (126, 72, 82), (82, 46, 68))
    draw_mountain_ridge(arr, HORIZON_Y - 1, 14, 0.042, 0.2, 302,
                        (168, 92, 54), (124, 64, 42), (84, 40, 34))
    project_ground(arr, grass_tex, HORIZON_Y, mul_rgb=(1.22, 0.72, 0.38),
                   horizon_fog=(214, 140, 88), fog_strength=0.32,
                   path_tex=cobble_tex, path_center_fn=lambda t: 138 + math.cos(t * 2.2) * 20,
                   path_half_w=20, vignette_edge=0.26)
    im = Image.fromarray(arr, "RGBA")
    aut_trees = [recolor_foliage_autumn(tree0, 0), recolor_foliage_autumn(tree1, 1), recolor_foliage_autumn(tree2, 0)]
    for i, tx in enumerate(range(6, W, 22)):
        sp = recolor_foliage_mist(aut_trees[i % 3], (202, 124, 84), 0.26)
        paste_sprite(im, sp, tx, HORIZON_Y + 2 + (i % 2) * 2, scale=0.52 + (i % 3) * 0.08, flip=(i % 2 == 1), shadow=False)
    paste_sprite(im, aut_trees[1], 2, 102, scale=1.02)
    paste_sprite(im, aut_trees[0], 268, 104, scale=1.04, flip=True)
    paste_sprite(im, recolor_foliage_autumn(bush, 0), 28, 82, scale=0.72)
    paste_sprite(im, recolor_foliage_autumn(bush, 1), 242, 83, scale=0.74)
    paste_sprite(im, rock1, 18, 155, scale=0.75)
    paste_sprite(im, recolor_foliage_autumn(bush, 1), 252, 160, scale=0.85)
    # Scattered fallen golden/crimson leaves across arena floor
    rng_l = random.Random(303)
    px_im = im.load()
    for _ in range(95):
        lx = rng_l.randint(6, W - 7)
        ly = rng_l.randint(HORIZON_Y + 4, H - 3)
        c = rng_l.choice([(228, 142, 52, 255), (196, 84, 46, 255), (242, 184, 72, 255)])
        px_im[lx, ly] = c
        if rng_l.random() < 0.45:
            px_im[lx + 1, ly] = c
    add_dappled_sunbeams(im, [(92, 24, -18), (144, 24, 22)], (255, 212, 134), alpha=18)
    im.save(OUT / "amber.png")

    # ------------------------------------------------------------------ 4. DUNES (Desert Mesas & Ruins)
    arr = dither_sky([
        (0.00, (44, 108, 186)),
        (0.45, (108, 168, 222)),
        (0.78, (206, 212, 206)),
        (1.00, (248, 218, 162)),
    ], 0, HORIZON_Y)
    draw_celestial(arr, 68, 20, 8, (255, 254, 232), (255, 234, 160), (255, 222, 148), 28)
    draw_pixel_clouds(arr, [(140, 16, 26, 6), (222, 22, 22, 5)],
                      (255, 248, 228), (232, 218, 198), (192, 178, 166), seed=4)
    draw_mountain_ridge(arr, HORIZON_Y - 4, 28, 0.024, 0.7, 401,
                        (218, 146, 94), (176, 108, 68), (124, 72, 48), mesa=True)
    draw_mountain_ridge(arr, HORIZON_Y + 1, 14, 0.036, 2.5, 402,
                        (236, 182, 114), (206, 146, 86), (160, 104, 58))
    project_ground(arr, sand_tex, HORIZON_Y, mul_rgb=(0.98, 0.88, 0.72),
                   horizon_fog=(236, 198, 144), fog_strength=0.34,
                   vignette_edge=0.24)
    im = Image.fromarray(arr, "RGBA")
    # Weathered ancient sandstone arch & broken pillars on horizon
    sand_arch = tint_image(ruin_arch, (1.18, 0.96, 0.72))
    sand_pil = tint_image(pillar, (1.16, 0.94, 0.70))
    paste_sprite(im, recolor_foliage_mist(sand_arch, (226, 184, 132), 0.25), 182, HORIZON_Y + 3, scale=0.82)
    paste_sprite(im, recolor_foliage_mist(sand_pil, (226, 184, 132), 0.22), 146, HORIZON_Y + 2, scale=0.68)
    paste_sprite(im, sand_pil, 22, 86, scale=0.88)
    paste_sprite(im, tint_image(rock2, (1.22, 0.92, 0.66)), 12, 148, scale=0.92)
    paste_sprite(im, tint_image(rock0, (1.20, 0.90, 0.65)), 256, 92, scale=0.96)
    paste_sprite(im, tint_image(rock1, (1.22, 0.94, 0.68)), 252, 156, scale=0.82)
    paste_sprite(im, tint_image(rock1, (1.18, 0.92, 0.68)), 76, HORIZON_Y + 5, scale=0.52)
    im.save(OUT / "dunes.png")

    # ------------------------------------------------------------------ 5. FROST (Aurora Alpine Peaks)
    arr = dither_sky([
        (0.00, (16, 26, 62)),
        (0.40, (28, 52, 108)),
        (0.76, (62, 108, 168)),
        (1.00, (148, 194, 228)),
    ], 0, HORIZON_Y)
    draw_stars(arr, 505, 42, HORIZON_Y - 18)
    draw_aurora(arr)
    draw_celestial(arr, 212, 22, 7, (240, 248, 255), (192, 222, 252), (128, 186, 246), 24)
    draw_mountain_ridge(arr, HORIZON_Y - 6, 36, 0.028, 0.9, 501,
                        (164, 196, 228), (94, 128, 174), (54, 78, 122), snow_cap=(236, 246, 255))
    draw_mountain_ridge(arr, HORIZON_Y - 2, 19, 0.044, 2.2, 502,
                        (134, 168, 208), (78, 108, 152), (44, 66, 106), snow_cap=(222, 238, 252))
    draw_water_band(arr, HORIZON_Y - 3, HORIZON_Y + 4, (56, 98, 152), (96, 152, 206), (214, 240, 255), seed=55, moon_x=212)
    project_ground(arr, snow_tex, HORIZON_Y + 3, mul_rgb=(0.90, 0.95, 1.02),
                   horizon_fog=(142, 186, 224), fog_strength=0.30,
                   vignette_edge=0.28)
    im = Image.fromarray(arr, "RGBA")
    for i, tx in enumerate([16, 40, 68, 106, 154, 196, 228, 254]):
        sp = recolor_foliage_mist(tree_snow, (144, 188, 224), 0.25)
        paste_sprite(im, sp, tx, HORIZON_Y + 1 + (i % 2) * 2, scale=0.52 + (i % 3) * 0.09, shadow=False)
    paste_sprite(im, tree_snow, 4, 98, scale=0.98)
    paste_sprite(im, tree_snow, 268, 100, scale=1.02, flip=True)
    paste_sprite(im, tint_image(crystal, (0.88, 1.04, 1.18)), 28, 86, scale=0.82)
    paste_sprite(im, tint_image(crystal, (0.88, 1.04, 1.18)), 244, 88, scale=0.78, flip=True)
    paste_sprite(im, tint_image(rock0, (0.78, 0.90, 1.12)), 16, 156, scale=0.78)
    paste_sprite(im, tint_image(crystal, (0.86, 1.02, 1.20)), 254, 158, scale=0.86)
    im.save(OUT / "frost.png")

    # ------------------------------------------------------------------ 6. FEN (Misty Emerald Bog)
    arr = dither_sky([
        (0.00, (24, 42, 48)),
        (0.45, (46, 76, 78)),
        (0.80, (86, 122, 114)),
        (1.00, (148, 178, 158)),
    ], 0, HORIZON_Y)
    draw_celestial(arr, 86, 24, 8, (226, 244, 222), (176, 210, 184), (132, 174, 150), 28)
    draw_pixel_clouds(arr, [(42, 18, 24, 6), (146, 24, 34, 7), (228, 16, 26, 6)],
                      (168, 194, 182), (118, 148, 142), (72, 102, 100), seed=6)
    draw_mountain_ridge(arr, HORIZON_Y - 6, 22, 0.026, 1.5, 601,
                        (76, 110, 102), (54, 84, 78), (36, 60, 58))
    draw_water_band(arr, HORIZON_Y - 6, HORIZON_Y + 6, (34, 68, 66), (56, 98, 88), (156, 198, 174), seed=66, moon_x=86)
    project_ground(arr, grass_dark_tex, HORIZON_Y + 5, mul_rgb=(0.66, 0.80, 0.70),
                   horizon_fog=(118, 152, 138), fog_strength=0.42,
                   path_tex=cave_tex, path_center_fn=lambda t: 136 + math.sin(t * 2.8) * 14,
                   path_half_w=26, vignette_edge=0.34)
    im = Image.fromarray(arr, "RGBA")
    # Sunken moss ruins & gnarled bog trees
    bog_arch = tint_image(ruin_arch, (0.72, 0.88, 0.78))
    paste_sprite(im, recolor_foliage_mist(bog_arch, (124, 158, 144), 0.36), 192, HORIZON_Y + 2, scale=0.72, shadow=False)
    for i, tx in enumerate([16, 48, 114, 148, 228, 256]):
        sp = recolor_foliage_mist(tint_image([tree2, pine0, tree1][i % 3], (0.68, 0.82, 0.74)), (120, 156, 140), 0.38)
        paste_sprite(im, sp, tx, HORIZON_Y + (i % 2) * 3, scale=0.58 + (i % 2) * 0.14, shadow=False)
    paste_sprite(im, tint_image(tree2, (0.58, 0.74, 0.66)), 2, 104, scale=1.02)
    paste_sprite(im, tint_image(pine1, (0.58, 0.74, 0.66)), 268, 104, scale=1.02)
    paste_sprite(im, tint_image(rock2, (0.68, 0.84, 0.76)), 24, 88, scale=0.72)
    paste_sprite(im, tint_image(pillar, (0.68, 0.84, 0.76)), 244, 92, scale=0.75)
    paste_sprite(im, tint_image(bush_plain, (0.62, 0.80, 0.68)), 14, 158, scale=0.88)
    paste_sprite(im, tint_image(rock0, (0.66, 0.82, 0.74)), 254, 160, scale=0.82)
    # Soft drifting horizontal marsh mist band
    mist = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    md = ImageDraw.Draw(mist)
    for y in range(HORIZON_Y - 4, HORIZON_Y + 14):
        a = int(44 * (1.0 - abs(y - (HORIZON_Y + 4)) / 10.0))
        if a > 0:
            md.line([(0, y), (W, y)], fill=(176, 212, 194, a))
    im.alpha_composite(mist)
    im.save(OUT / "fen.png")

    # ------------------------------------------------------------------ 7. HEATH (Highland Moor & Temple)
    arr = dither_sky([
        (0.00, (48, 42, 92)),
        (0.38, (94, 78, 134)),
        (0.74, (164, 132, 156)),
        (1.00, (226, 188, 158)),
    ], 0, HORIZON_Y)
    draw_celestial(arr, 200, 24, 7, (255, 244, 218), (238, 206, 162), (218, 174, 148), 24)
    draw_pixel_clouds(arr, [(54, 20, 28, 7), (138, 16, 24, 6), (242, 24, 22, 6)],
                      (238, 210, 196), (178, 144, 164), (110, 88, 126), seed=7)
    draw_mountain_ridge(arr, HORIZON_Y - 4, 30, 0.024, 2.0, 701,
                        (134, 114, 142), (88, 76, 108), (56, 50, 78))
    draw_mountain_ridge(arr, HORIZON_Y, 16, 0.038, 0.5, 702,
                        (108, 114, 94), (76, 84, 72), (52, 58, 54))
    project_ground(arr, grass_dark_tex, HORIZON_Y, mul_rgb=(0.86, 0.84, 0.72),
                   horizon_fog=(158, 138, 144), fog_strength=0.30,
                   path_tex=flag_tex, path_center_fn=lambda t: 136.0,
                   path_half_w=28, vignette_edge=0.28)
    im = Image.fromarray(arr, "RGBA")
    # Ancient highland sanctuary & weathered standing stones
    paste_sprite(im, recolor_foliage_mist(temple, (162, 138, 150), 0.25), 136, HORIZON_Y + 2, scale=0.46, shadow=False)
    for tx, sc in [(26, 0.55), (56, 0.48), (212, 0.50), (242, 0.58)]:
        paste_sprite(im, recolor_foliage_mist(pine0, (144, 124, 140), 0.28), tx, HORIZON_Y + 1, scale=sc, shadow=False)
    paste_sprite(im, tint_image(ruin_arch, (0.94, 0.88, 0.92)), 24, 86, scale=0.78)
    paste_sprite(im, tint_image(pillar, (0.94, 0.88, 0.92)), 244, 88, scale=0.82)
    paste_sprite(im, rock2, 12, 154, scale=0.88)
    paste_sprite(im, rock0, 256, 156, scale=0.84)
    im.save(OUT / "heath.png")

    # ------------------------------------------------------------------ 8. CASTLE_FIELD (Grand Boss Courtyard!)
    arr = dither_sky([
        (0.00, (12, 16, 44)),
        (0.38, (28, 32, 78)),
        (0.74, (66, 56, 114)),
        (1.00, (128, 86, 128)),
    ], 0, HORIZON_Y)
    draw_stars(arr, 808, 56, HORIZON_Y - 16)
    draw_celestial(arr, 198, 22, 10, (255, 248, 226), (232, 218, 186), (178, 146, 206), 34)
    draw_pixel_clouds(arr, [(54, 24, 30, 7), (238, 30, 24, 6)],
                      (146, 116, 158), (92, 74, 122), (48, 42, 82), seed=8)
    draw_mountain_ridge(arr, HORIZON_Y - 4, 34, 0.027, 0.3, 801,
                        (96, 84, 126), (56, 52, 88), (32, 30, 58))
    draw_mountain_ridge(arr, HORIZON_Y, 15, 0.052, 1.4, 802,
                        (62, 60, 88), (40, 40, 64), (24, 24, 44))
    project_ground(arr, flag_tex, HORIZON_Y, mul_rgb=(0.76, 0.78, 0.90),
                   horizon_fog=(88, 72, 108), fog_strength=0.28,
                   path_tex=cobble_tex, path_center_fn=lambda t: 136.0,
                   path_half_w=34, vignette_edge=0.34)
    im = Image.fromarray(arr, "RGBA")
    # Towering moonlit Elmswick Castle centered on horizon (full spire visible under starry sky!)
    cas = tint_image(castle, (0.86, 0.84, 0.96))
    paste_sprite(im, cas, 136, HORIZON_Y + 5, scale=0.56, shadow=False)
    # Stone battlement railing along courtyard edge
    dr = ImageDraw.Draw(im)
    for rx in range(0, W, 10):
        if 102 < rx < 164:
            continue
        dr.rectangle([rx, HORIZON_Y - 2, rx + 7, HORIZON_Y + 3], fill=(78, 82, 108, 255), outline=(28, 30, 48, 255))
        dr.line([(rx + 1, HORIZON_Y - 1), (rx + 6, HORIZON_Y - 1)], fill=(134, 138, 168, 255))
    # Grand stone pillars + glowing brass braziers flanking the boss arena
    for px_c, py_b, sc in [(26, 82, 0.88), (246, 82, 0.88), (76, 74, 0.70), (196, 74, 0.70)]:
        paste_sprite(im, tint_image(pillar, (0.82, 0.82, 0.96)), px_c, py_b, scale=sc)
        paste_sprite(im, torch, px_c, py_b - int(pillar.height * sc * 0.78), scale=sc * 0.85, shadow=False)
        add_torch_glow(im, px_c, py_b - int(pillar.height * sc * 0.92), int(28 * sc), (255, 168, 74), 96)
    # Warm golden light spilling from castle gate & towers
    add_torch_glow(im, 136, HORIZON_Y - 4, 24, (255, 178, 82), 68)
    add_torch_glow(im, 118, HORIZON_Y - 22, 14, (255, 194, 96), 52)
    add_torch_glow(im, 154, HORIZON_Y - 22, 14, (255, 194, 96), 52)
    im.save(OUT / "castle_field.png")

    # Build rich 256x192 (tiled/paired cleanly as 512x192) SNES twilight panorama for Title & Intro!
    # Keep 512x192 aspect so drawIntroScreen & drawTitleScreen both get razor-sharp 1:1 dithered pixels.
    t_arr = np.zeros((192, 272, 4), dtype=np.uint8)
    sky_full = dither_sky([
        (0.00, (10, 14, 42)),
        (0.28, (22, 26, 74)),
        (0.56, (48, 36, 98)),
        (0.76, (108, 48, 96)),
        (0.90, (186, 86, 78)),
        (1.00, (242, 152, 86)),
    ], 0, 168)
    # Harvest full moon with ordered-dither aura on right sky flank (clear of center logo!)
    draw_celestial(sky_full, 226, 42, 11, (255, 246, 206), (255, 212, 134), (214, 148, 178), 32)
    # Soft violet-lit drifting twilight clouds
    draw_pixel_clouds(sky_full, [(44, 48, 28, 7), (190, 62, 22, 6), (244, 72, 20, 5), (86, 84, 24, 6)],
                      (146, 108, 156), (92, 66, 118), (54, 40, 82), seed=77)
    # Twinkling pinpoint starfield in deep upper indigo sky
    srng = np.random.default_rng(765)
    for _ in range(52):
        sx = int(srng.integers(4, 268))
        sy = int(srng.integers(4, 106))
        if (sx - 226) ** 2 + (sy - 42) ** 2 < 24 ** 2:
            continue
        br = int(srng.integers(150, 255))
        sky_full[sy, sx] = (br, min(255, br + 4), 255, 255)
    # Three receding sculpted mountain ridge planes — solidly grounded down to y=168 (no sky peeking beneath!)
    # Distant illuminated royal Lufia castle seated RIGHT behind the mid-range ridge saddle so the dark cliff hugs its base!
    t_im = Image.fromarray(sky_full, "RGBA")
    draw_mountain_ridge(sky_full, 134, 42, 0.024, 0.6, 701,
                        (96, 68, 118), (66, 48, 94), (44, 34, 70))
    sky_full[134:, :, :3] = (44, 34, 70)
    t_im = Image.fromarray(sky_full, "RGBA")
    t_castle = load_rgba(SPR / "ow_castle_blue.png")
    t_castle_night = tint_image(t_castle, (0.50, 0.48, 0.76))
    paste_sprite(t_im, t_castle_night, 48, 134, scale=0.88, shadow=False)
    add_torch_glow(t_im, 48, 120, 22, (255, 192, 92), 70)
    sky_full = np.array(t_im, dtype=np.uint8)
    draw_mountain_ridge(sky_full, 148, 28, 0.036, 2.2, 702,
                        (58, 44, 86), (38, 32, 66), (26, 24, 50))
    sky_full[148:, :, :3] = (26, 24, 50)
    draw_mountain_ridge(sky_full, 162, 16, 0.052, 4.1, 703,
                        (30, 28, 52), (18, 20, 38), (14, 16, 30))
    sky_full[162:, :, :3] = (14, 16, 30)
    t_im = Image.fromarray(sky_full, "RGBA")
    # Soft warm twilight mist glow along upper horizon behind mountains
    add_torch_glow(t_im, 136, 164, 100, (255, 140, 72), 46)
    # Pad cleanly to 256x192 with dense silhouetted Ansimuz conifer pine treeline anchoring above Route 765
    t_out = Image.new("RGBA", (256, 192), (12, 14, 26, 255))
    t_out.paste(t_im.crop((8, 0, 264, 168)), (0, 0))
    for i, tx in enumerate(range(-4, 264, 12)):
        ps = pine0 if (i % 2 == 0) else pine1
        p_sil = tint_image(ps, (0.16, 0.22, 0.34))
        paste_sprite(t_out, p_sil, tx, 184 + (i % 4) * 2, scale=0.44 + (i % 3) * 0.08, shadow=False)
    t_out.save(ROOT / "assets" / "ui" / "ridge_sky.png")

    # Build a crisp contact sheet of all 8 new backdrops for visual review
    names = ["amber", "castle_field", "dunes", "fen", "forest", "frost", "heath", "meadow"]
    sheet = Image.new("RGBA", (4 * W, 2 * (H + 16)), (12, 14, 22, 255))
    sdr = ImageDraw.Draw(sheet)
    for i, nm in enumerate(names):
        b = Image.open(OUT / f"{nm}.png").convert("RGBA")
        ox, oy = (i % 4) * W, (i // 4) * (H + 16)
        sheet.paste(b, (ox, oy + 16))
        sdr.text((ox + 6, oy + 3), f"{nm}.png ({b.width}x{b.height})", fill=(255, 232, 150, 255))
    pathlib.Path("/tmp/eval_art").mkdir(parents=True, exist_ok=True)
    sheet.save("/tmp/eval_art/new_backdrops.png")
    print(f"[backdrops] Generated 8 native {W}x{H} SNES backdrops -> {OUT}")


if __name__ == "__main__":
    main()
