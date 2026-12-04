Credits & licenses

## Soundtrack (Multi-Genre SNES RPG / Jazz / Lo-Fi Score & Legacy Fallbacks)

The primary soundtrack plays 13 distinct, multi-section cues synthesized directly in `tools/synth_snes_score.py` (CC0 1.0, `assets/audio/drift_*.wav`, 22050 Hz 16-bit PCM WAV with seamless wrap-around reverb tails). Styles span cinematic SNES RPG (`title`, `field`), jazz bossa nova (`village`), swung lo-fi chillhop & late-night jazz trio (`wood`, `fen`, `hearth`), a 3/4 Celtic harp waltz (`pass`), desert modal jazz (`dunes`), beatless cathedral pipe organ chorale (`chapel`), jazz-fusion & gothic metal-fusion combat (`battle`, `boss`), plus one-shot `victory` and `gameover` cues. See [`assets/audio/SCORE.txt`](assets/audio/SCORE.txt) for full track metadata.

The 13 `.ogg` fallback cues are recordings of compositions from [EasyRPG/OpenRTP](https://github.com/EasyRPG/RTP/tree/993d88cbc78c658d348bbfa74a3b424d393d27e5/Music). **Juan Manuel Nigretti** ([Good Game Audio](https://soundcloud.com/goodgameaudio)) wrote the twelve CC BY pieces in 2010; **[Someoneman](https://github.com/Someoneman)** wrote *Boss 3* (2022, CC0). See [the cue sheet](assets/audio/SCORE.txt) for every cue, its use, duration, BPM, and license. The original MIDIs are included.

`tools/render_score.py` renders these `.ogg` fallbacks offline with the **GeneralUser GS** instrument bank by **[S. Christian Collins](https://www.schristiancollins.com/generaluser.php)**, adds stereo echo, prepares loop/release tails and balances levels. The bank has its own license; it is not redistributed. The score is not covered by the original SFX's CC0 dedication.

## Pixel art

Source: [OpenRTP, revision `993d88c`](https://github.com/EasyRPG/RTP/tree/993d88cbc78c658d348bbfa74a3b424d393d27e5). The [vendored authors list](assets/source/openrtp/AUTHORS.md) gives licenses, attribution links and individual frame credits. CC BY here means [CC BY 4.0 International](https://creativecommons.org/licenses/by/4.0/); CC0 means [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/).

| Source | Credit and use in this game |
|---|---|
| `ChipSet/{Exterior,Interior,Dungeon,World}.png` | **[Jason Perry / finalbossblues](https://finalbossblues.itch.io/openrtp-tiles)** (CC0). Cropped 16 px textures and complete objects; palette swaps, transition masks, planted scenery, the town gate, and battlefield compositions. |
| `ChipSet/retro_Exterior.png` | **MrBeast** (CC BY), **Stephen Challener / Redshrike** (CC BY, commissioned by OpenGameArt), **Carl Olsson / surt** (CC0), **Ogrebane** (CC0), **Garrett Wessner / Gwes** (CC0), **Dmytro Kushnariov / jikmok** (CC0), **Tom Lemmens** (CC0) and **marianognu** (WTFPL); per-file links in the [vendored authors list](assets/source/openrtp/AUTHORS.md). The SNES-retro Exterior chipset. `tools/village_art.py` composes the walking-scale buildings (`house_0..4`, `shop`, `inn`, `temple`, `manor`, `smithy`, `castle`, `tower`) from its dithered shingle, half-timber, plaster and stone cells, palette-ramped to muted roof families; the `meadow`/`fen` battle backdrops embed a miniature `house_0`/`tower`. Since the ART_BIBLE 10.3 retro pass it also supplies the field ground textures (meadow/forest/amber/heath/fen/dunes, cobble, court, tile/stone floors), the flora (`tree_*`, `pine_*`, `willow`, `tree_snow`, `bush*`, `flower_*`) and the props re-sourced to its own 16-bit objects (`torch`, `campfire`, `fence*`, `noticeboard`, `barrel`, `longtable`), plus the `town_*` material atlases. |
| `ChipSet/retro_Dungeon.png` | Same multi-author SNES-retro pack as `retro_Exterior.png` (per-file links in [AUTHORS.md](assets/source/openrtp/AUTHORS.md)). Since the 10.3 retro pass it supplies the cave/dungeon floor and rock tiles, the dripstone and crystal formations, the field rocks (`rock_0/1`, `boulder`, `crystal`) and the rock/snow/ice ground textures, palette-ramped to the locked biome ramps. |
| `ChipSet/retro_World.png` | Same pack (`MrBeast`, `Redshrike`, `surt`, `Ogrebane`, `Gwes`, `jikmok`; see [AUTHORS.md](assets/source/openrtp/AUTHORS.md)). The SNES-retro world chipset: the overworld plate library (ART_BIBLE §9) and, since the 10.3 retro pass, the earth/heath/relief-crag texture cells behind the field terrain atlas. |
| `CharSet/Actor1.png` | **[Marina Navarro Travesset](https://muerteatartajo.blogspot.com)** (base) and **[VictorSena](https://vashmaker.blogspot.com/p/works.html)** (edits), CC BY. Color-keyed and reordered walking frames. |
| `CharSet/People1–5.png`, `Animal.png` | **VictorSena** (CC BY); **[Garakuta](http://garakutamaker.blog.fc2.com/)** (CC0 animal frames). People3 includes **Easychar** work by **R.C.O.**, **Jason Perry** and **Marina Navarro Travesset**; see upstream frame credits. The expanded generated-village roster, ranger, and cow/horse farm animals are cropped and reordered; the child was resized. |
| `CharSet/Monster1–3.png`, `Monster/Hornet.png` | **MerchantShade**, **Garakuta**, **Jetrotal**, **Jason Perry** (CC0 contributions); **VictorSena**, **R.C.O.** and **Orochii Zouveleki** (CC BY contributions). Field and side-view battle frames were selected, keyed and scaled, including previously unused bandit, goblin, reaper, faerie, drake, naga, shade, dread knight and archfiend slots. The Slime King is a crowned adaptation of MerchantShade's slime; tiger and porcupine use OpenRTP Animal frames. The wolf, bat, wisp and serpent are repository-drawn instead. |
| `CharSet/Object1.png`, `Object2.png` | **Tom Lemmens**, **Blarumyrran** (original chest, CC0) and **Verdant_Jack** (Object2, CC0). Cropped object frames and building doors. |
| `FaceSet/{Actor1,Actor2,People1,People2,Monster}.png` | **Garakuta**, CC0. Cropped character portraits. |
| `Battle/{Arrow,Blow,Sword1}.png` | **Someoneman**, CC0. Green-keyed, trimmed combat-effect frames. |
| `System/{System,Royal}.png` | **andwhyisit**, CC BY / OGA-BY. UI frame and gauge crops. |
| `Title/{Title1,Title2}.png` | **Francisco de la Peña**, CC0. Resized title plates. |
| `GameOver/Game Over.png` | **jetrotal**, CC0; **kou**, CC BY (koubit_001 font). Resized game-over plate. |
| `Panorama/{Dawn2,Night Sky1}.png`, `Picture/Cloud.png` | **Tom Lemmens**, CC BY / OGA-BY (panoramas); **DonMiguel**, CC0 (cloud). Resized backgrounds and trimmed cloud sprite. |

### Racing pack — the machines and the pit lane

Source: [Kenney Racing Pack](https://kenney.nl/assets/racing-pack) by **Kenney**
([kenney.nl](https://kenney.nl)), released [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/).
The vendored subset, its licence text, the mirror it was taken from and the
revision hashes are recorded in
[`assets/source/kenney_racing/`](assets/source/kenney_racing/README.md).

| Source | Credit and use in this game |
|---|---|
| `racing/cars/*.png` | **Kenney**, CC0. Six liveried machines, resized only (no redraw) by `tools/build_kenney_cars.py` to `car_0..5` (32 px wide, nose up). `car_0..5` are the parked pit-lane machines in every town and the overworld highway avatar (livery picked from the party leader's class, facing picked from the walking direction). |
| `racing/objects/*.png` | **Kenney**, CC0. `cone`, `tires`, `pitbarrel_red`/`pitbarrel_blue`, `arrow_sign` (16 px) and `barrier`/`barrier_white` (48 px). Resampled from Kenney Racing Pack (`cone_straight`, `tires_white`, `barrel_red`, `barrel_blue`, `arrow_white`, `barrier_red`, `barrier_white`) by `tools/build_ridge_assets.py` for paddock pit-lane and highway shoulder furniture. |

No other pixels in the racing set are shipped.

### Midnight Ridge Highway overworld & horizon (`tools/build_ridge_assets.py`)

`assets/tiles/ow_atlas.png` is updated by `tools/build_ridge_assets.py` using
dark midnight mountain rock (`retro_Exterior.png`), midnight coastal ocean/wet
puddle water (`World.png`), nocturnal snow/frost (`retro_Exterior.png` /
`assets/backdrops/frost.png`), dark dune ground (`assets/backdrops/dunes.png`),
and wet charcoal asphalt highway & roadbed ramps over MrBeast / OpenRTP crops.
`assets/ui/ridge_sky.png` is composited from `assets/ui/night.png`, OpenRTP
`retro_Exterior.png` mountain/pine silhouettes, and `assets/backdrops/frost.png`
snow peaks for the distant midnight mountain horizon strip.

Additional original artwork and synthesized UI/combat sound effects in `tools/` are CC0 by the repository's authors. That dedication does **not** replace the licenses of any upstream material used in a composite.

The additional `cave_floor_*`, `cave_rock_*` tiles and `cave_stalagmite*`,
`cave_crystal*`, `cave_rock_pile` and `cave_boulder` sprites are
native-resolution crops of the SNES-retro `ChipSet/retro_Dungeon.png`
(originally cropped from Jason Perry's CC0 `ChipSet/Dungeon.png`; the 10.3
retro pass re-sourced them to the retro sheet at the same cells), extracted
from that sheet in an earlier pass (the extraction recipe has since been
removed; the vendored source stays under `assets/source/openrtp/`). Existing
OpenRTP art is preserved. The shipped sea tile (`water_0`) is a repository
composition in the same dialect (ordered dither + crest dashes on the
ART_BIBLE 2.4 water ramps) — CC0.


## Overworld source sheets (gathered for the Lufia 2-style world map)

Source sheets vendored under `assets/source/overworld/` for the upcoming
SNES-style overworld. Not yet adapted into runtime tiles.

- **ArMM1998 — Zelda-like tilesets and sprites**, CC0 1.0 (public domain).
  [OpenGameArt](https://opengameart.org/content/zelda-like-tilesets-and-sprites).
  Overworld, objects, characters, NPCs and cave sheets.
- **MrBeast — Worldmap/Overworld tileset**, CC-BY 3.0, commissioned by
  [OpenGameArt](https://opengameart.org/content/worldmapoverworld-tileset).
  Worldmap terrain, mountain ranges and animated water/coast strip.
  Attribution: "Worldmap/Overworld tileset" by MrBeast, commissioned by
  OpenGameArt.org, licensed under CC-BY 3.0.
- The primary overworld chipset remains the vendored OpenRTP
  `ChipSet/World.png` / `retro_World.png` (see above).

### Walking-overworld atlas

`assets/tiles/ow_atlas.png` is rebuilt by `tools/ow_atlas.py` from native
crops of the packs above: grass and forest/snow canopy fills from
`retro_World.png` (CC0), water frames from `World.png` (CC0), and the gray
mountain fill from MrBeast's `mountains.png` (CC-BY 3.0, attribution as
above). Per-pixel palette ramps target the reference greens/blues sampled from
`reference/lufia2/17,19` (reference pixels are targets only and are never
copied). No drawing: crop, alpha-key and colour ramp only.

## Visual references, source of truth (not game assets)

- [Elcid](https://www.snesmaps.com/maps/Lufia2/01Elcid.html) and the [Lufia II map index](https://www.snesmaps.com/maps/Lufia2/Lufia2.html), *Lufia II: Rise of the Sinistrals*, via SNESMaps, plus the [PureZC "Lufia 2 Houses" tile rip](https://www.purezc.net/index.php?page=tiles&id=1368). The study was about **what a house looks like in a SNES JRPG**: steep pitched roofs of dithered/checker shingles in muted dusty clay/slate/ochre/moss/wine, half-timber cream-plaster walls on a stone foundation, tall two-pane pale-blue windows, a recessed timber door, dormer gables on the larger houses, and hanging gold-pictogram trade signs (no baked INN/PUB lettering). This drove the retro-dialect rebuild of `tools/village_art.py`. No map or graphics from that game are distributed here; the reference rips live only in the gitignored `image-search/` folder.


## Engine and font

- [raylib](https://github.com/raysan5/raylib) 5.5 — zlib/libpng license; fetched at build time.
- **[Departure Mono](https://github.com/rektdeckard/departure-mono) v1.500** by **Helena Zhang** (`departuremono.com`) — SIL Open Font License 1.1. Disassembled from the exact 50-unit native integer vector grid (`7×11` px cells, `8` px cap-height) by `tools/build_departure_font.py` into `assets/fonts/departure_mono_snes.png` for crisp 1:1 pixel-snapped rendering at `256×224`. See [OFL.txt](assets/fonts/OFL.txt) and [`DEPARTURE_MONO_METRICS.json`](assets/fonts/DEPARTURE_MONO_METRICS.json).

## Additional approved art sources (Lufia II operation)

- **OpenRTP / Open RPG Fantasy Tilesets** — finalbossblues. CC0 (public domain).
  https://finalbossblues.itch.io/openrtp-tiles (vendored at assets/source/openrtp/).
- **EasyAdditions TileSheet #0000** — KotatsuAkira. CC0.
  https://kotatsuakira.itch.io/easyadd-tilesheet0000 (add-on chipset for OpenRTP).
- **SNES style 16-bit tiles** — snesfreak. Free commercial/non-commercial;
  credit snesfreak; no AI training / NFTs. https://snesfreak.itch.io/16-bit-tiles
  (primary complete-building source; SNES Mana/Star Ocean/Tales style).

Lufia II reference screenshots in reference/lufia2/ are © Taito/Alfa System/Nintendo,
collected for internal art-direction reference only; not shipped as game assets.

### OpenRTP & CC0 SNES town, flora, vehicle and overworld rebuild

All 11 walking-scale town buildings (`inn`, `shop`, `smithy`, `temple`, `manor`,
`house_0..4`, `castle`) are assembled by `tools/build_openrtp_buildings.py` from
verified CC0 pixel sheets using crop, alpha-key, layer composite, luminance
shading, and HSV palette ramps (zero procedural drawing):

- **Tiny RPG Town** — Luis Zuno (`@ansimuz`), [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/), vendored at `assets/source/ansimuz_town/transparent-bg-tiles.png`.
- **OpenRTP `ChipSet/Exterior.png` & `ChipSet/World.png`** — Jason Perry (`finalbossblues`), CC0 1.0, vendored at `assets/source/openrtp/ChipSet/`. Also supplies the 48×64 RM2K autotile blocks (`auto_cobble`, `auto_flagstone`, `auto_dirt`, `auto_sand`, `auto_tallgrass`, `auto_canal`), base meadow tiles, and the rounded broadleaf/pine/snow forest and mountain rows in `assets/tiles/ow_atlas.png`.
- **OpenRTP `ChipSet/retro_Exterior.png` hanging trade signs** — CC0 contributions per `assets/source/openrtp/AUTHORS.md`.
- **OpenRTP `CharSet/Object1.png` doors** — Tom Lemmens & Blarumyrran, CC0 1.0.
- **ArMM1998 Zelda-like tileset (`Overworld.png`)** — CC0 1.0, striped market awning crop on `shop.png`.

Additional newly vendored CC0 1.0 asset packs adapted by `tools/build_snes_world_art.py`:

| Pack & vendored path | Author / upstream source | License | Runtime use |
|---|---|---|---|
| `assets/source/oga_forest_tiles/` | OpenGameArt [`forest-tiles`](https://opengameart.org/content/forest-tiles) (via `mizael107/2d-assets` `fantasy/oga-forest-tiles`, see `SOURCE.md`) | CC0 1.0 | `tree_0..2`, `pine_0..2`, `bush`, `bush_plain`, `stump`, `rock_0..1` |
| `assets/source/kenney_pixel_vehicles/` | **Kenney** — Pixel Car / Vehicle Pack (`kenney.nl`, see `License.txt`) | CC0 1.0 | Side-view title screen racers (`title_car_red/yellow/race/formula`) and highway props (`title_gantry`, `title_barrier`, `title_lamp`, `title_lamp_dbl`) |
| `assets/source/kenney_rpg_urban/` | **Kenney** — RPG Urban Pack (`kenney.nl`, see `License.txt`) | CC0 1.0 | Vendored reference/urban road & curb tilemap |
| `assets/source/ansimuz_stranger_forest/` | **Luis Zuno (`@ansimuz`)** — TinyRPG Stranger Forest (`ansimuz.com`, via OpenGameArt CC0 mirror `zuujis-cc0/opengameart-2d-art-9`, see `LICENSE.txt`) | Public domain / permissive | Layered conifer pine trees (`pine_0..2`), canopy tiles, weathered timber cabin & woodland props (`house_3`) |
| `assets/source/ansimuz_forest/` | **Luis Zuno (`@ansimuz`)** — Tiny RPG Forest (`ansimuz.com`, see `LICENSE.txt`) | Public domain | Rounded broadleaf oak canopies (`tree_0..2`), ancient stone shrine (`ruin_shrine`), stumps, bushes, boulders |
| `assets/source/ansimuz_mountain/` | **Luis Zuno (`@ansimuz`)** — Tiny RPG Mountain (`ansimuz.com`, via OpenGameArt CC0 mirror `zuujis-cc0/opengameart-2d-art-9`, see `LICENSE.txt`) | Public domain / permissive | Jagged charcoal-slate mountain/cave cliff rock faces (`snes_dungeon.png`), rope bridge, arched cave mouth |
| `assets/source/openrtp/CharSet/Vehicles.png` | **OpenRTP** (`EasyRPG/RTP`, see `assets/source/openrtp/AUTHORS.md`) | CC0 / CC BY | Animated 16-bit SNES airship sprites (`airship.png`, `airship_zeppelin.png`) for title screen, overworld, and sky patrols |

Previous building sprites remain preserved in `assets/source/legacy_buildings/`. Unused LimeZu source files remain under `assets/source/serene_village/` with their attribution note.
