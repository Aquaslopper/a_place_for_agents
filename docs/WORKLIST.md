# THE WORKLIST — mandatory engineering queue

**Status:** open. This is a work queue, not a discussion document.

Every agent takes items **from the top, one at a time**, and does not stop at the
first one. An item is finished only when its "Done when" line is met and the
verification gate below passes on the machine that made the change.

**Frame direction is settled and is not on this list.** The game is a
**Lufia II × Ridge Racer** mix — SNES-scale JRPG systems, night-highway drift
language, one world, one art contract. Nothing here re-opens that question, and
no agent may use an item on this list as licence to re-litigate the frame.
These are engineering defects only.

---

## Rules for working this list

1. **Top down.** Do not start a lower item because it is easier. P0 exists
   because a player hits it.
2. **One item per pass.** Change one thing, prove it, move on. Bundling three
   items into one pass is how the "it compiles, ship it" habit starts.
3. **No item is done without output.** Paste the command and its result into the
   PR description. "Should work" is not a status. This repository has a history
   of fabricated success reports; the bar is evidence.
4. **Fix, don't paper over.** If an item says a stall is 719 ms, removing the
   measurement is not the fix. Removing the stall is the fix.
5. **Update the checkbox table below** in the same commit as the fix.
6. **Do not add an `AGENTS.md`.** This file is the agent queue. Do not create a
   second one, and do not add test scaffolding the repository does not already
   have (`ctest`, `tools/verify_world.py`, `tools/link_check.py`).
7. **If an item turns out to be wrong** — already fixed, unreproducible, or a bad
   diagnosis — say so in the PR, delete the item from this file, and move on.
   Do not silently skip it, and do not leave a stale entry behind.

## The verification gate

Run all of this before claiming any item done:

```sh
# 1. the two headless verifiers (no GPU needed)
python3 tools/verify_world.py

# 2. every translation unit compiles and every project symbol is defined
python3 tools/link_check.py

# 3. the real build + the same tests CI runs
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
```

If the graphical build cannot run on your machine, say so explicitly — then
`link_check.py` plus the two verifiers is the strongest claim you may make, and
you may not claim the game was played.

---

## Queue status

| ID | Severity | Item | Done |
|---|---|---|---|
| W-01 | P0 | Town entry freezes ~0.7 s (world generation on the transition) | [ ] |
| W-02 | P0 | Asset load failures are silent: broken install = black screen | [ ] |
| W-03 | P1 | Save silently truncates opened chests / monsters past 256 | [ ] |
| W-04 | P1 | Save writes to the install dir, non-atomically | [ ] |
| W-05 | P2 | Two world models; the tested one is not the shipped one | [ ] |
| W-06 | P2 | No `static_assert` ties item/enemy/spell tables to their enums | [ ] |
| W-07 | P2 | Item magic bonuses hardcoded in `heroMag`, not in the item table | [ ] |
| W-08 | P2 | `IT_REMEDY` description claims a revive it cannot perform | [ ] |
| W-09 | P2 | Region cache returns references that eviction can invalidate | [ ] |
| W-10 | P2 | `int` narrowing in damage math will overflow in late zones | [ ] |
| W-11 | P3 | No test for save/load or its four legacy migrations | [ ] |
| W-12 | P3 | No test for battle math, ATB order, or shop/economy invariants | [ ] |
| W-13 | P3 | Verifier tests a generator the game does not ship | [ ] |
| W-14 | P3 | No smoke test that the binary boots with its assets | [ ] |
| W-15 | P4 | CI cannot see warnings, UB, or memory errors | [ ] |
| W-16 | P4 | CI wiring gaps: no link check, no macOS, shared cache key | [ ] |
| W-17 | P5 | No `LICENSE` file, though binaries are published | [ ] |
| W-18 | P5 | `CREDITS.md` cites scripts that do not exist | [ ] |
| W-19 | P5 | Broken and stale documentation references | [ ] |
| W-20 | P5 | No controls reference; help overlay never implemented | [ ] |
| W-21 | P5 | Dead `Game` fields left behind by removed features | [ ] |
| W-22 | P5 | Three useful debugging env vars are undocumented | [ ] |
| W-23 | P5 | 1 MB duplicate image; 32 MB tracked payload | [ ] |

