// Rendering-only wall attachment; never changes tiles, collision or save IDs.
#pragma once

#include "town_gen.hpp"

namespace apfa {

// A run along map Y is DEPTH, not the height of a single billboard. Only
// authored two-row facades share a foot. In particular, the citadel's west
// and east curtain walls must not all attach to the southernmost wall tile.
inline int townWallBaseRow(const TownDef& town, int x, int y) {
    const auto here = townTileAt(town, x, y);
    const auto below = townTileAt(town, x, y + 1);
    if (y + 1 < town.h) {
        if (here == TT_CASTLE_ROOF && below == TT_CASTLE_WALL) return y + 2;
        if (here == TT_WALL_TOP && below == TT_WALL_FACE) return y + 2;

        // Gate lintel/jambs and the two-tile waterfall have no separate upper
        // enum. Pair only an isolated two-row facade, not a longer map run.
        if ((here == TT_CASTLE_ARCH || here == TT_WATERFALL) && below == here &&
            townTileAt(town, x, y - 1) != here && townTileAt(town, x, y + 2) != here)
            return y + 2;
    }
    return y + 1;
}

} // namespace apfa
