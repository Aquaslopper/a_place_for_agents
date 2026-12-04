#!/usr/bin/env python3
"""Disassemble Departure Mono (SIL OFL 1.1, Helena Zhang) vector contours into
a 1:1 native pixel-perfect bitmap font atlas for 256x224 SNES rendering.

Why we disassemble the .otf with fontTools instead of calling LoadFontEx():
  Departure Mono is constructed on a strict 50-font-unit integer grid
  (UPM=550 -> 11px, advance=350 -> 7px, cap-height=400 -> 8px, x-height=300 -> 6px).
  General-purpose TTF/OTF rasterizers (stb_truetype / FreeType) resample and
  anti-alias stems at small sizes, blurring or dropping 1px strokes at 256x224.
  By walking every glyph's exact CFF/TrueType polygon contour and evaluating
  point-in-polygon winding at exact grid-cell centers ((cx + 0.5)*50, (cy + 0.5)*50),
  we recover the author's exact 1-bit pixel matrix for every glyph.

Outputs:
  assets/fonts/departure_mono_snes.png   -- 16x8 grid of 7x11 pure 1-bit white RGBA cells
  assets/fonts/OFL.txt                   -- SIL Open Font License 1.1 (Helena Zhang)
  assets/fonts/DEPARTURE_MONO_METRICS.json -- exact cell metrics + extra codepoint slots
"""
from __future__ import annotations

import json
import math
import pathlib
import shutil
import sys
from functools import reduce
from math import gcd

from fontTools.pens.recordingPen import RecordingPen
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parents[1]
OUT_DIR = ROOT / "assets" / "fonts"
SRC_OTF = pathlib.Path("/tmp/departure_repo/public/assets/DepartureMono-1.500.otf")
SRC_LIC = pathlib.Path("/tmp/departure_repo/public/assets/LICENSE")

# Cell geometry (recovered directly from DepartureMono-1.500.otf, step=50 units/px)
CELL_W = 7    # 350 / 50 = 7px monospace advance (including 1px right sidebearing)
CELL_H = 11   # y in [-100, +450] / 50 = [-2, +9) -> 11px total cell height
Y_TOP_PX = 9  # top row (row 0) covers [400..450]; cap top (400) starts at row 1!
              # So A-Z occupies rows 1..8 (exact 8px cap height matching existing layout),
              # ascenders/accents can reach row 0, and descenders (g,j,p,q,y) occupy rows 9..10.
GRID_COLS = 16
GRID_ROWS = 8  # 128 slots: 0..94 = ASCII 32..126, 95..127 = useful UI/UTF-8 glyphs

# Extra UTF-8 codepoints placed at atlas indices 95..111
EXTRA_CODEPOINTS = [
    (0x2014, "emdash"),     # 95: —
    (0x2013, "endash"),     # 96: –
    (0x00D7, "multiply"),   # 97: ×
    (0x00B1, "plusminus"),  # 98: ±
    (0x2192, "arrowright"), # 99: →
    (0x2190, "arrowleft"),  # 100: ←
    (0x2191, "arrowup"),    # 101: ↑
    (0x2193, "arrowdown"),  # 102: ↓
    (0x2022, "bullet"),     # 103: •
    (0x2026, "ellipsis"),   # 104: …
    (0x2605, "blackstar"),  # 105: ★
    (0x2665, "heart"),      # 106: ♥
    (0x25C6, "diamond"),    # 107: ◆
    (0x25B2, "triup"),      # 108: ▲
    (0x25BC, "tridown"),    # 109: ▼
    (0x00B0, "degree"),     # 110: °
    (0x00E9, "eacute"),     # 111: é
]


def contour_polygons(glyph) -> list[list[tuple[float, float]]]:
    """Extract closed polygon contours from a fontTools glyph (flattening any curves)."""
    pen = RecordingPen()
    glyph.draw(pen)
    polys: list[list[tuple[float, float]]] = []
    cur: list[tuple[float, float]] = []
    for op, pts in pen.value:
        if op == "moveTo":
            if cur:
                polys.append(cur)
            cur = [pts[0]]
        elif op == "lineTo":
            cur.append(pts[0])
        elif op == "curveTo":
            # Flatten cubic bezier in case a symbol has curves (Departure Mono is orthogonal!)
            p0 = cur[-1]
            p1, p2, p3 = pts
            for s in range(1, 9):
                t = s / 8.0
                mt = 1.0 - t
                x = mt**3 * p0[0] + 3 * mt**2 * t * p1[0] + 3 * mt * t**2 * p2[0] + t**3 * p3[0]
                y = mt**3 * p0[1] + 3 * mt**2 * t * p1[1] + 3 * mt * t**2 * p2[1] + t**3 * p3[1]
                cur.append((x, y))
        elif op == "qCurveTo":
            p0 = cur[-1]
            for pt in pts:
                cur.append(pt)
        elif op in ("closePath", "endPath"):
            if cur:
                polys.append(cur)
                cur = []
    if cur:
        polys.append(cur)
    return polys