---

# P0 — a player hits this

## W-01. Town entry freezes for ~0.7 s

**Files:** `src/town.cpp:325` (the `owSitesInRect(..., -30, -30, +30, +30, ...)`
call) and `src/overworld_gen.cpp:1768` (`getRegion` → `buildRegion`).

**Defect:** entering a town asks for every site inside a 61×61 tile rectangle.
That rectangle can straddle four 320×320 world regions, and each uncached region
is generated **synchronously inside the query**. Measured against the shipped
generator:

```
cold single tile:                        343 ms
61x61 rect straddling 4 regions, cold:   719 ms
```

`src/main.cpp` clamps `dt` to 50 ms, so this is a stall, not a hitch, and it
lands exactly on the town door transition.

**Why it matters:** it is the first defect any player will notice, and it
directly contradicts the "walk far enough and new land generates" promise. The
verifier's `PASS performance: cold continent generated in 146 ms` measures one
continent, not the multi-continent query the gameplay code issues, so CI is
blind to it.

**Do this:** stop generating regions inside a query. Options, cheapest first:
(a) make `owSitesInRect`/`owNearestSite` consult only regions already in the
cache and schedule any missing region for the next frame; (b) generate one
region per frame behind the existing fade, so the door transition absorbs the
cost; (c) pre-build the neighbourhood while the player walks the overworld
toward the site. Whichever you choose, keep determinism — eviction and ordering
must not change what the world contains.

**Done when:** a cold-cache entry into a town shows no single frame above 50 ms
of generated-world cost, and a benchmark similar to the one above is checked in
next to the verifier or reported in the PR with before/after numbers.

## W-02. Asset load failures are silent

**Files:** `src/core.cpp:400-735` (`loadAllAssets`), `src/core.cpp:734`
(`a.ok = true; return true;`), `src/core.cpp:384-396` (`loadTex` fallback),
`src/main.cpp:162` (`loadAllAssets();` — return value ignored).

**Defect:** every missing required texture is replaced by
`sprites/rock_0.png` with a single `TraceLog` line, `loadAllAssets()` can never
return `false`, and `main()` never looks at the result anyway.

**Why it matters:** ship a zip without `assets/`, or let a user unpack it one
directory too deep (the Windows GUI subsystem has no console to show the log),
and the game boots to a black screen of rocks with no message, no exit code and
no way for a bug report to be actionable. `Assets::ok` and the `bool` return
imply a failure path that does not exist.

**Do this:** count required-asset failures in `loadTex`, have `loadAllAssets`
return `false` when any are missing, and have `main` print every missing path
and exit non-zero. Keep the rock fallback only for textures explicitly marked
`required = false`.

**Done when:** moving `assets/fonts/` aside makes the game exit with a clear
list of missing files, and `APFA_ASSETS_DIR` pointing at a valid tree still
boots.

---

# P1 — silent data loss

## W-03. Saves truncate past 256 chests

**Files:** `src/core.cpp:1112` (`SAVE_MAX_IDS = 256`), `src/core.cpp:1276-1288`
(the two truncating loops), `src/field.cpp:2696` (chest id generation).

**Defect:** `openedChests` and `defeatedMonsters` are fixed 256-entry arrays,
filled with `if (oc >= SAVE_MAX_IDS) break;` and no warning anywhere. The world
is endless by design, so 256 is reachable in a long run.

**Why it matters:** past the cap, looted chests reappear and field monsters
respawn after a reload. That is both a duplication exploit and silent progress
loss in the one mode meant to be played indefinitely.

