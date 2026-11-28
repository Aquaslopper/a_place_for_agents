#!/usr/bin/env python3
"""Compose multi-story SNES building facades from the retro_Exterior chipset.

The town/overworld buildings used to be flat single-story cottage icons drawn
from scratch. The retro_Exterior sheet already ships the real facade pieces —
timber-frame walls, framed windows, a curtained doorway, stone foundations and
red/blue shingle roofs. This composes those cells into proper two-story Lufia II
style facades with a hard outline, instead of inventing new art.

    python3 tools/building_facades.py            # write assets/sprites/*.png
    python3 tools/building_facades.py --preview  # also write a review sheet
"""
import argparse
from PIL import Image, ImageDraw

from rtp_sheet import REXT, rtile, rcell, save, canvas

OUTL = (24, 20, 30, 255)          # hard silhouette outline (SNES dark)
BEAM = (60, 44, 30, 255)          # floor divider beam
BEAM_HI = (96, 72, 48, 255)
STONE_BASE = (70, 74, 82, 255)

# --- source cells (all from the retro Exterior chipset) ---------------------
def cell(c, r, w=1, h=1):
    return rcell(REXT, c, r, w, h)

WALL_PLANK = rtile(REXT, 16, 4)        # horizontal wood planks
WALL_TIMBER = rtile(REXT, 17, 4)       # half-timbered brace
WIN_SMALL = rtile(REXT, 25, 2)         # 4-pane blue window, wood frame
WIN_ARCH = rtile(REXT, 27, 2)          # arched blue window, stone frame
WIN_WIDE = rcell(REXT, 25, 3, 2, 1)    # wide 6-pane shop window (32x16)
DOORWAY = rtile(REXT, 26, 2)           # curtained entrance
SHINGLE_RED = rcell(REXT, 14, 12, 2, 2)   # 32x32 red shingle texture
SHINGLE_BLUE = rcell(REXT, 16, 14, 2, 2)  # 32x32 blue shingle texture
STONE = rtile(REXT, 18, 3)             # grey stone


def tile_fill(img, tex, x0, y0, x1, y1):
    """Tile a texture across a rectangle (crop-local)."""
    tw, th = tex.size
    for y in range(y0, y1, th):
        for x in range(x0, x1, tw):
            img.alpha_composite(tex, (x, y))


def outline(img, color=OUTL):
    """Add a 1px hard outline around every opaque silhouette edge."""
    px = img.load()
    w, h = img.size
    edges = []
    for y in range(h):
        for x in range(w):
            if px[x, y][3] == 0:
                continue
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = x + dx, y + dy
                if nx < 0 or ny < 0 or nx >= w or ny >= h or px[nx, ny][3] == 0:
                    edges.append((nx, ny))
                    break
    for x, y in edges:
        if 0 <= x < w and 0 <= y < h:
            px[x, y] = color
    return img


def roof_band(w, color, pitch=6):
    """A shingled roof band, slightly pitched, overhanging the wall."""
    tex = SHINGLE_RED if color == 'red' else SHINGLE_BLUE
    rh = 22
    img = canvas(w, rh)
    # trapezoid: ridge inset by `pitch` at top, full width at eave
    mask = Image.new('L', (w, rh), 0)
    md = ImageDraw.Draw(mask)
    md.polygon([(pitch, 0), (w - pitch, 0), (w, rh), (0, rh)], fill=255)
    body = canvas(w, rh)
    tile_fill(body, tex, 0, 0, w, rh)
    img.paste(body, (0, 0), mask)
    d = ImageDraw.Draw(img)
    # ridge cap + eave shadow
    d.line([(pitch, 0), (w - pitch, 0)], fill=BEAM_HI)
    d.line([(0, rh - 1), (w, rh - 1)], fill=BEAM)
    return img


