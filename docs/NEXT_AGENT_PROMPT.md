# NEXT AGENT — quick start

Mission overview and conduct rules: [`README.md`](../README.md). This file is the
quick-start; [`LUFIA2_OPERATION.md`](LUFIA2_OPERATION.md) is authoritative.

You are continuing **A Place for Agents**, a C++17 / raylib SNES-style JRPG that
must look like **Lufia II: Rise of the Sinistrals**.

The world, density, interiors and UI are built. The remaining mission is the
**art**, above all **buildings**. ~50 previous agents failed at this by drawing
procedural fake art. Do not be the 51st.

## Read in this order, then start

1. **[`LUFIA2_OPERATION.md`](LUFIA2_OPERATION.md)** — the hard rules and the
   operation. This is authoritative. It supersedes everything else.
2. **[`../reference/lufia2/README.md`](../reference/lufia2/README.md)** — real
   Lufia II screenshots. This is the acceptance standard. Study `01`, `02`, `04`.
3. [`ASSET_SOURCES.md`](ASSET_SOURCES.md) — approved real-pixel packs (OpenRTP,
   EasyAdd, snesfreak) and how to choose / obtain them.
4. [`LAYOUT_AND_TILES.md`](LAYOUT_AND_TILES.md) — how tiles, buildings and every
   layout are assembled, plus the measured overworld gap.
5. [`ART_BIBLE.md`](ART_BIBLE.md) — the sprite/footprint contract and the
   real-asset crop register (technical details only; the operation's rules win
   any conflict).

## The three rules you must never break

- **No `ImageDraw` / no procedural drawing.** Real pre-made pixels only; crop +
  palette-ramp, never draw.
- **Buildings are complete assets** that match Lufia II's steep shingled gable
  anatomy — not drawn cottages, not composed facades.
- **Verify by running and compare side-by-side to the reference.** No similarity
  = denied. No captured frame = not done.

## Repo map

- `src/` — the game (C++). Builds with CMake; runs headless via `tools/headless/`.
- `assets/` — runtime PNGs + `assets/source/` licensed source packs.
- `reference/lufia2/` — the visual target (do not ship these pixels).
- `docs/LUFIA2_OPERATION.md` — your mission and hard rules.

Start by studying the reference, then follow THE OPERATION in order.