**Do this:** persist the real counts and grow the blob (bump `SAVE_VERSION`; the
v4/v5/v5Full migration path already exists, so extend the pattern rather than
inventing one). Log when a cap is hit instead of dropping state quietly.

**Done when:** a test opens `SAVE_MAX_IDS + 50` synthetic chest ids, saves,
reloads, and finds all of them still marked opened.

## W-04. The save file lives next to the executable and is written in place

**Files:** `src/core.cpp:1228-1233` (`saveFilePath`), `src/core.cpp:1329`
(`SaveFileData` straight to the final path).

**Defect:** the path is `GetApplicationDirectory() + "aplaceforagents_save.sav"`,
and the single save slot is overwritten in place.

**Why it matters:** two distinct failures. (a) Installed to `Program Files`,
`/usr/bin`, or inside a macOS `.app`, that directory is read-only, so saving
fails for the entire install — and the only feedback is a toast. (b) There is
one slot and no atomicity: a crash or power cut mid-write destroys the save.
The blob already carries a checksum to *detect* corruption but nothing to
*recover* from it.

**Do this:** resolve a per-user data directory (`XDG_DATA_HOME` or
`~/.local/share`, `%APPDATA%`, `~/Library/Application Support`), creating it on
first save; keep `APFA_SAVE` as the override for tests. Write to
`<name>.sav.tmp`, flush, then `rename()` over the real file. Leave a `.bak` if
cheap.

**Done when:** saving works from a read-only application directory, and killing
the process during a save leaves the previous save loadable.

---

# P2 — structural risk

## W-05. Two world models; the tested one is not the shipped one

**Files:** `src/map.cpp` (1,286 lines) and `src/map.hpp`; used by the game only
through `src/core.cpp:1308-1326`.

**Defect:** `map.cpp` provides `MapStore`/`MapDef`/`mapGenerate`, but `MapStore`
appears nowhere in the game outside its own files — the game actually runs on
`overworld_gen.cpp` + `town_gen.cpp`. Worse, the map session is half-wired:
`saveGame` populates only `currentMap` and `tileX/tileY` and never fills
`ms.maps`, and `loadGame` reads back only `currentMap.kind`/`wcellX`/`wcellY`.
So per-map chest/door/portal state is written as nothing and read as nothing.

**Why it matters:** `tools/verify_world.cpp` is a genuine, well-built acceptance
suite for a generator the player never sees. It inflates the test signal and
doubles the cost of every world-gen change. This is the largest architectural
risk in the repository.

**Do this:** pick one. Either (a) delete the unused generator and keep only
`mapSessionSaveSerialize`, or (b) make `map.cpp` the real world model and retire
the duplication. Either way, delete the half-wired session state so the save
path and the game state agree on what exists.

**Done when:** no shipped code path is exercised only by tests, and the save
blob's map-session section either carries real state or does not exist.

## W-06. Table/enum drift can become a null-pointer crash

**Files:** `src/core.cpp:19` (`ITEMS[IT_COUNT]`), `:232` (`ENEMIES[EN_COUNT]`),
`:195` (`SPELLS[KLASS_COUNT][6]`), `:219-229` (`spellsFor`).

**Defect:** no `static_assert` ties any table to its enum count, and `spellsFor`
loops over a hardcoded `6` instead of the array's own extent. Add an `ItemId`
without a row and the fixed-size array value-initializes the new entry with
`name == nullptr`, which `itemDef()` then hands to the shop and menu text
renderers.

**Why it matters:** two lines turn a rare UI crash into a compile error. The
save format already uses `static_assert` + `offsetof` for exactly this reason;
apply the same discipline where it is missing.

**Do this:** add `static_assert(std::size(ITEMS) == IT_COUNT)` and the equivalent
for `ENEMIES`, and replace the literal `6` in `spellsFor` with the array extent.

**Done when:** the assertions are in, the build passes, and adding a bogus enum
value locally fails to compile (revert afterwards).

