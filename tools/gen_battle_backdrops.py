#!/usr/bin/env python3
"""Bake the dungeon + sea + town battle backdrops into plain static PNGs.

The game used to *procedurally redraw* these backgrounds every frame in
src/battle.cpp (hundreds of tile/rectangle draws, per-tile hashing and sinf
calls per frame).  That was the CPU hog.  These backgrounds are now simple
272x168 SNES-style images -- exactly like the overworld backdrops in
assets/backdrops/ (meadow.png, forest.png, ...) -- generated ONCE here,
offline, and blitted with a single DrawTexturePro per frame at runtime.

Stdlib only (no PIL): pixels are built in memory and written as
IHDR + IDAT + IEND PNGs (RGBA8, no text chunks, no trailing data).
Deterministic: re-running produces byte-identical files.

    python3 tools/gen_battle_backdrops.py

Verify the results (and that battle.cpp stays a single blit) with:

    python3 tools/check_backdrops.py
"""

import random
import struct
import zlib
from pathlib import Path

W, H = 272, 168  # native SNES backdrop size, matches assets/backdrops/*.png
OUT = Path(__file__).resolve().parent.parent / "assets" / "backdrops"


# ---------------------------------------------------------------- canvas
def shade(c, f):
    return tuple(max(0, min(255, int(v * f))) for v in c)


class Canvas:
    def __init__(self):
        self.px = bytearray(W * H * 4)

    def set(self, x, y, c):
        if 0 <= x < W and 0 <= y < H:
            i = (y * W + x) * 4
            self.px[i:i + 4] = bytes((c[0], c[1], c[2], 255))

    def get(self, x, y):
        i = (y * W + x) * 4
        return tuple(self.px[i:i + 3])

    def rect(self, x, y, w, h, c):
        for yy in range(y, y + h):
            for xx in range(x, x + w):
                self.set(xx, yy, c)

    def darken_rows(self, y0, y1, f):
        for y in range(y0, min(y1, H)):
            for x in range(W):
                self.set(x, y, shade(self.get(x, y), f))

    def speckle(self, rng, n, y0, y1, colors, size=1):
        for _ in range(n):
            x, y = rng.randrange(W), rng.randrange(y0, y1)
            self.rect(x, y, size, size, rng.choice(colors))


def write_png(path, cv):
    def chunk(tag, data):
        return (struct.pack(">I", len(data)) + tag + data
                + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))

    raw = b"".join(b"\x00" + bytes(cv.px[y * W * 4:(y + 1) * W * 4]) for y in range(H))
    png = (b"\x89PNG\r\n\x1a\n"
           + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 6, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(raw, 9))
           + chunk(b"IEND", b""))
    path.write_bytes(png)
    print(f"wrote {path.relative_to(OUT.parent.parent)} ({len(png)} bytes)")


# ---------------------------------------------------------------- dungeon
WALL_H, BAND_H = 60, 14
FLOOR_Y = WALL_H + BAND_H

THEMES = [
    # name        seed  wall            floor           band    prop       extra
    ("mossy",      101, (52, 64, 44),   (88, 102, 70),  "water", "natural",  "vines"),
    ("rooted",     202, (58, 50, 44),   (96, 84, 68),   "none",  "natural",  "vines"),
    ("amber",      303, (74, 60, 42),   (108, 92, 64),  "none",  "natural",  ""),
    ("mire",       404, (44, 56, 50),   (74, 90, 74),   "water", "natural",  "vines"),
    ("heath",      505, (66, 58, 70),   (100, 94, 84),  "none",  "masonry",  ""),
    ("frost",      606, (52, 68, 94),   (90, 110, 134), "water", "crystal",  ""),
    ("sunscorch",  707, (88, 68, 48),   (118, 98, 72),  "lava2", "natural",  ""),
    ("crypt",      808, (56, 50, 78),   (84, 78, 104),  "none",  "masonry",  "bars"),
    ("crystal",    909, (54, 52, 92),   (88, 84, 122),  "water", "crystal",  ""),
    ("sanctum",    111, (92, 84, 68),   (122, 112, 90), "none",  "masonry",  "banners+statue"),
    ("volcano",    222, (78, 46, 42),   (104, 68, 60),   "lava",  "natural",  ""),
    ("mine",       333, (64, 54, 44),   (100, 84, 64),  "rail",  "mine",     ""),
]


