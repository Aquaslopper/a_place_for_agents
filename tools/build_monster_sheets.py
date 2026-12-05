#!/usr/bin/env python3
"""Build the 6 unified native 288x256 RGBA OpenRTP monster CharSet sheets.

Reads strictly from vendored upstream EasyRPG OpenRTP CharSets under
assets/source/openrtp/CharSet/ (CC-BY 4.0 / CC0, see AUTHORS.md).
Zero upscaling, zero resampling, zero synthetic/drawn pixels:
  - converts palette index 0 (or top-left key pixel) to alpha 0
  - removes detached dark baked oval shadows below airborne cells so the
    engine draws a single consistent dynamic ground shadow in dungeons & battle

Because .github/workflows/build.yml strips assets/source/ from release zips,
the resulting 6 sheets live in assets/sprites/openrtp_*.png alongside
assets/sprites/party_walks.png.
"""
import os
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC_DIR = os.path.join(ROOT, "assets", "source", "openrtp", "CharSet")
OUT_DIR = os.path.join(ROOT, "assets", "sprites")


def read_png_rgba(path):
    with open(path, "rb") as f:
        data = f.read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", f"Not a PNG: {path}"
    pos = 8
    idat = bytearray()
    plte = None
    trns = None
    w = h = bd = ct = 0
    while pos < len(data):
        ln, typ = struct.unpack(">I4s", data[pos:pos + 8])
        chunk = data[pos + 8:pos + 8 + ln]
        pos += 12 + ln
        if typ == b"IHDR":
            w, h, bd, ct, *_ = struct.unpack(">IIBBBBB", chunk)
        elif typ == b"PLTE":
            plte = chunk
        elif typ == b"tRNS":
            trns = chunk
        elif typ == b"IDAT":
            idat.extend(chunk)
        elif typ == b"IEND":
            break
    assert bd == 8, f"Unsupported bit depth {bd} in {path}"
    raw = zlib.decompress(bytes(idat))
    bpp = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ct]
    st = w * bpp
    out = bytearray(h * st)
    for y in range(h):
        ft = raw[y * (st + 1)]
        row = raw[y * (st + 1) + 1:(y + 1) * (st + 1)]
        dst = y * st
        for i in range(st):
            x = row[i]
            a = out[dst + i - bpp] if i >= bpp else 0
            b = out[dst - st + i] if y > 0 else 0
            c = out[dst - st + i - bpp] if (y > 0 and i >= bpp) else 0
            if ft == 0:
                v = x
            elif ft == 1:
                v = (x + a) & 255
            elif ft == 2:
                v = (x + b) & 255
            elif ft == 3:
                v = (x + ((a + b) >> 1)) & 255
            else:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                v = (x + (a if (pa <= pb and pa <= pc) else (b if pb <= pc else c))) & 255
            out[dst + i] = v

    rgba = bytearray(w * h * 4)
    key_rgb = None
    if ct == 2:
        key_rgb = (out[0], out[1], out[2])
    elif ct == 6 and out[3] == 255:
        key_rgb = (out[0], out[1], out[2])

    for y in range(h):
        for x in range(w):
            o = (y * w + x) * 4
            if ct == 3:
                idx = out[y * st + x]
                rgba[o:o + 3] = plte[idx * 3:idx * 3 + 3]
                if idx == 0:
                    rgba[o + 3] = 0
                elif trns and idx < len(trns):
                    rgba[o + 3] = trns[idx]
                else:
                    rgba[o + 3] = 255
            elif ct == 2:
                r, g, b = out[y * st + x * 3:y * st + x * 3 + 3]
                rgba[o:o + 3] = bytes((r, g, b))
                rgba[o + 3] = 0 if (r, g, b) == key_rgb else 255
            elif ct == 6:
                r, g, b, a = out[y * st + x * 4:y * st + x * 4 + 4]
                if key_rgb is not None and a == 255 and (r, g, b) == key_rgb:
                    rgba[o:o + 4] = b"\x00\x00\x00\x00"
                else:
                    rgba[o:o + 4] = bytes((r, g, b, a))
            else:
                raise ValueError(f"Unsupported PNG color type {ct} in {path}")
    return w, h, rgba