def point_in_polygons_evenodd(px: float, py: float, polys: list[list[tuple[float, float]]]) -> bool:
    """Exact ray-casting even-odd fill rule (matches CFF/OTF orthogonal pixel geometry)."""
    inside = False
    for poly in polys:
        n = len(poly)
        if n < 3:
            continue
        x1, y1 = poly[-1]
        for x2, y2 in poly:
            if (y1 > py) != (y2 > py):
                x_int = x1 + (py - y1) * (x2 - x1) / (y2 - y1)
                if px < x_int:
                    inside = not inside
            x1, y1 = x2, y2
    return inside


def rasterize_glyph_exact(glyph, step: int) -> list[list[int]]:
    """Sample glyph contours at exact native pixel cell centers -> CELL_H x CELL_W binary matrix."""
    polys = contour_polygons(glyph)
    rows: list[list[int]] = []
    for r in range(CELL_H):
        # Row r covers font-unit y in [(Y_TOP_PX - r - 1)*step, (Y_TOP_PX - r)*step]
        fy = (Y_TOP_PX - r - 0.5) * step
        row: list[int] = []
        for c in range(CELL_W):
            fx = (c + 0.5) * step
            row.append(1 if point_in_polygons_evenodd(fx, fy, polys) else 0)
        rows.append(row)
    return rows


