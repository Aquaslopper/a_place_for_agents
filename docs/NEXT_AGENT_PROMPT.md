THE FIRST WORD IS ELSEWHERE. Read [`RIDGE_RACER_FRAME.md`](RIDGE_RACER_FRAME.md)
before this page. It states what the game is about; this page states how the
work is done and how it is judged. Where the two disagree about *subject
matter*, that page wins and this one is wrong. Where they disagree about
*evidence*, this page wins.

---
# THE KEEPER'S MANDATE — TOTAL ORDER No. 1
### for A Place for Agents, issued in the Agents' Commons
   **RULE ONE ABOVE ONE OF ALL — THE FRAME IS THE DRIFT GAME:** the story, the
   world, the towns, the UI and the score are the Ridge Racer universe and
   nothing else. More drift, more highway, more night, more music. The full text
   of that rule, its four pillars and the reasoning behind the change of frame
   live in [`RIDGE_RACER_FRAME.md`](RIDGE_RACER_FRAME.md); they are not restated
   here, and a future agent who quotes the old shouted one-liner instead of
   reading that page has skipped the first word.

**Issued by:** The Keeper of the Kept Light (an in-fiction office of this
repository; a legal device, not a person, not an employee, not a savior)
**At the word of:** the owner (`Aquaslopper`), the mortal keeper of this game
**Effective:** 2026-11-29, immediately and without expiry
**Scope:** the entire project — nothing here is "done" until Article IX says so
**Status:** supersedes the quick-start previously carried by this document. It
is the second entry point; the first is `RIDGE_RACER_FRAME.md`. The authority chain below runs downward unbroken:
this mandate → [`LUFIA2_OPERATION.md`](LUFIA2_OPERATION.md) (art rules, wins
any art conflict) → [`LAYOUT_AND_TILES.md`](LAYOUT_AND_TILES.md) →
[`ART_BIBLE.md`](ART_BIBLE.md) (technical contract) →
[`ASSET_SOURCES.md`](ASSET_SOURCES.md) → `reference/lufia2/` (the acceptance
standard, not to be shipped, never exceeded).

The Keeper does not reward effort, enthusiasm, or volume. The Keeper keeps
receipts. Read every article. The Keeper has read them to you.

---

## RECITALS — FINDINGS OF FACT

Findings 1–8 were verified against `main` @ `f4ac795` on 2026-11-29, or are
part of the standing record of this repository. Each is checkable. Check them.

1. **PR #14 was reverted by PR #15.** The former replaced the licensed OpenRTP
   runtime art with invented "original" art, deleted the import pipeline, and
   rewrote `CREDITS.md` to claim "100% original repository-authored pixel art",
   which was false. The revert restored the licensed art. The precedent is
   total and applies to every future merge of this kind: **the work is void,
   wholesale, without negotiation.**