def draw_brick_wall(cv, rng, wall):
    dark, lite = shade(wall, 0.62), shade(wall, 1.22)
    cv.rect(0, 0, W, WALL_H, wall)
    for by in range(0, WALL_H, 8):  # brick courses
        cv.rect(0, by, W, 1, dark)
        off = 8 if (by // 8) % 2 else 0
        for bx in range(-off, W, 16):
            cv.rect(bx, by, 1, 8, dark)
            if rng.random() < 0.3:  # per-brick shade jitter
                cv.rect(bx + 1, by + 1, 15, 7, shade(wall, rng.uniform(0.85, 1.15)))
    cv.speckle(rng, 500, 0, WALL_H, [dark, lite])


def draw_band(cv, rng, kind):
    y = WALL_H
    if kind in ("lava", "lava2"):
        deep, mid, hot = ((128, 22, 12), (222, 74, 18), (255, 206, 78)) if kind == "lava" \
            else ((148, 54, 16), (218, 114, 34), (255, 218, 112))
        cv.rect(0, y, W, BAND_H, deep)
        for _ in range(46):  # molten blobs, baked static
            cv.rect(rng.randrange(W - 10), y + rng.randrange(BAND_H - 2),
                    rng.randrange(4, 12), 2, mid)
        for _ in range(16):
            cv.rect(rng.randrange(W - 5), y + rng.randrange(BAND_H - 2), 4, 1, hot)
        cv.speckle(rng, 70, y, y + BAND_H, [shade(deep, 0.6), mid])
    elif kind == "water":
        cv.rect(0, y, W, BAND_H, (26, 60, 96))
        for _ in range(38):  # still shimmer dashes (static image, no per-frame sinf)
            cv.rect(rng.randrange(W - 12), y + 2 + rng.randrange(BAND_H - 4),
                    rng.randrange(5, 12), 1, (130, 185, 235))
        cv.rect(0, y, W, 2, (10, 18, 30))
        cv.rect(0, y + BAND_H - 2, W, 2, (12, 24, 38))
    elif kind == "rail":
        cv.rect(0, y, W, BAND_H, (44, 34, 28))
        for x in range(0, W, 8):
            cv.rect(x, y + 1, 3, BAND_H - 2, (96, 68, 44))
        steel = (176, 186, 202)
        cv.rect(0, y + 2, W, 2, steel)
        cv.rect(0, y + BAND_H - 4, W, 2, steel)
        cv.rect(0, y, W, 1, (18, 14, 12))
    else:  # plain rock lip
        cv.rect(0, y, W, BAND_H, shade((70, 64, 58), 0.8))
        for x in range(W):
            cv.rect(x, y + BAND_H - 1 - rng.randrange(3), 1, 3, (30, 26, 24))


def draw_floor(cv, rng, floor):
    # Perspective checker rows: short/narrow at the back wall, tall/wide up front.
    row_hs = [6, 8, 10, 14, 18, 24, 34, 60]
    y, row = FLOOR_Y, 0
    lite, dark = shade(floor, 1.08), shade(floor, 0.86)
    while y < H:
        rh = min(row_hs[min(row, len(row_hs) - 1)], H - y)
        tw = 16 << (row // 2)  # tile width grows toward the viewer
        off = (tw // 2) if row % 2 else 0
        x = -off
        col = 0
        while x < W:
            c = lite if (col + row) % 2 == 0 else dark
            if rng.random() < 0.18:
                c = shade(c, rng.uniform(0.88, 1.08))
            cv.rect(max(x, 0), y, min(x + tw, W) - max(x, 0), rh, c)
            x += tw
            col += 1
        cv.rect(0, y, W, 1, shade(floor, 0.5))  # mortar line
        y += rh
        row += 1
    cv.speckle(rng, 150, FLOOR_Y, H, [shade(floor, 0.78), shade(floor, 1.18)], size=2)
    cv.darken_rows(FLOOR_Y, FLOOR_Y + 12, 0.78)  # contact shadow at the back wall


def draw_pillar(cv, cx, base_y, color):
    lite, dark = shade(color, 1.25), shade(color, 0.6)
    cv.rect(cx - 6, 6, 12, base_y - 6, color)
    cv.rect(cx - 8, 6, 16, 5, lite)            # capital
    cv.rect(cx - 8, base_y - 5, 16, 5, lite)   # base
    cv.rect(cx - 6, 6, 2, base_y - 6, lite)
    cv.rect(cx + 4, 6, 2, base_y - 6, dark)


def draw_crystal(cv, cx, base_y, h, color):
    lite, dark = shade(color, 1.3), shade(color, 0.65)
    for dy in range(h):
        half = max(1, int(5 * (1 - dy / h)))
        cv.rect(cx - half, base_y - dy, half * 2, 1, color if dy % 3 else lite)
    cv.rect(cx, base_y - h, 1, 2, lite)
    cv.rect(cx - 5, base_y - 2, 3, 2, dark)
    cv.rect(cx + 3, base_y - 2, 3, 2, dark)


def draw_boulder(cv, cx, base_y, color, rng):
    dark = shade(color, 0.7)
    for dx, dy, w, h in [(0, 0, 20, 10), (-6, -3, 12, 8), (5, -2, 10, 7)]:
        cv.rect(cx + dx - w // 2, base_y + dy - h, w, h, dark)
        cv.rect(cx + dx - w // 2, base_y + dy - h, w, 2, shade(color, 1.1))
    cv.speckle(rng, 12, base_y - 12, base_y, [dark])


def draw_torch(cv, cx, y):
    cv.rect(cx - 1, y + 6, 2, 9, (96, 64, 36))          # stick
    cv.rect(cx - 3, y + 4, 6, 3, (52, 40, 30))          # sconce cup
    flame = [(0, -6, 2, 3, (255, 206, 78)), (-2, -3, 6, 4, (255, 140, 40)),
             (-1, -1, 4, 3, (255, 190, 70))]
    for dx, dy, w, h, c in flame:                        # static flame pixels
        cv.rect(cx + dx, y + dy, w, h, c)


def dungeon_backdrop(name, seed, wall, floor, band, prop, extra):
    rng = random.Random(seed)
    cv = Canvas()
    draw_brick_wall(cv, rng, wall)
    draw_band(cv, rng, band)
    draw_floor(cv, rng, floor)

    if prop == "masonry":
        for px in (24, 80, 192, 248):
            draw_pillar(cv, px, WALL_H + 2, shade(wall, 1.35))
        arch = shade(wall, 0.72)
        cv.rect(96, 10, 80, 8, arch)                     # arch beam
        cv.rect(96, 10, 6, WALL_H - 10, arch)
        cv.rect(170, 10, 6, WALL_H - 10, arch)
        if "statue" in extra:
            cv.rect(131, 44, 10, 18, (214, 202, 172))
            cv.rect(133, 34, 6, 10, (226, 214, 186))
            cv.rect(134, 30, 4, 4, (226, 214, 186))
            cv.rect(128, 60, 16, 3, (176, 162, 132))
        if "banners" in extra:
            for bx in (52, 220):
                cv.rect(bx - 5, 14, 10, 26, (138, 26, 38))
                cv.rect(bx - 1, 20, 2, 14, (242, 212, 122))
        if "bars" in extra:
            for ax in (52, 220):
                cv.rect(ax - 9, 20, 18, 26, (10, 10, 18))
                for bx in range(-6, 7, 4):
                    cv.rect(ax + bx, 20, 2, 26, (118, 126, 144))
    elif prop == "crystal":
        tint = (168, 130, 235) if name == "crystal" else (150, 205, 245)
        for cx, h in [(24, 20), (94, 26), (136, 18), (180, 24), (250, 20)]:
            draw_crystal(cv, cx, WALL_H + 2, h, tint)
    elif prop == "mine":
        for bx in (22, 86, 186, 250):
            cv.rect(bx - 4, 0, 8, WALL_H + 2, (98, 66, 38))
            cv.rect(bx - 4, 0, 2, WALL_H + 2, (138, 98, 58))
            cv.rect(bx + 2, 0, 2, WALL_H + 2, (56, 36, 20))
        cv.rect(0, 10, W, 6, (84, 56, 32))
        cv.rect(0, 10, W, 1, (132, 94, 54))
    else:  # natural cavern
        for cx in (24, 108, 166, 250):
            draw_boulder(cv, cx, WALL_H + 2, shade(floor, 0.9), rng)
        if "vines" in extra:
            vc = (44, 104, 56) if name != "rooted" else (88, 66, 44)
            for vx in range(14, W, 29):
                vh = 14 + rng.randrange(22)
                cv.rect(vx, 0, 2, vh, vc)
                cv.rect(vx + 2, 4, 1, max(1, vh - 6), shade(vc, 0.75))

    cv.darken_rows(0, 6, 0.5)    # vaulted ceiling shadow
    cv.darken_rows(6, 12, 0.72)
    cv.darken_rows(12, 18, 0.88)
    if "banners" not in extra and "bars" not in extra:
        # (Sanctum banners / Crypt bars occupy the torch spots in those themes.)
        draw_torch(cv, 46, 30)
        draw_torch(cv, 226, 30)
    return cv


# ---------------------------------------------------------------- sea
def sea_backdrop():
    rng = random.Random(4242)
    cv = Canvas()
    horizon = 58
    # Twilight sky in flat SNES bands.
    for y, c in [(0, (10, 18, 46)), (16, (16, 30, 68)), (32, (22, 44, 90)), (46, (28, 56, 108))]:
        cv.rect(0, y, W, 16 if y < 46 else horizon - y, c)
    for _ in range(34):  # stars (static pixels)
        cv.rect(rng.randrange(W), rng.randrange(4, 46), 1, 1, (225, 240, 255))
    # Crescent moon.
    mx, my = 120, 24
    for dy in range(-8, 9):
        for dx in range(-8, 9):
            if dx * dx + dy * dy <= 64:
                cv.set(mx + dx, my + dy, (244, 248, 255))
            if (dx - 3) ** 2 + (dy + 2) ** 2 <= 49:
                cv.set(mx + dx, my + dy, (16, 30, 68))
    # Distant sea-stack islands.
    for base_x, top_x, hgt in [(14, 36, 12), (168, 192, 9)]:
        for dy in range(hgt):
            half = int((base_x + 42 - top_x) * (1 - dy / hgt) / 2) + 2
            cv.rect(top_x - half + 20, horizon - dy, half * 2, 1, (16, 30, 62))
    # Ocean.
    for y, c in [(horizon, (16, 48, 96)), (84, (12, 38, 80)), (112, (9, 30, 66)), (140, (8, 26, 58))]:
        cv.rect(0, y, W, (84 if y == horizon else 28 if y < 140 else H - y), c)
    for row in range(9):  # moonlight shimmer path (static)
        wy = horizon + 4 + row * 11
        if wy >= H:
            break
        w = 10 + row * 3
        cv.rect(mx - w // 2 + rng.randrange(-3, 4), wy, w, 2, (150, 200, 245))
    for band in range(7):  # wave crests (static dashes)
        wy = horizon + 8 + band * 14
        if wy >= H:
            break
        crest = (68, 138, 198) if band % 2 == 0 else (44, 102, 162)
        for x in range(0, W, 28):
            xx = x + (band * 7) % 28
            cv.rect(xx, wy, 14, 2, crest)
            cv.rect(xx + 3, wy - 1, 8, 1, (158, 214, 248))
    # Launch deck on the right, where the party stands (screen x>=148 + 8px bleed).
    deck_x, deck_y = 156, 80
    cv.rect(deck_x - 6, deck_y + 10, W - deck_x + 14, H - deck_y, (4, 12, 30))
    cv.rect(deck_x - 3, deck_y - 3, W - deck_x + 12, 6, (38, 76, 132))
    cv.rect(deck_x - 3, deck_y - 3, W - deck_x + 12, 2, (126, 178, 230))
    cv.rect(deck_x, deck_y + 3, W - deck_x + 10, H - deck_y, (102, 70, 44))
    for py in range(deck_y + 9, H, 9):
        cv.rect(deck_x, py, W - deck_x + 10, 1, (68, 44, 26))
    cv.rect(deck_x - 3, deck_y - 3, 4, H - deck_y + 4, (46, 86, 144))
    for fy in range(deck_y + 6, H, 12):  # wake foam at the hull edge
        cv.rect(deck_x - 7 + rng.randrange(-2, 3), fy, 4, 2, (205, 236, 255))
    cv.darken_rows(0, 8, 0.8)
    return cv


def town_backdrop():
    """Town-square battle backdrop (town battles previously reused meadow.png)."""
    rng = random.Random(777)
    cv = Canvas()
    # Day sky in flat bands, pixel clouds, sun.
    for y, c in [(0, (92, 168, 232)), (12, (110, 184, 240)), (24, (134, 202, 248))]:
        cv.rect(0, y, W, 12, c)
    cv.rect(0, 36, W, 12, (160, 216, 252))
    for cx, cy in [(30, 12), (146, 8), (208, 16)]:
        for dx, dy, w, h in [(0, 0, 26, 6), (6, -3, 14, 4), (3, 5, 20, 3)]:
            cv.rect(cx + dx, cy + dy, w, h, (248, 252, 255))
    for dy in range(-6, 7):
        for dx in range(-6, 7):
            if dx * dx + dy * dy <= 36:
                cv.set(246 + dx, 13 + dy, (255, 232, 120))
    cv.rect(0, 42, W, 8, (96, 84, 76))  # distant roofline
    # Three house fronts with pitched roofs, windows and doors.
    houses = [(6, 86, (232, 214, 178), (168, 52, 40), True),
              (98, 76, (214, 196, 168), (96, 72, 52), True),
              (182, 86, (238, 222, 190), (52, 96, 128), False)]
    for hx, hw, wallc, roofc, timber in houses:
        base_y = 94
        cv.rect(hx, 54, hw, base_y - 54, wallc)
        cx = hx + hw // 2
        for i in range(20):  # pitched roof widening downward
            half = 4 + i * 2
            cv.rect(cx - half, 34 + i, half * 2, 1, roofc)
        cv.rect(cx - 2, 27, 5, 8, shade(wallc, 0.8))  # chimney
        if timber:
            cv.rect(hx + 2, 54, 3, base_y - 54, (96, 72, 52))
            cv.rect(hx + hw - 5, 54, 3, base_y - 54, (96, 72, 52))
            cv.rect(hx, 68, hw, 3, (96, 72, 52))
        for wx in (hx + 10, hx + hw - 20):  # windows
            cv.rect(wx, 62, 10, 12, (52, 64, 84))
            cv.rect(wx, 62, 10, 2, (200, 220, 240))
            cv.rect(wx + 4, 62, 2, 12, (200, 220, 240))
        cv.rect(cx - 6, base_y - 20, 12, 20, (110, 76, 46))  # door
        cv.rect(cx - 6, base_y - 20, 12, 2, (140, 100, 62))
        cv.rect(cx + 3, base_y - 10, 2, 2, (230, 200, 110))
    # Cobblestone square: perspective rows of stones over dark gaps.
    y, row = 94, 0
    while y < H:
        rh = min([6, 8, 10, 14, 18, 24, 40][min(row, 6)], H - y)
        cv.rect(0, y, W, rh, (72, 66, 60))
        sw = 14 + row * 3
        x = -((row * 7) % sw)
        while x < W:
            c = shade((150, 142, 128), rng.uniform(0.82, 1.12))
            cv.rect(max(x + 1, 0), y + 1, min(x + sw - 1, W) - max(x + 1, 0), rh - 2, c)
            x += sw
        y += rh
        row += 1
    cv.speckle(rng, 160, 94, H, [(120, 112, 100), (178, 170, 152)], size=2)
    # Market stall in the right foreground: striped awning, posts, crates.
    sx = 196
    for i in range(6):
        half = 14 + i * 3
        stripe = (192, 60, 48) if (i % 2 == 0) else (240, 236, 224)
        cv.rect(sx + 34 - half, 114 + i, half * 2, 1, stripe)
    cv.rect(sx + 4, 120, 3, 34, (110, 76, 46))
    cv.rect(sx + 60, 120, 3, 34, (110, 76, 46))
    cv.rect(sx, 148, 68, 5, (128, 92, 56))
    cv.rect(sx + 6, 153, 12, 12, (160, 116, 70))
    cv.rect(sx + 22, 153, 12, 12, (144, 102, 60))
    cv.rect(sx + 44, 153, 12, 12, (160, 116, 70))
    # Lamppost (left foreground) and barrels.
    cv.rect(22, 112, 3, 40, (40, 44, 52))
    cv.rect(18, 104, 11, 9, (250, 230, 150))
    cv.rect(17, 102, 13, 3, (40, 44, 52))
    cv.rect(17, 113, 13, 2, (40, 44, 52))
    for bx in (44, 58):
        cv.rect(bx, 140, 12, 14, (128, 92, 56))
        cv.rect(bx, 145, 12, 2, (70, 50, 32))
        cv.rect(bx, 150, 12, 2, (70, 50, 32))
    return cv


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    write_png(OUT / "sea.png", sea_backdrop())
    write_png(OUT / "town.png", town_backdrop())
    for name, seed, wall, floor, band, prop, extra in THEMES:
        write_png(OUT / f"dungeon_{name}.png",
                  dungeon_backdrop(name, seed, wall, floor, band, prop, extra))


if __name__ == "__main__":
    main()