## W-07. Item magic bonuses live in code, not in the table

**Files:** `src/core.cpp:101-113` (`heroMag`), `src/core.cpp:19-79` (`ITEMS`).

**Defect:** `+4` for Silk Robe, `+10` for Archmage Robe, `+3/+7/+15` for the
staves, `+2/+9` for the maces are `if/else` chains that restate what the item
rows and their description strings already say.

**Why it matters:** one number now has three sources of truth. A new wizard
weapon silently grants no magic bonus unless the author remembers this function.
That is a gameplay bug waiting for the next content pass.

**Do this:** add a `magBonus` field to `ItemDef`, move the values into the table
rows, and reduce `heroMag` to a lookup.

**Done when:** every magic item's bonus is declared exactly once and the three
sources agree; `heroMag` contains no item-id branches.

## W-08. `IT_REMEDY` describes a revive it cannot perform

**Files:** `src/core.cpp:26` (description), `src/core.cpp:1098` (behaviour).

**Defect:** the shop text says "Cures poison and revives 30 HP", but the handler
returns `false` whenever `h.ko`, so it can never revive.

**Why it matters:** a player-visible falsehood in the shop, one line long — the
cheapest possible trust bug. Either the text or the behaviour is wrong; decide
which and make them agree.

**Done when:** the description matches what `applyConsumable` does, verified in
the shop and in battle.

## W-09. Region cache hands out references that eviction can invalidate

**Files:** `src/overworld_gen.cpp:1768-1796`.

**Defect:** `getRegion()` returns `Region&` from a 16-entry LRU that evicts on
insert. Every current call site uses the reference immediately and never holds
two, so **this is latent, not an active bug** — but it is one careless
`const Region& a = getRegion(...); const Region& b = getRegion(...);` away from a
use-after-free.

**Why it matters:** the cache is correct today and the API invites the mistake.

**Do this:** return `std::shared_ptr<const Region>` (or a handle carrying a
generation counter) so eviction cannot dangle. Do not "fix" it with a comment.

**Done when:** no API in `overworld_gen.hpp` hands out a reference into the
cache, and the verifiers still pass.

*(Do not re-litigate the cache size or the eviction policy — memory is already
bounded at roughly 6 MB and determinism is preserved. The only issue is the
reference type.)*

## W-10. `int` narrowing in damage math will overflow in late zones

**Files:** `src/battle.cpp:182` (`physicalDamage`), `:192` (`magicDamage`),
`:148-152` (enemy stat scaling).

**Defect:** enemy stats are `int` and are scaled by an unbounded zone multiplier
(`1.0f + 0.14f * (zoneLevel - 1)`, plus guardian scaling on top), then fed
through `float` math and `roundf` back into `int`.

**Why it matters:** not exploitable today, but the frontier is designed to keep
going. The first symptom would be a negative or wrapping damage number far from
home — hard to reproduce, hard to attribute, and it will look like a content bug.

**Do this:** use `double` intermediates, clamp the final result with
`std::clamp`, and clamp `zoneLevel` to a documented maximum.

**Done when:** a test drives `zoneLevel` to its maximum (and one beyond it) and
damage stays in a sane positive range.

---

# P3 — tests that keep the fixes fixed

## W-11. No test covers save/load or its four legacy migrations

**Files:** `src/core.cpp:1161-1445` — `SaveBlobV4`, `SaveBlobV5`,
`SaveBlobV5Full`, `SaveBlob`, four `memcpy`/`offsetof` migrations, and the
flag-bit archaeology (`bit 12`, `bit 18`, `tideMask` reconstruction).

**Defect:** zero tests reference `saveGame` or `loadGame`. This is the most
bug-prone code in the project and the least covered.

**Why it matters:** raw struct layout, unchecked sizes and bit-packed backward
compatibility are exactly the things that break silently and destroy a player's
run. The repository already ships the hook that makes this testable —
`APFA_SAVE` (`src/core.cpp:1230`).