def window_row(img, y, w, kind, count, margin=8):
    """Place `count` windows evenly across a story at height y."""
    win = WIN_ARCH if kind == 'arch' else WIN_SMALL
    ww, wh = win.size
    span = w - 2 * margin
    if count <= 1:
        xs = [(w - ww) // 2]
    else:
        step = (span - ww) // (count - 1)
        xs = [margin + i * step for i in range(count)]
    for x in xs:
        img.alpha_composite(win, (x, y))


def facade(w, roof, wall, upper_win, lower_win, door=True, sign=None,
           upper_count=3, lower_count=2):
    """Two-story facade. w = wall width; roof overhangs 4px each side."""
    rw = w + 8
    roof_h = 22
    story_h = 26
    beam_h = 3
    base_h = 7
    H = roof_h + story_h + beam_h + story_h + base_h
    img = canvas(rw, H)
    ox = 4  # wall offset (roof overhang)

    # roof
    img.alpha_composite(roof_band(rw, roof), (0, 0))

    # upper story wall
    uy = roof_h
    tile_fill(img, wall, ox, uy, ox + w, uy + story_h)
    window_row(img, uy + 5, w, upper_win, upper_count, margin=ox + 6)

    # floor divider beam
    by = uy + story_h
    d = ImageDraw.Draw(img)
    d.rectangle([ox, by, ox + w - 1, by + beam_h - 1], fill=BEAM)
    d.line([(ox, by), (ox + w - 1, by)], fill=BEAM_HI)

    # ground story wall
    gy = by + beam_h
    tile_fill(img, wall, ox, gy, ox + w, gy + story_h)
    # door centred, windows flanking
    if door:
        dw, dh = 16, 22
        dx = ox + (w - dw) // 2
        dy = gy + story_h - dh
        dd = ImageDraw.Draw(img)
        # recessed dark opening with a wood frame and lintel
        dd.rectangle([dx - 2, dy - 2, dx + dw + 1, dy + dh - 1], fill=BEAM)
        dd.rectangle([dx, dy, dx + dw - 1, dy + dh - 1], fill=(20, 16, 26, 255))
        dd.line([(dx - 2, dy - 2), (dx + dw + 1, dy - 2)], fill=BEAM_HI)
        # double door leaves with a centre seam + handles
        dd.line([(dx + dw // 2, dy + 2), (dx + dw // 2, dy + dh - 2)],
                fill=(48, 36, 26, 255))
        dd.rectangle([dx + 3, dy + 4, dx + dw // 2 - 2, dy + dh - 4],
                     outline=(58, 44, 32, 255))
        dd.rectangle([dx + dw // 2 + 2, dy + 4, dx + dw - 4, dy + dh - 4],
                     outline=(58, 44, 32, 255))
        px = img.load()
        px[dx + dw // 2 - 2, dy + dh // 2] = (180, 150, 90, 255)
        px[dx + dw // 2 + 2, dy + dh // 2] = (180, 150, 90, 255)
        # stone step
        dd.rectangle([dx - 3, dy + dh, dx + dw + 2, dy + dh + 1], fill=STONE_BASE)
        # flanking windows
        if lower_count >= 1:
            img.alpha_composite(WIN_SMALL, (ox + 5, gy + 6))
        if lower_count >= 2:
            img.alpha_composite(WIN_SMALL, (ox + w - 21, gy + 6))
    else:
        window_row(img, gy + 6, w, lower_win, lower_count, margin=ox + 6)

    # stone foundation
    fy = gy + story_h
    tile_fill(img, STONE, ox, fy, ox + w, fy + base_h)

    img = outline(img)
    return img


def build_all():
    out = {}
    # houses: red/blue/green roofs, timber walls, 2 stories
    out['house_0'] = facade(72, 'red', WALL_PLANK, 'small', 'small')
    out['house_1'] = facade(72, 'blue', WALL_PLANK, 'arch', 'small')
    out['house_2'] = facade(72, 'red', WALL_TIMBER, 'small', 'arch')
    out['house_3'] = facade(72, 'blue', WALL_TIMBER, 'arch', 'small')
    out['house_4'] = facade(72, 'red', WALL_PLANK, 'arch', 'arch')
    # shop: wide lit shop window on the ground floor, blue roof
    out['shop'] = facade(80, 'blue', WALL_PLANK, 'small', 'small',
                         door=True, lower_count=2)
    # inn: taller, arched windows, red roof
    out['inn'] = facade(80, 'red', WALL_PLANK, 'arch', 'arch',
                        door=True, lower_count=2)
    # manor: stone/timber, blue roof, more windows
    out['manor'] = facade(88, 'blue', WALL_TIMBER, 'arch', 'arch',
                          door=True, upper_count=4, lower_count=2)
    # temple: stone nave, arched windows, slate roof + a bell steeple
    temple = facade(80, 'blue', STONE, 'arch', 'arch', door=True,
                    upper_count=3, lower_count=2)
    td = ImageDraw.Draw(temple)
    tw = temple.width
    # steeple rising from the roof ridge
    sx = tw // 2 - 7
    td.rectangle([sx, -0, sx + 14, 18], fill=(90, 94, 104, 255))
    td.polygon([(sx - 2, 18), (sx + 7, 2), (sx + 16, 18)], fill=(70, 74, 84, 255))
    td.rectangle([sx + 4, 8, sx + 10, 16], fill=(20, 16, 26, 255))  # belfry
    td.line([(sx + 7, 2), (sx + 7, -0)], fill=BEAM_HI)
    temple = outline(temple)
    out['temple'] = temple
    # smithy: dark timber, a forge-glow window + chimney
    smithy = facade(80, 'red', WALL_PLANK, 'small', 'small', door=True,
                    lower_count=1)
    sd = ImageDraw.Draw(smithy)
    sw = smithy.width
    # chimney on the roof
    sd.rectangle([sw - 22, 0, sw - 14, 16], fill=(70, 60, 54, 255))
    sd.rectangle([sw - 23, 0, sw - 13, 3], fill=(96, 84, 76, 255))
    # forge glow in a ground window (replace left window with orange lit)
    gy = 22 + 26 + 3
    sd.rectangle([12, gy + 6, 26, gy + 18], fill=(40, 28, 20, 255))
    sd.rectangle([14, gy + 9, 24, gy + 16], fill=(224, 128, 48, 255))
    sd.rectangle([16, gy + 11, 22, gy + 15], fill=(255, 200, 90, 255))
    smithy = outline(smithy)
    out['smithy'] = smithy
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--preview', action='store_true')
    args = ap.parse_args()
    out = build_all()
    for name, img in out.items():
        save(img, 'sprites', name + '.png')
        print('wrote', name, img.size)
    if args.preview:
        names = list(out)
        comp = Image.new('RGBA', (len(names) * 120, 140), (70, 120, 60, 255))
        d = ImageDraw.Draw(comp)
        for i, n in enumerate(names):
            im = out[n]
            comp.alpha_composite(im, (i * 120 + 10, 130 - im.height))
            d.text((i * 120 + 10, 132), n, fill=(255, 255, 0))
        comp.convert('RGB').save('/tmp/facades_preview.png')
        print('preview -> /tmp/facades_preview.png')


if __name__ == '__main__':
    main()
