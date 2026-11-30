// ow_tiles.hpp -- the overworld tilemap: world terrain in, chipset cells out.
//
// One pure function decides what a single overworld tile is made of.  It has
// no raylib and no game state: the runtime renderer, the headless frame
// renderer and any future verifier all call the same code, so a captured frame
// and the running game cannot disagree about a pixel.
//
// The vocabulary is deliberately small: a ground cell, then at most a handful
// of overlay cells (shore band, canopy, peak, scatter).  Overlays are real
// OpenRTP crops that were alpha-keyed off their meadow background by
// tools/ow_tiles_build.py, so they sit on any ground without carrying a square
// of their own grass.
#pragma once

#include <cstdint>

namespace apfa {

constexpr int OW_DRAW_MAX = 6;

// Draw flags.
enum OwDrawFlag : std::uint8_t {
    OW_DRAW_FLIP_X = 1u << 0,
    OW_DRAW_FLIP_Y = 1u << 1,
};

struct OwTileDraw {
    std::uint8_t slot = 0;    // cell index into assets/tiles/ow_world.png
    std::uint8_t flags = 0;   // OwDrawFlag bits
};

// Fill `out` with the cells that make up overworld tile (tx,ty), ground first.
// Returns the number written (0..OW_DRAW_MAX).  `waterFrame` is 0..3 and only
// affects open water.  Deterministic for a given (seed, tx, ty, waterFrame).
int owTileDraws(std::uint32_t seed, int tx, int ty, int waterFrame,
                OwTileDraw* out, int maxOut);

} // namespace apfa
