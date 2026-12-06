# AGENTS.md — read this first, especially on handoff

You may be a fresh agent resuming mid-task from a summary alone. That is
expected. Do **not** restart discovery, re-litigate the stack, or question
the existing architecture. Anchor on the repo state instead:

1. Read this file, `README.md`, `CMakeLists.txt`, and
   `.github/workflows/build.yml` (the canonical build).
2. Run `git status` and `git diff` — trust what is actually in the tree
   over your summary of the previous agent's intent.
3. Continue the task with the smallest correct change. Existing comments
   in `src/*.hpp` describe deliberate constraints (e.g. which generators
   are raylib-free); trust them.

## What this is

"A Place for Agents": a C++17 / Raylib 5.5 SNES-style JRPG. All game code
is in `src/` (~24k lines). `src/game.hpp` is the shared state/types header
and the only place that includes `raylib.h`; most other files include it
indirectly. Entry point: `src/main.cpp`.

## Dependencies: already handled — do not fetch anything yourself

- **Raylib is fetched by CMake, pinned by URL + SHA256** in
  `CMakeLists.txt` (`FetchContent`, tag 5.5, from `github.com/raysan5/raylib`).
  That is the *only* way raylib enters this build. Do not download raylib,
  GLFW, X11, or any other library from any other website, release mirror,
  or "X11 build" tarball, and do not vendor binaries into the repo.
- **Never run `apt-get`/`apt` to fix a build in a sandboxed agent
  environment.** Such sandboxes typically allow outbound traffic only to
  GitHub/PyPI/npm, so Debian mirrors are unreachable and `apt` will just
  fail repeatedly. Missing `cmake`/`pkg-config`/X11 headers there is an
  environment limitation, not a code bug — do not chase it.
- On a normal Linux machine/CI, the system deps raylib needs are exactly
  the ones in `.github/workflows/build.yml`:

  ```bash
  sudo apt-get update
  sudo apt-get install -y build-essential cmake \
    libgl1-mesa-dev libx11-dev libxrandr-dev libxinerama-dev \
    libxcursor-dev libxi-dev libasound2-dev libudev-dev
  cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
  cmake --build build -j
  ./build/bin/APlaceForAgents
  ```

  Windows needs no system deps (the same CMake command works).

## Verifying a change inside a restricted sandbox

A full link needs the X11/GL headers above, which the sandbox does not
have and cannot install. Do not burn the session trying. Instead,
syntax-check every translation unit against the pinned raylib headers
(the same GitHub tarball CMake uses — GitHub *is* reachable):

```bash
curl -L -o /tmp/raylib-5.5.tar.gz \
  https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz
# must match URL_HASH in CMakeLists.txt:
# aea98ecf5bc5c5e0b789a76de0083a21a70457050ea4cc2aec7566935f5e258e
echo "aea98ecf5bc5c5e0b789a76de0083a21a70457050ea4cc2aec7566935f5e258e  /tmp/raylib-5.5.tar.gz" | sha256sum -c
tar -xzf /tmp/raylib-5.5.tar.gz -C /tmp
for f in src/*.cpp; do
  g++ -std=c++17 -fsyntax-only -Isrc -I/tmp/raylib-5.5/src "$f" || break
done
```

If that passes, say so plainly and note that the full link is left to CI
(`.github/workflows/build.yml` builds Linux + Windows on every push/PR).
A green CI run is the canonical verification — a sandbox that cannot
link is not evidence the code is broken.

## Working rules

- Minimal, focused diffs. Do not refactor, reformat, or "improve" code
  outside the task, and do not delete assets or generated content.
- If a build error mentions X11/GLFW headers, the fix is the apt line
  above on a real machine — never a downloaded X11 bundle. `CMakeLists.txt`
  now fails early with exactly that message; believe it and stop there.
- Old comments mention a "headless verifier" that used to be in
  `CMakeLists.txt`; it was deliberately removed. Do not try to resurrect
  or rebuild it unless the task explicitly asks.
- `reference/` is design reference imagery only — never ship it, never
  build against it. Runtime assets live in `assets/` and are copied next
  to the binary by CMake.

## Working from a screenshot (read before diagnosing any visual bug)

This project is a pixel-art game and a real sandbox usually cannot render
it. Most visual bugs therefore reach you **only** as an image from the user,
and the failure mode below has already happened more than once:

> The user sends a 1:1 before/after screenshot. The agent splits it into two
> separate crops, inspects each alone, then answers from a **theory it built
> earlier** instead of from the picture. It reports projection matrices and
> "inside-out" geometry, none of which is what the user asked about, and
> ships a fix for a cause nobody observed.

Rules, in order:

1. **Describe before you diagnose.** In plain words, say what the image
   shows: what is bent, torn, repeated, missing, offset, or wrong-sized.
   Only after that may you name a cause. If you cannot describe it
   concretely, say "I can see there is a problem but I cannot yet say what
   it is" — do not substitute analysis for description.
2. **Never decompose a comparison.** A side-by-side is a *single* piece of
   evidence. Keep both panels visible together; crop to inspect detail
   only *after* you have named the difference.
3. **No fix without an observed cause.** If you cannot point at the pixels
   that prove the cause, you are guessing. Say so and ask.
4. **State your uncertainty.** "This is a guess" must be said out loud. A
   confident wrong answer costs the user a build cycle and their trust.
5. **One hypothesis at a time**, with the observation that would disprove
   it. Long confident analyses are not work.

### About the 3D town (`src/town3d.cpp`)

The 2D buildings are **single fake-3/4 elevation sprites**: roof and wall
are drawn together, in one projection, as one picture. They are **not** a
texture atlas and cannot be cut into "roof on top, walls on the sides".
Doing so produces a cardboard box with a picture glued on, which is exactly
the bug the user reported ("a tower falls back as if all building textures
were simply put on a cube", with large gaps at every wall corner).

If 3D buildings are revisited, the options are:

- keep buildings as **camera-facing billboards** in front of extruded
  ground (what the art actually supports), or
- author **separate top-face and side-face art**, the way the ground
  stonework already does with `TT_WALL_TOP` / `TT_WALL_FACE` tiles.

Do not "fix" this with UV tweaks. The source art has no top-down roof.
