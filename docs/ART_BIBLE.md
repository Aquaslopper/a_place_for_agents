# ART BIBLE — technical contract (lean)

> **THE FIRST WORD.** [`RIDGE_RACER_FRAME.md`](RIDGE_RACER_FRAME.md) decides *what
> the game is about*: a Ridge Racer universe. This file remains the technical
> contract — grid, footprints, doorstep aprons, semantic tags, crop register —
> and still binds. The Lufia similarity *verdict* no longer binds (§4 replaces
> it with the four pillars: road, machine, three planes, score). All art here is
> judged in a night, mountain-highway frame.

> **Mission & hard rules live in [`LUFIA2_OPERATION.md`](LUFIA2_OPERATION.md).**
> The visual acceptance standard is [`reference/lufia2/`](../reference/lufia2/README.md).
> This file holds only the *technical* placement / collision contract and the
> real-source crop register. The old procedural art system was removed; do not
> resurrect it. **No `ImageDraw`, no drawn art — use licensed source pixels.**
Building facades may be assembled from tiles.

---

## 1. Grid & scale

- Tile = **16×16 px**. The game renders to the native **256×224** SNES
  framebuffer and presents it at 4:3. UI is laid out natively inside 256×224
  with 8×8 text; nothing may overhang the frame. SNES-era, foot-anchored sprites.
- Building sprites are **transparent, foot-anchored, native-size**. At runtime,
  derive image bounds from the texture itself; **never scale a sprite to fit a
  footprint**. The footprint governs blocked ground, lot packing and door
  placement only — the texture supplies roof/walls/entrance art.
- Palette work on real pixels = crop / flip / alpha-key / **HSV ramps**. Never a
  whole-sprite tint, never Bayer dither, never drawn shapes.

## 2. Town building footprints (canonical placement contract)

Logical solid footprint in 16-px tiles. Image size is whatever the real asset
is (the historical sizes below are illustrative, not a target). Place each
building centered on its lot, south/base edge at the footprint anchor; entrance
at bottom-center of that edge, door tile outside the solid footprint.

| Runtime sprite | Logical solid footprint | Roof / upper-art allowance |
|---|---:|---|
| `house_0..4` | 4×2 | up to 2 tiles north of base |
| `shop` | 5×2 | up to 2 tiles north |
| `inn` | 5×2 | up to 3 tiles north |
| `temple` | 5×3 | up to 2 tiles north |
| `manor` | 5×2 | up to 3 tiles north |
| `smithy` | 5×2 | up to 2 tiles north |
| `castle` | 7×3 | up to 3 tiles north |

Building footprints plus their lot buffer must **not overlap**, even when
transparent sprite bounds visually overhang an adjacent lot.

**Two-tile doorstep apron.** Reserve a clear 2×2-tile rectangle immediately
south of every door: walkable, no solid prop/fence/crop/NPC spawn/other
footprint, joined to a street/plaza or continuous lane. Keep ≥1-tile open
service margin on the other sides of each lot; walls/town edge leave gates
aligned to the street network. Every door must be reachable from every gate.

## 3. Interior wall height & layering

A north-facing interior wall has three visible rows: **top cap** at `y-2`,
**upper front face** at `y-1`, **base front face** at `y`, drawn back-to-front.
The cap is the wall's top surface, not a fourth face row. Mount wall props
against `y-1`/`y`, drawn before actors in the same depth band. Walkable floor
begins at `y+1`; furniture footprints/collision are on floor cells. Leave a clear
2-tile-deep landing inside every `IN_DOOR_EXIT`; keep the circulation spine
connected to all required NPC/bed/stair/chest approach cells.

## 4. Locked semantic vocabulary (used by src/)

Tags describe meaning; the chosen art is a separate rendering decision.

Town: `TN_GRASS, TN_WOOD_FLOOR, TN_PATH, TN_COBBLE, TN_COURT, TN_WATER, TN_CANAL,
TN_BRIDGE, TN_GARDEN, TN_WALL, TN_GATE, TN_TREE, TN_WELL, TN_SIGN, TN_LAMP,
TN_MARKET, TN_LOT_DOOR`

Interior: `IN_VOID, IN_WALL_CAP, IN_WALL_FACE, IN_FLOOR_WOOD, IN_FLOOR_TILE,
IN_FLOOR_STONE, IN_CARPET, IN_DOOR_EXIT, IN_STAIR_UP, IN_STAIR_DOWN, IN_COUNTER,
IN_HEARTH, IN_SHELF, IN_RACK_WEAPONS, IN_RACK_ARMOR, IN_BED, IN_TABLE, IN_ALTAR,
IN_THRONE, IN_CHEST`

`TN_LOT_DOOR` and `IN_DOOR_EXIT` are portal cells, not decorative door pixels;
their target map/portal bindings live in layout metadata. Art placement must not
change collision or connectivity.

## 5. Real-source crop register (reference — verify against the sheets)

Coordinates are zero-based `(column, row; w×h)` in 16×16 cells unless noted.
These are *component* chipsets (walls/roofs/props), **not complete buildings**.
Complete Lufia-style buildings must be sourced per the operation; use these only
for ground/props/interior faces. Helper: `tools/rtp_sheet.py` (`REXT`, `rcell`,
`rtile`, `keyed_any`).

| Source | Selection | Use |
|---|---|---|
| `ChipSet/Exterior.png`, key `(255,103,139)` | facade `(12,0;6×6)`, masonry `(14,9;4×3)`, fort `(18,0;6×5)` | facade / masonry / battlement component art |
| same | red shingles `(14,12;2×2)`, blue shingles `(16,14;2×2)` | roof shingle components |
| `ChipSet/retro_Exterior.png` | brick face `(12,1;3×2)`, plaster `(15,1;3×2)`, small windows `(25,2)`,`(27,2)`, stone `(18,3)` | retro wall faces / windows |
| `ChipSet/Interior.png`, key `(255,103,139)` | wall faces `(14,0;4×12)`; doorway `(26,3;1×2)`; stair `(21,3;1×3)` | interior faces / doors / stairs |
| `CharSet/Object1.png`, key `(254,103,138)` | 24×32 cells, cols 0,3,6 rows 0–2 | wooden/iron door variants |
| `overworld/armm1998_zelda_like/Overworld.png` (CC0) | lodge `(96,0,176,82)`, inn `(176,0,256,82)`, shrine `(48,436,128,544)`, gatehouse `(312,448,384,544)`, towers `(0,384,40,440)` | complete buildings — **but curved-roof Zelda silhouette; does NOT match Lufia steep gable (see operation failed-approaches)** |
