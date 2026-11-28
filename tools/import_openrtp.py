#!/usr/bin/env python3
"""import_openrtp.py — adapt the vendored OpenRTP sheets to this game's layout.

This script adapts the OpenRTP package vendored under
``assets/source/openrtp/`` (see CREDITS.md for authors and licences). A few
small overlays and fallback objects are generated in-repository instead:

  * it crops chipset tiles (16x16 cells),
  * cuts sprites out of their magenta / cyan colour key,
  * re-orders RPG Maker 2000 walking frames (up / right / down / left)
    into the row order this renderer draws (down / up / right, mirrored for left),
  * composes cottages, a castle and battle effects out of the original pieces.

    python3 tools/import_openrtp.py

Two colour keys are in play: ``(0,147,146)`` on the charset sheets and
``(255,103,139)`` on the chipsets.
"""
from PIL import Image, ImageDraw
import art_objects
import art_misc
from rtp_sheet import (EXT, WLD, INT, DUN, KEY_CYAN, KEY_PINK, KEY_PINK2, load, keyed,
                       tile, rect, tcell, save, trim, canvas, centered, centered_mid, tint,
                       REXT, RWLD, RDUN, rtile, rcell)
from landscape_art import make_landscape, ramp, mute

# Muted hue-shifted families (ART_BIBLE 10.3): modern-sheet props that have
# no retro-sheet counterpart keep their silhouette and are palette-ramped
# into the walking-scale building families so they sit beside the retro art.
WOOD_FAMILY = '4a3a2c 6b5238 8a6c48 a8865c c0a074'
STONE_FAMILY = '4a5258 5c666c 707a7e 86908e 9ca49c b0b4a8'
CLAY_FAMILY = '5c3a3e 7c4a48 9c5c52 b87264 cf8a72'
from village_art import build_buildings
from town_art import build_town_art
from battle_scenery import build_backdrops

# =================================================================== 1. tiles
def build_tiles():
    """Ground textures, used as seamless 16x16 fills by the world renderer."""
    make_landscape()
    # Interior walls come from the RETRO dungeon chipset, not the modern
    # Interior sheet. The modern INT(15,0) is a lavender brick and INT(16,5)
    # is a red/green confetti mosaic — both read as wrong-era tiles forced
    # into every shop/inn wall. retro_Dungeon carries proper warm SNES brick.
    save(rtile(RDUN, 13, 3), 'tiles', 'brick.png')
    save(rtile(RDUN, 12, 4), 'tiles', 'brick_dark.png')
    save(tile(RDUN, 13, 6), 'tiles', 'dungeon_floor.png')
    save(mute(tile(INT, 13, 3)), 'tiles', 'plank_floor.png')
    # Floors: keep the retro exterior stone cells but stop ramping them into a
    # washed-out pale grey; use the woven retro surface directly so the shop
    # floor reads as 16-bit stone, not felt.
    save(rtile(REXT, 7, 10), 'tiles', 'tile_floor.png')
    save(rtile(REXT, 12, 11), 'tiles', 'stone_floor.png')
    save(mute(tile(INT, 16, 13)), 'tiles', 'carpet.png')

    # Small, transparent ground cover, not full shrubs or indoor furniture.
    for v in range(3):
        img = canvas(16, 16)
        d = ImageDraw.Draw(img)
        for x, y in [(3 + v, 12), (8, 10 + v), (12 - v, 13)]:
            d.line((x, y, x - 1, y - 3), fill=(49, 103, 43, 255))
            d.line((x, y, x + 1, y - 4), fill=(135, 181, 71, 255))
        save(img, 'tiles', f'tuft_{v}.png')
    save(trim(rcell(REXT, 18, 11, 1, 1)), 'tiles', 'flower_0.png')
    # Reuse scattered blossoms, not the large flowering bush, as a ground overlay.
    save(trim(rcell(REXT, 18, 11, 1, 1)).transpose(Image.Transpose.FLIP_LEFT_RIGHT),
         'tiles', 'flower_1.png')
    pebble = canvas(16, 16)
    d = ImageDraw.Draw(pebble)
    d.ellipse((4, 10, 7, 12), fill=(100, 107, 96, 255))
    d.ellipse((10, 12, 12, 13), fill=(155, 157, 139, 255))
    save(pebble, 'tiles', 'pebble.png')

# A separate, additive cave palette, cropped at native resolution from the
# SNES-retro Dungeon chipset (same cells as Dungeon.png, 16-bit texture).
def build_cave_art():
    for name, x, y in [
        ('cave_floor_0', 0, 12), ('cave_floor_1', 1, 12),
        ('cave_floor_2', 2, 13), ('cave_floor_3', 1, 14),
        ('cave_rock_0', 21, 0), ('cave_rock_1', 22, 0),
        ('cave_rock_2', 23, 1), ('cave_rock_3', 12, 15),
    ]:
        save(tile(RDUN, x, y), 'tiles', name + '.png')
    # Complete formations, not individual fragments of neighbouring sprites.
    for name, x, y, w, h in [
        ('cave_stalagmite', 21, 8, 1, 2),
        ('cave_stalagmite_small', 18, 9, 1, 1),
        ('cave_crystal_blue', 22, 8, 1, 2),
        ('cave_crystal_cluster', 20, 10, 2, 2),
        ('cave_rock_pile', 18, 10, 2, 2),
        ('cave_boulder', 22, 10, 2, 2),
    ]:
        save(trim(rcell(RDUN, x, y, w, h)), 'sprites', name + '.png')

