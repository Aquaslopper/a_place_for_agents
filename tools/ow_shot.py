#!/usr/bin/env python3
"""Render a real overworld frame from the game's own tilemap.

Builds tools/ow_shot.cpp (overworld generator + src/ow_tiles.cpp, no raylib),
runs it for the requested window, and composites its chipset cells from
assets/tiles/ow_world.png.  Site icons and the hero come from the same
assets/sprites files the game loads.

    python3 tools/ow_shot.py --seed 20261128 --x -10 --y -9 --w 16 --h 14 \
        --hero-x 0 --hero-y 0 --out docs/overworld_frame.png
"""

from __future__ import annotations

import argparse
import pathlib
import struct
import subprocess
import tempfile

from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parents[1]
ATLAS = ROOT / "assets" / "tiles" / "ow_world.png"
SPRITES = ROOT / "assets" / "sprites"

# Site icon per type/climate, mirroring siteIconTexture() in src/world.cpp.
SITE_SPRITES = {
    1: "ow_hamlet.png",       # HAMLET
    2: "ow_town.png",         # TOWN
    3: "ow_castle_blue.png",  # CITY
    4: "ow_castle_grey.png",  # CASTLE
    5: "ow_cave_grass.png",   # CAVE
    6: "ow_tower.png",        # TOWER
    7: "ow_temple.png",       # TEMPLE
    8: "ow_ruins.png",        # RUINS
    9: "ow_camp.png",         # CAMP
}
SITE_SPRITES_SNOW = {
    1: "ow_town_snow.png", 2: "ow_town_snow.png",
    5: "ow_cave_snow.png",
}
SITE_SPRITES_SAND = {5: "ow_cave_sand.png"}


def compile_dump(binary: pathlib.Path) -> None:
    cmd = [
        "g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Wno-unused-parameter",
        f"-I{ROOT / 'src'}",
        str(ROOT / "src" / "overworld_gen.cpp"),
        str(ROOT / "src" / "ow_tiles.cpp"),
        str(ROOT / "tools" / "ow_shot.cpp"),
        "-o", str(binary),
    ]
    subprocess.run(cmd, check=True, cwd=ROOT)


def read_dump(path: pathlib.Path):
    data = path.read_bytes()
    assert data[:8] == b"OWSHOT1\0", "not an owshot file"
    off = 8
    seed, x0, y0, w, h, frame, hero_x, hero_y = struct.unpack_from("<Iiiiiiii", data, off)
    off += 32
    (nsites,) = struct.unpack_from("<I", data, off)
    off += 4
    sites = []
    for _ in range(nsites):
        stype, tx, ty, climate, ln = struct.unpack_from("<BiiBB", data, off)
        off += 1 + 4 + 4 + 1 + 1
        name = data[off:off + ln].decode("utf-8", "replace")
        off += ln
        sites.append((stype, tx, ty, climate, name))
    tiles = []
    for _ in range(w * h):
        (n,) = struct.unpack_from("<B", data, off)
        off += 1
        draws = []
        for _ in range(n):
            slot, flags = struct.unpack_from("<BB", data, off)
            off += 2
            draws.append((slot, flags))
        tiles.append(draws)
    return dict(seed=seed, x=x0, y=y0, w=w, h=h, frame=frame,
                hero=(hero_x, hero_y), sites=sites, tiles=tiles)


def flip(img: Image.Image, flags: int) -> Image.Image:
    if flags & 1:
        img = img.transpose(Image.FLIP_LEFT_RIGHT)
    if flags & 2:
        img = img.transpose(Image.FLIP_TOP_BOTTOM)
    return img


def sprite_for_site(stype: int, climate: int) -> Image.Image | None:
    name = None
    if climate == 2:  # snow
        name = SITE_SPRITES_SNOW.get(stype, SITE_SPRITES.get(stype))
    elif climate == 1:  # sand
        name = SITE_SPRITES_SAND.get(stype, SITE_SPRITES.get(stype))
    else:
        name = SITE_SPRITES.get(stype)
    if not name:
        return None
    p = SPRITES / name
    return Image.open(p).convert("RGBA") if p.exists() else None


