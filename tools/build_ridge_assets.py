#!/usr/bin/env python3
"""Build Ridge Racer night-mountain assets from vendored licensed sources.

Uses only Python standard library (struct/zlib/colorsys) and performs only
permitted transforms on pre-made licensed pixels: crop, flip, alpha-key,
downsample, and palette/HSV ramps (docs/LUFIA2_OPERATION.md Article II).

Sources:
  - assets/source/openrtp/ChipSet/World.png (CC0)
  - assets/source/openrtp/ChipSet/retro_World.png (CC0)
  - assets/source/openrtp/ChipSet/retro_Exterior.png (CC0)
  - assets/source/openrtp/Panorama/Night Sky1.png (CC0)
  - assets/source/overworld/mrbeast_worldmap/mountains.png (CC-BY 3.0)
  - assets/backdrops/castle_field.png (OpenRTP derived, CC0)
  - assets/source/kenney_racing/objects/*.png (CC0)
"""
from __future__ import annotations

import colorsys
import pathlib
import struct
import zlib

ROOT = pathlib.Path(__file__).resolve().parents[1]
SRC = ROOT / "assets" / "source"


# ------------------------------------------------------------------ pure-Python PNG I/O
def _paeth(a: int, b: int, c: int) -> int:
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def load_png(path: pathlib.Path) -> tuple[int, int, bytearray]:
    with open(path, "rb") as f:
        if f.read(8) != b"\x89PNG\r\n\x1a\n":
            raise ValueError(f"Not a PNG: {path}")
        idat = bytearray()
        plte = None
        trns = None
        w = h = bd = col = 0
        while True:
            ln_raw = f.read(4)
            if not ln_raw:
                break
            ln = struct.unpack(">I", ln_raw)[0]
            ct = f.read(4)
            data = f.read(ln)
            f.read(4)
            if ct == b"IHDR":
                w, h, bd, col, comp, flt, inter = struct.unpack(">IIBBBBB", data)
                if bd not in (1, 2, 4, 8) or inter != 0:
                    raise ValueError(f"Unsupported PNG format ({bd}bit, inter={inter}): {path}")
            elif ct == b"PLTE":
                plte = data
            elif ct == b"tRNS":
                trns = data
            elif ct == b"IDAT":
                idat.extend(data)
            elif ct == b"IEND":
                break
    raw = zlib.decompress(bytes(idat))
    if bd < 8:
        bpp = 1
        stride = (w * bd + 7) // 8
    else:
        bpp = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[col]
        stride = w * bpp
    out = bytearray(h * stride)
    pos = 0
    for y in range(h):
        ft = raw[pos]
        pos += 1
        row = raw[pos : pos + stride]
        pos += stride
        prev = out[(y - 1) * stride : y * stride] if y > 0 else bytes(stride)
        cur = bytearray(stride)
        for i in range(stride):
            x = row[i]
            a = cur[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if ft == 0:
                cur[i] = x
            elif ft == 1:
                cur[i] = (x + a) & 255
            elif ft == 2:
                cur[i] = (x + b) & 255
            elif ft == 3:
                cur[i] = (x + ((a + b) >> 1)) & 255
            elif ft == 4:
                cur[i] = (x + _paeth(a, b, c)) & 255
            else:
                raise ValueError(f"Bad PNG filter {ft}")
        out[y * stride : (y + 1) * stride] = cur

    if bd < 8:
        unpacked = bytearray(w * h)
        mask = (1 << bd) - 1
        ppb = 8 // bd
        for y in range(h):
            r0 = y * stride
            for x in range(w):
                byte = out[r0 + x // ppb]
                shift = (ppb - 1 - (x % ppb)) * bd
                unpacked[y * w + x] = (byte >> shift) & mask
        out = unpacked

    rgba = bytearray(w * h * 4)
    if col == 6:
        rgba[:] = out
    elif col == 2:
        for i in range(w * h):
            rgba[i * 4 : i * 4 + 3] = out[i * 3 : i * 3 + 3]
            rgba[i * 4 + 3] = 255
    elif col == 4:
        for i in range(w * h):
            g = out[i * 2]
            rgba[i * 4 : i * 4 + 4] = bytes((g, g, g, out[i * 2 + 1]))
    elif col == 0:
        for i in range(w * h):
            g = out[i]
            rgba[i * 4 : i * 4 + 4] = bytes((g, g, g, 255))
    elif col == 3:
        for i in range(w * h):
            idx = out[i]
            rgba[i * 4 : i * 4 + 3] = plte[idx * 3 : idx * 3 + 3]
            rgba[i * 4 + 3] = trns[idx] if (trns and idx < len(trns)) else 255
    return w, h, rgba


def save_png(path: pathlib.Path, w: int, h: int, rgba: bytes | bytearray) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    raw = bytearray((w * 4 + 1) * h)
    stride = w * 4
    for y in range(h):
        raw[y * (stride + 1)] = 0
        raw[y * (stride + 1) + 1 : (y + 1) * (stride + 1)] = rgba[y * stride : (y + 1) * stride]

    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(raw), 9)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", idat))
        f.write(chunk(b"IEND", b""))


class Img:
    def __init__(self, w: int, h: int, px: bytearray | None = None):
        self.w = w
        self.h = h
        self.px = px if px is not None else bytearray(w * h * 4)

    @classmethod
    def open(cls, path: pathlib.Path) -> "Img":
        w, h, px = load_png(path)
        return cls(w, h, px)

    def save(self, path: pathlib.Path) -> None:
        save_png(path, self.w, self.h, self.px)

    def get(self, x: int, y: int) -> tuple[int, int, int, int]:
        o = (y * self.w + x) * 4
        return self.px[o], self.px[o + 1], self.px[o + 2], self.px[o + 3]

    def put(self, x: int, y: int, c: tuple[int, int, int, int]) -> None:
        if 0 <= x < self.w and 0 <= y < self.h:
            o = (y * self.w + x) * 4
            self.px[o], self.px[o + 1], self.px[o + 2], self.px[o + 3] = c

    def crop(self, x0: int, y0: int, cw: int, ch: int) -> "Img":
        out = Img(cw, ch)
        for y in range(ch):
            for x in range(cw):
                if 0 <= x0 + x < self.w and 0 <= y0 + y < self.h:
                    out.put(x, y, self.get(x0 + x, y0 + y))
        return out

    def cell(self, cx: int, cy: int) -> "Img":
        return self.crop(cx * 16, cy * 16, 16, 16)

    def paste(self, src: "Img", dx: int, dy: int) -> "Img":
        for y in range(src.h):
            for x in range(src.w):
                r, g, b, a = src.get(x, y)
                if a == 0:
                    continue
                if a == 255:
                    self.put(dx + x, dy + y, (r, g, b, 255))
                else:
                    dr, dg, db, da = self.get(dx + x, dy + y)
                    ia = 255 - a
                    out_a = min(255, a + (da * ia) // 255)
                    self.put(dx + x, dy + y, (
                        (r * a + dr * ia) // 255,
                        (g * a + dg * ia) // 255,
                        (b * a + db * ia) // 255,
                        out_a,
                    ))
        return self

    def downsample_box(self, tw: int, th: int) -> "Img":
        out = Img(tw, th)
        sx = self.w / tw
        sy = self.h / th
        for y in range(th):
            y0, y1 = y * sy, (y + 1) * sy
            iy0, iy1 = int(y0), min(self.h, int(y1) + 1)
            for x in range(tw):
                x0, x1 = x * sx, (x + 1) * sx
                ix0, ix1 = int(x0), min(self.w, int(x1) + 1)
                sr = sg = sb = sa = sw = 0.0
                for yy in range(iy0, iy1):
                    wy = min(yy + 1.0, y1) - max(float(yy), y0)
                    if wy <= 0:
                        continue
                    for xx in range(ix0, ix1):
                        wx = min(xx + 1.0, x1) - max(float(xx), x0)
                        if wx <= 0:
                            continue
                        w = wx * wy
                        r, g, b, a = self.get(xx, yy)
                        aw = w * (a / 255.0)
                        sr += r * aw
                        sg += g * aw
                        sb += b * aw
                        sa += a * w
                        sw += w
                if sw > 0 and sa > 0:
                    wa = sa / 255.0
                    alpha = int(round(sa / sw))
                    if alpha < 20:
                        out.put(x, y, (0, 0, 0, 0))
                    else:
                        out.put(x, y, (
                            min(255, int(round(sr / wa))),
                            min(255, int(round(sg / wa))),
                            min(255, int(round(sb / wa))),
                            min(255, alpha),
                        ))
        return out


def ramp_to(im: Img, target: tuple[int, int, int]) -> Img:
    sr = sg = sb = n = 0
    for y in range(im.h):
        for x in range(im.w):
            r, g, b, a = im.get(x, y)
            if a > 0:
                sr += r; sg += g; sb += b; n += 1
    if not n:
        return im
    kr = target[0] / max(sr / n, 1.0)
    kg = target[1] / max(sg / n, 1.0)
    kb = target[2] / max(sb / n, 1.0)
    out = Img(im.w, im.h)
    for y in range(im.h):
        for x in range(im.w):
            r, g, b, a = im.get(x, y)
            if a:
                out.put(x, y, (min(255, int(r * kr)), min(255, int(g * kg)), min(255, int(b * kb)), a))
    return out


def hsv_ramp(im: Img, target_hue: float | None, sat_scale: float, val_scale: float,
             cool_shift: tuple[float, float, float] = (1.0, 1.0, 1.0)) -> Img:
    out = Img(im.w, im.h)
    for y in range(im.h):
        for x in range(im.w):
            r, g, b, a = im.get(x, y)
            if a == 0:
                continue
            h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
            if target_hue is not None:
                h = target_hue
            s = min(1.0, s * sat_scale)
            v = min(1.0, v * val_scale)
            nr, ng, nb = colorsys.hsv_to_rgb(h, s, v)
            out.put(x, y, (
                min(255, int(nr * 255 * cool_shift[0])),
                min(255, int(ng * 255 * cool_shift[1])),
                min(255, int(nb * 255 * cool_shift[2])),
                a,
            ))
    return out


def lum(c: tuple[int, int, int, int]) -> float:
    return 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2]


# ------------------------------------------------------------------ 1. Night Mountain Highway ow_atlas.png
def build_night_ow_atlas() -> None:
    atlas_path = ROOT / "assets" / "tiles" / "ow_atlas.png"
    atlas = Img.open(atlas_path)

    wld = Img.open(SRC / "openrtp" / "ChipSet" / "World.png")
    rw = Img.open(SRC / "openrtp" / "ChipSet" / "retro_World.png")
    rext = Img.open(SRC / "openrtp" / "ChipSet" / "retro_Exterior.png")
    mbm = Img.open(SRC / "overworld" / "mrbeast_worldmap" / "mountains.png")

    # Midnight Mountain palette targets (dark slate/indigo mountain terrain + wet asphalt)
    night_grass = ramp_to(wld.cell(0, 8), (20, 32, 38))         # dark midnight mountain slope
    night_water = ramp_to(wld.cell(1, 5), (12, 24, 58))         # midnight bay
    night_deep = ramp_to(wld.cell(2, 5), (7, 13, 38))           # deep midnight sea
    night_rock = ramp_to(mbm.cell(2, 2), (48, 54, 68))          # dark granite cliffs
    night_snowrock = ramp_to(mbm.cell(8, 2), (66, 76, 98))      # moonlit summit rock
    night_canopy = ramp_to(rw.cell(4, 1), (13, 24, 30))         # midnight pine canopy
    night_snow_fol = ramp_to(wld.cell(9, 4), (70, 84, 108))     # moonlit snow pine canopy
    night_sand = ramp_to(wld.cell(7, 2), (48, 50, 58))          # dark wet shoulder gravel
    night_snow = ramp_to(wld.cell(9, 4), (74, 88, 114))         # moonlit snow field
    night_asphalt = ramp_to(rext.cell(10, 10), (30, 35, 44))    # wet charcoal tarmac!

    def fill(src: Img, x: int, y: int) -> tuple[int, int, int]:
        r, g, b, _ = src.get(x % 16, y % 16)
        return r, g, b

    # Compute rim thresholds before mutating atlas
    rim_rows = {1: 0.55, 9: 0.62, 10: 0.65}
    rim_thr: dict[tuple[int, int], float] = {}
    for row, _ in rim_rows.items():
        for col in range(16):
            ls = sorted(lum(atlas.get(col * 16 + x, row * 16 + y))
                        for y in range(16) for x in range(16)
                        if atlas.get(col * 16 + x, row * 16 + y)[3] > 0)
            if ls:
                rim_thr[(row, col)] = ls[len(ls) // 2] * 0.72

    for row in range(16):
        for col in range(16):
            thr = rim_thr.get((row, col))
            for y in range(16):
                for x in range(16):
                    ox, oy = col * 16 + x, row * 16 + y
                    old = atlas.get(ox, oy)
                    a = old[3]
                    if row == 15:
                        # Row 15 = Wet Asphalt Highway using Row 4 road/shore autotile edge mask
                        ma = atlas.get(col * 16 + x, 4 * 16 + y)[3]
                        if ma == 0:
                            atlas.put(ox, oy, (0, 0, 0, 0))
                        else:
                            f = fill(night_asphalt, x, y)
                            # Subtle lighter curb rim at mask boundary for cambered road edge
                            edge = False
                            for nx, ny in ((x-1, y), (x+1, y), (x, y-1), (x, y+1)):
                                if 0 <= nx < 16 and 0 <= ny < 16:
                                    if atlas.get(col * 16 + nx, 4 * 16 + ny)[3] == 0:
                                        edge = True
                                        break
                            if edge:
                                f = (min(255, int(f[0] * 1.45)),
                                     min(255, int(f[1] * 1.45)),
                                     min(255, int(f[2] * 1.50)))
                            atlas.put(ox, oy, (*f, ma))
                        continue

                    if a == 0:
                        continue

                    if row == 0:
                        if col < 4:
                            atlas.put(ox, oy, (*fill(night_water, x, y), 255))
                        elif col < 8:
                            atlas.put(ox, oy, (*fill(night_deep, x, y), 255))
                        elif col in (8, 9):
                            # Steel/dark bridge viaduct deck
                            r, g, b, _ = old
                            v = int((0.299 * r + 0.587 * g + 0.114 * b) * 0.52)
                            atlas.put(ox, oy, (v, int(v * 1.04), int(v * 1.15), 255))
                        elif col in (10, 11):
                            # Mountain asphalt tunnel pass
                            r, g, b, _ = old
                            if g > r and g > b:
                                atlas.put(ox, oy, (*fill(night_grass, x, y), 255))
                            else:
                                atlas.put(ox, oy, (*fill(night_asphalt, x, y), 255))
                        elif col == 12:
                            atlas.put(ox, oy, (*fill(night_grass, x, y), 255))
                        elif col == 13:
                            # Swamp/wet shoulder reeds -> dark night slate-emerald
                            r, g, b, _ = old
                            atlas.put(ox, oy, (int(r * 0.40), int(g * 0.45), int(b * 0.55), a))
                        elif col == 14:
                            # Isolated mountain rock
                            atlas.put(ox, oy, (*fill(night_rock, x, y), a))
                    elif row == 1:
                        f = fill(night_grass, x, y)
                        if thr is not None and lum(old) < thr:
                            f = tuple(int(v * rim_rows[1]) for v in f)
                        atlas.put(ox, oy, (*f, 255))
                    elif row in (2, 4):
                        atlas.put(ox, oy, (*fill(night_sand, x, y), a))
                    elif row in (3, 5):
                        r, g, b, _ = old
                        atlas.put(ox, oy, (int(r * 0.44), int(g * 0.50), int(b * 0.64), a))
                    elif row in (6, 7):
                        atlas.put(ox, oy, (*fill(night_canopy, x, y), 255))
                    elif row == 8:
                        r, g, b, _ = old
                        atlas.put(ox, oy, (int(r * 0.44), int(g * 0.50), int(b * 0.64), a))
                    elif row in (9, 10):
                        f = fill(night_rock if row == 9 else night_snowrock, x, y)
                        if thr is not None and lum(old) < thr:
                            f = tuple(int(v * rim_rows[row]) for v in f)
                        atlas.put(ox, oy, (*f, 255))
                    elif row == 11:
                        # Fence/railings -> dark steel highway rail tone
                        r, g, b, _ = old
                        l = int((0.299 * r + 0.587 * g + 0.114 * b) * 0.72)
                        atlas.put(ox, oy, (l, int(l * 1.03), min(255, int(l * 1.12)), a))
                    elif row == 12:
                        if col < 8:
                            # Grass variations -> dark midnight turf variation
                            var = wld.cell(col % 3, 8 + (col // 3) % 2)
                            var_n = ramp_to(var, (21, 34, 41))
                            atlas.put(ox, oy, (*fill(var_n, x, y), 255))
                        else:
                            atlas.put(ox, oy, (*fill(night_rock, x, y), 255))
                    elif row == 13:
                        # Swamp ground / shore diagonals -> cool midnight tones
                        r, g, b, _ = old
                        atlas.put(ox, oy, (int(r * 0.34), int(g * 0.42), int(b * 0.56), a))
                    elif row == 14:
                        # Grass/Sand/Snow corner masks
                        if col < 2:
                            atlas.put(ox, oy, (*fill(night_grass, x, y), a))
                        elif col < 4:
                            atlas.put(ox, oy, (*fill(night_sand, x, y), a))
                        elif col < 6:
                            atlas.put(ox, oy, (*fill(night_snow, x, y), a))
                        elif col < 8:
                            atlas.put(ox, oy, (*fill(night_rock, x, y), a))
                        else:
                            # Road junction markers -> dark asphalt
                            atlas.put(ox, oy, (*fill(night_asphalt, x, y), a))

    atlas.save(atlas_path)
    print(f"Wrote {atlas_path}")


# ------------------------------------------------------------------ 2. Crisp Highway Props (Kenney CC0 + OpenRTP CC0)
def build_highway_props() -> None:
    ko = SRC / "kenney_racing" / "objects"

    # Cone: 8x8 centered inside transparent 16x16 so it never reads as an orange square block
    cone_src = Img.open(ko / "cone_straight.png").downsample_box(8, 8)
    cone_src = hsv_ramp(cone_src, None, 1.0, 0.92)
    cone_out = Img(16, 16)
    cone_out.paste(cone_src, 4, 4)
    cone_out.save(ROOT / "assets" / "sprites" / "cone.png")

    # Guardrail barriers (red & white)
    bar_red = Img.open(ko / "barrier_red.png").downsample_box(36, 10)
    bar_red = hsv_ramp(bar_red, None, 0.95, 0.90)
    bar_red.save(ROOT / "assets" / "sprites" / "barrier.png")

    bar_wht = Img.open(ko / "barrier_white.png").downsample_box(36, 10)
    bar_wht = hsv_ramp(bar_wht, None, 0.95, 0.88)
    bar_wht.save(ROOT / "assets" / "sprites" / "barrier_white.png")

    # Tires & pit barrels centered 12x12 in 16x16 with slight night tone
    for src_name, dst_name in [
        ("tires_white.png", "tires.png"),
        ("barrel_red.png", "pitbarrel_red.png"),
        ("barrel_blue.png", "pitbarrel_blue.png"),
    ]:
        s = Img.open(ko / src_name).downsample_box(12, 12)
        s = hsv_ramp(s, None, 0.95, 0.88)
        o = Img(16, 16)
        o.paste(s, 2, 2)
        o.save(ROOT / "assets" / "sprites" / dst_name)

    # Corner chevron arrow sign cropped from OpenRTP World.png (CC0)
    wld = Img.open(SRC / "openrtp" / "ChipSet" / "World.png")
    # World.png has 4 chevron tiles at (12,12)..(13,13) — pick right/up chevron (13, 13)
    chev = wld.cell(13, 13)
    chev = hsv_ramp(chev, None, 1.10, 0.95)
    chev.save(ROOT / "assets" / "sprites" / "arrow_sign.png")

    # Far-field night mountain skyline backdrop cropped & night-ramped from OpenRTP frost.png
    fr = Img.open(ROOT / "assets" / "backdrops" / "frost.png")
    sky_strip = fr.crop(0, 0, 512, 72)
    sky_night = hsv_ramp(sky_strip, None, 0.80, 0.34, (0.72, 0.80, 1.24))
    # Smooth sky-to-black gradient fade above the mountain ridge
    sky_out = Img(512, 128)
    ns = Img.open(SRC / "openrtp" / "Panorama" / "Night Sky1.png").crop(0, 0, 512, 128)
    ns = hsv_ramp(ns, None, 0.8, 0.45, (0.72, 0.80, 1.15))
    sky_out.paste(ns, 0, 0)
    for y in range(72):
        # Smooth alpha fade at top 24px so mountain sky blends seamlessly into pitch-black sky
        fade = min(1.0, y / 22.0) if y < 22 else 1.0
        for x in range(512):
            r, g, b, _ = sky_night.get(x, y)
            br, bg, bb, _ = sky_out.get(x, 56 + y)
            sky_out.put(x, 56 + y, (
                int(r * fade + br * (1.0 - fade)),
                int(g * fade + bg * (1.0 - fade)),
                int(b * fade + bb * (1.0 - fade)),
                255,
            ))
    sky_out.save(ROOT / "assets" / "ui" / "ridge_sky.png")
    print("Wrote highway props and assets/ui/ridge_sky.png")


if __name__ == "__main__":
    build_night_ow_atlas()
    build_highway_props()
