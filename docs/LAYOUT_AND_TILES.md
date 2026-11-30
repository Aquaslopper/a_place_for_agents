# How tiles, buildings and layouts work (Lufia II target)

> **THE FIRST WORD.** [`RIDGE_RACER_FRAME.md`](RIDGE_RACER_FRAME.md) redefines
> every layout below: the overworld is a continuous mountain highway, towns are
> pit lanes, castles are works garages, caves are unlit tunnels. The assembly
> rules (16 px grid, tiles, footprints, assembly from licensed pixels) still
> hold; §3's measured gap is now read against the road's three planes rather
> than against Lufia's hedgerows.

Read with [`LUFIA2_OPERATION.md`](LUFIA2_OPERATION.md) (rules),
[`ASSET_SOURCES.md`](ASSET_SOURCES.md) (where pixels come from) and
[`../reference/lufia2/`](../reference/lufia2/README.md) (the visual target).
Everything below is judged against the reference, not against "is it an asset".

---

## 1. How tiles are used

- **16×16 grid.** Every ground/prop tile is 16 px. The overworld and towns are
  tile maps; sprites (buildings, heroes, icons) are foot-anchored on top.
- **Two layers.** A ground layer (grass/dirt/water/floor) and an upper layer
  (trees, roofs, walls, props, site icons). Upper art may overhang its cell.
- **Autotiles / organic transitions.** Lufia never shows hard square blobs.
  Grass→forest, grass→water, grass→mountain use rounded, shaded transition
  tiles so regions read as organic shapes (ref `17,18,19`). RM2k chipsets encode
  these as autotile corner/edge cells; select the correct transition cell for
  each neighbour configuration instead of stamping a full square.
- **Palette, not tint.** Recolor real tiles with HSV ramps toward the reference
  (muted deep grass green, saturated blue water, tan dirt, gray+brown mountain).
  Never a flat whole-tile tint, never Bayer dither, never drawn noise.
- **Texture.** Lufia grass has a subtle diagonal weave; forest is individual
  shaded canopies; water has a shoreline band. Flat single-color or uniform-dot
  tiles are the defect the chipset renderer in §3 removes.

## 2. How buildings are built

- **Buildings:** `tools/build_openrtp_buildings.py` assembles 80×96 sprites from
  the licensed OpenRTP roof, wall, window and door tiles. This replaces the
  small residential sprites and the shop, inn, smithy, temple and manor.
- **Placement contract** (see ART_BIBLE §2): foot-anchored, native size, door at
  bottom-center, logical footprint (house 4×2, shop/inn/smithy/manor 5×2, temple
  5×3, castle 7×3), 2×2 walkable doorstep apron south of the door, 1-tile service
  margin. Derive bounds from the texture; never scale to fit the footprint.
- **Variety:** per-seed roof color ramps (red / blue-gray / green) and a varied
  roster so no two towns are identical (ref `01,02,03,04,11`).

## 3. Layout of the overworld map  (`src/overworld_gen.cpp`, `src/overworld.cpp`)

A **walking-scale map**, not an abstract minimap (ref `17,18,19`, full `05`):
textured grass plains; organic dark-green **forest clusters**; **mountain chains**
of gray boulders + brown peaks acting as walls; **water** lakes/ocean with brown
shorelines; tan dirt/desert patches; and a **sprite-per-place vocabulary**
(detailed town, castle, shrine, tower, cave, camp). Travel is compressed. Sites
are entered to load a bounded map; leaving returns you to the same spot.

**OVERWORLD RENDERER — `docs/gap_overworld.png` (before | after | Lufia II).**

The ground is now a real chipset map, not a painted backdrop:

- `tools/ow_tiles_build.py` builds `assets/tiles/ow_world.png` from OpenRTP
  `ChipSet/World.png` and `ChipSet/Exterior.png`. Cells are cropped, the meadow
  background is alpha-keyed **by palette index** (so canopy and peak tiles
  become overlays instead of carrying their own square of grass), and each
  group is palette-ramped toward colours sampled from frames 17/19. It also
  writes `src/ow_slots.hpp`, so builder and renderer cannot drift.
- `src/ow_tiles.cpp` turns `owSampleTile(seed, tx, ty)` into a short list of
  chipset cells per tile: ground, then at most a shore/bank band, a 3×3
  canopy/peak edge cell or an overhang, and a scatter sprite. Neighbour masks
  choose the edge cell, a slow field chooses the tone variant, and a river flag
  from the generator chooses the thin wet bank instead of the ocean surf.
- `src/world.cpp` draws exactly those cells (`worldDrawGroundTiles`). The
  headless renderer `tools/ow_shot.py` runs the same `ow_tiles.cpp` through
  `tools/ow_shot.cpp` and composites the same PNG, so a captured frame and the
  running game agree by construction.

