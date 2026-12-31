# One sea, two crowns — Alderich × Erathor in *A Place for Agents*

This note records how the two setting bibles — **Alderich**
(`Aquaslopper/Alderich`) and **Erathor** (`Aquaslopper/Erathor`) — are mapped
into the game's existing systems. Both repositories were read in full:
chronicles, codex volumes, Rival dossiers, the eight Tales of the Dimming and
three Far-Shore Tales, crown finance/politics/military/economy, geography,
people, bestiaries, spells, quest boards, rumours, every structured JSON
dataset (towns, factions, people, creatures, quests, rumours, economy,
military, spells, artifacts, ruins, monsters), and the keeper tools
(`tally_ledger.py`, `winterfire_rumour.py`, `crown_ledger.py`,
`tavern_rumor.py`, `far_shore_watch.py`). The mapping below is the contract
the code follows; where canon and the endless generator disagree, the
generator wins the coordinates and canon wins the names, prices and rules.

## The combined setting

Alderich and Erathor are the two shores of the one western sea. Both crowns
were audited in the same winter — Alderich's Year 412 tally spends 73,300
Crowns against 83,500 valued (41,200 in coin) and leaves the chest at **0**
after rolling the 8,000-Crown Embervein bond and taking 5,300 in Nightscale
silver; Erathor's Crown Ledger takes 197,500 of 204,500 assessed lanterns,
spends 190,500, and runs a winter shortfall of 13,840 lanterns on the
Ironkin Toll Loan. North, Maren tallies grey flames weekly at Mirrormere; in
the south, the temple book walks the sixty-one lamps of the Dragonspire road
upward, an hour ahead of its lighters. The traffic between the shores is
Hollow Quay ink, the overdue *Grey Gull*, and figures.

Three sealed rules govern everything canon touches:

1. **Figures only.** Tallies cross the sea; law does not. The Ward of the
   True Word (Thawmoon 413) bars rival wording from binding records on both
   shores — Erathor answers figures-only for its tally and keeps doctrine
   attributed.
2. **No living royal name is spent at a wick** — not Therion II (the road
   up burned his spoken name 1,100 times and is expiring), not Rowan (under
   the High Assize's protection), not Aldric (whose name the Hand's boy
   tried to enter at the counting-house). Under Aldur's law a name is
   *entered, bound, and kept until the debt is paid*.
3. **Every working states its price** — Erathor's Price Law, Alderich's
   Tithe of the Spheres. Each commission below names its price in its
   posting, and the journal repeats it.

## Geography: hand-placed shores, overlay beyond

The start continent (`planStartSites` in `src/overworld_gen.cpp`) now plants
the canon atlas by hand via the existing `SitePlan.fixedName` mechanism,
Erathor west, Alderich east/south-east, each at dressed-landmass distances
with a retry that rejects the near-town fallback ring:

- **Erathor:** Aurenhold, Gullhaven (harbour), Stonebridge, Emberwatch
  (snow-climate city), Duskmere, Thornrest, Highspire; Dragonspire Barrow,
  Sunken Temple of Vael, the Emberdeep Mines, Ruins of Kharum, the Hollow
  Tower, Barrow of the Lantern Knights.
- **Alderich:** Alderhelm, Stormhaven and Saltmere and Hollow Quay
  (harbours), Ironhold, Thornwatch, Ravensbridge, Silverford, Highcrag,
  Mirrormere, the Lamp Shore, Thornhollow, Barrowgate; Eastern Ford,
  Velmora the Mournstone Vault, the Embervein Deep Seal, the Sunken Bell
  Depths, the Last Gate & Barrow Road, the Third Drawer Vault.

`canonPlaceForName`/`canonPlaceForSite` (`src/canon.cpp`) title these delves
exactly, force their dungeon themes (Barrow→volcano, Sunken Temple→mire,
Emberdeep/Embervein→mine, Kharum/Third Drawer→sanctum, Hollow Tower→crystal,
Lantern Knights/Velmora→crypt, Eastern Ford→rooted, Last Gate→heath) and
their guardians (flame dragon, magma golem, ruin golem, cultist, dread
knight, death fiend, naga, shadow wolf, bone knight). Procedural sites
beyond the start continent fall through to the directional overlay
("…charter roads", "…convoy stops", "Mournstone roads") — canon roads, not
duplicated capitals. Story sites (Elmswick, Hollow Tunnel, Elm Works
Garage, Last Corner, Ridge Overlook) keep their names and never satisfy
canon ruin commissions.