# ================================================================= 2. objects
def build_objects():
    """Trees, rocks, bushes, fences, street furniture and landmarks."""
    k = KEY_PINK

    save(ramp(trim(tcell(EXT, 21, 8, 1, 2, k)), WOOD_FAMILY), 'sprites', 'dead_tree.png')

    # ---- rocks -----------------------------------------------------------
    lump = trim(rcell(RDUN, 20, 9, 1, 1))               # SNES-retro rounded stone
    save(centered(lump, (20, 18)), 'sprites', 'rock_0.png')
    save(centered(lump.transpose(Image.Transpose.FLIP_LEFT_RIGHT), (20, 18)),
         'sprites', 'rock_1.png')
    save(centered(ramp(trim(tcell(WLD, 27, 1, 1, 1, k)), STONE_FAMILY), (22, 18)),
         'sprites', 'rock_2.png')
    # ---- plants ----------------------------------------------------------
    save(ramp(trim(tcell(EXT, 19, 8, 1, 1, k)), WOOD_FAMILY), 'sprites', 'stump.png')  # real tree stump
    save(centered(trim(rcell(REXT, 18, 9, 1, 1)), (18, 18)), 'sprites', 'bush.png')
    save(centered(trim(rcell(REXT, 19, 9, 1, 1)), (16, 16)), 'sprites', 'bush_plain.png')
    # The dungeon crop was a pile of stones, not a mushroom.
    save(centered(art_objects.mushroom(), (16, 16)), 'sprites', 'mushroom.png')
    save(mute(trim(tcell(EXT, 21, 11, 1, 1, k))), 'sprites', 'potted_plant.png')
    save(ramp(trim(tcell(EXT, 22, 11, 1, 1, k)), CLAY_FAMILY), 'sprites', 'urn.png')

    # ---- street furniture ------------------------------------------------
    save(ramp(trim(tcell(EXT, 24, 0, 2, 2, k)), STONE_FAMILY), 'sprites', 'well.png')
    save(centered(ramp(trim(tcell(EXT, 20, 14, 1, 1, k)), WOOD_FAMILY), (20, 18)),
         'sprites', 'sign.png')
    save(ramp(trim(tcell(EXT, 27, 10, 2, 1, k)), WOOD_FAMILY), 'sprites', 'bench.png')
    save(trim(rcell(REXT, 18, 10, 1, 1)), 'sprites', 'torch.png')
    save(trim(rcell(REXT, 21, 12, 1, 1)), 'sprites', 'campfire.png')
    save(mute(trim(tcell(INT, 23, 10, 1, 1, k))), 'sprites', 'cauldron.png')  # real iron cauldron
    save(mute(trim(tcell(INT, 25, 8, 1, 1, k))), 'sprites', 'basin.png')      # real wooden bucket
    bed = canvas(28, 12)
    d = ImageDraw.Draw(bed)
    d.rectangle((1,6,26,11),fill='#986644',outline='#614c36'); d.line((2,7,25,7),fill='#d19d64')
    bush = trim(rcell(REXT,18,9,1,1)).resize((13,8),Image.Resampling.NEAREST)
    bed.alpha_composite(bush,(1,0)); bed.alpha_composite(bush,(14,0))
    save(bed, 'sprites', 'flowerbed.png')
    save(ramp(trim(tcell(EXT, 20, 11, 1, 1, k)), WOOD_FAMILY), 'sprites', 'mailbox.png')

    # ---- fences (SNES-retro picket cells) --------------------------------
    save(trim(rcell(REXT, 19, 12, 1, 1)), 'sprites', 'fence.png')
    save(trim(rcell(REXT, 18, 12, 1, 1)), 'sprites', 'fence_post.png')
    save(trim(rcell(REXT, 18, 12, 3, 1)), 'sprites', 'fence_gate.png')
    save(ramp(trim(tcell(EXT,22,10,1,1,k)), WOOD_FAMILY), 'sprites', 'ladder.png')

    # ---- landmarks -------------------------------------------------------
    save(centered(ramp(trim(tcell(EXT, 26, 8, 1, 2, k)), STONE_FAMILY), (24, 40)),
         'sprites', 'statue.png')
    save(centered(ramp(trim(tcell(EXT, 27, 8, 1, 2, k)), STONE_FAMILY), (22, 40)),
         'sprites', 'pillar.png')
    save(ramp(trim(tcell(EXT, 24, 13, 3, 3, k)), STONE_FAMILY), 'sprites', 'monument.png')
    save(trim(tcell(EXT, 27, 13, 3, 3, k)), 'sprites', 'pavilion.png')  # canvas tent, for camps
    arch=canvas(36,35); pier=trim(tcell(EXT,27,8,1,2,k)); arch.alpha_composite(pier,(0,4))
    arch.alpha_composite(pier.crop((0,6,pier.width,pier.height)),(25,10))
    lintel=ramp(tile(EXT,15,11),'48525b 646d71 818683 a3a395 bfb9a3')
    arch.alpha_composite(lintel.crop((0,0,16,8)),(1,2));arch.alpha_composite(lintel.crop((0,0,6,5)),(17,2))
    save(arch,'sprites','ruin_arch.png')

    # ---- interior dressing (shops, inns, houses) -------------------------
    save(trim(rcell(REXT, 27, 5, 1, 1)), 'sprites', 'barrel.png')
    crate = tile(INT,13,3); d=ImageDraw.Draw(crate)
    d.rectangle((0,0,15,15),outline='#513c30',width=2); d.line((2,2,13,13),fill='#ab8058',width=2)
    save(crate,'sprites','crate.png')
    save(mute(trim(tcell(INT, 26, 7, 1, 1, k))), 'sprites', 'table.png')      # round wooden table
    save(mute(trim(tcell(INT, 26, 10, 1, 1, k))), 'sprites', 'counter.png')   # real shop counter
    save(mute(trim(tcell(INT, 26, 6, 1, 1, k))), 'sprites', 'lantern.png')
    save(mute(trim(tcell(INT, 24, 6, 1, 1, k))), 'sprites', 'candle.png')
    save(mute(trim(tcell(INT, 27, 6, 1, 1, k))), 'sprites', 'plate.png')
    save(mute(trim(tcell(INT, 25, 6, 1, 1, k))), 'sprites', 'keg.png')
    save(mute(trim(tcell(INT, 24, 10, 1, 2, k))), 'sprites', 'bed.png')       # real cosy bed
    save(mute(trim(tcell(INT, 26, 8, 1, 1, k))), 'sprites', 'stool.png')
    save(trim(rcell(REXT, 20, 10, 1, 1)), 'sprites', 'noticeboard.png')
    save(mute(trim(tcell(INT, 18, 1, 3, 2, k))), 'sprites', 'shelf.png')      # real bookcase / shop shelf
    save(trim(rcell(REXT, 24, 7, 3, 1)), 'sprites', 'longtable.png')          # retro long wooden table

    # ---- chests: closed and open, from the object charset -----------------
    obj = 'CharSet/Object1.png'
    closed = trim(keyed(rect(obj, 2 * 72, 128 + 64, 24, 32), KEY_PINK2))
    save(centered(closed, (18, 18)), 'sprites', 'chest_closed.png')
    opened = trim(keyed(rect(obj, 2 * 72, 128 + 96, 24, 32), KEY_PINK2))
    save(centered(opened, (18, 22)), 'sprites', 'chest_open.png')