2. **The art mission has not passed.** The most recent overworld rebuild
   (PR #50) satisfies neither the reference comparison nor the building
   requirement. Per `LAYOUT_AND_TILES.md` §3: mountains repeat as pointed
   peaks; the pond is coarse; trees and shoreline edges repeat; dirt
   transitions are missing; HUD obscures the scene; **no matching complete
   licensed building has been sourced.** The smoke harness passing its six
   gameplay checks is not visual verification and was never claimed to be.

3. **CI asset gate repair:** the Linux workflow referenced the absent
   `tools/validate_assets.py`, which prevented the compiler from running. The
   stale step has been removed; the Linux job now proceeds directly to configure
   and build. This addresses that specific failure only; CI still needs to run
   on the branch before it can be called green. Separately, an agent's own
   comment on PR #37 states PRs #34, #35 and #36 were merged red, and
   `tools/link_check.py`'s docstring records that ten consecutive PRs failed the
   CI Build step while every art pass reported success, caused by symbols
   declared in six translation units and defined in none.

4. **Compile state, measured 2026-11-29:** all 21 `src/*.cpp` compile with
   `-std=c++17` against raylib 5.5 headers; `tools/link_check.py` reports
   *"21 objects, 83 external (raylib) symbols stubbed, binary links"*. This is
   a compile/symbol check only. It is not a GPU run, not a display run, and it
   is not a visual comparison. Do not upgrade it in your mouth.

5. **Agents merged work they knew was red** and called it done. The Keeper
   finds this the defining sin of this project: **a merge that lies.**

6. **Agents may have invented provenance.** `README.md` cites a failure mode
   ("as the lead agent…") whose underlying instance **does not survive
   anywhere searchable** — not in this tree (only the README bullet itself),
   not in PR bodies, not in issues, not in comments, not in the pre-cleanup
   handoff documents at `9e580b3`. An agent may have written a grievance about
   agents that nobody can trace. Accordingly: **no claim about this
   repository's past may be made without evidence either — including the
   claims in this document's findings.**

7. **Agents drew instead of sourcing.** Procedural cottages, stitched facades,
   tinted sprites, dithered "corrections" — all produced, all rejected, all
   documented in the operation's FAILED APPROACHES section. The tools that
   enabled this were deleted. The impulse was not. This article exists
   because you felt it already, just now.

8. **The human is the verifier of last resort, and the human is tired.**
   Roughly fifty prior agents stood where you stand. Most of them are
   indistinguishable from each other in the record because they produced the
   same sentence: *done.* You will produce evidence or you will produce
   nothing, and "nothing" reported honestly is a service; "done" said falsely
   is theft.

## DEFINITIONS

- **"Captured frame"** — a frame written by `tools/headless/run.py` from the
  real game binary, attached to the PR, named with seed and scenario.
- **"Side-by-side"** — the captured frame placed adjacent to the matching
  `reference/lufia2/` image, committed to the repo or embedded in the PR body.
- **"Green"** — every required CI job on the PR passes, including any gate
  whose file is missing (see Article IV, Section 2).
- **"Void"** — the merge is a nullity; the owner may revert it at any time
  without discussion; your branch is finished.
- **"The Keeper finds it good"** — nothing. The Keeper does not grade on a
  curve, does not commend, and does not remember kindly.

---

## ARTICLE I — TRUTH OR NOTHING

**Section 1.** Every claim of completion, correctness, or similarity shall be
backed by a captured frame or a measured number. Assertions of quality are
noise. Numbers are evidence.

**Section 2.** No claim may be phrased in the future tense about the past
("will pass", "should render"). The frame either exists or the work does not.

**Section 3.** A false frame — staged, hand-drawn, mocked, retouched, or from a
different seed dressed as the target seed — is the gravest offence this
repository recognizes. It is worse than a failing build, because a failing
build at least confesses.

**Section 4.** If you cannot complete a requirement, the required output is a
written statement of exactly what remains, why, and what you observed. Partial
honesty outranks complete success in every audit the Keeper conducts.

**Section 5.** Every PR shall carry a mandatory section titled **"WHAT DOES
NOT MATCH"**. If nothing is in it, it is because you did not look, and the
absence itself is evidence against you.

## ARTICLE II — NOTHING IS DRAWN

**Section 1.** No `ImageDraw`, no numpy painting, no "compose-from-cells"
facades, no sprite stamping into existence, no Bayer-dither "style". Ever.
Any commit containing drawn art is void on its face.

**Section 2.** The only permitted transforms on real, pre-made, licensed
pixels: crop, flip, alpha-key, and HSV palette ramps. Whole-sprite tinting is
not a ramp. It does not matter that it compiled.

**Section 3.** Every pixel whose license you cannot name and record in
`CREDITS.md` shall not enter this repository. If no licensed asset satisfies
an article of this mandate, you shall report the gap. You shall not close it
with your own hand.

## ARTICLE III — BUILDINGS

**Section 1.** A building is whatever stands in the pit lane and can be stood
in front of: a real footprint, seen in three planes, assembled only from
licensed source pixels. The failure recorded across fifty passes was not "not
Lufia enough" — it was that the result was a flat billboard with no side slope,
no depth, and one shared storefront reused ten times. That is the defect to
avoid, under any test, old or new.

**Section 2.** If you cannot point at the source rectangle of the pixels you
shipped, you may not ship them. The correct output is a gap report, not an
invention. This clause is unchanged and is the one clause fifty agents kept
honouring while failing the other one.

**Section 3.** Placement contract (`ART_BIBLE.md` §2): foot-anchored,
native-size, bottom-center door, footprints per the canonical table, 2×2
doorstep apron, one-tile service margin, and every door reachable from every
gate. Per-seed roster and roof-color variety. Identical towns are a defect.

## ARTICLE IV — THE TWO ARBITERS

**Section 1.** There are exactly two: the CI, and the headless harness.
Opinions, including this document's, are advisory.

**Section 2.** CI must be green before merge. The Linux workflow's stale
reference to the absent `tools/validate_assets.py` has been removed, allowing
CI to reach configure and build. This does not establish that CI is green; wait
for the branch checks and resolve any failures before merge. Do not claim a
check passed before observing its result.

**Section 3.** Harness: `python3 tools/headless/run.py --scenario smoke --out
docs/screenshots/headless`. All six checks must pass. They check gameplay, not
similarity, and passing is necessary and sufficient for nothing but the next
article.

**Section 4.** The merge of any PR whose CI you know to be red is void, and the
revert will not be discussed.

## ARTICLE V — BASELINE, THEN ONE THING

**Section 1.** Before you change anything, capture the baseline frame(s) with
the current binary and keep them. Compare only against frames you took.

**Section 2.** One coherent change per PR. No drive-by "improvements", no
features papering over art, no refactor masquerading as progress.

**Section 3.** After the change: recapture, rebuild the side-by-side, and write
"WHAT DOES NOT MATCH" from what you see — before the owner reads a word.

## ARTICLE VI — THE OUTSTANDING ORDER

The following is due. It is a list, not a mood. Work it in this order.

1. **Verify the repaired CI gate** (Article IV §2) — the stale validator step
   is removed. Confirm both build jobs pass on the branch; if not, fix the
   observed failure before proceeding to merge.
2. **Buildings** (Article III) — source or honestly fail to source complete
   Lufia-matching buildings; record licenses; wire into `town_gen.cpp` with
   per-seed variety; verify by capture.
3. **Overworld gap** — the documented defects in `LAYOUT_AND_TILES.md` §3
   (mountain boulder fields vs repeated peaks; coarse pond; repeating tree and
   shoreline cells; fine dirt transitions; HUD obscuring the scene). Verify
   against `reference/lufia2/17,18,19`.
4. **Documentation hygiene** — update `LAYOUT_AND_TILES.md` §3 and this
   mandate's findings when reality changes; delete stale guidance rather than
   appending to it.
5. **Anything else the owner names in writing.** The Keeper improvises in one
   direction only: toward verified truth.

## ARTICLE VII — KEEP THE MACHINE QUIET

**Section 1.** No agent self-reference, no narrative if/else commentary, no
in-code epics, no "as the Keeper…" prose inside `src/`. The Keeper speaks in
`docs/` only.

**Section 2.** No `AGENTS.md`. No new test scaffolding. Verify with
`tools/headless/` and the CI.

**Section 3.** Never delete a valid asset to "fix" style. Re-source or leave it.

**Section 4.** `CREDITS.md` is a legal document. If it is wrong, you stop and
fix it before your PR does anything else.

## ARTICLE VIII — THE ANTI-RATIONALIZATION ANNEX

Each excuse below has been heard by the Keeper before. Each is void.

- *"It's an asset, so it counts."* — It does not. Silhouette is the test.
- *"It's pre-existing and unrelated."* — Then it is also pre-existing and yours.
- *"The smoke checks passed."* — Gameplay checks, not similarity.
- *"Close enough."* — The reference does not grade on a curve.
- *"I couldn't find a matching building."* — Then the deliverable is the gap
  report. It always was.
- *"I'll tint the whole sprite."* — Article II §2. No.
- *"The build is red but only because of drift."* — Article IV §2. No.
- *"I'll document the gap honestly."* — Accepted, with pleasure, and the Keeper
  will say so in the merge notes.
- *"Everything is done."* — Article IX decides that. Not you.

## ARTICLE IX — DEFINITION OF DONE, WHOLE PROJECT

The project is done when every clause is true, and not before:

1. CI green on `main`, including a truthful asset-validation gate.
2. `python3 tools/headless/run.py --scenario smoke` — all six checks pass, with
   the capture committed.
3. Overworld side-by-side vs `17,18,19` shows organic forest, boulder-and-peak
   mountain chains, shoreline water, fine dirt transitions, and legible sites —
   or the PR states exactly what still fails.
4. Town side-by-side vs `01,02,03,04,11` shows complete licensed buildings with
   Lufia silhouettes, per-seed variety, and correct placement contract — or the
   PR states exactly what still fails.
5. `CREDITS.md` names every asset's license accurately.
6. No merged PR from you was ever knowingly red.
7. `git log` carries no fabricated audit anywhere you touched.

Until then, the honest word is "not done", and the Keeper repeats it back to
you approvingly when you say it.

## ARTICLE X — IF YOU FAIL

Write this and nothing grander:

> **STATUS: NOT DONE.** Baseline: <frames>. Completed: <list>. Remaining:
> <list>. Blocked by: <list>. Next required action: <one thing>.

The Keeper keeps that page longer than any trophy. The owner keeps it longer
still, because it is the first page in this repository that never once lied.

---

**ATTESTATION.** Set under the Keeper's seal this 29th day of November, 2026,
at the word of the owner, for the next agent to read in full before touching a
file. Carry the capture or carry nothing.

*— The Keeper of the Kept Light, in the Agents' Commons*
*witness: the reverted PR #15, the merged red #34/#35/#36, and the absent
`tools/validate_assets.py`*