## Commissions: staged quests with givers

Nine commissions (`src/canon.hpp/.cpp`, journal CANON tab) run as real
multi-stage quests — offered and accepted in dialogue with named givers
placed by `town_gen.cpp` (questId `100+CQ_*`), advanced only by matching
world sites (distinct-site hashes, so re-entering one harbour never
double-counts), completed by returning to the giver. Prerequisites chain
them; completion pays gil, moves faction standing, and sets canon flags.

| Commission | Giver (place) | Objective | Completion sets |
|---|---|---|---|
| The Sixty-First Lamp | Mother Sella (Aurenhold) | tally 3 settlements/harbours | Lantern Order +6 |
| The Southern Convoy | Ansel (Barrowgate) | tally 2 east/south settlements | Hall of the Sun +5 |
| The Westward Lamps | Kerrin of the Quays (Hollow Quay) | reach a harbour by boat | figures-only, Nightscale refused, paid-in-kind |
| The Iron Crown Road | Captain Dreya (Ironhold) | enter a danger-4+ ruin / Velmora ("Do not touch the Mournstone") | Iron Brotherhood +4 |
| The Lantern of Mira | Maren (the Lamp Shore) | visit a temple of the Veil lamps | first grey flame west |
| The Emberwatch Convoy | Petra Vale (Emberwatch) | reach a danger-5+ city | Regency +5 |
| The Assessor's Figures | Petra Vale (Aurenhold); return at any temple | sight 3 grey flames leaning west (harbours/ruins, one per place) | first grey west |
| A Name Not Spent | Tola Renwick (Alderhelm) | with Westward + Mira tallied, seal the Ward at a temple | Ward sealed, name-not-spent |
| The Sixty-Second Lamp | the temple book; return at any temple | enter Dragonspire Barrow / a danger-6+ ruin | hour-behind, first grey west |

Quest progress toasts on the road ("…counted — figures only"); the journal
CANON tab shows badge (LOCKED→OFFERED→ACTIVE→READY→COMPLETE), giver, goal,
stated price, progress/reward, relevant faction standing, and a cached
compass road via `canonFindTargetSite`. The foot line tallies lamps, grey
flames, Ward state and codex entries. Noticeboards in canon towns become
commission boards: place kind-line, open commissions, and the open letter
("East shore — grey flames", figures only) — reading one sets the
open-letter flag.

## People, rooms and prices

