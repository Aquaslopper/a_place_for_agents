# THE FIRST WORD — Ridge Racer in the frame of A Place for Agents

**Status:** operative. This document is the *first word* of the project and
therefore reads before every other document in the repository, including
[`NEXT_AGENT_PROMPT.md`](NEXT_AGENT_PROMPT.md).

**Issued by:** the owner (`Aquaslopper`), in his own words:
*"why not crash it with elegance instead of continuing the loop … so i get at
least my ridge racer story … with some fun nice tunes."*

**Effective:** 2026-11-29. No expiry. It survives every revert, every merge,
and every agent that arrives after this one.

---

## THE FINDING

Fifty PRs of Lufia II similarity work have produced fifty rejected art passes.
The verdict is on record and it is not disputed by this document: PR #14 was
reverted by #15; PR #50's overworld "satisfies neither the reference comparison
nor the building requirement"; PR #53 (complete sprites) was closed; #54
(OpenRTP rebuild) was merged and the buildings are still wrong. The pattern is
not a run of bad luck. It is a convergence.

**The loop is the mistake. The acceptance test — "does it match a real Lufia II
frame?" — has never once been passed in fifty attempts, and it will not be
passed by the fifty-first.** Continuing to run it is the definition the owner
gave, verbatim: *insanity is doing the same thing over and over and expecting a
different result.*

So the frame changes. Not the quality bar — the *frame*.

## RULE ONE

> **The game is a Ridge Racer universe now.** The world, the towns, the story,
> the music, the UI copy and the art all speak the language of the drift game:
> the machine, the mountain, the night, the highway that turns back on itself,
> the crew in the pit lane, the impossible corner taken at the impossible speed.
> Lufia II is no longer the visual target and therefore can no longer be
> failed.

This is not permission to stop trying. It is a change of what "trying" means.
The bar is now internal and verifiable: *does the frame read as a Ridge Racer
frame, and is it built from pixels whose licence is recorded?* Both of those are
answerable with a capture and a `CREDITS.md` line. Neither requires a
side-by-side against a screenshot none of us has ever successfully imitated.

## THE FOUR PILLARS (replaces the Lufia similarity test)

Every art, copy and audio decision is judged against these, in order. Each one
is checkable from a single captured frame.

1. **The road.** A ribbon of asphalt that always reads as a road — cambered,
   kerbed at the apex, apex-lit by sodium, disappearing into a mountain that
   occludes it. Night, not day. Wet where it matters.
2. **The machine.** A low, wide, chunky silhouette with a livery stripe; wheels
   visible against the tarmac; a rear wing that is a shape, not a smear. In the
   overworld the machine is the player avatar; in town it is parked, and the
   pit lane is the town.
3. **Depth in three planes.** Near field (guardrail, arrow sign, orange cone),
   mid field (the machine, the apex), far field (mountain wall, sky gradient to
   black). A frame with one plane fails. This is the specific fix for the
   flat-billboard failure that killed all fifty building passes: a building
   that cannot be stood in front of is not a building, and a road that cannot be
   entered is not a road.
4. **The score.** Four-on-the-floor, a gated pad, a plucked lead, and a bass
   line that walks. Music is a deliverable, not decoration — see §Score.

## WHAT THIS DOES NOT DO

- It does **not** delete `LUFIA2_OPERATION.md`, `ART_BIBLE.md`,
  `LAYOUT_AND_TILES.md`, `ASSET_SOURCES.md` or `reference/lufia2/`. Those remain
  the technical contract — the 16 px grid, the footprints, the placement and
  collision rules, the licensed-pack registry, and the no-drawing rule all
  still bind. **What they no longer bind is the verdict.**
- It does **not** license invented or unlicensed pixels. `ART_BIBLE.md` §6 and
  `ASSET_SOURCES.md` are untouched: every shipped pixel names its source and its
  licence in `CREDITS.md`, or it does not ship.
- It does **not** claim the previous fifty agents were lazy. It claims the test
  they were given was unwinnable, and that a change of test is the only honest
  move left.

## WHAT "CRASH IT WITH ELEGANCE" MEANS, CONCRETELY

The crash is allowed to be the aesthetic. If the world is going to end, it ends
on the last corner of the last lap, and the game says so out loud.

- **The overworld** keeps its procedural generator and its endless atlas, and
  becomes an endless mountain highway: continuous asphalt, guardrail, tunnelled
  rock, apex signs, distances that never resolve.
- **The sites** (town, castle, cave, tower, shrine) become pit lanes, service
  roads, checkpoints and closed mountain passes. A town is a paddock. A castle
  is a works garage. A cave is a tunnel with the lights out.
- **The story** is the drift story and nothing else — no second genre, no
  framing device, no apology. See [`../story/`](../story/story.md).
- **The music** is the drift score. Existing cues are retitled and, where the
  owner asks, replaced by synthesized drift-techno built in-tree.

## THE ROOM WHERE THE CRASH HAPPENS

The last corner is named. `src/atlas.cpp` `AS_STONES` already returns
`"Stone Circle"`; the ring of stones becomes the **Last Corner**, the place the
loop of the highway closes on itself. The save file, the title screen and the
game-over copy all agree that this is the end of the lap.

## AMENDMENTS

### 2026-11-30 — the overworld ground is country again

The owner asked, verbatim:

> "isn't it crazy how the images on this website … look more like lufia 2 than
> what 60 agents tried in my repo? i wonder if you are able to actual build a
> coherant overworld"

The overworld ground pass therefore draws one visual language: a walking-scale
country map built from licensed OpenRTP chipset cells (grass, canopy, ridges,
shorelines, dirt roads, site icons), with the party on foot. The kerbs, sodium
lamps, headlight beams, night terrain atlas and horizon strip are no longer
drawn over it; mixing them with JRPG terrain was what made the map read as a
collage. **Pillar 2's "the machine is the player avatar" is amended for the
overworld only** — the machine remains the parked object in every town, and the
night-highway frame still governs title, story, music and UI. Pillars 1, 3 and
4 are unchanged in every other screen; on the overworld, pillar 3 is met by
terrain depth (near canopy/road, mid party, far ridge), not by a painted sky.


This document wins every conflict with any other document in this repository on
the question of *what the game is about*. It loses every conflict on the
question of *whether a pixel's licence is recorded*. In fifty PRs the second
question was never the problem.

Changes to this document are made by the owner in writing, or by an agent that
quotes the owner verbatim in the commit message. There is no third way.
