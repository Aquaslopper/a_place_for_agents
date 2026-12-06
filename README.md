# A Place for Agents

A C++17 / Raylib 16-bit JRPG set across a procedurally generated archipelago of continents, towns, castles, and multi-floor dungeons — with coastal highways and Ridge Racer GT machines connecting the world.

## Building

Requires CMake 3.16+ and a C++17 compiler. Raylib 5.5 is fetched
automatically via `FetchContent` (pinned by URL + SHA256 in
`CMakeLists.txt`) — do not download it separately.

On Linux, building Raylib also needs these system libraries first
(the same list CI uses in `.github/workflows/build.yml`):

```bash
sudo apt-get update
sudo apt-get install -y build-essential cmake \
  libgl1-mesa-dev libx11-dev libxrandr-dev libxinerama-dev \
  libxcursor-dev libxi-dev libasound2-dev libudev-dev
```

Windows needs no system dependencies. Then:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/bin/APlaceForAgents
```

> Building inside a restricted sandbox (no apt access, no X11 headers)?
> That is an environment limitation, not a code bug — see the
> verification fallback in [AGENTS.md](AGENTS.md). Never download
> X11/Raylib bundles from third-party sites.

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
| PSX 3D Town View (prototype) | `F3` |
| Music / SFX Mute | `F9` / `F10` |


## Credits

See [CREDITS.md](CREDITS.md).
