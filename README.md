# A Place for Agents

A C++17 / Raylib 16-bit JRPG set across a procedurally generated archipelago of continents, towns, castles, and multi-floor dungeons — with coastal highways and Ridge Racer GT machines connecting the world.

## Building

Requires CMake 3.16+, a C++17 compiler, and Raylib 5.5 (fetched automatically via `FetchContent` if not installed on the system).

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/aplaceforagents
```

## Controls

| Action | Keys / Mouse |
| --- | --- |
| Move / Drive / Sail | `WASD`, Arrow keys, or Left-click |
| Talk / Interact / Enter / Board or Land Boat | `E`, `Space`, `Enter`, or Right-click |
| Run | `Shift` |
| Party / Bag / Equipment / Quests Menu | `I`, `Tab`, or `Esc` |
| World Map | `M` |
| Quick Save | `F5` |
| CRT Filter Toggle | `F2` |
| Music / SFX Mute | `F9` / `F10` |

## Tests

Headless verification of overworld generation, town layouts, save serialization, and symbol linkage:

```bash
python3 tools/verify_world.py
python3 tools/link_check.py
python3 tools/check_backdrops.py   # battle backdrops: clean static PNGs + single-blit draw
```

Battle backdrops are plain static 272x168 SNES images blitted once per frame.
The dungeon/sea variants are baked offline (stdlib only, deterministic) by
`python3 tools/gen_battle_backdrops.py` — never redrawn procedurally at runtime.

## Credits

See [CREDITS.md](CREDITS.md).