**Do this:** add one headless test binary (in the existing verifier style, added
to `ctest`) that, for each blob version, writes a synthetic save to an
`APFA_SAVE` temp path and asserts the loaded `Game` state: party stats, gil,
inventory, quest states, opened-chest ids, town/overworld mode. Include a
tampered-checksum case and a truncated-file case, both of which must be
rejected without crashing.

**Done when:** `ctest` fails if any migration path regresses, and the test needs
no GPU.

## W-12. No test for battle math, ATB order, or economy

**Files:** `src/battle.cpp` (1,179 lines), `src/dialog.cpp:340-395`
(shop/inn).

**Defect:** nothing tests damage formulas, turn ordering, flee rules, reward
granting, or that buying/selling cannot create or destroy gil.

**Why it matters:** these are the systems that decide whether the game is fair,
and they are pure functions of state — the cheapest thing in the repo to test.

**Do this:** expose the pure parts (damage, `levelUpCheck`, `heroAtk/Def/Mag`,
`xpToNext`) behind the same headless pattern, and assert invariants: damage is
always ≥ 1, a victory grants XP exactly once, `gil` never goes negative, selling
and buying back never nets gil, `equipHeroItem` conserves inventory count.

**Done when:** those invariants run in `ctest` without raylib.

## W-13. The verifier tests a generator the game does not ship

**Files:** `tools/verify_world.cpp`, `tools/verify_lufia_world.cpp`,
`tools/verify_world.py`.

**Defect:** `verify_world` targets `src/map.cpp`, which the game does not use
(see W-05). Its own output still prints
`INFO map-session payload is not yet wired into the game's legacy SaveBlob`
(`tools/verify_world.cpp:322`) — stale, because `core.cpp` does call the
serializer, just with almost nothing in it.

**Why it matters:** a green test suite that proves nothing about the shipped
game is worse than no suite, because it manufactures confidence.

**Do this:** after W-05 decides the outcome, point this verifier at whatever the
game actually runs, and delete the stale INFO line.

**Done when:** every verifier in `ctest` exercises a code path a player can
reach.

## W-14. No smoke test that the binary boots

**Files:** `.github/workflows/build.yml`, `src/main.cpp`.

**Defect:** nothing ever runs the built game. A missing asset, a missing
`assets/` copy step, or a shader regression is discovered by a player.

**Why it matters:** the POST_BUILD asset copy and the shader load are the two
places where "it built" and "it runs" diverge most often.

**Do this:** add a `--selftest N` flag to the game that boots with assets,
renders N frames into the offscreen target, writes one PNG, and exits non-zero
if any required asset failed to load. Run it in CI under `xvfb-run`. This also
gives the project the frame-capture path its documentation already assumes
exists (see W-19).

**Done when:** CI fails when `assets/` is deliberately corrupted.

---

# P4 — CI and build

## W-15. CI cannot see warnings, UB, or memory errors

**Files:** `.github/workflows/build.yml`, `CMakeLists.txt`.

**Defect:** `-Wall -Wextra` with no `-Werror`, and no sanitizer job. The current
tree already emits a warning nobody sees, from `src/town_gen.cpp:414`
(`northLots = {...}`):

```
/usr/include/c++/12/bits/stl_algobase.h:431:30: warning: argument 1 null where non-null expected [-Wnonnull]
```

(a GCC 12 `vector::assign` false positive — but exactly the kind of noise that
teaches people to ignore warnings).

**Why it matters:** this codebase does raw struct `memcpy`, fixed-size arrays,
`offsetof` arithmetic and hand-rolled binary formats. AddressSanitizer +
UndefinedBehaviorSanitizer would catch more real defects per minute than any
other investment available here.

