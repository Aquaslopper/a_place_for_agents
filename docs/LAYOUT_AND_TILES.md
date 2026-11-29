# How tiles, buildings and layouts work (Lufia II target)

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
  tiles are the current defect (see §3 gap).

## 2. How buildings are built

- **Complete pre-made building assets** (snesfreak preview is the model): a
  single transparent sprite containing the whole house — steep shingled gable
  roof, dormers, plaster+timber or stone facade, hanging role sign, centered
  door, base props. Not a drawn cottage, not a facade stitched from cells.
- **Current source:** the vendored CC0 **JaiGod RPG Pixel Pack** supplies the
  town houses (`house_0..4`) and shops as complete 96 px sprites (88 px opaque),
  cropped foot-anchored and roof-ramped by `tools/town_buildings.py`. Adjacent
  5-tile lots have 96 px centre spacing, so only ≤96 px sprites fit without roof
  overlap; the pack's larger inns (160 px), large houses/blacksmiths (128 px) and
  castles (192 px) are vendored but **not shipped** — they need wider lots (a
  generation change) or the snesfreak pack. `inn`, `temple`, `manor`, `smithy`,
  `castle` still render the legacy flat-roof facade compositions and remain the
  open building gap.
- **Placement contract** (see ART_BIBLE §2): foot-anchored, native size, door at
  bottom-center, logical footprint (house 4×2, shop/inn/smithy/manor 5×2, temple
  5×3, castle 7×3), 2×2 walkable doorstep apron south of the door, 1-tile service
  margin. Derive bounds from the texture; never scale to fit the footprint.
- **Variety:** per-seed roof color ramps (red / blue-gray / green) and a varied
  roster so no two towns are identical (ref `01,02,03,04,11`). Implemented: each
  house ships three HSV roof ramps and the town renderer picks one per building
  from `owHash2(tx, index, townSeed)`; shops pick one of four complete variants
  the same way.

## 3. Layout of the overworld map  (`src/overworld_gen.cpp`, `src/overworld.cpp`)

A **walking-scale map**, not an abstract minimap (ref `17,18,19`, full `05`):
textured grass plains; organic dark-green **forest clusters**; **mountain chains**
of gray boulders + brown peaks acting as walls; **water** lakes/ocean with brown
shorelines; tan dirt/desert patches; and a **sprite-per-place vocabulary**
(detailed town, castle, shrine, tower, cave, camp). Travel is compressed. Sites
are entered to load a bounded map; leaving returns you to the same spot.

**OVERWORLD GAP — `docs/gap_overworld.png` (left = build, right = Lufia):**
The comparison is from the smoke harness (seed 20261128). It is **not a visual
pass**. Grass variants previously sampled tree cells rather than grass, and the
water fill sampled a shoreline tile: the result was a repeated forest across
open ground and striped water. The atlas now uses actual grass and open-water
crops. Temperate dirt is a visual overlay rather than a desert terrain change;
the starting meadow is cleared and its pond no longer has a sand beach.

The side-by-side still shows major gaps: mountains are repeating pointed peaks
instead of Lufia's varied boulder fields and brown peaks; the pond is coarse and
blocky; trees and shoreline edges repeat visibly; dirt patches lack the
reference's fine transitions; HUD and labels obscure the scene. The building
track is partially resolved: complete CC0 houses and shops (JaiGod RPG Pixel
Pack) with per-seed roof ramps now render in towns (`docs/gap_buildings.png`,
left). The civic roles (`inn`, `temple`, `manor`, `smithy`, `castle`) still use
the legacy flat-roof facades and do **not** match the reference; sourcing them
needs the snesfreak pack or wider lots. The smoke run passed its six gameplay
checks, but that does not verify visual similarity. New suitable terrain and
complete civic-building assets are still needed before the art mission can pass.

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
