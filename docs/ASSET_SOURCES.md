# Asset sources — real pixels only (no drawing)

> **THE FIRST WORD.** [`RIDGE_RACER_FRAME.md`](RIDGE_RACER_FRAME.md) sets the
> target: night asphalt, sodium apex light, mountain walls, low wide machines.
> The licensing rule below is unchanged and absolute — a pack enters only with
> its licence recorded in `CREDITS.md`. Preference now goes to packs that carry
> road, kerb, guardrail, tunnel, mountain and vehicle pixels.

Game art should use **real, licensed** packs; building sprites may be
assembled from their tiles. This is the approved source list. More sources = more diversity = more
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
| **MrBeast worldmap** | CC-BY 3.0 | Terrain autotiles + tiny world icons. | Overworld terrain/icons only; no walking-scale buildings. | Vendored `assets/source/overworld/mrbeast_worldmap/` |
| **Kenney Racing Pack** — Kenney <https://kenney.nl/assets/racing-pack> | **CC0** (no credit required) | Six top-down race cars with liveries, plus cones, barriers, tire stacks and pit barrels. | The machines of the Ridge Racer frame (pillar 2): parked in the town pit lane, and the avatar on the overworld highway. | **Vendored** at `assets/source/kenney_racing/`; pixel-snapped runtime crops built by `tools/build_snes_world_art.py` |
| **Tiny RPG Town** — Luis Zuno (`@ansimuz`) | **CC0 1.0** | 16×16 SNES-style modular town roofs, steep gables with flower boxes, half-timber walls, double timber doors, stone chimneys, wildflowers. | High-craft 16-bit SNES town architecture matching the steep-gabled roof/timber language of the references. | **Vendored** at `assets/source/ansimuz_town/` |
| **Tiny RPG Forest** — Luis Zuno (`@ansimuz`) | **Public Domain** (`LICENSE.txt`) | Lush multi-layered 16-bit broadleaf oaks, shrubs, forest terrain & props (`tileset.png`, `objects.png`). | Native SNES oak canopy shading for towns and battle backdrops. | **Vendored** at `assets/source/ansimuz_forest/` |
| **Tiny RPG Stranger Forest** — Luis Zuno (`@ansimuz`) | **Public Domain** (`LICENSE.txt`) | Sculpted tall 16-bit conifer pine sprites (`Pine.png`, `Pine_b.png`, `64×112`). | Layered alpine conifers for towns, twilight title skyline, and mountain battle backdrops. | **Vendored** at `assets/source/ansimuz_stranger_forest/` |
| **Tiny RPG Mountain Tileset** — Luis Zuno (`@ansimuz`) | **Public Domain** (`LICENSE.txt`) | Sculpted craggy charcoal-slate vertical cliff rock faces & mountain steps (`tileset.png`). | High-contrast cool slate cavern walls in `snes_dungeon.png` matching Lufia II Secret Skills Cave relief. | **Vendored** at `assets/source/ansimuz_mountain/` |
| **OpenRTP Vehicles (`CharSet/Vehicles.png`)** — EasyRPG RTP / finalbossblues | **CC0** | 24×32 3-frame animated 16-bit brass hover-airship, white zeppelin, and golden sky-dragon sprites. | Soaring Lufia-style sky fleet across Title screen, Overworld continents, and capital skies. | **Vendored** at `assets/source/openrtp/CharSet/Vehicles.png` |
| **Forest Tiles** — OpenGameArt <https://opengameart.org/content/forest-tiles> | **CC0 1.0** | 16-bit broadleaf oaks, tall leafy trees, sculpted pines, bushes, stumps, shaded boulders. | Lush SNES multi-tone foliage matching `openrtp_hometown_editor.png`. | **Vendored** at `assets/source/oga_forest_tiles/` |
| **Kenney Pixel Vehicle Pack** — Kenney <https://kenney.nl> | **CC0 1.0** | Native pixel-art side-view sports cars, formula racer, highway overhead gantry, streetlamps, red/white barriers. | Crisp 1:1 SNES-scale Ridge Racer side-view machines and highway skyline furniture for the title screen. | **Vendored** at `assets/source/kenney_pixel_vehicles/` |
| **Kenney RPG Urban Pack** — Kenney <https://kenney.nl> | **CC0 1.0** | 16×16 urban roads, beveled curbs, crosswalks, parking stalls, cones, barriers. | Vendored reference/urban road tilemap. | **Vendored** at `assets/source/kenney_rpg_urban/` |
| **Departure Mono v1.500** — Helena Zhang <https://github.com/rektdeckard/departure-mono> | **SIL OFL 1.1** | Monospaced lo-fi technical pixel font on an exact 11px em (`7×11` px cell, `8` px cap-height) grid. | Disassembled via `fontTools` (`tools/build_departure_font.py`) into a pure 1-bit pixel-perfect bitmap atlas for `256×224` SNES clarity. | **Active** at `assets/fonts/departure_mono_snes.png` (`OFL.txt`) |

## How to choose

1. For **buildings**, use the vendored OpenRTP components or properly licensed
   alternatives. Build at native pixel resolution and compare with the reference.
2. For **terrain / overworld / interiors / props**, use OpenRTP (+EasyAdd) retro
   chipsets, palette-ramped toward the Lufia reference.
3. Record every new pack's license in `CREDITS.md` and this table.

See [`LAYOUT_AND_TILES.md`](LAYOUT_AND_TILES.md) for how tiles, buildings and
layouts are assembled from these sources.

## Town building sprites

`tools/build_openrtp_buildings.py` assembles the five houses, shop, inn,
smithy, temple, and manor from the vendored OpenRTP `Exterior.png` and
`Object1.png`. The castle is unchanged. The earlier Ansimuz and LimeZu
experiments remain available under `assets/source/ansimuz_town/` and
`assets/source/serene_village/`; their licenses and origins are recorded there.