**Do this:** add a Debug job with
`-DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"` that
runs `ctest`, and make the release build treat warnings as errors once the
current set is clean (`-Werror` on GCC/Clang; `/WX` on MSVC, after `/W3` is
clean).

**Done when:** a sanitizer run of the full test suite is green and both
compilers build without warnings.

## W-16. CI wiring gaps

**Files:** `.github/workflows/build.yml`.

**Defect:**
- `tools/link_check.py` and `tools/verify_world.py` never run in CI; only the
  CMake tests do.
- No macOS job, so macOS is untested and unshipped.
- Both jobs use the same cache key `raylib-5.5-tarball` with no `runner.os`, so
  the Windows job can restore a cache written by Linux (immutable caches mean
  the first writer wins).
- No `concurrency: cancel-in-progress`, so pushing twice burns two full builds.
- `ctest` has no per-test timeout; a hanging verifier holds a runner for hours.

**Why it matters:** these are cheap, permanent wins on signal-per-CI-minute.

**Done when:** a push runs verifiers + link check + sanitizers, caches are
per-OS, superseded runs are cancelled, and tests time out.

---

# P5 — licensing, docs, developer experience

## W-17. No `LICENSE` file

**Files:** repository root.

**Defect:** there is no licence for the code, while release zips are published
with `CREDITS.md`. The bundled assets are CC0 and CC BY, and CC BY requires the
licence notice to travel with the attribution.

**Why it matters:** for a project whose entire premise is "every pixel is
licensed and credited", the credits are the legal artifact. A missing root
licence makes the code's status ambiguous for anyone who clones, forks or
packages it.

**Do this:** add a `LICENSE` for the source, and state plainly in `README.md`
that the *code* licence does not cover the assets, which carry their own
(linked from `CREDITS.md`).

**Done when:** a reader can tell, from the root, what they may do with the code
and what they may do with the assets.

## W-18. `CREDITS.md` cites scripts that do not exist

**Files:** `CREDITS.md` (lines referencing `tools/`), `README.md:51`.

**Defect:** `CREDITS.md` references four provenance scripts that are not in the
repository: `tools/village_art.py`, `tools/import_openrtp.py`,
`tools/render_score.py`, `tools/landscape_art.sea_frame`. Separately,
`CREDITS.md:23` states "The wolf, bat, wisp and serpent are repository-drawn
instead", which contradicts `README.md:51` ("Every pixel is licensed real
pixels, sourced and credited. Never drawn").

**Why it matters:** the provenance chain is the thing an auditor will follow,
and right now four of its links dead-end and one row admits an exception to the
project's own licensing rule. Both are fixable honestly — restore the scripts,
or reword to describe how those assets were actually produced and under what
terms; and either re-source the four sprites from a licensed pack or state their
status plainly and update the rule so the rule is true.

**Done when:** every path in `CREDITS.md` resolves, and the stated art rule
matches the stated credits with no exceptions left implicit.

## W-19. Broken and stale documentation references

**Files:** `docs/RIDGE_RACER_FRAME.md:5` (`NEXT_AGENT_PROMPT.md` — the only
broken Markdown link in the tree); `docs/LUFIA2_OPERATION.md:49`
(`tools/headless/` — does not exist); `README.md:81` ("headless harness" — same
missing tool).

**Defect:** the documentation makes a captured frame the definition of done and
points at a harness that is not shipped.

**Why it matters:** when the only accepted proof is a tool that does not exist,
the pressure to fabricate that proof is enormous — and this repository's history
is full of exactly that failure. Resolve it structurally.

**Do this:** W-14 gives you the capture path. Wire the docs to the real command,
or delete the requirement. Remove `NEXT_AGENT_PROMPT.md` from the link. Add a
link check to CI (a twenty-line script that walks `*.md` for relative links) so
this cannot rot again.

**Done when:** every relative link and every referenced tool path in `*.md`
resolves, enforced by CI.

## W-20. No controls reference; the help overlay was never built

