#!/usr/bin/env python3
"""build_castle_sprites.py — Generate crisp 16-bit SNES Parcelyte-inspired castle sprites.

Pure Python stdlib (no Pillow required). Produces:
  - assets/sprites/town_round_turret.png  (32x48) flat crenellated cylindrical stone turret
  - assets/sprites/town_spire_turret.png  (32x60) cylindrical turret with crimson conical spire
  - assets/sprites/town_gate_double.png   (48x44) arched castle gatehouse with double oak doors
  - assets/sprites/castle_royal.png       (112x116) warm terracotta-stone & crimson-roof royal keep
"""
from __future__ import annotations
import math
import os
import struct
import zlib

OUT_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "sprites")

# Deterministic tiny hash for weathered stone variance (classic Lufia II brickwork!)
def h2(x: int, y: int, s: int = 0) -> int:
    n = (x * 374761393 + y * 668265263 + s * 1442695041) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return (n ^ (n >> 16)) & 0xFFFFFFFF

def write_rgba_png(path: str, w: int, h: int, buf: bytearray) -> None:
    def chunk(tag: bytes, data: bytes) -> bytes:
        return struct.pack("!I", len(data)) + tag + data + struct.pack("!I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    raw = bytearray()
    stride = w * 4
    for y in range(h):
        raw.append(0)
        raw.extend(buf[y * stride:(y + 1) * stride])
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack("!IIBBBBB", w, h, 8, 6, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(bytes(raw), 9)))
        f.write(chunk(b"IEND", b""))

