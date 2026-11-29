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

**OVERWORLD GAP — `docs/gap_overworld.png` (left = build, right = Lufia):**
Three passes now: (1) atlas rebuilt from real pack pixels + palette ramps;
(2) banding/canopy/icon fixes; (3) the opening screen was rebuilt as a
*landscape* — the old generator composed at continent scale while the player
sees a 32×18-tile viewport, so the first frame was an empty lawn (79% one
flat 5-colour grass tile, lakes explicitly excluded from the |14| ring,
mountains 44+ tiles north). Pass 3: eight textured grass variants in atlas
row 12 picked per-tile by hash, an authored vale pond inside the view, and a
backdrop hill chain + east knoll with walking notches (town approach kept
clear). Measured on the captured frame: distinct colours 265 → 520, greens in
a grass window ~5 → 51, water 5%, rock/tan present. Harness: 6 checks, 0
failures. What still separates the two frames:
- Mountain/tan share is still below the reference (~3% vs ~13%); the backdrop
  reads as a horizon wall rather than a boulder chain with depth.
- Canopy fill is slightly darker/less warm than ref forest (57,111,33);
  clusters lack the reference's coastline density ramp.
- Site icons are readable but smaller and less detailed than Lufia's
  castle/shrine sprites (ref `18,19`).
- Walking-scale town buildings are untouched (snesfreak unreachable).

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