# ============================================================== 3b. commons
def build_commons_stone():
    """The standing stones of the Agents' Commons (three 30x46 sheets).

    The upright is a palette-ramped crop of the OpenRTP standing pillar
    (ChipSet/Exterior, CC0 — the sheet that already supplies the church, the
    ruin and the Standing Stones), doubled on the pixel grid so it reads as a
    monolith beside the 24x32 villagers. The plinth is a slab of the same
    sheet's cut-stone floor, ramped into the same cold family so stone and base
    belong together.

    Three heights are emitted and the ring cycles them, because Avebury's
    sarsens do not match: an even ring of identical columns reads as scenery
    furniture, an uneven one reads as a place somebody raised by hand.
    """
    RAMP = '4f6276 5b6f83 697d90 7a8ea0 8ea1b1 a7b7c4 c6d2d8'
    full = ramp(trim(tcell(EXT, 27, 8, 1, 2, KEY_PINK)), RAMP)   # 12 x 30
    w, h = full.size
    plinth = ramp(tile(EXT, 12, 11), RAMP)

    def make(name, r0, r1):
        shaft = full.crop((0, r0, w, r1))
        shaft = shaft.resize((shaft.width * 4 // 3, shaft.height * 4 // 3),
                             Image.Resampling.NEAREST)
        sw, sh = shaft.size
        # Weather the crown: chamfered shoulders plus one chip, so no two
        # neighbouring stones present the same silhouette.
        for x, y in ((0, 0), (1, 0), (0, 1), (sw - 1, 0), (sw - 2, 0), (sw - 1, 1), (sw - 4, 0)):
            shaft.putpixel((x, y), (0, 0, 0, 0))
        stone = canvas(30, 46)
        top = 46 - 7 - sh                      # base sits on the slab
        stone.alpha_composite(shaft, ((30 - sw) // 2, top))
        stone.alpha_composite(plinth.crop((0, 2, 26, 9)), (2, top + sh - 1))
        save(stone, 'sprites', name)
        return shaft

    make('commons_stone.png', 3, 27)          # middling sarsen
    make('commons_stone_tall.png', 0, 30)     # the entrance pair
    make('commons_stone_low.png', 8, 30)      # a squat, half-sunk slab



# ================================================================= 4. heroes
CELL_W, CELL_H = 24, 32
CHAR_W, CHAR_H = 72, 128


def charset_char(sheet, col, row, key=KEY_CYAN):
    im = keyed(load(sheet), key)
    return im.crop((col * CHAR_W, row * CHAR_H, col * CHAR_W + CHAR_W, row * CHAR_H + CHAR_H))


def walk_sheet(sheet, col, row, key=KEY_CYAN):
    """Re-order RM2k frames into idle/walkA/walkB columns and down/up/right rows.

    RM2k charset row order is 0=UP, 1=RIGHT, 2=DOWN, 3=LEFT.
    The game draws row 0=DOWN, row 1=UP, row 2=RIGHT (horizontally flipped for LEFT).
    """
    block = charset_char(sheet, col, row, key)
    out = canvas(CELL_W * 3, CELL_H * 3)
    for dst_row, src_row in ((0, 2), (1, 0), (2, 1)):
        for dst_col, src_col in enumerate((1, 0, 2)):
            out.alpha_composite(
                block.crop((src_col * CELL_W, src_row * CELL_H,
                            src_col * CELL_W + CELL_W, src_row * CELL_H + CELL_H)),
                (dst_col * CELL_W, dst_row * CELL_H))
    return out


def charset_cell(sheet, col, row, dir_row=2, key=KEY_CYAN):
    """Extract the middle animation frame of a charset character facing ``dir_row``.
    RM2k rows: 0=up, 1=right, 2=down (front), 3=left.
    """
    block = charset_char(sheet, col, row, key)
    return trim(block.crop((CELL_W, dir_row * CELL_H, CELL_W * 2, (dir_row + 1) * CELL_H)))


def portrait(sheet, col, row, size=48):
    im = load(sheet)
    return im.crop((col * 48, row * 48, col * 48 + 48, row * 48 + 48)).resize(
        (size, size), Image.Resampling.NEAREST)


def build_heroes():
    A = 'CharSet/Actor1.png'
    # Aldric the knight (red armour), Iris the mage (witch hat), Pip the cleric.
    save(walk_sheet(A, 2, 0), 'sprites', 'hero_knight.png')
    save(walk_sheet(A, 1, 1), 'sprites', 'hero_mage.png')
    save(walk_sheet(A, 0, 0), 'sprites', 'hero_cleric.png')
    roster = [(0, 1), (1, 0), (2, 1), (3, 0), (3, 1), (0, 0)]
    for i, (col, row) in enumerate(roster):
        save(walk_sheet(A, col, row), 'sprites', f'hero_alt{i}.png')

    F = 'FaceSet/Actor1.png'
    save(portrait(F, 2, 0), 'sprites', 'face_knight.png')     # red-helmeted knight Aldric
    save(portrait(F, 1, 1), 'sprites', 'face_mage.png')       # witch-hat mage Iris
    save(portrait(F, 0, 0), 'sprites', 'face_cleric.png')     # brown-haired cleric Pip
    save(portrait(F, 2, 0, 64), 'sprites', 'face_knight_big.png')

    P = 'FaceSet/People1.png'
    save(portrait(P, 0, 0), 'sprites', 'face_villager0.png')
    save(portrait(P, 1, 0), 'sprites', 'face_villager1.png')
    save(portrait(P, 2, 0), 'sprites', 'face_villager2.png')
    save(portrait(P, 3, 0), 'sprites', 'face_villager3.png')
    save(portrait(P, 2, 1), 'sprites', 'face_elder.png')      # grey-bearded elder
    save(portrait(P, 0, 1), 'sprites', 'face_mayor.png')
    save(portrait(P, 1, 1), 'sprites', 'face_woman.png')
    save(portrait(P, 1, 0), 'sprites', 'face_child.png')
    # Extra faces for the larger generated-village roster; all from OpenRTP People1.
    for name, col, row in (
        ('face_villager4', 0, 3), ('face_villager5', 1, 3),
        ('face_villager6', 0, 1), ('face_villager7', 2, 1),
        ('face_villager8', 0, 2), ('face_villager9', 3, 3),
    ):
        save(portrait(P, col, row), 'sprites', name + '.png')
    P2 = 'FaceSet/People2.png'
    save(portrait(P2, 0, 0), 'sprites', 'face_smith.png')
    save(portrait(P2, 3, 2), 'sprites', 'face_bard.png')
    A2 = 'FaceSet/Actor2.png'
    save(portrait(P, 3, 0), 'sprites', 'face_shopkeeper.png')
    save(portrait(P, 0, 1), 'sprites', 'face_innkeeper.png')
    save(portrait(A2, 3, 0), 'sprites', 'face_guard.png')
    save(portrait(A2, 0, 1), 'sprites', 'face_ranger.png')
    # The Commons keeper: an unused People2 face (long silver hair) beside the
    # unused People1 mantle-and-circlet walking slot below. Both are plain
    # crops of the vendored sheets — no recolour, no repository-drawn frames.
    save(portrait(P2, 1, 1), 'sprites', 'face_keeper.png')


def build_villagers():
    """NPC walking sprites so villages are actually inhabited."""
    npcs = [
        ('npc_villager0', 'CharSet/People1.png', 0, 0),
        ('npc_villager1', 'CharSet/People1.png', 1, 0),
        ('npc_villager2', 'CharSet/People1.png', 2, 0),
        ('npc_villager3', 'CharSet/People1.png', 3, 0),
        ('npc_villager4', 'CharSet/People3.png', 2, 0),  # orange-haired traveller
        ('npc_villager5', 'CharSet/People3.png', 3, 0),  # village woman
        ('npc_villager6', 'CharSet/People4.png', 0, 1),  # woodland farmer
        ('npc_villager7', 'CharSet/People4.png', 2, 1),  # orange-capped traveller
        ('npc_villager8', 'CharSet/People5.png', 2, 0),  # dark-haired townsfolk
        ('npc_villager9', 'CharSet/People5.png', 3, 0),  # flower-haired townsfolk
        ('npc_elder',     'CharSet/People1.png', 2, 1),
        ('npc_mayor',     'CharSet/People1.png', 0, 1),
        ('npc_woman',     'CharSet/People1.png', 1, 1),
        ('npc_child',     'CharSet/People1.png', 1, 0),
        ('npc_guard',     'CharSet/People3.png', 3, 1),
        ('npc_soldier',   'CharSet/People3.png', 2, 1),
        ('npc_knight',    'CharSet/People3.png', 0, 1),
        ('npc_merchant',  'CharSet/People1.png', 3, 0),
        ('npc_smith',     'CharSet/People2.png', 3, 0),
        ('npc_priest',    'CharSet/People4.png', 0, 0),
        ('npc_farmer',    'CharSet/People5.png', 0, 1),   # straw-hat farmer
        ('npc_ranger',    'CharSet/People5.png', 0, 0),   # blue-capped field ranger
        # Keeper of the Commons — OpenRTP People1 slot not used by any other NPC
        # (crowned circlet, long mantle): a silhouette nothing else in the village has.
        ('npc_keeper',    'CharSet/People1.png', 1, 0),
        # Ferryman Bel — a People4 slot with a broad hat and a caped coat: the
        # silhouette of a man who has stood on a dock in the rain for years.
        ('npc_ferryman',  'CharSet/People4.png', 3, 0),
    ]
    for name, sheet, col, row in npcs:
        frames=walk_sheet(sheet,col,row)
        if name=='npc_child':
            small=canvas(72,96)
            for y in range(3):
                for x in range(3):
                    cell=frames.crop((24*x,32*y,24*x+24,32*y+32))
                    small.alpha_composite(cell.resize((19,25),Image.Resampling.NEAREST),(x*24+2,y*32+7))
            frames=small
        save(frames,'sprites',name+'.png')
    # OpenRTP Animal: the first row supplies the town pets, the second adds farm stock.
    for name, col, row in (
        ('npc_dog', 0, 0), ('npc_cat', 1, 0), ('npc_chicken', 2, 0), ('npc_sheep', 3, 0),
        ('npc_cow', 0, 1), ('npc_horse', 1, 1),
    ):
        save(walk_sheet('CharSet/Animal.png', col, row), 'sprites', name + '.png')


# =============================================================== 5. monsters
# name: (sheet, char col, char row, field sprite size, optional tint)
MONSTERS = {
    'slime':        ('CharSet/Monster1.png', 0, 0, (36, 28), None),
    'imp':          ('CharSet/Monster1.png', 1, 0, (34, 40), None),
    'hornet':       ('Monster/Hornet.png',   0, 0, (38, 34), None),
    'skeleton':     ('CharSet/Monster1.png', 0, 1, (32, 42), None),
    'ghost':        ('CharSet/Monster1.png', 3, 0, (34, 40), None),
    'orc':          ('CharSet/Monster1.png', 3, 1, (38, 42), None),             # horned warrior orc
    'golem':        ('CharSet/Monster2.png', 0, 1, (40, 44), None),             # stone golem
    'night_rider':  ('CharSet/Monster3.png', 3, 0, (42, 46), None),
    # Previously unused OpenRTP monster frames: varied humanoids, spirits, and dragons.
    'bandit':       ('CharSet/Monster1.png', 2, 0, (38, 42), None),
    'goblin':       ('CharSet/Monster1.png', 1, 1, (38, 42), None),
    'reaper':       ('CharSet/Monster1.png', 2, 1, (40, 42), None),
    'faerie':       ('CharSet/Monster2.png', 0, 0, (38, 44), None),
    'drake':        ('CharSet/Monster2.png', 1, 0, (48, 50), None),
    'naga':         ('CharSet/Monster3.png', 1, 0, (46, 48), None),
    'shade':        ('CharSet/Monster3.png', 2, 0, (38, 46), None),
    'dread_knight': ('CharSet/Monster2.png', 3, 0, (48, 52), None),
    'archfiend':    ('CharSet/Monster2.png', 3, 1, (48, 52), None),
    # OpenRTP wildlife is also a useful fit for wilderness encounters.
    'tiger':        ('CharSet/Animal.png',   2, 1, (44, 36), None),
    'porcupine':    ('CharSet/Animal.png',   3, 1, (42, 36), None),
}


def monster_sprite(entry, battle=False):
    sheet, col, row, _, rgb = entry
    if sheet.startswith('Monster/'):
        im = load(sheet)
        p = im.load()
        for y in range(im.height):
            for x in range(im.width):
                r, g, b, a = p[x, y]
                if r > 220 and g < 80 and b > 220:
                    p[x, y] = (0, 0, 0, 0)
        out = trim(im)
    else:
        # Field faces forward; the party stands to the right in battle.
        dir_row = 1 if battle else 2
        out = charset_cell(sheet, col, row, dir_row=dir_row, key=KEY_CYAN)
    return tint(out, rgb) if rgb else out


def build_slime_king():
    """Royal crowned Slime King built from the OpenRTP slime + golden pixel crown."""
    raw = tint(charset_cell('CharSet/Monster1.png', 0, 0, dir_row=2, key=KEY_CYAN),
               (145, 255, 195))
    # Scale the royal slime body 2x first so the golden crown sits cleanly in proportion
    base = raw.resize((raw.width * 2, raw.height * 2), Image.Resampling.NEAREST)
    bw, bh = base.size
    crown_h = 9
    king = canvas(max(bw + 4, 36), bh + crown_h)
    ox = (king.width - bw) // 2
    king.alpha_composite(base, (ox, crown_h))
    d = ImageDraw.Draw(king)
    cx = king.width // 2
    gold = (252, 214, 72, 255)
    dark = (96, 52, 14, 255)
    hi   = (255, 246, 176, 255)
    ruby = (224, 48, 64, 255)
    # Well-proportioned royal crown perched on top of the dome
    d.rectangle((cx - 7, 5, cx + 6, 10), fill=dark)
    for px in (cx - 6, cx, cx + 5):
        d.rectangle((px - 1, 2, px + 1, 6), fill=dark)
    d.rectangle((cx - 6, 6, cx + 5, 9), fill=gold)
    for px in (cx - 6, cx, cx + 5):
        d.rectangle((px, 3, px, 6), fill=gold)
        d.point((px, 3), fill=hi)
    d.rectangle((cx - 6, 7, cx + 5, 7), fill=hi)
    d.rectangle((cx - 1, 7, cx, 8), fill=ruby)
    # Fierce royal eyes on the slime body
    ey = crown_h + bh // 2 - 2
    d.rectangle((cx - 7, ey, cx - 5, ey + 2), fill=(24, 24, 36, 255))
    d.rectangle((cx + 4, ey, cx + 6, ey + 2), fill=(24, 24, 36, 255))
    d.point((cx - 6, ey), fill=(255, 240, 120, 255))
    d.point((cx + 5, ey), fill=(255, 240, 120, 255))

    save(centered(king, (48, 44)), 'sprites', 'slime_king.png')
    save(centered(king, (120, 110)), 'sprites', 'slime_king_battle.png')


def build_monsters():
    for name, entry in MONSTERS.items():
        w, h = entry[3]
        field_sp = monster_sprite(entry, battle=False)
        battle_sp = monster_sprite(entry, battle=True)
        save(centered(field_sp, (w, h)), 'sprites', name + '.png')
        save(centered(battle_sp, (w * 2, h * 2)), 'sprites', name + '_battle.png')
    # The OpenRTP sheets do not provide matching wolf, bat, wisp or small-snake
    # silhouettes, so keep those four hand-drawn adaptations distinct.
    serpent=canvas(36,31); d=ImageDraw.Draw(serpent)
    d.ellipse((6,19,33,29),fill='#456457',outline='#344946');d.ellipse((10,20,26,26),fill='#87a469',outline='#587958')
    d.line([(26,22),(23,15),(17,12),(16,7)],fill='#344946',width=7)
    d.line([(25,22),(22,16),(16,12),(15,7)],fill='#82965e',width=5)
    d.polygon([(6,5),(14,3),(19,7),(16,11),(7,10),(4,8)],fill='#9bac70',outline='#405b4e')
    d.point((9,6),fill='#f3d380');d.line((5,9,1,11),fill='#aa6564');d.line((28,25,35,19),fill='#55775c',width=2)
    for name, im, dims in [('wolf',art_misc.wolf(),(40,32)),('wisp',art_misc.wisp(),(34,40)),
                           ('bat',art_misc.bat(),(40,34)),('serpent',serpent,(44,42))]:
        body=trim(im); w,h=dims
        field=centered_mid(body,(max(1,w*2//3),max(1,h*2//3)))
        f=canvas(w,h); f.alpha_composite(field,((w-field.width)//2,h-field.height)); save(f,'sprites',name+'.png')
        save(centered(body,(2*w,2*h)), 'sprites',name+'_battle.png')
    build_slime_king()

    # FaceSet/Monster.png is 4x4 portraits (cols 0..3, rows 0..3)
    M = 'FaceSet/Monster.png'
    save(portrait(M, 0, 0), 'sprites', 'face_slime.png')
    save(portrait(M, 3, 0), 'sprites', 'face_ghost.png')
    save(portrait(M, 0, 1), 'sprites', 'face_skeleton.png')
    save(portrait(M, 1, 0), 'sprites', 'face_demon.png')
    dog = centered_mid(charset_cell('CharSet/Animal.png',0,0), (40,40))
    panel=Image.new('RGBA',(48,48),'#334956'); panel.alpha_composite(dog,(4,4)); save(panel,'sprites','face_dog.png')


# ================================================================== 6. items
# ============================================================ 5b. the open water
def build_boat():
    """The ferry's boat, from the OpenRTP Vehicles row (CC BY, VictorSena).

    The top-left block of CharSet/Vehicles.png is the plain rowing boat: its
    RM2k rows are 0=up, 1=right, 2=down, 3=left. The renderer draws row 0 as
    "bow up", row 1 as "bow down" and row 2 as "bow right" (mirrored for
    left), so the same walk_sheet re-order the heroes and villagers use is
    exactly right here too — the boat becomes a 72x96 character sheet, and
    it bobs on the same 24x32 cell grid as the party it carries.
    """
    save(walk_sheet('CharSet/Vehicles.png', 0, 0), 'sprites', 'boat.png')


def build_tidewells():
    """The Tidemill Isles' Tidewell: a stone basin cut from the OpenRTP well.

    The drum is the same 2x2 well the Exterior chipset gives this game (and
    that Elmswick's square is built around), cut down to its rim and filled
    with water. Its two colours are re-mapped onto the Commons' cold-grey
    stone ramp and a three-step water ramp, so the isles read as places
    raised by the same hands as the ring. A flat plinth of the Commons'
    flagstone sits it on the grass.

    Two states are emitted: dry (the Tidewell is asleep) and wet (found and
    running). The renderer adds the glow; the art only has to read at 1x.
    """
    STONE = '4f6276 5b6f83 697d90 7a8ea0 8ea1b1 a7b7c4 c6d2d8'
    well_src = trim(tcell(EXT, 24, 0, 2, 2, KEY_PINK))
    w, h = well_src.size
    # keep only the rim: the bottom third of the drum is the plinth it came with
    rim = well_src.crop((0, 0, w, max(6, h * 2 // 3)))
    rim = ramp(rim, STONE)
    out = canvas(w + 8, rim.height + 10)
    plinth = ramp(tile(EXT, 12, 11), STONE)
    out.alpha_composite(plinth.crop((0, 0, w + 4, 7)), (2, out.height - 7))
    out.alpha_composite(rim, (4, 0))
    save(out, 'sprites', 'tidewell_dry.png')

    wet = out.copy()
    wd = ImageDraw.Draw(wet)
    # the basin mouth: an inset ellipse of still water, brightest at the front
    cx = 4 + w // 2
    for i, (col, inset) in enumerate(((tuple(bytes.fromhex('4a7691')) + (255,), 3),
                                      (tuple(bytes.fromhex('6f9fba')) + (255,), 6),
                                      (tuple(bytes.fromhex('a8d0e2')) + (255,), 8))):
        wd.ellipse((cx - w // 2 + 3 + inset // 2, 5 + i,
                    cx + w // 2 - 3 - inset // 2, 11 + i), fill=col)
    save(wet, 'sprites', 'tidewell.png')

    # the lone marker stone seen from across the water
    tall = ramp(trim(tcell(EXT, 27, 8, 1, 2, KEY_PINK)), STONE)
    stone = canvas(26, 36)
    stone.alpha_composite(tall.resize((tall.width * 2, tall.height * 2),
                                      Image.Resampling.NEAREST), (1, 0))
    save(stone, 'sprites', 'tide_stone.png')


def build_coin_icon():
    """Crisp 16x16 golden coin icon matching the OpenRTP pixel palette."""
    im = canvas(16, 16)
    d = ImageDraw.Draw(im)
    d.ellipse((2, 2, 13, 13), fill=(244, 192, 52, 255), outline=(120, 68, 16, 255))
    d.ellipse((4, 4, 11, 11), fill=(255, 226, 102, 255), outline=(196, 134, 28, 255))
    d.rectangle((7, 5, 8, 10), fill=(196, 134, 28, 255))
    d.point((5, 5), fill=(255, 250, 210, 255))
    d.point((6, 4), fill=(255, 250, 210, 255))
    return im


def build_items():
    """Item and equipment icons lifted from the chipset prop banks."""
    k = KEY_PINK
    # Shop shelf goods are not standalone inventory flasks.
    save(art_misc.icon_potion(), 'icons', 'potion.png')
    save(art_misc.icon_hipotion(), 'icons', 'hi_potion.png')
    save(art_misc.icon_ether(), 'icons', 'ether.png')
    save(art_misc.icon_elixir(), 'icons', 'elixir.png')
    save(centered_mid(trim(tcell(INT, 25, 4, 1, 1, k)), (16, 16)), 'icons', 'book.png')
    save(centered_mid(trim(tcell(INT, 24, 6, 1, 1, k)), (16, 16)), 'icons', 'icon_candle.png')
    save(centered_mid(trim(tcell(INT, 28, 6, 1, 1, k)), (16, 16)), 'icons', 'food.png')        # herbs / antidote
    save(centered_mid(trim(tcell(INT, 22, 11, 1, 1, k)), (16, 16)), 'icons', 'feather.png')    # phoenix feather
    save(centered_mid(trim(tcell(DUN, 28, 3, 1, 1, k)), (16, 16)), 'icons', 'gem.png')         # blue gem / key
    save(centered_mid(trim(tcell(INT, 22, 8, 1, 1, k)), (16, 16)), 'icons', 'shield.png')      # real heater shield
    save(centered_mid(trim(tcell(INT, 21, 10, 1, 1, k)), (16, 16)), 'icons', 'ring.png')       # pendant / ring / locket
    save(build_coin_icon(), 'icons', 'coin.png')
    key = canvas(16,16); d=ImageDraw.Draw(key)
    d.ellipse((1,1,8,8),outline='#674d43',width=3);d.ellipse((2,2,7,7),outline='#c39155',width=2)
    d.line((7,7,14,14),fill='#705042',width=3);d.line((7,6,14,13),fill='#cea264',width=2)
    d.line((10,10,12,8),fill='#ad7949',width=2);d.line((13,12,15,10),fill='#ad7949',width=2)
    save(key,'icons','key.png')
    crown=canvas(16,16);d=ImageDraw.Draw(crown)
    d.polygon([(1,4),(5,7),(8,2),(11,7),(14,4),(13,12),(3,12)],fill='#e3ad48',outline='#885641')
    d.line((3,10,13,10),fill='#ffe690');d.rectangle((7,8,8,9),fill='#aa4b53');save(crown,'icons','crown.png')

    # weapons: crisp sword blades tinted by metal tier
    sword_base = trim(tcell(INT, 20, 8, 1, 1, k))
    save(centered_mid(tint(sword_base, (240, 195, 130)), (16, 16)), 'icons', 'sword_0.png')    # bronze
    save(centered_mid(sword_base, (16, 16)), 'icons', 'sword_1.png')                           # iron
    save(centered_mid(tint(sword_base, (165, 225, 255)), (16, 16)), 'icons', 'sword_2.png')    # mythril/dragon

    # armour: real interior armour sprites
    save(centered_mid(trim(tcell(INT, 22, 9, 1, 1, k)), (16, 16)), 'icons', 'armor_0.png')     # leather vest
    save(ramp(art_misc.icon_armor(1),'363c49 505e6c 77868a a5b3af d8d8c5'), 'icons', 'armor_1.png')     # chain/helm
    save(centered_mid(trim(tcell(INT, 20, 9, 1, 1, k)), (16, 16)), 'icons', 'armor_2.png')     # mythril mail
    save(ramp(art_misc.icon_armor(2),'47394e 594760 80667d a08088 d1a18d'), 'icons', 'armor_3.png')     # dragon scale stand


# =================================================================== 7. UI
def build_window():
    blue = load('System/System.png')
    save(blue.crop((64, 0, 96, 32)), 'ui', 'window_frame.png')
    save(blue.crop((32, 0, 64, 32)), 'ui', 'window_selector.png')
    save(blue.crop((96, 0, 160, 8)), 'ui', 'gauge.png')
    save(blue.crop((32, 40, 144, 56)), 'ui', 'digits.png')

    royal = load('System/Royal.png')
    save(royal.crop((64, 0, 96, 32)), 'ui', 'window_frame_royal.png')
    save(royal.crop((32, 0, 64, 32)), 'ui', 'window_selector_royal.png')


# ================================================================= 8. title
def build_title():
    save(load('Title/Title1.png').convert('RGB').resize((512, 288), Image.Resampling.BICUBIC),
         'title_bg.png')
    save(load('Title/Title2.png').convert('RGB').resize((512, 288), Image.Resampling.BICUBIC),
         'title_atlas.png')
    cloud = keyed(load('Picture/Cloud.png'), KEY_PINK)
    save(trim(cloud), 'sprites', 'cloud.png')
    save(load('GameOver/Game Over.png').convert('RGB').resize((512, 288),
                                                             Image.Resampling.BICUBIC),
         'ui', 'gameover_plate.png')
    save(load('Panorama/Dawn2.png').convert('RGB').resize((512, 288), Image.Resampling.BICUBIC),
         'ui', 'dawn.png')
    save(load('Panorama/Night Sky1.png').convert('RGB').resize((512, 288),
                                                              Image.Resampling.BICUBIC),
         'ui', 'night.png')


# =============================================================== 9. effects
def build_effects():
    def frames(sheet, fw, fh, cols, rows):
        im = keyed(load(sheet), (24, 117, 24))  # Battle sheets use green, NOT chipset pink
        out = []
        for r in range(rows):
            for c in range(cols):
                cell = im.crop((c * fw, r * fh, c * fw + fw, r * fh + fh))
                if cell.getbbox():
                    out.append(trim(cell))
        return out

    sword = frames('Battle/Sword1.png', 96, 96, 5, 3)
    if sword:
        save(centered(sword[2], (30, 30)), 'fx', 'slash.png')
        save(art_misc.fx_spark(), 'fx', 'spark.png')
        save(art_misc.fx_sparkle(), 'fx', 'sparkle.png')
    blow = frames('Battle/Blow.png', 96, 96, 5, 3)
    if blow:
        save(centered(blow[0], (22, 22)), 'fx', 'impact.png')
        save(centered(blow[len(blow) // 2], (26, 22)), 'fx', 'poof.png')
        save(art_misc.fx_fireball(), 'fx', 'fireball.png')
    arrow = frames('Battle/Arrow.png', 96, 48, 5, 2)
    if arrow:
        save(centered(max(arrow, key=lambda im: im.width), (20, 20), upscale=False), 'fx', 'arrow.png')


# =====================================================================
def main():
    build_tiles()
    build_cave_art()
    build_objects()
    build_commons_stone()
    build_buildings()
    build_town_art()
    build_backdrops()
    build_heroes()
    build_villagers()
    build_monsters()
    build_boat()
    build_tidewells()
    build_items()
    build_window()
    build_title()
    build_effects()
    import art_extra
    art_extra.main()
    print('OpenRTP art imported into assets/')


if __name__ == '__main__':
    main()