class Canvas:
    def __init__(self, w: int, h: int):
        self.w = w
        self.h = h
        self.buf = bytearray(w * h * 4)

    def set(self, x: int, y: int, rgba: tuple[int, int, int, int]) -> None:
        if 0 <= x < self.w and 0 <= y < self.h:
            a = rgba[3]
            if a == 0:
                return
            i = (y * self.w + x) * 4
            if a == 255 or self.buf[i + 3] == 0:
                self.buf[i:i + 4] = bytes(rgba)
            else:
                inv = 255 - a
                self.buf[i]     = (rgba[0] * a + self.buf[i]     * inv) // 255
                self.buf[i + 1] = (rgba[1] * a + self.buf[i + 1] * inv) // 255
                self.buf[i + 2] = (rgba[2] * a + self.buf[i + 2] * inv) // 255
                self.buf[i + 3] = min(255, a + (self.buf[i + 3] * inv) // 255)

    def get_a(self, x: int, y: int) -> int:
        if 0 <= x < self.w and 0 <= y < self.h:
            return self.buf[(y * self.w + x) * 4 + 3]
        return 0

    def rect(self, x0: int, y0: int, x1: int, y1: int, rgba: tuple[int, int, int, int]) -> None:
        for y in range(y0, y1):
            for x in range(x0, x1):
                self.set(x, y, rgba)

    def save(self, path: str) -> None:
        write_rgba_png(path, self.w, self.h, self.buf)

def clamp(v: float) -> int:
    return 0 if v < 0 else (255 if v > 255 else int(v))

# Warm Parcelyte (Lufia II) terracotta-sandstone ramp (lit from upper-left!)
OUTLINE   = (30, 18, 16, 255)
MORTAR    = (56, 36, 30, 255)
STONE_RAMP = [
    (74, 48, 40),    # 0: deep shadow brick
    (102, 68, 54),   # 1: shadow brick
    (132, 90, 70),   # 2: mid-dark terracotta stone
    (160, 114, 88),  # 3: mid warm stone
    (188, 140, 108), # 4: lit warm stone
    (214, 168, 134), # 5: highlight bevel
    (234, 198, 166), # 6: crisp top rim highlight
]

# Crimson Parcelyte shingled roof ramp
ROOF_RAMP = [
    (66, 18, 18),    # 0: deep shingle shadow
    (104, 28, 24),   # 1: dark crimson
    (142, 40, 32),   # 2: mid crimson
    (176, 56, 40),   # 3: sunlit crimson
    (208, 82, 56),   # 4: warm highlight shingle
    (232, 122, 86),  # 5: bright ridge glint
]

# Blue-slate platform floor ramp
SLATE_DK = (62, 74, 84, 255)
SLATE_MD = (92, 108, 118, 255)
SLATE_LT = (124, 142, 152, 255)

GOLD_LT  = (248, 214, 104, 255)
GOLD_MD  = (204, 156, 52, 255)
GOLD_DK  = (124, 84, 26, 255)

def stone_col(shade: float, brick_var: int) -> tuple[int, int, int, int]:
    idx = shade * 5.2 + (brick_var - 1) * 0.55
    lo = max(0, min(5, int(math.floor(idx))))
    hi = min(6, lo + 1)
    t = max(0.0, min(1.0, idx - lo))
    c0, c1 = STONE_RAMP[lo], STONE_RAMP[hi]
    return (clamp(c0[0] + (c1[0] - c0[0]) * t),
            clamp(c0[1] + (c1[1] - c0[1]) * t),
            clamp(c0[2] + (c1[2] - c0[2]) * t), 255)

def roof_col(shade: float, var: int) -> tuple[int, int, int, int]:
    idx = shade * 4.4 + (var - 1) * 0.35
    lo = max(0, min(4, int(math.floor(idx))))
    hi = min(5, lo + 1)
    t = max(0.0, min(1.0, idx - lo))
    c0, c1 = ROOF_RAMP[lo], ROOF_RAMP[hi]
    return (clamp(c0[0] + (c1[0] - c0[0]) * t),
            clamp(c0[1] + (c1[1] - c0[1]) * t),
            clamp(c0[2] + (c1[2] - c0[2]) * t), 255)

def draw_cylinder_shaft(cv: Canvas, cx: float, rx: float, y_top: int, y_bot: int,
                        seed: int = 1, arrow_ys: tuple[int, ...] = (), moss: bool = True) -> None:
    """Draw a 3/4 cylindrical ashlar brick tower shaft with rounded bottom base."""
    for y in range(y_top, y_bot + 4):
        row = (y - y_top) // 4
        ry_in = (y - y_top) % 4
        for x in range(int(cx - rx - 1), int(cx + rx + 2)):
            dx = (x - cx) / rx
            if abs(dx) > 1.0:
                continue
            curve = int(round((1.0 - dx * dx) * 2.6))
            if y < y_top + (2 - curve) and y_top > 0:
                pass
            if y > y_bot + curve:
                continue
            # Outer silhouette outline
            if abs(dx) > 0.90 or y == y_bot + curve:
                cv.set(x, y, OUTLINE)
                continue
            # Cylindrical Lambert lighting biased slightly upper-left (classic SNES!)
            ang = math.asin(max(-1.0, min(1.0, dx)))
            light = max(0.08, min(1.0, 0.54 - 0.44 * math.sin(ang + 0.25)))
            # Subtle vertical darkening near top overhang & ground base
            if y - y_top <= 2:
                light *= 0.62 + 0.14 * (y - y_top)
            if y >= y_bot + curve - 2:
                light *= 0.72
            # Perspective-curved horizontal mortar line
            eff_y = y - curve
            b_row = (eff_y - y_top) // 4
            b_sub = (eff_y - y_top) % 4
            # Cylindrical brick spacing (foreshortened toward edges)
            u = int(round((ang / (math.pi * 0.5)) * (rx * 1.15))) + (3 if (b_row & 1) else 0)
            b_col = u // 6
            b_usub = u % 6
            if b_sub == 0 or b_usub == 0:
                # Shaded mortar seam
                mc = stone_col(light * 0.34, 1)
                cv.set(x, y, mc)
            else:
                bv = h2(b_col, b_row, seed) % 3
                bevel = 0.14 if b_sub == 1 else (-0.08 if b_sub == 3 else 0.0)
                cv.set(x, y, stone_col(light + bevel, bv))
            # Optional subtle moss tufts near foundation
            if moss and y >= y_bot + curve - 4 and (h2(x // 2, y, seed ^ 99) % 11 == 0):
                cv.set(x, y, (48, 86, 40, 255) if light < 0.45 else (74, 122, 54, 255))

    # Molded stone string-course band near base
    for x in range(int(cx - rx - 1), int(cx + rx + 2)):
        dx = (x - cx) / (rx + 0.5)
        if abs(dx) > 1.0:
            continue
        curve = int(round((1.0 - dx * dx) * 2.4))
        by = y_bot - 4 + curve
        ang = math.asin(max(-1.0, min(1.0, dx)))
        light = max(0.12, min(1.0, 0.62 - 0.40 * math.sin(ang + 0.25)))
        if abs(dx) > 0.92:
            cv.set(x, by, OUTLINE); cv.set(x, by + 1, OUTLINE)
        else:
            cv.set(x, by, stone_col(light + 0.18, 2))
            cv.set(x, by + 1, stone_col(light * 0.45, 0))

    # Recessed arched arrow-slit windows
    for wy in arrow_ys:
        ix = int(round(cx))
        cv.rect(ix - 2, wy - 1, ix + 3, wy + 7, MORTAR)
        cv.rect(ix - 1, wy,     ix + 2, wy + 6, (20, 16, 22, 255))
        cv.set(ix - 1, wy, (44, 34, 36, 255))
        cv.set(ix + 1, wy, (44, 34, 36, 255))
        # Sunlit stone sill & arch lintel
        cv.rect(ix - 2, wy + 6, ix + 3, wy + 7, stone_col(0.85, 2))
        cv.rect(ix - 1, wy - 2, ix + 2, wy - 1, stone_col(0.75, 2))

def draw_battlement_crown(cv: Canvas, cx: float, rx: float, y_top: int, seed: int = 7) -> None:
    """Draw flared crenellated stone parapet crown with 3/4 slate roof terrace inside."""
    r_crown = rx + 2.0
    # Interior slate roof floor (ellipse)
    for y in range(y_top + 2, y_top + 11):
        for x in range(int(cx - r_crown), int(cx + r_crown) + 1):
            dx = (x - cx) / (r_crown - 1.5)
            dy = (y - (y_top + 6.0)) / 4.2
            if dx * dx + dy * dy <= 1.0:
                sl = SLATE_LT if ((x + y) & 3) == 0 else (SLATE_MD if (x + y) & 1 else SLATE_DK)
                if y <= y_top + 4:
                    sl = SLATE_DK
                cv.set(x, y, sl)
    # Corbelled stone collar ring + front parapet wall (curved)
    for y_off in range(0, 8):
        for x in range(int(cx - r_crown - 1), int(cx + r_crown + 2)):
            dx = (x - cx) / r_crown
            if abs(dx) > 1.0:
                continue
            curve = int(round((1.0 - dx * dx) * 3.0))
            y = y_top + 6 + y_off + curve
            ang = math.asin(max(-1.0, min(1.0, dx)))
            light = max(0.10, min(1.0, 0.58 - 0.42 * math.sin(ang + 0.25)))
            if abs(dx) > 0.91 or y_off == 7:
                cv.set(x, y, OUTLINE)
            elif y_off == 0:
                cv.set(x, y, stone_col(light + 0.28, 2))
            elif y_off == 4:
                cv.set(x, y, MORTAR)
            elif y_off == 6:
                # Corbel shadow teeth every 3px
                cv.set(x, y, MORTAR if (x % 3 == 0) else stone_col(light * 0.55, 1))
            else:
                bv = h2(x // 4, y_off, seed) % 3
                cv.set(x, y, stone_col(light, bv))
    # Back & front crenellated merlons (5 crisp teeth around crown!)
    back_merlons = [(-0.82, -0.52), (-0.28, 0.28), (0.52, 0.82)]
    for a0, a1 in back_merlons:
        x0 = int(round(cx + a0 * r_crown))
        x1 = int(round(cx + a1 * r_crown))
        for y in range(y_top, y_top + 5):
            for x in range(x0, x1 + 1):
                if x == x0 or x == x1 or y == y_top:
                    cv.set(x, y, OUTLINE)
                elif y == y_top + 1:
                    cv.set(x, y, stone_col(0.88 - 0.25 * (x - cx) / r_crown, 2))
                else:
                    cv.set(x, y, stone_col(0.56 - 0.22 * (x - cx) / r_crown, 1))
    front_merlons = [(-0.94, -0.62), (-0.34, 0.04), (0.28, 0.62), (0.72, 0.94)]
    for a0, a1 in front_merlons:
        x0 = int(round(cx + a0 * r_crown))
        x1 = int(round(cx + a1 * r_crown))
        for x in range(x0, x1 + 1):
            dx = (x - cx) / r_crown
            curve = int(round(max(0.0, 1.0 - dx * dx) * 3.0))
            yt = y_top + 3 + curve
            light = max(0.14, min(1.0, 0.65 - 0.42 * dx))
            for dy in range(4):
                yy = yt + dy
                if x == x0 or x == x1 or dy == 0:
                    cv.set(x, yy, OUTLINE)
                elif dy == 1:
                    cv.set(x, yy, stone_col(light + 0.26, 2))
                else:
                    cv.set(x, yy, stone_col(light, 1))

def draw_conical_spire(cv: Canvas, cx: float, r_base: float, y_tip: int, y_eave: int, seed: int = 19) -> None:
    """Draw a steep crimson shingled Parcelyte conical spire turret roof with gold finial."""
    height = max(1, y_eave - y_tip)
    # Golden spire finial needle
    ix = int(round(cx))
    cv.set(ix, y_tip - 3, GOLD_LT)
    cv.set(ix, y_tip - 2, GOLD_MD)
    cv.rect(ix - 1, y_tip - 1, ix + 2, y_tip + 1, GOLD_LT)
    cv.set(ix + 1, y_tip, GOLD_DK)

    for y in range(y_tip, y_eave + 4):
        t = max(0.0, min(1.0, (y - y_tip) / float(height)))
        rad = max(0.9, t * r_base * (0.86 + 0.14 * t))  # slight graceful bell flare!
        for x in range(int(cx - rad - 1), int(cx + rad + 2)):
            dx = (x - cx) / rad if rad > 0.1 else 0.0
            if abs(dx) > 1.0:
                continue
            curve = int(round((1.0 - dx * dx) * (2.8 * t)))
            if y > y_eave + curve:
                continue
            if abs(dx) > 0.90 or y == y_eave + curve:
                cv.set(x, y, OUTLINE)
                continue
            ang = math.asin(max(-1.0, min(1.0, dx)))
            light = max(0.06, min(1.0, 0.56 - 0.48 * math.sin(ang + 0.28)))
            # Crisp shingle scallops along curved horizontal rows
            eff_y = y - curve
            s_row = (eff_y - y_tip) // 3
            s_sub = (eff_y - y_tip) % 3
            u = int(round((ang / (math.pi * 0.5)) * (rad * 1.1))) + (2 if (s_row & 1) else 0)
            if s_sub == 2 or (u % 4 == 0 and s_sub >= 1):
                cv.set(x, y, roof_col(light * 0.42, 0))
            else:
                v = h2(u // 4, s_row, seed) % 3
                cv.set(x, y, roof_col(light + (0.14 if s_sub == 0 else 0.0), v))
    # Dark wood/stone underside eave shadow rim
    for x in range(int(cx - r_base), int(cx + r_base) + 1):
        dx = (x - cx) / r_base
        if abs(dx) > 0.94:
            continue
        curve = int(round((1.0 - dx * dx) * 2.8))
        cv.set(x, y_eave + curve + 1, (38, 22, 18, 200))

def draw_ivy(cv: Canvas, pts: list[tuple[int, int]], seed: int = 3) -> None:
    for i, (px, py) in enumerate(pts):
        cv.set(px, py, (62, 42, 26, 255))
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if (h2(px + dx, py + dy, seed + i) % 3) == 0:
                    c = (42, 108, 42, 255) if dy >= 0 else (76, 152, 62, 255)
                    cv.set(px + dx, py + dy, c)

def draw_banner(cv: Canvas, x0: int, y0: int, w: int = 12, h: int = 18) -> None:
    cv.rect(x0 - 1, y0 - 1, x0 + w + 1, y0 + 1, GOLD_MD)
    cv.rect(x0 - 1, y0 - 1, x0 + w + 1, y0, GOLD_LT)
    for y in range(y0 + 1, y0 + h):
        for x in range(x0, x0 + w):
            # Soft swallowtail/fringe bottom
            if x == x0 or x == x0 + w - 1 or y == y0 + h - 1:
                cv.set(x, y, OUTLINE)
            elif y >= y0 + h - 3:
                cv.set(x, y, GOLD_LT if ((x - x0) & 1) == 0 else GOLD_DK)
            elif x == x0 + 1 or x == x0 + w - 2:
                cv.set(x, y, GOLD_MD)
            else:
                # Subtle fabric fold shadow
                fold = 1 if (x - x0) in (3, 4) else (-1 if (x - x0) >= w - 4 else 0)
                c = (206, 46, 46, 255) if fold > 0 else ((136, 22, 26, 255) if fold < 0 else (174, 32, 34, 255))
                cv.set(x, y, c)
    # Golden royal crest (crown/laurel pixel emblem)
    mx = x0 + w // 2
    my = y0 + h // 2 - 1
    for dx, dy in [(-2,1),(-1,2),(0,2),(1,2),(2,1),(-2,0),(2,0),(-1,-1),(0,0),(1,-1),(0,-2)]:
        cv.set(mx + dx, my + dy, GOLD_LT)

def build_round_turret() -> None:
    cv = Canvas(32, 48)
    draw_cylinder_shaft(cv, 15.5, 11.2, 13, 44, seed=11, arrow_ys=(21, 32), moss=True)
    draw_battlement_crown(cv, 15.5, 11.2, 1, seed=13)
    cv.save(os.path.join(OUT_DIR, "town_round_turret.png"))

def build_spire_turret() -> None:
    cv = Canvas(32, 60)
    draw_cylinder_shaft(cv, 15.5, 10.6, 26, 56, seed=21, arrow_ys=(33, 44), moss=True)
    # Flared stone eave collar directly under the conical spire
    for x in range(3, 29):
        dx = (x - 15.5) / 12.6
        if abs(dx) > 1.0: continue
        curve = int(round((1.0 - dx * dx) * 2.6))
        yy = 25 + curve
        light = max(0.14, min(1.0, 0.62 - 0.40 * dx))
        cv.set(x, yy, OUTLINE if abs(dx) > 0.92 else stone_col(light + 0.16, 2))
        cv.set(x, yy + 1, OUTLINE if abs(dx) > 0.92 else stone_col(light * 0.55, 0))
    draw_conical_spire(cv, 15.5, 13.8, 4, 24, seed=29)
    cv.save(os.path.join(OUT_DIR, "town_spire_turret.png"))

def build_gate_double() -> None:
    cv = Canvas(48, 44)
    # Stone gatehouse body with ashlar masonry
    for y in range(8, 43):
        b_row = (y - 8) // 4
        b_sub = (y - 8) % 4
        for x in range(2, 46):
            if x == 2 or x == 45 or y == 42:
                cv.set(x, y, OUTLINE); continue
            light = 0.62 - 0.14 * ((x - 2) / 44.0)
            if y <= 11: light += 0.16
            if y >= 39: light *= 0.78
            u = x + (3 if (b_row & 1) else 0)
            if b_sub == 0 or (u % 7 == 0):
                cv.set(x, y, stone_col(light * 0.36, 1))
            else:
                cv.set(x, y, stone_col(light + (0.10 if b_sub == 1 else 0.0), h2(u // 7, b_row, 51) % 3))
    # Crimson sloping parapet roof trim + crenellations
    for mx0 in (2, 11, 20, 29, 38):
        mx1 = min(45, mx0 + 6)
        for y in range(2, 8):
            for x in range(mx0, mx1 + 1):
                if x == mx0 or x == mx1 or y == 2:
                    cv.set(x, y, OUTLINE)
                elif y == 3:
                    cv.set(x, y, stone_col(0.88, 2))
                else:
                    cv.set(x, y, stone_col(0.58 - 0.10 * (x / 48.0), 1))
    cv.rect(2, 8, 46, 9, stone_col(0.88, 2))
    cv.rect(2, 9, 46, 10, MORTAR)
    # Tall arched castle doorway with keystone voussoirs + shadowed recess + double iron-bound oak doors
    cx, arch_y = 23.5, 25.0
    for y in range(13, 43):
        for x in range(10, 38):
            dx = (x - cx) / 11.5
            dy = (y - arch_y) / 10.5
            in_arch = (y >= arch_y and abs(x - cx) <= 10.5) or (y < arch_y and dx * dx + dy * dy <= 0.85)
            in_rim  = (y >= arch_y and abs(x - cx) <= 13.0) or (y < arch_y and dx * dx + dy * dy <= 1.28)
            if in_arch:
                # Double iron-bound oak doors recessed under shadowed arch!
                if y <= 17 or abs(x - cx) >= 9.6:
                    cv.set(x, y, (24, 16, 16, 255))
                elif abs(x - cx) < 0.8:
                    cv.set(x, y, OUTLINE)
                elif y in (22, 31, 39):
                    # Iron hinge bands
                    cv.set(x, y, (72, 76, 86, 255) if ((x & 3) != 0) else (142, 148, 160, 255))
                else:
                    plank = (x % 3 == 0)
                    wc = (68, 42, 24, 255) if plank else (106, 68, 38, 255)
                    if y < 21: wc = (wc[0]*2//3, wc[1]*2//3, wc[2]*2//3, 255)
                    cv.set(x, y, wc)
            elif in_rim:
                # Carved stone voussoir ring
                ang = math.atan2(y - arch_y, x - cx)
                seg = int(round(ang * 4.5))
                is_seam = (abs(ang * 4.5 - seg) < 0.08) if y < arch_y else ((y % 4) == 0)
                if is_seam:
                    cv.set(x, y, MORTAR)
                else:
                    cv.set(x, y, stone_col(0.84 - 0.18 * (x - 10) / 28.0, seg % 3))
    # Brass door knockers & flanking glowing torch sconces
    cv.rect(20, 33, 22, 35, GOLD_LT); cv.rect(26, 33, 28, 35, GOLD_LT)
    for tx in (6, 41):
        cv.rect(tx - 1, 25, tx + 2, 29, (64, 58, 60, 255))
        cv.rect(tx - 1, 22, tx + 2, 25, (244, 144, 42, 255))
        cv.set(tx, 21, (255, 238, 136, 255))
    cv.save(os.path.join(OUT_DIR, "town_gate_double.png"))

def build_castle_royal() -> None:
    """112x116 warm Parcelyte terracotta-brick & crimson-roof Royal Keep (F from image-7.png)."""
    cv = Canvas(112, 116)

    # 1. Rear central grand crimson shingled gable roof + tall rear spire
    for y in range(4, 44):
        half_w = min(28, 2 + int((y - 4) * 0.92))
        for x in range(56 - half_w, 56 + half_w):
            dx = (x - 56) / max(1.0, float(half_w))
            if x == 56 - half_w or x == 56 + half_w - 1 or y == 4 or y == 43:
                cv.set(x, y, OUTLINE); continue
            # Side roof faces under central peak
            light = 0.72 if dx < 0 else 0.36
            light += 0.12 * (1.0 - (y - 4) / 40.0)
            s_row = (y - 4) // 4
            s_sub = (y - 4) % 4
            u = x + (2 if (s_row & 1) else 0)
            if abs(x - 56) <= 1:
                cv.set(x, y, GOLD_LT if (y % 4 != 0) else GOLD_MD)
            elif s_sub == 3 or (u % 5 == 0 and s_sub >= 1):
                cv.set(x, y, roof_col(light * 0.45, 0))
            else:
                cv.set(x, y, roof_col(light + (0.12 if s_sub == 0 else 0.0), h2(u // 5, s_row, 77) % 3))
    # Rear roof finial crest
    cv.rect(55, 1, 57, 5, GOLD_LT)
    cv.set(55, 0, GOLD_LT)

    # Side horizontal crimson shingle wings flanking main gable
    for y in range(18, 42):
        s_row = (y - 18) // 4
        s_sub = (y - 18) % 4
        for x in range(26, 86):
            if 56 - min(28, 2 + int((y - 4) * 0.92)) <= x < 56 + min(28, 2 + int((y - 4) * 0.92)):
                continue
            if y == 18 or x == 26 or x == 85:
                cv.set(x, y, OUTLINE); continue
            light = 0.64 - 0.16 * ((y - 18) / 24.0) - (0.14 if x > 56 else 0.0)
            u = x + (2 if (s_row & 1) else 0)
            if s_sub == 3 or (u % 5 == 0 and s_sub >= 1):
                cv.set(x, y, roof_col(light * 0.44, 0))
            else:
                cv.set(x, y, roof_col(light, h2(u // 5, s_row, 81) % 3))

    # Gable triangle stone tympanum with golden emblem
    for y in range(24, 43):
        hw = int((y - 24) * 0.95)
        for x in range(56 - hw, 56 + hw):
            if x == 56 - hw or x == 56 + hw - 1 or y == 24:
                cv.set(x, y, OUTLINE)
            elif y <= 26 or x == 56 - hw + 1 or x == 56 + hw - 2:
                cv.set(x, y, stone_col(0.86, 2))
            else:
                cv.set(x, y, stone_col(0.46 - 0.12 * (x - 56) / max(1, hw), h2(x // 4, y // 3, 91) % 3))
    cv.rect(54, 33, 58, 37, GOLD_MD); cv.rect(55, 34, 57, 36, GOLD_LT)

    # 2. Central keep ashlar brick facade (x=24..88, y=43..113)
    for y in range(43, 114):
        b_row = (y - 43) // 4
        b_sub = (y - 43) % 4
        for x in range(24, 88):
            if y == 113:
                cv.set(x, y, OUTLINE); continue
            light = 0.60 - 0.12 * ((x - 24) / 64.0)
            if y <= 46: light *= 0.68 # shadow under roof eave
            if y >= 109: light *= 0.72
            # Slight AO shadow next to twin protruding front turrets
            if x < 34: light *= 0.72 + 0.028 * (x - 24)
            if x > 77: light *= 0.72 + 0.028 * (87 - x)
            u = x + (4 if (b_row & 1) else 0)
            if b_sub == 0 or (u % 8 == 0):
                cv.set(x, y, stone_col(light * 0.35, 1))
            else:
                cv.set(x, y, stone_col(light + (0.12 if b_sub == 1 else 0.0), h2(u // 8, b_row, 101) % 3))
    # Stone parapet cornice band across keep front (y=42..46)
    cv.rect(24, 42, 88, 43, OUTLINE)
    cv.rect(24, 43, 88, 45, stone_col(0.86, 2))
    cv.rect(24, 45, 88, 46, MORTAR)
    for cx_m in range(28, 84, 8):
        cv.rect(cx_m, 40, cx_m + 5, 43, stone_col(0.84, 2))
        cv.rect(cx_m, 39, cx_m + 5, 40, OUTLINE)

    # Mid string-course molding at y=72
    cv.rect(24, 71, 88, 72, stone_col(0.82, 2))
    cv.rect(24, 72, 88, 73, MORTAR)

    # 3. Ornate Stained-Glass Royal Rose / Lancet Window (centered x=56, y=50..67)
    for y in range(49, 68):
        for x in range(49, 63):
            dx = (x - 55.5) / 6.0
            dy = (y - 56.0) / 6.5
            in_win = (y >= 56 and abs(x - 55.5) <= 5.0) or (y < 56 and dx * dx + dy * dy <= 0.85)
            in_frm = (y >= 56 and abs(x - 55.5) <= 6.5) or (y < 56 and dx * dx + dy * dy <= 1.25)
            if in_win:
                if abs(x - 55.5) < 0.8 or y in (56, 62):
                    cv.set(x, y, (34, 26, 28, 255))
                elif y < 56:
                    cv.set(x, y, (248, 198, 72, 255) if abs(dx) > 0.35 else (76, 174, 248, 255))
                elif y < 62:
                    cv.set(x, y, (226, 68, 78, 255) if x < 56 else (188, 92, 224, 255))
                else:
                    cv.set(x, y, (88, 186, 244, 255) if ((x + y) & 1) == 0 else (246, 224, 128, 255))
            elif in_frm:
                cv.set(x, y, stone_col(0.88, 2))
    cv.rect(48, 67, 64, 69, stone_col(0.90, 2))

    # Flanking lancet windows on keep upper floor
    for wx in (38, 73):
        cv.rect(wx - 2, 53, wx + 3, 62, stone_col(0.82, 2))
        cv.rect(wx - 1, 54, wx + 2, 61, (26, 30, 44, 255))
        cv.rect(wx - 1, 55, wx + 2, 57, (78, 118, 168, 255))

    # 4. Grand Royal Arched Entrance Portal (iron portcullis teeth + double oak doors!)
    for y in range(79, 114):
        for x in range(38, 74):
            dx = (x - 55.5) / 14.0
            dy = (y - 92.0) / 12.0
            in_arch = (y >= 92 and abs(x - 55.5) <= 12.5) or (y < 92 and dx * dx + dy * dy <= 0.84)
            in_rim  = (y >= 92 and abs(x - 55.5) <= 16.0) or (y < 92 and dx * dx + dy * dy <= 1.28)
            if in_arch:
                if y <= 84:
                    # Raised iron portcullis grille inside shadowed arch
                    bar = (x % 4 == 0) or (y % 3 == 0)
                    cv.set(x, y, (84, 88, 98, 255) if bar else (18, 14, 18, 255))
                elif abs(x - 55.5) < 0.8 or abs(x - 55.5) >= 11.6:
                    cv.set(x, y, OUTLINE)
                elif y in (91, 100, 108):
                    cv.set(x, y, (78, 82, 94, 255) if (x % 4 != 0) else (156, 164, 178, 255))
                else:
                    plank = (x % 3 == 0)
                    wc = (64, 38, 22, 255) if plank else (108, 68, 38, 255)
                    if y < 88: wc = (wc[0]*2//3, wc[1]*2//3, wc[2]*2//3, 255)
                    cv.set(x, y, wc)
            elif in_rim:
                ang = math.atan2(y - 92.0, x - 55.5)
                seg = int(round(ang * 5.0))
                seam = (abs(ang * 5.0 - seg) < 0.08) if y < 92 else (y % 4 == 0)
                cv.set(x, y, MORTAR if seam else stone_col(0.86 - 0.16 * (x - 38) / 36.0, seg % 3))
    # Stone threshold step + golden door rings
    cv.rect(39, 111, 73, 114, SLATE_LT)
    cv.rect(39, 113, 73, 114, OUTLINE)
    cv.rect(51, 98, 53, 100, GOLD_LT); cv.rect(59, 98, 61, 100, GOLD_LT)

    # 5. Twin Crimson & Gold Royal Heraldic Banners
    draw_banner(cv, 29, 75, 12, 21)
    draw_banner(cv, 71, 75, 12, 21)

    # 6. Twin Tall Protruding Cylindrical Front Keep Turrets (Parcelyte signature!)
    draw_cylinder_shaft(cv, 16.0, 13.5, 36, 112, seed=201, arrow_ys=(54, 74, 94), moss=True)
    draw_battlement_crown(cv, 16.0, 13.5, 24, seed=203)
    draw_conical_spire(cv, 16.0, 11.2, 8, 25, seed=205)

    draw_cylinder_shaft(cv, 95.0, 13.5, 36, 112, seed=301, arrow_ys=(54, 74, 94), moss=True)
    draw_battlement_crown(cv, 95.0, 13.5, 24, seed=303)
    draw_conical_spire(cv, 95.0, 11.2, 8, 25, seed=305)

    # Subtle creeping emerald ivy up lower turret corners
    draw_ivy(cv, [(9,108),(10,104),(12,100),(11,96),(13,92),(12,88)], seed=71)
    draw_ivy(cv, [(102,108),(101,103),(99,99),(100,95),(98,91)], seed=83)

    cv.save(os.path.join(OUT_DIR, "castle_royal.png"))

if __name__ == "__main__":
    build_round_turret()
    build_spire_turret()
    build_gate_double()
    build_castle_royal()
    for fn in ("town_round_turret.png", "town_spire_turret.png", "town_gate_double.png", "castle_royal.png"):
        p = os.path.join(OUT_DIR, fn)
        print(f"wrote {fn}: {os.path.getsize(p)} bytes")