def write_png_rgba(path, w, h, rgba):
    def chunk(typ, data):
        crc = zlib.crc32(typ + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + typ + data + struct.pack(">I", crc)

    raw = bytearray()
    st = w * 4
    for y in range(h):
        raw.append(0)
        raw.extend(rgba[y * st:(y + 1) * st])
    comp = zlib.compress(bytes(raw), 9)
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", comp))
        f.write(chunk(b"IEND", b""))


def copy_block(dst, dw, dcx, dcy, src, sw, scx, scy):
    """Copy a 72x128 OpenRTP CharSet block (3x4 frames of 24x32) 1:1."""
    dx0, dy0 = dcx * 72, dcy * 128
    sx0, sy0 = scx * 72, scy * 128
    for y in range(128):
        do = ((dy0 + y) * dw + dx0) * 4
        so = ((sy0 + y) * sw + sx0) * 4
        dst[do:do + 72 * 4] = src[so:so + 72 * 4]


def strip_detached_shadow(rgba, w, cx, cy):
    """Remove baked dark oval shadows beneath airborne 24x32 frames.

    Handles both detached ovals (when bobbing up) and ovals touching the toe
    pixel by 1 row (when bobbing down): every row in the shadow is strictly
    near-black (max channel <= 32) at the very bottom (y >= 27), whereas the
    actual boots/feet immediately above always carry lit shading (> 100).
    """
    removed = 0
    bx0, by0 = cx * 72, cy * 128
    for row in range(4):
        for col in range(3):
            fx0, fy0 = bx0 + col * 24, by0 + row * 32
            for y in range(31, 26, -1):
                opaque = []
                max_lum = 0
                for x in range(24):
                    o = ((fy0 + y) * w + fx0 + x) * 4
                    if rgba[o + 3] > 0:
                        opaque.append(o)
                        max_lum = max(max_lum, rgba[o], rgba[o + 1], rgba[o + 2])
                if not opaque:
                    continue
                if max_lum <= 32 and len(opaque) >= 2:
                    for o in opaque:
                        rgba[o:o + 4] = b"\x00\x00\x00\x00"
                        removed += 1
                else:
                    break
    return removed


def load_src(name):
    w, h, rgba = read_png_rgba(os.path.join(SRC_DIR, name))
    assert (w, h) == (288, 256), f"Expected 288x256 for {name}, got {w}x{h}"
    return rgba


def main():
    m1 = load_src("Monster1.png")
    m2 = load_src("Monster2.png")
    m3 = load_src("Monster3.png")
    an = load_src("Animal.png")
    a3 = load_src("Actor3.png")
    p2 = load_src("People2.png")
    p3 = load_src("People3.png")
    p5 = load_src("People5.png")
    o1 = load_src("Object1.png")

    r_fae = strip_detached_shadow(m2, 288, 0, 0)  # Faerie
    r_har = strip_detached_shadow(m3, 288, 0, 0)  # Harpy

    # openrtp_foes_a.png: 8 authentic OpenRTP humanoid/celestial/fae enemy cells
    foes_a = bytearray(288 * 256 * 4)
    layout_a = [
        (0, 0, a3, 2, 0),  # Highway Bandit (hooded leather rogue)
        (1, 0, a3, 0, 0),  # Crimson Samurai (red horned armor)
        (2, 0, a3, 1, 0),  # Wandering Ronin (black-haired swordsman)
        (3, 0, a3, 3, 0),  # Shadow Kunoichi (scarfed orange/black assassin)
        (0, 1, p2, 0, 0),  # Dark Warlock (wide-brim hat, gold-trim black coat)
        (1, 1, p2, 2, 1),  # Fallen Seraph (haloed red-haired winged angel)
        (2, 1, p2, 3, 1),  # Forest Pixie (tiny emerald butterfly sprite)
        (3, 1, p3, 3, 1),  # Cobalt Knight (blue horned full-plate guard)
    ]
    for dcx, dcy, src, scx, scy in layout_a:
        copy_block(foes_a, 288, dcx, dcy, src, 288, scx, scy)
    r_ser = strip_detached_shadow(foes_a, 288, 1, 1)  # Fallen Seraph
    r_pix = strip_detached_shadow(foes_a, 288, 2, 1)  # Forest Pixie

    # openrtp_foes_b.png: 8 additional authentic OpenRTP enemy & mimic cells
    foes_b = bytearray(288 * 256 * 4)
    layout_b = [
        (0, 0, p5, 0, 0),  # Mad Jester (blue star-cap court fool)
        (1, 0, p5, 2, 0),  # Blood Shinobi (crimson-bandana ninja)
        (2, 0, p5, 0, 1),  # Bamboo Ronin (straw-hat blue samurai)
        (3, 0, p2, 2, 0),  # Iron Monk (orange-robe martial artist)
        (0, 1, p2, 0, 1),  # Dusk Cultist (purple-vest rogue/acolyte)
        (1, 1, a3, 3, 1),  # Dune Chieftain (feathered desert warrior)
        (2, 1, o1, 2, 1),  # Crimson Mimic (animated ornate red chest)
        (3, 1, o1, 3, 1),  # Oak Mimic (animated wooden chest)
    ]
    for dcx, dcy, src, scx, scy in layout_b:
        copy_block(foes_b, 288, dcx, dcy, src, 288, scx, scy)

    outputs = [
        ("openrtp_monster1.png", m1),
        ("openrtp_monster2.png", m2),
        ("openrtp_monster3.png", m3),
        ("openrtp_animal.png", an),
        ("openrtp_foes_a.png", foes_a),
        ("openrtp_foes_b.png", foes_b),
    ]
    total_bytes = 0
    for name, buf in outputs:
        p = os.path.join(OUT_DIR, name)
        write_png_rgba(p, 288, 256, buf)
        sz = os.path.getsize(p)
        total_bytes += sz
        print(f"Wrote {name:24s}  288x256 RGBA  {sz:6d} B")
    print(f"Total: {total_bytes} B across 6 sheets (stripped shadow px: faerie={r_fae}, harpy={r_har}, seraph={r_ser}, pixie={r_pix})")


if __name__ == "__main__":
    main()
