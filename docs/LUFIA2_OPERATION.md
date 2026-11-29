# THE LUFIA II OPERATION — hard rules for every agent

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

1. **NO `ImageDraw`. No procedural pixel drawing. Ever.**
   Do not draw roofs, walls, windows, doors, signs, tiles, sprites or icons
   with `ImageDraw`, numpy painting, or any "compose-from-cells" facade builder.
   Every game graphic must come from **real, pre-made pixels** in a licensed
   asset pack. The only permitted transforms of real pixels are: crop, flip,
   alpha-key, and **palette/HSV ramps** (recolor). Drawing shapes is forbidden.

2. **Buildings must be COMPLETE building assets.**
   Use whole, pre-drawn buildings. Do NOT assemble a facade from chipset cells,
   and do NOT draw a cottage. If you cannot point at the source rectangle of a
   complete building in a real sheet, you are not allowed to ship it.

3. **Lufia II similarity is the acceptance test.**
   Before you claim done, put your captured game frame **side by side** with the
   matching `reference/lufia2/` image. If a reviewer comparing the two sees no
   similarity, the work is **DENIED**. There is no "close enough", no "it's an
   asset so it counts". The silhouette, roof, facade and props must read as
   Lufia II (see the building anatomy in the reference README).

4. **Use the vendored real assets; never invent art.**
   Source packs live in `assets/source/` (OpenRTP chipsets, the CC0
   `armm1998_zelda_like` pack, `mrbeast_worldmap`). Exhaust them first. If — and
   only if — no vendored pack contains a complete building whose silhouette
   matches Lufia II, you may add a **properly-licensed** (CC0 / CC-BY) real asset
   pack that does, and record its license in `CREDITS.md`. You may **not** fall
   back to drawing. Surface the gap honestly instead of faking it.

5. **Verify by RUNNING, then compare.**
   Use the headless harness (`tools/headless/`) to boot the real game and capture
   real frames. A claim of success without a captured frame is a lie. Compare the
   captured frame to the reference; iterate until the similarity is real.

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
- **Facade cell-composition** (`building_facades`): stitching retro_Exterior
  chipset cells into a 2-story facade. "Not the same… no actual assets used."
  Removed.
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
2. **Inventory** `assets/source/` for *complete* buildings. Record each candidate
   with its source rect and a zoomed crop. Judge each against the anatomy.
3. **Select / source** complete buildings that match. Start with the **snesfreak
   16-bit pack** (its preview shows complete Lufia-style houses; see
   `ASSET_SOURCES.md`). Recolor roofs to the Lufia red / blue-gray / green ramps
   (HSV, not whole-sprite tint). If the vendored packs genuinely lack a matching
   complete building, add a licensed pack that has one (rule 4) — do not draw.
4. **Extract** foot-anchored, transparent, native-size sprites; door at
   bottom-center; logical footprints per the sprite contract (houses 4×2,
   shop/inn/smithy/manor 5×2, temple 5×3, castle 7×3); 2×2 walkable doorstep
   apron south of the door; 1-tile service margin. Never scale a sprite to fit a
   footprint — derive bounds from the texture.
5. **Wire** the sprites into `src/town_gen.cpp` rosters with per-seed variety.
6. **Run** the headless harness, capture town frames, build a side-by-side against
   `reference/lufia2/`, and iterate until rule 3 is satisfied.
7. **Commit + push** to the working branch and update the PR with the captured
   evidence and an honest statement of what matches and what does not.

### Overworld track (same rules)

Source terrain + site icons from OpenRTP retro_World / MrBeast (and snesfreak
where it fits), palette-ramped to ref `17,18,19`. Replace the square forest
blobs with organic canopy autotiles, add boulder+peak mountain chains and
shorelined water, and use detailed town/castle/shrine/tower site sprites. Verify
with a captured overworld frame side-by-side against `17` until the gap in
`docs/gap_overworld.png` is closed. Generation (sites/regions/density) is already
correct — this is an art/rendering task.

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
