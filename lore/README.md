# Added lore — Alderich & Erathor

This directory is an **addition on top of the game's existing lore**, not a
replacement for it. Elmswick, the Hollow Tunnel, the Works Phantom, the
existing quests, names and town generation are untouched. The two kingdoms
below simply give the world more names, places, peoples and stories to draw
on, in two in-game places:

- **Menu → Quest → CODEX tab** — a browsable codex of both kingdoms
  (places, peoples, factions, ruins, artifacts, bestiary, people, rumours),
  built from the JSON data in this directory.
- **Town noticeboards** — each town's Timing Board now also carries one
  pinned Erathor tavern rumour, chosen deterministically per town.

## The two realms

| Realm | Upstream repository | Vendored here |
| --- | --- | --- |
| **Alderich** — the white-stone kingdom of the Hall of the Sun, King Aldric IV, the grey wind over Thornwood and the dead mustering at Velmora | <https://github.com/Aquaslopper/Alderich> | `alderich/codex/`, `alderich/chronicles/`, `alderich/Rival/`, `alderich/data/`, `alderich/README.md`, `alderich/OPEN-LETTER.md` |
| **Erathor** — the kingdom across the western sea during the Dimming: Queen-Regent Elira, the missing King Therion II, and Aurenhold's dying lanterns | <https://github.com/Aquaslopper/Erathor> | `erathor/lore/`, `erathor/geography/`, `erathor/people/`, `erathor/crown/`, `erathor/magic/`, `erathor/bestiary/`, `erathor/stories/`, `erathor/tavern/`, `erathor/data/`, `erathor/README.md`, `erathor/hall-of-bards.md` |

The two realms already know about each other in their own scrolls: the
*Grey Gull* sails between them, the Far Lantern burns at the Hollow Quay,
and Alderich's Ward of the True Word answers Erathor's counted lamps. In the
Codex tab a gold dot marks Alderich entries and a blue dot marks Erathor
entries; the detail panel names the realm and category of each entry.

### Provenance

Copied from upstream `main` on 2026-12-31:

- Alderich: `3c78c9e23d62bebaf368917d874c959f077c5f9f`
  (*Merge pull request #11*, 2026-12-30)
- Erathor: `3bd44943fb775a5fc872d5ee1a49128e2da95d40`
  (*Merge pull request #12*, 2026-12-30)

Only the lore text and structured `data/*.json` were copied. The upstream
paintings (`assets/`, ~140 MB in Alderich), the standalone websites
(`site/`, `index.html`) and the upstream generator tools were **not**
copied — they are not needed by the game and would bloat the download.
Neither upstream repository carries a LICENSE file; both are by this
project's author, and the originals remain the living archives.

## From scrolls to the game

`src/lore_data.hpp` is **generated** from the vendored JSON — never edit it
by hand:

```bash
python3 tools/build_lore_codex.py           # regenerate src/lore_data.hpp
python3 tools/build_lore_codex.py --check   # fail if it is stale
```

That yields 179 Codex entries (93 Alderich, 86 Erathor) and 27 noticeboard
rumours, folded to the printable-ASCII glyphs of the game's pixel font.
The table is compiled into the game (header-only), so no runtime file is
loaded and the web bundle is unchanged.

To take a newer copy of either kingdom: refresh `alderich/` / `erathor/`
from upstream (same file selection as above, and update the commits
above), then re-run the generator.

## Also woven into the game world

Beyond the Codex tab and noticeboard rumours, the lore now reaches the
generated world itself — additively, with every fixed story site of the
original game (Elmswick, Hollow Tunnel, Elm Works Garage, the pinned
hamlets, the five original quests) keeping its name and behaviour:

- **Reachable far-shore capitals** — **Alderhelm** (Alderich) and
  **Aurenhold** (Erathor) are pinned as visitable cities on the starting
  continent, each with its own building names and townsfolk who speak for
  their kingdom. Two far-shore envoys — Avran of Aurenhold and Kerrin of
  the Quays — also stand at Elmswick's Timing Board and point the way.
- **Generated place names** — about 1 in 4 generated towns/cities/harbours
  takes a canonical Alderich or Erathor place name (Alderhelm, Aurenhold,
  Velmora, Emberwatch…), about 1 in 5 generated dungeons a lore ruin name
  (Mournstone Vault, Dragonspire Barrow, Emberdeep Mines…), and some
  continents/provinces carry lore region names (Stormreach, the Mournlands,
  the Lantern Road…). Hamlets and all hand-pinned sites are unaffected.
- **Lore items** — Hearth Coal (Alderich/Hesta), Lantern Oil (Erathor/fen),
  and the Far Lantern Wick, claimed from unused consumable-variant slots so
  `IT_COUNT` and every existing save remain valid. Sold in town shops
  (Wick in larger towns), dropped by lore creatures, usable in battle.
- **Lore enemies** — Thornwolf, Lantern Moth, Mire Lurker, Stoneback,
  Ember Imp (Erathor bestiary) and the Grey Wight (Alderich), appended to
  the roster on existing OpenRTP sheets. They appear as rare biome sightings
  on the overworld and in matching dungeon themes.
- **Noticeboard errands** — two repeatable errands offered at any town
  Timing Board: the Lantern Order's *Moth-Ledger* (3 Lantern Oil →
  120 gil + Hearth Coal) and the Grey Lamp *Vigil* (3 Hearth Coal →
  150 gil + Lantern Oil). Progress is the items carried; state rides the
  two spare bits of the existing save flags — no save-format change.
- **Factions in person** — Lantern Watch guards, Lantern Order peddlers and
  Hearthkeeper/Lampwright/Warden chatter colour generated-town NPCs.
  Elmswick's original people keep their original lines and quests; the two
  far-shore envoys at its board are purely additive.
- **Upstream paintings** — `assets/lore/alderhelm-gate.jpg` (Alderich's own
  light web copy) alternates with the night painting on the title screen,
  and `assets/lore/emberwatch.jpg` (Erathor) backs battles against the
  lore roster. Copied unaltered from the commits above.
