# A Place for Agents

A C++17 / Raylib 16-bit JRPG set across a procedurally generated archipelago of continents, towns, castles, and multi-floor dungeons — with coastal highways and Ridge Racer GT machines connecting the world.

## Building

Requires CMake 3.16+, a C++17 compiler, and Raylib 5.5 (fetched automatically via `FetchContent` if not installed on the system).

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/aplaceforagents
```

## Playing in the browser

A WebAssembly build of the same sources runs on GitHub Pages:

<https://aquaslopper.github.io/a_place_for_agents/play/>

The `Web build & Pages` workflow (`.github/workflows/web.yml`) builds it with
Emscripten and publishes it to `/play/` on every push to `main`. To build it
locally you need the [emsdk](https://emscripten.org/docs/getting_started/downloads.html)
on your `PATH`:

```bash
emcmake cmake -B build-web -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build-web -j
python3 tools/serve_web.py build-web/bin   # http://localhost:8080/
```

The browser build ships the art, the `drift_*.wav` score and the SFX — about
20 MB, mostly audio. Pass `-DAPFA_WEB_AUDIO=ogg` for the in-tree `.ogg` music
fallbacks or `-DAPFA_WEB_AUDIO=none` for a ~4 MB silent build. Saves are stored
in the browser's IndexedDB, so they survive a reload.

Two constraints shape that build and are worth knowing before editing it:

- **Single-threaded.** GitHub Pages cannot send the COOP/COEP headers that
  `SharedArrayBuffer` (and therefore pthreads) requires, so the continent
  prefetch worker is replaced by `apfa::owPumpPrefetch()` on the main thread,
  budgeted per frame.
- **Two CRT shaders.** `assets/shaders/…fs` is GLSL 330 for the desktop build;
  WebGL 1 needs GLSL ES 1.00, which lives in `web/shaders/…fs`. Keep them in
  step with `python3 tools/sync_web_shaders.py --write` (CI checks it).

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


## Added lore: Alderich & Erathor

On top of the game's own lore sits a browsable codex of two further
kingdoms — **Alderich** and its rival across the western sea, **Erathor** —
vendored in [`lore/`](lore/README.md) and readable in-game under
**Menu → Quest → CODEX**. The lore also reaches the generated world:
**Alderhelm** and **Aurenhold** are visitable far-shore capitals on the
starting continent (with far-shore envoys in Elmswick pointing the way),
canonical place/ruin names for some generated sites, three lore consumables
and six lore creatures, noticeboard errands, faction-flavoured townsfolk,
and two upstream paintings (title screen + lore battles). Fixed story sites
and the five original quests are unchanged; see [`lore/README.md`](lore/README.md)
for details, sources and regeneration.

## Credits

See [CREDITS.md](CREDITS.md).
