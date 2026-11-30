// ow_tiles.cpp -- see ow_tiles.hpp.
#include "ow_tiles.hpp"

#include "overworld_gen.hpp"
#include "ow_slots.hpp"

namespace apfa {
namespace {

inline bool isWater(OwTileKind k) { return k == OWT_SEA || k == OWT_DEEP_SEA; }
inline bool isForest(OwTileKind k) {
    return k == OWT_FOREST_LEAF || k == OWT_FOREST_PINE || k == OWT_FOREST_SNOW;
}
inline bool isMountain(OwTileKind k) {
    return k == OWT_MOUNTAIN || k == OWT_MOUNTAIN_SNOW;
}
inline bool isSnowKind(OwTileKind k) {
    return k == OWT_SNOW || k == OWT_FOREST_SNOW || k == OWT_MOUNTAIN_SNOW;
}

struct Sink {
    OwTileDraw* out;
    int n = 0;
    int cap = 0;
    void add(int slot, int flags = 0) {
        if (n >= cap) return;
        out[n].slot = static_cast<std::uint8_t>(slot);
        out[n].flags = static_cast<std::uint8_t>(flags);
        ++n;
    }
};

// 3x3 edge lookup for the keyed canopy/peak blocks: corners and sides are
// chosen by which cardinal neighbours are open, so a forest or a range ends in
// a rounded clump instead of a cut square.
inline int edgeCell(int openW, int openE, int openN, int openS) {
    int c = openW ? 0 : (openE ? 2 : 1);
    int r = openN ? 0 : (openS ? 2 : 1);
    return OW_ATLAS_COLS * r + c;
}

// A slow field (about one cell per eight tiles) picks the tone variant of
// meadow, canopy and rock.  Adjacent tiles therefore share a tone, which is
// what makes a field read as a field instead of as 16 px confetti.
inline int toneOf(std::uint32_t seed, int tx, int ty) {
    float f = owFbm(static_cast<float>(tx) * 0.045f,
                    static_cast<float>(ty) * 0.045f,
                    seed ^ 0x70E5u, 2);
    int v = static_cast<int>(f * 4.0f);
    return v & 3;
}

} // namespace

int owTileDraws(std::uint32_t seed, int tx, int ty, int waterFrame,
                OwTileDraw* out, int maxOut) {
    if (!out || maxOut <= 0) return 0;
    Sink d{out, 0, maxOut < OW_DRAW_MAX ? maxOut : OW_DRAW_MAX};

    const OwCellTile t = owSampleTile(seed, tx, ty);
    const OwTileKind k = t.kind;
    const OwTileKind kN = owSampleTile(seed, tx, ty - 1).kind;
    const OwTileKind kS = owSampleTile(seed, tx, ty + 1).kind;
    const OwTileKind kW = owSampleTile(seed, tx - 1, ty).kind;
    const OwTileKind kE = owSampleTile(seed, tx + 1, ty).kind;
    const std::uint32_t h = owHash2(tx, ty, seed ^ 0x7A11EDu);

    // ---------------------------------------------------------------- water
    if (isWater(k)) {
        if (k == OWT_DEEP_SEA) {
            d.add(OWS_DEEP);
            return d.n;
        }
        // Lakes and sea are the quiet deep cell with a rim; the animated
        // surface card carries a scrollwork lattice that tiles visibly across
        // a whole lake, so it is kept for rivers, where it is one tile wide.
        int frame = waterFrame & 3;
        d.add(t.river ? (OWS_WATER_A + frame) : OWS_DEEP);
        // A river channel gets the thin wet bank; open sea and lakes get the
        // surf band.  The generator marks river tiles, so this is exact.
        const bool river = t.river;
        if (!isWater(kN)) d.add(river ? OWS_BANK_N : OWS_SHORE_N);
        if (!isWater(kS)) d.add(river ? OWS_BANK_S : OWS_SHORE_S);
        if (!isWater(kW)) d.add(river ? OWS_BANK_W : OWS_SHORE_W);
        if (!isWater(kE)) d.add(river ? OWS_BANK_E : OWS_SHORE_E);
        return d.n;
    }

    // ---------------------------------------------------------------- ground
    const int tone = toneOf(seed, tx, ty);
    int base = OWS_GRASS_A + tone;
    if (isSnowKind(k)) {
        base = OWS_SNOW;
    } else if (k == OWT_SAND) {
        base = OWS_SAND;
    } else if (k == OWT_SWAMP) {
        base = OWS_SWAMP;
    } else if (k == OWT_PASS_H || k == OWT_PASS_V || k == OWT_BRIDGE_H ||
               k == OWT_BRIDGE_V) {
        base = OWS_DIRT;
    }
    if (t.hasRoad) base = OWS_ROAD;
    d.add(base);

    // ---------------------------------------------------------------- forest
    // Woods are a dark canopy with whole trees standing along the rim.  The
    // source block is a seamless leaf texture whose crowns and trunks run off
    // the cell edge, so using its edge cells (what the first pass did) put
    // sliced crowns along every boundary.  A real tree sprite on each rim tile
    // gives a ragged, complete silhouette instead.
    if (isForest(k) && k != OWT_FOREST_SNOW) {
        const bool fN = isForest(kN), fS = isForest(kS);
        const bool fW = isForest(kW), fE = isForest(kE);
        if (fN && fS && fW && fE) {
            d.add(OWS_CANOPY_IN0 + tone, (h & 0x10u) ? OW_DRAW_FLIP_X : 0);
        } else {
            const bool pine = ((h >> 3) & 3u) == 0u;
            d.add(pine ? OWS_TREE_PINE : OWS_TREE_ROUND);
        }
    }

    // -------------------------------------------------------------- mountain
    // The brown mound autotile: rim cells on the open sides, body inside.  A
    // hill is never flipped vertically -- the first pass flipped interior
    // cells by hash to break up repetition and that is literally an upside
    // down mountain, because the ridge and its shadow swap places.
    if (isMountain(k)) {
        if (k == OWT_MOUNTAIN_SNOW) {
            d.add(OWS_SNOWROCK);
        } else {
            const bool mN = isMountain(kN), mS = isMountain(kS);
            const bool mW = isMountain(kW), mE = isMountain(kE);
            if (mN && mS && mW && mE) {
                d.add(OWS_PEAK_IN0 + tone, (h & 0x10u) ? OW_DRAW_FLIP_X : 0);
                // A few trees standing on the hill body: the mound texture is
                // flat on its own, and the reference hills carry scrub.
                if ((h % 11u) == 0u) d.add(OWS_TREE_PINE);
                else if ((h % 17u) == 3u) d.add(OWS_TREE_ROUND);
            } else {
                d.add(OWS_PEAK + edgeCell(!mW, !mE, !mN, !mS));
            }
        }
    }

    // --------------------------------------------------------------- scatter
    if (k == OWT_GRASS && !t.hasRoad) {
        // A hill's rim spills one row up into the grass tile above it, so the
        // massif's skyline is a torn edge instead of the 16 px grid.
        if (isMountain(kS) && (h % 3u) != 0u) d.add(OWS_HILL_TOP);
        else if ((h % 97u) == 0u) d.add(OWS_BUSH_FLOWER);
        else if ((h % 29u) == 0u) d.add(OWS_TREE_ROUND);
        else if ((h % 37u) == 0u) d.add(OWS_TREE_PINE);
        else if ((h % 29u) == 0u) d.add(OWS_TUFT);
    } else if (k == OWT_SWAMP && (h % 7u) == 0u) {
        d.add(OWS_TUFT);
    }

    return d.n;
}

} // namespace apfa