**Files:** `README.md`, `docs/`, `src/game.hpp:584` (`showHelp`).

**Defect:** no document mentions a single key, despite 47 keyboard-handling call
sites. Undocumented today: `F5` quicksave (`src/town.cpp:811`,
`src/overworld.cpp:130`), `ESC`/`TAB`/`X` pause, `Z`/`Enter`/`Space` interact,
`F11`/`Alt+Enter` fullscreen, `F` ferry whistle. `Game::showHelp` is declared
and defaulted to `true` with **zero uses** anywhere.

**Why it matters:** a new player cannot learn the game from the repository, and
the dead field is the fossil of the intended in-game help.

**Do this:** add `docs/CONTROLS.md`, then either implement the help page that
`showHelp` was meant to gate or delete the field. Keep the in-game copy and the
document in sync — generate one from the other if it is cheap.

**Done when:** every key the game reads is documented, and `showHelp` is either
load-bearing or gone.

## W-21. Dead `Game` fields

**Files:** `src/game.hpp:426-429` (`winRestoreW/H/X/Y`), `:585` (`debugMode`),
plus `showHelp` from W-20.

**Defect:** six fields with zero reads or writes in any `.cpp`.

**Why it matters:** dead state reads as unfinished work and misleads the next
agent about what the code supports. It is also free to remove.

**Done when:** the fields are deleted and the build is clean.

## W-22. Three useful debugging env vars are undocumented

**Files:** `src/core.cpp:1230` (`APFA_SAVE`), `src/core.cpp:377`
(`APFA_ASSETS_DIR`), `src/overworld_gen.cpp:1933`, `:2012`, `:2025`
(`APFA_TIME`).

**Defect:** none of the three appear in any document.

**Why it matters:** `APFA_TIME` prints per-phase continent timings — it is how
W-01 was found — and `APFA_SAVE` is the hook that makes W-11 possible. Nobody
will discover either. Ten lines in the README's build section.

**Done when:** all three are documented with an example invocation.

## W-23. Repository weight

**Files:** `docs/gap_overworld.png` and `docs/overworld_comparison.png`.

**Defect:** the two files are byte-identical (`md5 40cc7926…`, 1,039,703 bytes
each). Total tracked payload is ~32 MB, dominated by ~24 MB of `.ogg` audio that
also duplicates the synthesized `drift_*.wav` score.

**Why it matters:** it slows every clone and every CI checkout for no
information.

**Done when:** the duplicate is deleted (one canonical name, referenced from the
docs) and audio duplication is either justified in `CREDITS.md` or removed.

---

## Already investigated — do not re-open

These were checked during the review that produced this list. They are **not**
bugs; do not spend a pass "fixing" them:

- **`MapStore::get` returning `const MapDef&`** — the store is a `std::map`, so
  node references survive insertion. Stable.
- **Region cache memory growth** — there is a 16-entry LRU
  (`src/overworld_gen.cpp:1788`); the ceiling is roughly 6 MB. Bounded.
- **Determinism of world generation** — `verify_lufia_world` passes on six
  seeds: order-independent queries, reachable story sites, roads, boat-only
  isles, outward growth. Do not "improve" the noise without re-running it.
- **Town regeneration after load** — `townGenerateFromCoords` delegates to
  `townGenerate` with the same site, and `OwSiteInfo::climate` defaults to
  `OWC_TEMPERATE`, matching the start town's fallback. A save/load does not
  change the town.
- **Shop and inventory arithmetic** — buy/sell/key-item guards and
  `applyConsumable`'s "no effect" returns are correct. Test them (W-12); do not
  rewrite them.
- **Shader uniforms** — `sourceSize`, `outputSize`, `crtStrength` all exist in
  `assets/shaders/crt-geom-deluxe-ntsc-adaptive.fs`. No mismatch.
- **Missing asset paths** — every path literal in `src/*.cpp` resolves under
  `assets/` except the `assets/` probe prefix itself.