What the comparison shows, and what it does not:

- **Fixed in the second pass (2026-11-30):** mountains were upside down and
  trees were sliced along every forest edge. Both had a specific cause.
  1. The peak block was cut from the sheet's *isolated cone* row (cols 3-5,
     row 12 upward), whose middle cell is empty, and interior cells were
     flipped vertically by hash to break repetition -- a vertically flipped
     hill is literally a hill with its ridge and shadow swapped. The block now
     comes from the sheet's brown **mound autotile** (cols 6-8, rows 1-3) with
     its overhang row 0 spilling into the tile above, and nothing that reads as
     a hill is ever flipped in Y.
  2. The alpha key listed `{99, 105, 113, 122, 124, 125}`, but 99 and 105 are
     the sheet's dark green outline and shadow colours, not meadow. Keying them
     punched holes through crowns and rims. The key is now exactly the meadow
     dither `{113, 122, 124, 125}`.
  3. Forest rims use whole tree sprites from `Exterior.png` over the canopy
     floor instead of 3x3 edge cells cut from a seamless leaf texture, whose
     crowns and trunks run off the cell edge and therefore always look sliced.
- **Fixed earlier:** every terrain pixel is textured; lakes and sea carry a
  thin dark rim, narrow rivers a wet bank only; meadows are dappled by a slow
  tone field and dotted with trees, scrub and flowers; places are drawn at
  2x2-tile icon size on a cleared pad; lone forest tiles and 2x2 forest dots are
  pruned at generation time so canopy reads as clumps, and
  `tools/verify_lufia_world.cpp` still passes on all six seeds.
- **Still open:** 45 degree coasts and rivers are 16 px staircases (the source
  chipset has no 47-tile coast autotile, so the shore is a real 3 px waterline
  strip rotated per side); the road network is A* on a four-neighbour lattice
  and makes long straight runs and right angles; the hill body is a single
  texture with only brightness variants, so a large massif is flat inside its
  rim; meadow is still more open than the reference's; buildings in town remain
  the unresolved track described in section 2.

`docs/overworld_before.png` is the previous renderer's frame from the old
two-panel comparison, kept so the before/after stays checkable. Reproduce the
after panel with:

```sh
python3 tools/ow_tiles_build.py
python3 tools/ow_shot.py --x -9 --y -8 --w 16 --h 14 --hero-x -3 --hero-y 2 \
    --out docs/overworld_frame.png --raw docs/overworld_frame_native.png
python3 tools/overworld_compare.py
```

## 4. Layout of a town  (`src/town_gen.cpp`, `src/town.cpp`)

A bounded map of a few screens (ref `11` Elcid full, `01,03,04`): an entry
**gate** aligned to the street network; **cobble streets + plaza** connecting
**lots**; each lot holds one building with a doorstep apron; a **canal/river with
bridges** and **walls** where civic; props (barrels, hay, fences, flowers, trees,
well, signs) and NPCs. Per-seed lot-column jitter + roster + roof variety so
towns differ. Every door reachable from every gate (0 overlaps, 0 stranded doors).

## 5. Layout of interiors  (`src/room.cpp`)

Small bounded rooms (ref `06,07,12,13,14`): north wall = top cap (`y-2`) + upper
face (`y-1`) + base face (`y`); walkable floor from `y+1`; warm wood/stone/tile
floor + carpet; furniture (counter, hearth, shelves, bed, table, throne, chest)
as semantic tags; a clear 2-tile landing inside `IN_DOOR_EXIT`; circulation spine
connected to every NPC/bed/stair/chest approach cell.

## 6. Layout of dungeons  (`src/dungeon.cpp`)

Multi-floor puzzle maps (ref `08,15,16`): stone tile floors, push-blocks, floor
switches, chasm bridges, locked doors, chests, and a guardian at the bottom
holding the key item that opens the next region. Progression by capability
(bridge/boat/pass), not by an enclosing wall.

## 7. Semantic vocabulary

Ground/structure/interactable tags (`TN_*`, `IN_*`) are listed in ART_BIBLE §4.
Tags describe meaning; the chosen real asset is a separate rendering decision.
Art placement must never change collision or connectivity.

### OpenRTP building rebuild

The five houses and five civic buildings use assembled OpenRTP sprites; the
castle retains its previous art. Run `python3 tools/build_openrtp_buildings.py`
to regenerate them. The headless `house` scenario captures west and east views
and verifies a house can be entered. See `docs/screenshots/house/town_west.png`
and `town_east.png`. These are larger than the previous 59–60px-tall houses,
but compared with reference `01` their facades and silhouettes are simpler and
too similar to each other. This is not a full Lufia II visual match.
