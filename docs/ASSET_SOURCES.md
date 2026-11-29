# Asset sources — real pixels only (no drawing)

All game art must be cropped / palette-ramped from **real, licensed, pre-made**
packs. This is the approved source list. More sources = more diversity = more
ways to match Lufia II. Add new packs here with their license before using them.

> **Sandbox note:** this environment can only reach GitHub / npm / PyPI. The
> itch.io packs below cannot be downloaded from here. A future agent (or the
> user) must download the zip and commit it under `assets/source/<pack>/` with
> its license file. The preview images in `reference/asset_packs/` show what each
> pack contains so you can judge fit before downloading.

## Approved packs

| Pack | License | Content | Fit to Lufia II | Status |
|---|---|---|---|---|
| **OpenRTP / Open RPG Fantasy Tilesets** — finalbossblues <https://finalbossblues.itch.io/openrtp-tiles> | **CC0** (no credit required) | Full world: Overworld, Exterior (town/castle), Interior, Dungeon, Ship. RM2k/3 chipset layout, 16×16. | Component chipsets (walls/roofs/props/terrain). Good for ground, interiors, props; **not** complete Lufia buildings. | **Vendored** at `assets/source/openrtp/` |
| **EasyAdditions TileSheet #0000** — KotatsuAkira <https://kotatsuakira.itch.io/easyadd-tilesheet0000> | **CC0** | Add-on chipset (`EasyChipSetAddons.png`) designed to sit alongside OpenRTP. Extra exterior/interior tiles. | Extra component variety in the same dialect; fills gaps in OpenRTP. | To download |
| **SNES style 16-bit tiles** — snesfreak <https://snesfreak.itch.io/16-bit-tiles> | Free commercial/non-commercial; **credit snesfreak**; no AI/NFT | Exterior town tiles in the style of Secret/Trials of Mana, Star Ocean, Tales of Phantasia. 16×16 base (also 48×3x). | **PRIMARY building source.** Preview shows complete houses with steep shingled gable roofs, plaster+timber facades, arched doors, windows, flower boxes — the Lufia building language. | To download (itch.io unreachable from sandbox) |
| **RPG Pixel Pack** — JaiGod / Jaineil Rana <https://github.com/JaiGod/rpg-pixel-pack> | **CC0 1.0** (art); MIT (code, not vendored) | Complete buildings: small houses, shops, inns, large houses, blacksmiths, castles + props. 32×32 base. | Complete steep-gable houses, but **flat modern coloring — fails the SNES/Lufia bar** (review 2026-11-29). | **Vendored, not wired** at `assets/source/jaigod_rpg_pixel_pack/` (reference only) |
| **Zelda-like tilesets** — ArMM1998 (CC0) | CC0 | Complete SNES-style buildings (timber lodges, chapel, conical tower, stone gatehouse, market stall, gate) + props. | **The town building source** (user override 2026-11-29). Genuine SNES shading; roofs HSV-ramped toward the Lufia clay-red/blue-gray/green palette. Bell/curved roof silhouette is Zelda-dialect, not a pixel match to Lufia — honest gap, but reads as a real SNES JRPG town. | Vendored `assets/source/overworld/armm1998_zelda_like/`; wired via `tools/town_buildings.py` |
| **MrBeast worldmap** | CC-BY 3.0 | Terrain autotiles + tiny world icons. | Overworld terrain/icons only; no walking-scale buildings. | Vendored `assets/source/overworld/mrbeast_worldmap/` |

## How to choose

1. For **buildings**, use the vendored **ArMM1998 Zelda-like** complete SNES
   buildings (`tools/town_buildings.py`): crop foot-anchored at native size,
   flip for variety, HSV-ramp the roof/awning band toward the Lufia palette.
   Do not compose facades from chipset cells and do not draw. **snesfreak**
   (itch.io, unreachable here) remains the preferred Lufia-dialect upgrade once
   a human downloads and vendors it; until then ArMM1998 is the shipped source.
   If a role has no fitting complete sprite, report the gap honestly.
2. For **terrain / overworld / interiors / props**, use OpenRTP (+EasyAdd) retro
   chipsets, palette-ramped toward the Lufia reference.
3. Record every new pack's license in `CREDITS.md` and this table.

See [`LAYOUT_AND_TILES.md`](LAYOUT_AND_TILES.md) for how tiles, buildings and
layouts are assembled from these sources.
