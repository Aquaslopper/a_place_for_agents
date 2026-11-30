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
        int frame = waterFrame & 3;
        d.add(OWS_WATER_A + frame);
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
    if (isForest(k) && k != OWT_FOREST_SNOW) {
        const bool fN = isForest(kN), fS = isForest(kS);
        const bool fW = isForest(kW), fE = isForest(kE);
        if (!fW && !fE) {
            d.add((h & 1u) ? OWS_BUSH : OWS_TUFT);
        } else if (!fN && !fS) {
            d.add((h & 1u) ? OWS_TUFT : OWS_BUSH);
        } else if (fN && fS && fW && fE) {
            d.add(OWS_CANOPY_IN0 + tone, (h & 0x10u) ? OW_DRAW_FLIP_X : 0);
        } else {
            d.add(OWS_CANOPY + edgeCell(!fW, !fE, !fN, !fS));
        }
    }

    // -------------------------------------------------------------- mountain
    if (isMountain(k)) {
        if (k == OWT_MOUNTAIN_SNOW) {
            d.add(OWS_SNOWROCK);
        } else {
            const bool mN = isMountain(kN), mS = isMountain(kS);
            const bool mW = isMountain(kW), mE = isMountain(kE);
            // The peak block is a 3x3 massif: edge cells are the rounded
            // crest, the centre cell is solid rock.  Every mountain tile takes
            // its cell from the same neighbour mask, so a two-tile ridge reads
            // as a ridge rather than as scattered cones.
            if (mN && mS && mW && mE) {
                const bool mNW = isMountain(owSampleTile(seed, tx - 1, ty - 1).kind);
                const bool mNE = isMountain(owSampleTile(seed, tx + 1, ty - 1).kind);
                const bool mSW = isMountain(owSampleTile(seed, tx - 1, ty + 1).kind);
                const bool mSE = isMountain(owSampleTile(seed, tx + 1, ty + 1).kind);
                if (mNW && mNE && mSW && mSE) {
                    // Deep inside a massif the crest gives way to boulder
                    // field; the 3x3 block's nine cells are picked by hash so
                    // the field does not repeat one stamp.
                    const int b = static_cast<int>((h >> 5) & 3u);
                    const int flip = ((h & 0x40u) ? OW_DRAW_FLIP_X : 0) |
                                     ((h & 0x80u) ? OW_DRAW_FLIP_Y : 0);
                    d.add(OWS_BOULDER + OW_ATLAS_COLS * (b >> 1 ? 2 : 0) + (b & 1 ? 2 : 0), flip);
                } else {
                    d.add(OWS_PEAK_IN0 + tone, (h & 0x20u) ? OW_DRAW_FLIP_Y : 0);
                }
            } else {
                d.add(OWS_PEAK + edgeCell(!mW, !mE, !mN, !mS));
            }
        }
    }

    // --------------------------------------------------------------- scatter
    if (k == OWT_GRASS && !t.hasRoad) {
        // Edge overhang: a wood or a ridge next to open ground spills one row
        // of its own art onto the grass, so the boundary is a ragged canopy /
        // broken crest instead of the 16 px grid.  Only the south-facing row
        // of a mountain is spilled, which is how the tile below it reads as
        // walkable ground under an overhang.
        const bool fN = isForest(kN), fS = isForest(kS);
        const bool fW = isForest(kW), fE = isForest(kE);
        if (fN && (h % 2u) == 0u) d.add(OWS_CANOPY + OW_ATLAS_COLS * 2 + 1);
        else if (fW && (h % 3u) == 0u) d.add(OWS_CANOPY + OW_ATLAS_COLS + 2);
        else if (fE && (h % 3u) == 1u) d.add(OWS_CANOPY + OW_ATLAS_COLS);
        else if (fS && (h % 3u) == 2u) d.add(OWS_CANOPY + 1);
        else if (isMountain(kN) && (h % 2u) == 1u) d.add(OWS_PEAK + OW_ATLAS_COLS * 2 + 1);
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
