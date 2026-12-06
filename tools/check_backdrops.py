#!/usr/bin/env python3
"""Guard against CPU-hog / hidden-code battle backdrops creeping back in.

Checks, for every runtime backdrop in assets/backdrops/:
  * valid PNG signature and CRCs
  * chunk whitelist IHDR/IDAT/IEND only -- no tEXt/iTXt/zTXt/eXIf payloads,
    no ancillary chunks smuggling data
  * IEND is the last chunk and ends exactly at EOF (no appended code)
  * IHDR is the native 272x168 RGBA8 non-interlaced SNES backdrop size
  * IDAT inflates to exactly one scanline per row at the expected size

And for src/battle.cpp drawBattleBackdrop():
  * exactly one DrawTexturePro call site (one blit per frame)
  * no loops, no sinf/cosf, no hash2i, no per-frame rectangle/circle drawing

    python3 tools/check_backdrops.py

Regenerate the baked dungeon/sea backdrops with:

    python3 tools/gen_battle_backdrops.py
"""

import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BACKDROPS = ROOT / "assets" / "backdrops"
W, H = 272, 168

REQUIRED = [
    "meadow.png", "forest.png", "amber.png", "fen.png", "heath.png",
    "frost.png", "dunes.png", "castle_field.png", "sea.png", "town.png",
    "dungeon_mossy.png", "dungeon_rooted.png", "dungeon_amber.png",
    "dungeon_mire.png", "dungeon_heath.png", "dungeon_frost.png",
    "dungeon_sunscorch.png", "dungeon_crypt.png", "dungeon_crystal.png",
    "dungeon_sanctum.png", "dungeon_volcano.png", "dungeon_mine.png",
]

failures = []


def check_png(path):
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        return failures.append(f"{path.name}: bad PNG signature")
    off, seen, idat = 8, [], b""
    while off < len(data):
        if off + 8 > len(data):
            return failures.append(f"{path.name}: truncated chunk header")
        length = struct.unpack(">I", data[off:off + 4])[0]
        tag = data[off + 4:off + 8]
        body = data[off + 8:off + 8 + length]
        crc_stored = struct.unpack(">I", data[off + 8 + length:off + 12 + length])[0]
        if crc_stored != zlib.crc32(tag + body) & 0xFFFFFFFF:
            return failures.append(f"{path.name}: bad CRC in {tag!r}")
        seen.append(tag)
        if tag == b"IHDR":
            w, h, depth, ctype, _comp, _filt, interlace = struct.unpack(">IIBBBBB", body)
            if (w, h, depth, ctype, interlace) != (W, H, 8, 6, 0):
                return failures.append(
                    f"{path.name}: IHDR {w}x{h} depth={depth} type={ctype} "
                    f"interlace={interlace}, expected {W}x{H} RGBA8 non-interlaced")
        elif tag == b"IDAT":
            idat += body
        elif tag == b"IEND":
            if off + 12 + length != len(data):
                return failures.append(f"{path.name}: trailing bytes after IEND "
                                       f"({len(data) - off - 12 - length} bytes)")
            break
        off += 12 + length
    else:
        return failures.append(f"{path.name}: no IEND chunk")
    bad = [t for t in seen if t not in (b"IHDR", b"IDAT", b"IEND")]
    if bad:
        return failures.append(f"{path.name}: non-image chunks present: {bad}")
    if seen[0] != b"IHDR" or seen.count(b"IHDR") != 1 or seen[-1] != b"IEND":
        return failures.append(f"{path.name}: malformed chunk sequence {seen[:4]}...")
    try:
        raw = zlib.decompress(idat)
    except zlib.error as e:
        return failures.append(f"{path.name}: IDAT does not inflate: {e}")
    stride = 1 + W * 4
    if len(raw) != H * stride:
        return failures.append(f"{path.name}: inflated {len(raw)} bytes, expected {H * stride}")
    if any(raw[y * stride] > 4 for y in range(H)):
        return failures.append(f"{path.name}: invalid scanline filter byte")


def check_battle_code():
    src = (ROOT / "src" / "battle.cpp").read_text()
    start = src.find("static void drawBattleBackdrop(")
    end = src.find("static std::string weaknessTag", start)
    if start < 0 or end < 0:
        return failures.append("battle.cpp: drawBattleBackdrop/weaknessTag markers not found")
    body = "\n".join(line.split("//", 1)[0] for line in src[start:end].splitlines())
    if body.count("DrawTexturePro(") != 1:
        failures.append(f"battle.cpp: drawBattleBackdrop must blit exactly once, "
                        f"found {body.count('DrawTexturePro(')} DrawTexturePro calls")
    for hog in ("for (", "for(", "while", "sinf", "cosf", "hash2i", "DrawRectangle",
                "DrawCircle", "DrawTriangle", "DrawEllipse", "DrawTexture("):
        if hog in body:
            failures.append(f"battle.cpp: drawBattleBackdrop contains per-frame hog token {hog!r}")
    if len(body.splitlines()) > 45:
        failures.append(f"battle.cpp: drawBattleBackdrop is {len(body.splitlines())} lines; "
                        "backdrops must stay a simple static blit")
    # Every battle context must select a static PNG through this one blit:
    # sea / dungeon themes / town / boss castle / biome fields.
    for tok in ("seaBattlefield", "dungeonBattlefield", "townBattlefield",
                "castleBattlefield", "battlefield["):
        if tok not in body:
            failures.append(f"battle.cpp: drawBattleBackdrop no longer selects {tok} "
                            "(a battle background is bypassing the static blit)")
    # No gradient-drawn background layers anywhere in the battle screen.
    code_only = "\n".join(line.split("//", 1)[0] for line in src.splitlines())
    if "DrawRectangleGradient" in code_only:
        failures.append("battle.cpp: DrawRectangleGradient found; battle backgrounds "
                        "must be static PNGs, not per-frame gradient draws")


def main():
    for name in REQUIRED:
        p = BACKDROPS / name
        if not p.exists():
            failures.append(f"missing backdrop: assets/backdrops/{name}")
        else:
            check_png(p)
    check_battle_code()
    if failures:
        print("BACKDROP CHECK FAILED:")
        for f in failures:
            print(f"  - {f}")
        return 1
    print(f"OK: {len(REQUIRED)} backdrops are clean 272x168 PNGs "
          "(IHDR+IDAT+IEND, no trailing data);")
    print("OK: drawBattleBackdrop is a single static blit (no loops/sinf/hash/per-frame draws).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