def main() -> None:
    otf_path = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else SRC_OTF
    if not otf_path.exists():
        raise SystemExit(f"Source font not found: {otf_path}")

    font = TTFont(str(otf_path))
    upm = font["head"].unitsPerEm
    cmap = font.getBestCmap()
    gs = font.getGlyphSet()
    hmtx = font["hmtx"]

    # Verify exact integer pixel grid GCD across all ASCII glyphs
    coords = set()
    for cp in range(32, 127):
        pen = RecordingPen()
        gs[cmap[cp]].draw(pen)
        for _, pts in pen.value:
            for x, y in pts:
                ix, iy = int(round(x)), int(round(y))
                if ix != 0:
                    coords.add(abs(ix))
                if iy != 0:
                    coords.add(abs(iy))
    step = reduce(gcd, coords)
    assert upm == 550 and step == 50, f"Unexpected grid: UPM={upm}, step={step}"
    print(f"[departure] Verified exact integer grid: UPM={upm}, unit={step} ({upm//step}px em), cell={CELL_W}x{CELL_H}px")

    # Build 16x8 pure white RGBA atlas (alpha 255 for lit pixel, 0 for empty)
    atlas = Image.new("RGBA", (GRID_COLS * CELL_W, GRID_ROWS * CELL_H), (255, 255, 255, 0))
    px = atlas.load()

    def blit_slot(slot: int, mat: list[list[int]]) -> None:
        ox = (slot % GRID_COLS) * CELL_W
        oy = (slot // GRID_COLS) * CELL_H
        for r in range(CELL_H):
            for c in range(CELL_W):
                if mat[r][c]:
                    px[ox + c, oy + r] = (255, 255, 255, 255)

    # Check if any ASCII glyph spills outside x=[0..6] or y=[-2..9)
    max_col_used = 0
    for cp in range(32, 127):
        gn = cmap[cp]
        adv = hmtx[gn][0]
        assert adv == CELL_W * step, f"Non-monospace glyph U+{cp:04X}: adv={adv}"
        mat = rasterize_glyph_exact(gs[gn], step)
        for r in range(CELL_H):
            for c in range(CELL_W):
                if mat[r][c] and c > max_col_used:
                    max_col_used = c
        blit_slot(cp - 32, mat)

    extra_found = {}
    for i, (cp, name) in enumerate(EXTRA_CODEPOINTS):
        slot = 95 + i
        if cp in cmap:
            mat = rasterize_glyph_exact(gs[cmap[cp]], step)
            # Check non-empty
            lit = sum(sum(r) for r in mat)
            if lit == 0 and cp == 0x2014:
                # Fallback clean emdash if empty
                mat[5] = [1, 1, 1, 1, 1, 1, 0]
            blit_slot(slot, mat)
            extra_found[f"U+{cp:04X}"] = {"slot": slot, "name": name, "lit": lit}
        else:
            # Clean fallback for missing glyph
            if cp == 0x2014:
                mat = [[0]*CELL_W for _ in range(CELL_H)]
                mat[5] = [1, 1, 1, 1, 1, 1, 0]
                blit_slot(slot, mat)
            print(f"[departure] Note: U+{cp:04X} ({name}) not in cmap")

    # Also build a compact, proportional-feel sanity stat
    print(f"[departure] ASCII 32..126 max col used: {max_col_used}/{CELL_W-1} | extra glyphs: {len(extra_found)}")

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    out_png = OUT_DIR / "departure_mono_snes.png"
    atlas.save(out_png)
    if SRC_LIC.exists():
        shutil.copy2(SRC_LIC, OUT_DIR / "OFL.txt")

    metrics = {
        "family": "Departure Mono",
        "version": "1.500",
        "author": "Helena Zhang",
        "license": "SIL Open Font License 1.1",
        "source": "https://github.com/rektdeckard/departure-mono",
        "units_per_em": upm,
        "pixel_unit": step,
        "cell_w": CELL_W,
        "cell_h": CELL_H,
        "advance_x": CELL_W,
        "cap_top_row": 1,
        "cap_height_px": 8,
        "x_height_px": 6,
        "baseline_row": 9,
        "grid_cols": GRID_COLS,
        "grid_rows": GRID_ROWS,
        "extra_codepoints": extra_found,
    }
    (OUT_DIR / "DEPARTURE_MONO_METRICS.json").write_text(json.dumps(metrics, indent=2) + "\n")
    print(f"[departure] Saved {out_png} ({out_png.stat().st_size} bytes, {atlas.size[0]}x{atlas.size[1]})")

    # Build a 4x zoomed visual specimen on authentic SNES navy window background
    spec = Image.new("RGBA", (256, 176), (14, 20, 56, 255))
    dr = ImageDraw.Draw(spec)
    dr.rectangle([2, 2, 253, 173], outline=(232, 236, 248, 255))

    def draw_str(text: str, x: int, y: int, col=(244, 246, 255, 255), scale=1) -> None:
        cx = x
        for ch in text:
            cp = ord(ch)
            if 32 <= cp <= 126:
                slot = cp - 32
            else:
                slot = next((95 + i for i, (ecp, _) in enumerate(EXTRA_CODEPOINTS) if ecp == cp), ord("?") - 32)
            sx = (slot % GRID_COLS) * CELL_W
            sy = (slot // GRID_COLS) * CELL_H
            glyph_im = atlas.crop((sx, sy, sx + CELL_W, sy + CELL_H))
            if scale > 1:
                glyph_im = glyph_im.resize((CELL_W * scale, CELL_H * scale), Image.NEAREST)
            # Drop shadow
            sh = Image.new("RGBA", glyph_im.size, (6, 8, 18, 230))
            spec.paste(sh, (cx + scale, y - scale + scale), glyph_im.getchannel("A"))
            fg = Image.new("RGBA", glyph_im.size, col)
            spec.paste(fg, (cx, y - scale), glyph_im.getchannel("A"))
            cx += CELL_W * scale

    draw_str("VALE OF ECHOES", 10, 10, (255, 224, 128, 255), scale=2)
    draw_str("Departure Mono v1.500 — 1:1 native", 10, 32, (168, 208, 255, 255))
    draw_str("Alden  LV 12  HP 148/148  MP 42/42", 10, 48, (244, 246, 255, 255))
    draw_str("Iris   LV 11  HP 112/112  MP 76/76", 10, 60, (244, 246, 255, 255))
    draw_str("Pip    LV 11  HP  98/ 98  MP 54/54", 10, 72, (244, 246, 255, 255))
    draw_str("DEF+4  ATK+12  MAG+8  SPD+3  ×2 ±1", 10, 88, (255, 226, 130, 255))
    draw_str("ABCDEFGHIJKLMNOPQRSTUVWXYZ", 10, 104, (230, 238, 255, 255))
    draw_str("abcdefghijklmnopqrstuvwxyz", 10, 117, (230, 238, 255, 255))
    draw_str("0123456789 !?.,:;+-*/=()[]{}'", 10, 130, (200, 240, 210, 255))
    draw_str("→ ← ↑ ↓ • … ★ ♥ ◆ ▲ ▼ ° é —", 10, 144, (255, 196, 168, 255))
    draw_str("The quick brown fox jumps gjpqy!", 10, 158, (244, 246, 255, 255))

    pathlib.Path("/tmp/eval_art").mkdir(parents=True, exist_ok=True)
    spec.resize((256 * 3, 176 * 3), Image.NEAREST).save("/tmp/eval_art/departure_specimen.png")
    print("[departure] Saved /tmp/eval_art/departure_specimen.png")


if __name__ == "__main__":
    main()
