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
| **SNES style 16-bit tiles** — snesfreak <https://snesfreak.itch.io/16-bit-tiles> | Free commercial/non-commercial; **credit snesfreak**; no AI/NFT | Exterior town tiles in the style of Secret/Trials of Mana, Star Ocean, Tales of Phantasia. 16×16 base (also 48×3x). | **PRIMARY building source.** Preview shows complete houses with steep shingled gable roofs, plaster+timber facades, arched doors, windows, flower boxes — the Lufia building language. | To download |
| **Zelda-like tilesets** — ArMM1998 (CC0) | CC0 | Complete buildings (lodge/inn/shrine/gatehouse/towers) + props. | Complete but **curved/bell roofs + rose windows = Zelda, not Lufia**. Use only for props; do not ship as houses. | Vendored `assets/source/overworld/armm1998_zelda_like/` |
| **MrBeast worldmap** | CC0 | Terrain autotiles + tiny world icons. | Overworld terrain/icons only; no walking-scale buildings. | Vendored `assets/source/overworld/mrbeast_worldmap/` |

## How to choose

1. For **buildings**, start with **snesfreak** and verify that the downloaded
   pack actually contains complete buildings that match the reference. If a
   role (inn/shop/church/castle) is missing, find another licensed pack with a
   complete suitable building. Do not assemble facades from components or draw.
2. For **terrain / overworld / interiors / props**, use OpenRTP (+EasyAdd) retro
   chipsets, palette-ramped toward the Lufia reference.
3. Record every new pack's license in `CREDITS.md` and this table.

See [`LAYOUT_AND_TILES.md`](LAYOUT_AND_TILES.md) for how tiles, buildings and
layouts are assembled from these sources.