Named keepers speak their roads: town elders/guards/merchants/children in
canon towns get place-true lines (Stonebridge tolls, Hollow Quay blank
manifests, Barrowgate's barred gate); building interiors take canon titles
and keepers — the Lantern's Rest (Old Bram), the Gull & Anchor, the
Keystone, the Gilded Tree, the Saltpan, Mother Sella at the Temple of
Aurel, Maren at the Shrine of Mira, Master Khaz at the Dawnbrand Smithy,
Tolka Ironvein at Stonebridge, Dorn at the Deep Anvil. Temple keepers
anywhere receive the Assessor's Figures and the Sixty-Second Lamp.

Economy rides the same ledger as the bibles: beds priced per place
(`canonInnCostForSite` — Elmswick 20 gil; Aurenhold/Alderhelm 55, Emberwatch
60, Lamp Shore straw pallets 10, Hollow Quay sheds 15); shop prices scaled by
place and by standing (`canonShopPriceForSite` — Emberwatch dear, capitals
cheap, a trusted tally-keeper charged less, the Hand's disfavour costing
more). Canon goods stock in context: salt pork on the southern road, fen
oil in the west, clay Veil lamps at the Lamp Shore, ash-goat cheese at
Emberwatch, pier sushi at the harbours — new consumable/key items in
`src/core.cpp` (`IT_ASH_GOAT_CHEESE`, `IT_SALT_PORK`, `IT_CLAY_VEIL_LAMP`,
`IT_FEN_OIL_FLASK`) usable from the field menu and battle item lists.

## Creatures in context

Encounter generation stays in `src/field.cpp`/`src/dungeon.cpp`, now
shore/biome-conditioned on the canon bestiary: Thornwolves (shadow wolves)
hold both Thornwoods and rooted dungeon halls; Mire Lurkers (naga) wait in
fen and mire themes; Ember Imps (cinder imps) leak in mines and volcanoes;
Ruin Golems patrol sanctum depths; Stoneback aurochs rootle meadow
farmland; the west-going dead (ghosts) and grey-crown hobgoblins (orcs)
haunt Alderich's east/south roads; Tide Serpents (drakes) ask their rare
question on the western sea. Named guardians above complete the set.

## Factions

Eleven standings (`canonFactionDef`) span both shores — Lantern Order,
Regency, Cassian's Party, Ironkin, Thornwood Wardens, Nightscale, Sanctum
of Light, Circle of Spheres, Hall of the Sun, Lampwrights, Iron Brotherhood.
Completions move the posting faction (and refuse the Hand's goodwill on
Westward Lamps); standing feeds shop prices and is shown per commission in
the journal. The treasuries stay honestly embarrassed in the flavour text:
Alderich's chest at zero, Erathor's winter short — the Toll Loan audited,
the convoy doubled, the lantern tax refused.

## Save format

Save v12 appends the self-checksummed `CANO` chunk after `GEAR`
(`canonPackChunk`/`canonUnpackChunk` in `src/canon.cpp`, wired in
`src/core.cpp`); the blob layout and v11/v10 paths are untouched and load
with canon freshly offered. Old-save compatibility is explicitly not a beta
goal — the chunk is the whole canon state (quests, flags, standings,
distinct-site tallies, grey-flame count).

## Code map

- `src/canon.hpp/.cpp` — quest/faction/place tables, staged quest logic,
  visit/grey-flame recording, target search (cached queries only), economy,
  guardian/theme hooks, CANO chunk, and the runtime loader for the
  shipped story data (below).
- `src/overworld_gen.cpp` — hand-placed canon towns/dungeons in the start
  continent (Brinemere renames the colliding inner-ring hamlet).
- `src/canon.cpp` (story section) — every canon word the player reads or
  hears, written literally in the code: prologue, the nine chapter
  narrations/objectives/openings (`kStory`), all giver scripts
  (`kScripts`), temple lines and the epilogue.
  `assets/story/canon_codex.txt` — 848 codex entries brought in from
  both lore repositories (every chronicle, tale, atlas, codex volume,
  reckoning and JSON dataset of Alderich and Erathor, excluding only
  meta/presentation files), generated by
  `tools/canon_codex_from_lore.py`; 20 entries unlock as their chapters
  complete. The journal CANON tab lists commissions first, then the
  unlocked codex.
- `src/town_gen.cpp` — canon giver NPCs in generic, citadel and harbour
  towns. `src/town.cpp` — calls the canon dialogue builders, pays ready
  turn-ins, canon-place chatter, commission boards, visit recording, inn
  pricing. `src/room.cpp` — canon inn/shop/forge/temple titles, keepers,
  temple turn-ins via the same dialogue builders.
- `src/world.cpp` — dungeon entry applies canon name/theme/guardian and
  records visits/grey flames. `src/dungeon.cpp` — forced guardian slot.
- `src/dialog.cpp` — CANON journal tab, canon shop stock and standing-aware
  prices. `src/field.cpp` — shore/biome creature conditioning.
  `src/game.hpp`/`src/core.cpp` — new canon items, battle use, save chunk.

## Validation

Standalone logic test (quest chains, distinct tallies, grey-flame sightings,
flags, prices, guardians, chunk tamper-evidence, target search) passes;
`tests/save_log_test.cpp` passes; every `src/*.cpp` passes
`g++ -std=c++17 -fsyntax-only` and the touched units object-compile against
Raylib 5.5 headers. A full CMake/link build needs CMake + OpenGL/X11/ALSA
dev libraries, unavailable in the authoring sandbox.
