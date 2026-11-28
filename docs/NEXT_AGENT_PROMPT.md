# NEXT AGENT — read this first

You are continuing **A Place for Agents**, a C++17 / raylib SNES-style JRPG.

**The one-line brief: build the world.**

---

## 0. Read in this order, then start

1. **This file** (mission, rules, done-criteria).
2. [`HANDOFF_WORLD_STRUCTURE.md`](HANDOFF_WORLD_STRUCTURE.md) 
3. [`VISUAL_AUDIT.md`](VISUAL_AUDIT.md) 
4. [`ART_BIBLE.md`](ART_BIBLE.md)

Repo root files you will need: `CMakeLists.txt`, `ART_MANIFEST.md` (asset names,
sizes, crop coordinates), `GROWTH.md` (what previous passes did and claimed).

---

## 1. The mission

Make this game have **a real world**, 1:1 Lufia II.

> **A procedurally generated 16-bit JRPG world:** a miniature overworld you walk
> at compressed scale, dotted with town, castle, cave, tower and ruin icons.
> Enter an icon and you load a **real, bounded, generated map** — a town with
> streets, houses, an inn, a shop and NPCs; a route between places; a
> multi-floor dungeon with chests, puzzles and a guardian. Leave, and you are
> back on the overworld where you left it. Every map is generated from a seed,
> and the same seed always gives the same map. The world never ends: walk far
> enough and new countries generate.

Everything else — art, story, UI, music — is already largely built and is
**not** your job this pass. The world is what is missing.



## 2. Reference: what a Lufia II world actually is

Study these before designing. They are why the target is shaped the way it is.

- **The overworld** is a *map*, not terrain: continents, mountain
  chains as walls, rivers with bridges, and a sprite-per-place vocabulary
  (town, cave, tower, castle, shrine, bridge). Travel is compressed — a few
  seconds between towns reads as a day's journey.
- **Towns** are bounded maps of a few screens, entered from a specific tile,
  with a gate you exit through. Streets connect lots; each lot is a building
  with a doorstep. Interiors are separate small maps.
- **Dungeons** are the puzzle game: switches, push blocks, movable platforms,
  chasm bridges, locked doors, and a boss at the bottom with a key item that
  opens the next region. Capsule Monsters aside, this is the identity.
- **Progression by capability**, not by wall: you get the bridge, the boat, the
  pass opened — and the map that was always there becomes crossable.


