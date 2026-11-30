# THE LUFIA II OPERATION — hard rules for every agent

> **THE FIRST WORD.** [`RIDGE_RACER_FRAME.md`](RIDGE_RACER_FRAME.md) is the
> frame this operation now runs inside. The seven-step operation, the failed
> approaches catalogue and the licensing rules below remain in force and are
> worth reading in full — but the acceptance test at its end is no longer
> "matches a Lufia II screenshot". It is the four pillars: road, machine, three
> planes, score. Fifty passes failed the old test; the test changed, not the
> quality bar. "I mirrored the reference exactly" is no longer the goal, and
> neither is another rebuild that reads as a flat billboard.

**This is the only art mission. Read it before writing a single line of art
code.** It supersedes the old handoff/audit notes (those were removed because
they misled ~50 agents into procedural fake art). The single source of visual
truth is [`reference/lufia2/`](../reference/lufia2/README.md).

The game is a SNES-style JRPG that must look like **Lufia II: Rise of the
Sinistrals**. The world generation, density, interiors and UI are already
built. What keeps failing is the **art** — **buildings** and the **overworld**.
This file exists so the next agent stops repeating the same traps.

Companion docs: [`ASSET_SOURCES.md`](ASSET_SOURCES.md) (approved real-pixel
packs), [`LAYOUT_AND_TILES.md`](LAYOUT_AND_TILES.md) (how tiles / buildings /
every layout are assembled, plus the measured overworld gap),
[`ART_BIBLE.md`](ART_BIBLE.md) (placement contract).

---

## HARD RULES (non-negotiable)

1. **Use licensed source pixels.** Do not draw substitute pixel art using
   `ImageDraw` or procedural shapes. Cropping, palette work, and assembling
   building facades from licensed tiles are permitted.

2. **Buildings may be assembled from tiles.** Use OpenRTP or another licensed
   source; preserve readable entrances and check the result in game.

3. **Lufia II similarity is the acceptance test.**
   Before you claim done, put your captured game frame **side by side** with the
   matching `reference/lufia2/` image. If a reviewer comparing the two sees no
   similarity, the work is **DENIED**. There is no "close enough", no "it's an
   asset so it counts". The silhouette, roof, facade and props must read as
   Lufia II (see the building anatomy in the reference README).

4. **Use licensed assets.** Start with the vendored OpenRTP sheets and record
   the provenance and license of other sources in `CREDITS.md`.

5. **Verify by RUNNING, then compare.**
   Capture a real frame with `tools/ow_shot.py` (which runs the game's own
   `src/ow_tiles.cpp` through `tools/ow_shot.cpp`) or boot the graphical build.
   A claim of success without a captured frame is a lie. Compare the captured
   frame to the reference; iterate until the similarity is real.

6. **Never delete valid tile/sprite assets to "fix" style.**
   Re-source from the correct real pack. Deletion of art is not a fix.

7. **Towns must vary.** Layout shape, building roster and roof colors differ per
   seed. Identical placement / identical villages is a defect.

8. **Keep the PR honest.** Every claim backed by a captured frame or a measured
   number. No overclaiming.

---

## FAILED APPROACHES — do not repeat

These were all tried and **rejected by the user**. They are why this file exists.

- **Procedural cottages** (`village_art.cottage`, `art_objects.house`): drawn
  roof/walls/timber/windows with ImageDraw. Not Lufia. Removed.
- Earlier composed facades did not match the reference. Tile composition is
  permitted, but the result still needs visual review.
- **armm curved-roof lodge used as-is**: the CC0 lodge has a *bell/curved* roof
  and a round rose window — Zelda language, not Lufia's steep shingled gable.
  It is a real asset but the **wrong silhouette**; it does not pass rule 3.
- **Whole-sprite tint / Bayer dither / salted-hash field churn**: palette hacks
  that don't change the underlying wrong art.
- **Tall cathedral arched windows** spanning two stories on houses.
- **Overworld square forest blobs / neon-flat grass / well-ring town icon /
  dotted roads:** fixed by the `tools/ow_atlas.py` atlas rebuild (grass,
  forest, mountain, water from real pack crops, palette-ramped to ref
  `17,18,19`; roads dropped from the walking view; settlement-cluster town
  icon). The remaining overworld gap is listed in `LAYOUT_AND_TILES.md` §3.
  The lesson stands: a real asset that is the *wrong style* still fails. Match
  the reference, not just "is it an asset".

---

## THE OPERATION (do this, in order)

1. **Study** `reference/lufia2/01,02,04` until you can describe the building
   anatomy from memory (steep shingled gable roof, dormers, timber/stone facade,
   hanging sign, centered door, props).
2. **Inventory** the licensed source sheets and identify suitable roof, wall,
   window and door art.
3. **Build** native-resolution sprites from the source assets and compare them
   with the reference. `tools/build_openrtp_buildings.py` is the current recipe.
4. **Extract** foot-anchored, transparent, native-size sprites; door at
   bottom-center; logical footprints per the sprite contract (houses 4×2,
   shop/inn/smithy/manor 5×2, temple 5×3, castle 7×3); 2×2 walkable doorstep
   apron south of the door; 1-tile service margin. Never scale a sprite to fit a
   footprint — derive bounds from the texture.
5. **Wire** the sprites into `src/town_gen.cpp` rosters with per-seed variety.
6. **Run** the headless harness, capture town frames, build a side-by-side against
   `reference/lufia2/`, and iterate until rule 3 is satisfied.
7. **Report** the captured evidence and what does not match. Only create or
   update a PR when the user requests one.

### Overworld track (same rules)

Done as a chipset map rather than a painted atlas: `tools/ow_tiles_build.py`
builds `assets/tiles/ow_world.png` from OpenRTP `World.png` / `Exterior.png`,
`src/ow_tiles.cpp` turns world tiles into cell lists, and `tools/ow_shot.py`
captures frames from the same code. The remaining overworld work is listed in
`docs/LAYOUT_AND_TILES.md` §3 (canopy repetition, 16 px coast staircases, road
topology, open meadow). Generation is otherwise correct — this is an
art/rendering task.

---

## What was removed in the cleanup (and why)

The procedural drawing apparatus and the misleading guidance were deleted so
they cannot trap the next agent: `art_terrain/art_objects/art_actors/art_misc/
art_extra`, `field_art`, `landscape_art`, `battle_scenery`, `village_art`,
`building_facades`, `building_assets`, the plate/layout composers, preview/score
scratch, and the old `HANDOFF_*`, `VISUAL_AUDIT`, `GROWTH`, stale `ART_MANIFEST`,
dead-end plate libraries (`docs/town_assets`, `docs/overworld_assets`) and
rejected `docs/visual_audit` comparisons. They remain recoverable from the base
commit `9e580b3` if ever needed. The game (`src/` + `assets/`) is untouched and
still builds and runs; only the offline fake-art pipeline and the misleading
notes are gone.