def render(frame: dict, *, hero: bool = True) -> Image.Image:
    w, h = frame["w"], frame["h"]
    canvas = Image.new("RGBA", (w * 16, h * 16), (0, 0, 0, 255))
    atlas = Image.open(ATLAS).convert("RGBA")
    cols = atlas.width // 16
    cache: dict[tuple[int, int], Image.Image] = {}

    for j in range(h):
        for i in range(w):
            for slot, flags in frame["tiles"][j * w + i]:
                key = (slot, flags)
                cell = cache.get(key)
                if cell is None:
                    cx, cy = (slot % cols) * 16, (slot // cols) * 16
                    cell = flip(atlas.crop((cx, cy, cx + 16, cy + 16)), flags)
                    cache[key] = cell
                canvas.alpha_composite(cell, (i * 16, j * 16))

    ox, oy = frame["x"] * 16, frame["y"] * 16

    def blit_foot(img: Image.Image, tx: int, ty: int) -> None:
        cx = (tx + 0.5) * 16 - ox
        fy = (ty + 1) * 16 - oy
        canvas.alpha_composite(img, (round(cx - img.width / 2), round(fy - img.height)))

    order = []
    for stype, tx, ty, climate, name in frame["sites"]:
        img = sprite_for_site(stype, climate)
        if img is not None:
            order.append((ty, 0, img, tx, ty))
    hx, hy = frame["hero"]
    if hero:
        sheet = Image.open(SPRITES / "hero_alt0.png").convert("RGBA")
        # The game draws the walking frame at 19x25 inside its 24x32 cell.
        hero_img = sheet.crop((24, 0, 48, 32)).resize((19, 25), Image.NEAREST)
        order.append((hy, 1, hero_img, hx, hy))
    order.sort(key=lambda t: (t[0], t[1]))
    for _, _, img, tx, ty in order:
        blit_foot(img, tx, ty)
    return canvas


def present(native: Image.Image, scale: int, stretch43: bool) -> Image.Image:
    img = native.resize((native.width * scale, native.height * scale), Image.NEAREST)
    if stretch43:
        # SNES pixels are not square: present the 256x224 canvas at 4:3.
        width = round(img.height * 4 / 3)
        img = img.resize((width, img.height), Image.NEAREST)
    return img


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--seed", type=int, default=20261128)
    ap.add_argument("--x", type=int, default=-8)
    ap.add_argument("--y", type=int, default=-7)
    ap.add_argument("--w", type=int, default=16)
    ap.add_argument("--h", type=int, default=14)
    ap.add_argument("--frame", type=int, default=0)
    ap.add_argument("--hero-x", type=int, default=0)
    ap.add_argument("--hero-y", type=int, default=0)
    ap.add_argument("--no-hero", action="store_true")
    ap.add_argument("--no-sites", action="store_true")
    ap.add_argument("--scale", type=int, default=3)
    ap.add_argument("--no-stretch", action="store_true")
    ap.add_argument("--out", default="ow_shot.png")
    ap.add_argument("--raw", help="also write the native-resolution frame here")
    args = ap.parse_args()

    with tempfile.TemporaryDirectory(prefix="apfa-owshot-") as tmp:
        binary = pathlib.Path(tmp) / "ow_shot"
        compile_dump(binary)
        dump = pathlib.Path(tmp) / "frame.bin"
        cmd = [str(binary), "--seed", str(args.seed), "--x", str(args.x),
               "--y", str(args.y), "--w", str(args.w), "--h", str(args.h),
               "--frame", str(args.frame), "--hero-x", str(args.hero_x),
               "--hero-y", str(args.hero_y), "--out", str(dump)]
        if args.no_sites:
            cmd.append("--no-sites")
        subprocess.run(cmd, check=True, cwd=ROOT)
        frame = read_dump(dump)

    native = render(frame, hero=not args.no_hero)
    out = pathlib.Path(args.out)
    if not out.is_absolute():
        out = ROOT / out
    out.parent.mkdir(parents=True, exist_ok=True)
    present(native, args.scale, not args.no_stretch).save(out)
    if args.raw:
        raw = pathlib.Path(args.raw)
        if not raw.is_absolute():
            raw = ROOT / raw
        native.save(raw)
    print(f"wrote {out}  from {frame['w']}x{frame['h']} tiles at {frame['x']},{frame['y']}  "
          f"sites={len(frame['sites'])}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
