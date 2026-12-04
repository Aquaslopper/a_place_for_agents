// town_gen.cpp — pure, deterministic, bounded Lufia II-style procedural town generator.
#include "town_gen.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <queue>
#include <sstream>

namespace apfa {
namespace {

struct LotSlot {
    int x0 = 0;         // inclusive left tile of lot
    int width = 5;      // lot width in tiles
    int yBase = 0;      // bottom solid tile row of building placed here
    bool isNorth = true;
    int maxFootW = 5;
};

struct Rng {
    std::uint32_t s;
    explicit Rng(std::uint32_t seed) : s(seed ? seed : 0x9E3779B9u) {}
    std::uint32_t next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    int range(int lo, int hi) {
        if (hi <= lo) return lo;
        return lo + static_cast<int>(next() % static_cast<std::uint32_t>(hi - lo + 1));
    }
};

inline void setTile(TownDef& t, int tx, int ty, TownTileKind k) {
    if (tx < 0 || ty < 0 || tx >= t.w || ty >= t.h) return;
    t.tiles[static_cast<std::size_t>(ty) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(tx)] = k;
}

inline void fillRect(TownDef& t, int x0, int y0, int x1, int y1, TownTileKind k) {
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            setTile(t, x, y, k);
}

void addPropSafe(TownDef& t, TownPropKind kind, int tx, int ty, bool solid, std::uint8_t var = 0) {
    if (!townInBounds(t, tx, ty)) return;
    // Never overwrite another solid prop on the exact same tile
    for (const auto& p : t.props) {
        if (p.tx == tx && p.ty == ty) return;
    }
    t.props.push_back(TownProp{kind, tx, ty, var, solid});
}

std::pair<int, int> footprintForKind(TownBuildingKind k) {
    switch (k) {
        case TB_SHOP:   return {5, 2};
        case TB_INN:    return {5, 2};
        case TB_SMITHY: return {5, 2};
        case TB_TEMPLE: return {5, 3};
        case TB_MANOR:  return {5, 2};
        case TB_CASTLE: return {7, 3};
        default:        return {4, 2};
    }
}

std::string buildingLabel(TownBuildingKind k, const std::string& townName, bool isStartTown, int houseIdx) {
    switch (k) {
        case TB_SHOP:   return isStartTown ? "Mira's Pit Parts" : (townName + " Parts Counter");
        case TB_INN:    return isStartTown ? "Apex Lodge & Inn" : (townName + " Driver Lodge");
        case TB_SMITHY: return isStartTown ? "Bram's Works Garage" : (townName + " Tuning Bay");
        case TB_TEMPLE: return isStartTown ? "Last Corner Shrine" : (townName + " Timing Shrine");
        case TB_MANOR:  return isStartTown ? "Race Control Hall" : (townName + " Stewards Hall");
        case TB_CASTLE: return townName + " Works HQ";
        default: {
            static const char* kCottage[5] = {
                "Crew Quarters A", "Tire Tech Bay", "Telemetry Room",
                "Fuel & Gear Nook", "Pit Crew Bunk"
            };
            return kCottage[houseIdx % 5];
        }
    }
}

void placeBuildingInLot(TownDef& t, const LotSlot& lot, TownBuildingKind kind,
                        int laneY, int& houseCounter, bool isStartTown) {
    auto [fw, fh] = footprintForKind(kind);
    if (fw > lot.width) fw = lot.width;

    int leftX = lot.x0 + (lot.width - fw) / 2;
    int centerTx = leftX + fw / 2;
    int baseTy = lot.yBase;

    TownBuilding b;
    b.kind = kind;
    b.tx = centerTx;
    b.ty = baseTy;
    b.w = fw;
    b.h = fh;
    b.doorTx = centerTx;
    b.doorTy = baseTy + 1;
    b.index = static_cast<int>(t.buildings.size());
    b.label = buildingLabel(kind, t.name, isStartTown, houseCounter);
    if (kind <= TB_HOUSE4) ++houseCounter;

    // Pave courtyard under civic halls & guarantee crisp 2-tile doorstep apron
    TownTileKind apron = (kind == TB_TEMPLE || kind == TB_MANOR || kind == TB_CASTLE)
        ? TT_COURT : (t.tier == TIER_HAMLET ? TT_ROAD : TT_COBBLE);
    if (kind == TB_TEMPLE || kind == TB_MANOR || kind == TB_CASTLE) {
        fillRect(t, leftX, baseTy - fh + 1, leftX + fw - 1, baseTy + 2, TT_COURT);
    } else {
        fillRect(t, b.doorTx - 1, baseTy + 1, b.doorTx + 1, baseTy + 2, apron);
    }
    // Connect doorstep cleanly down to the horizontal street lane
    int y0 = std::min(b.doorTy, laneY);
    int y1 = std::max(b.doorTy, laneY);
    for (int y = y0; y <= y1; ++y) {
        TownTileKind cur = townTileAt(t, b.doorTx, y);
        if (cur != TT_COBBLE && cur != TT_COURT && cur != TT_BRIDGE)
            setTile(t, b.doorTx, y, apron);
    }

    // Civic accents cleanly beside doorways (baked hanging INN/potion/sword signs &
    // crimson heraldic banners now live directly on each rebuilt SNES building facade!)
    int flankX = leftX;
    if (flankX == b.doorTx) flankX = leftX + fw - 1;
    switch (kind) {
        case TB_SHOP:
            addPropSafe(t, TP_FLOWERBED, flankX, baseTy + 1, false);
            addPropSafe(t, TP_CRATE, leftX + fw - 1, baseTy + 1, true);
            break;
        case TB_INN:
            addPropSafe(t, TP_FLOWERBED, flankX, baseTy + 1, false);
            addPropSafe(t, TP_TORCH, leftX + fw - 1, baseTy + 1, false);
            break;
        case TB_SMITHY:
            addPropSafe(t, TP_TORCH, flankX, baseTy + 1, false);
            addPropSafe(t, TP_BARREL, leftX + fw - 1, baseTy + 1, true);
            break;
        case TB_TEMPLE:
            addPropSafe(t, TP_TORCH, leftX, baseTy + 1, false);
            addPropSafe(t, TP_TORCH, leftX + fw - 1, baseTy + 1, false);
            break;
        case TB_MANOR:
            addPropSafe(t, TP_TORCH, leftX, baseTy + 1, false);
            addPropSafe(t, TP_TORCH, leftX + fw - 1, baseTy + 1, false);
            break;
        case TB_CASTLE:
            addPropSafe(t, TP_TORCH, leftX, baseTy + 1, false);
            addPropSafe(t, TP_STATUE, leftX + 1, baseTy + 1, true);
            addPropSafe(t, TP_STATUE, leftX + fw - 2, baseTy + 1, true);
            addPropSafe(t, TP_TORCH, leftX + fw - 1, baseTy + 1, false);
            break;
        default:
            if (b.index % 2 == 0)
                addPropSafe(t, TP_FLOWERBED, leftX, baseTy + 1, false);
            else
                addPropSafe(t, TP_BARREL, leftX + fw - 1, baseTy + 1, true);
            break;
    }

    t.buildings.push_back(b);
}

void decorateOpenLot(TownDef& t, const LotSlot& lot, int kind, Rng& rng) {
    int x0 = lot.x0;
    int x1 = lot.x0 + lot.width - 1;
    int yTop = lot.yBase - 3;
    int yBot = lot.yBase;

    if (kind == 0) {
        // Turnip kitchen garden with wooden rail on top
        fillRect(t, x0 + 1, yTop + 1, x1 - 1, yBot, TT_SOIL);
        for (int x = x0; x <= x1; ++x) {
            addPropSafe(t, TP_FENCE_H, x, yTop, true);
        }
        addPropSafe(t, TP_BARREL, x0, yBot, true);
    } else if (kind == 1) {
        // Open-air market stalls
        fillRect(t, x0, yTop, x1, yBot + 1, t.tier == TIER_HAMLET ? TT_ROAD : TT_COBBLE);
        addPropSafe(t, TP_MARKET_FLOWERS_RED,    x0 + 1, yTop + 1, true);
        if (lot.width >= 5)
            addPropSafe(t, TP_MARKET_FLOWERS_ORANGE, x0 + 3, yTop + 1, true);
        addPropSafe(t, TP_MARKET_SACKS,          x0 + 1, yBot,     true);
        addPropSafe(t, TP_CRATE,                 x1 - 1, yBot,     true);
    } else {
        // Shaded town park grove with biome-matched trees & bench
        fillRect(t, x0, yTop, x1, yBot, TT_GRASS_DARK);
        TownPropKind treeK = (t.climate == OWC_SNOW) ? TP_PINE
                           : (rng.range(0, 2) == 0 ? TP_PINE : TP_TREE);
        addPropSafe(t, treeK, x0 + 1, yTop + 1, true, static_cast<std::uint8_t>(rng.next() & 3u));
        if (lot.width >= 5)
            addPropSafe(t, treeK, x1 - 1, yTop + 1, true, static_cast<std::uint8_t>(rng.next() & 3u));
        addPropSafe(t, TP_BENCH, (x0 + x1) / 2, yBot, true);
        addPropSafe(t, TP_FLOWERBED, x0, yBot, false);
        addPropSafe(t, TP_BUSH, x1, yBot, true);
    }
}

bool occupiedByBuilding(const TownDef& t, int tx, int ty) {
    for (const auto& b : t.buildings) {
        int leftX = b.tx - b.w / 2;
        int rightX = leftX + b.w - 1;
        int topY = b.ty - b.h + 1;
        if (tx >= leftX && tx <= rightX && ty >= topY && ty <= b.ty)
            return true;
    }
    return false;
}

} // namespace

TownTier townTierForSite(OwSiteType type) {
    if (type == OWS_CITY) return TIER_CITY;
    if (type == OWS_TOWN) return TIER_TOWN;
    return TIER_HAMLET;
}

bool townInBounds(const TownDef& t, int tx, int ty) {
    return tx >= 0 && ty >= 0 && tx < t.w && ty < t.h;
}

TownTileKind townTileAt(const TownDef& t, int tx, int ty) {
    if (!townInBounds(t, tx, ty)) return TT_WALL_FACE;
    return t.tiles[static_cast<std::size_t>(ty) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(tx)];
}

bool townCellWalkable(const TownDef& t, int tx, int ty) {
    if (!townInBounds(t, tx, ty)) return false;
    TownTileKind k = townTileAt(t, tx, ty);
    if (k == TT_WALL_TOP || k == TT_WALL_FACE || k == TT_WATER) return false;
    if (occupiedByBuilding(t, tx, ty)) return false;
    for (const auto& p : t.props) {
        if (p.solid && p.tx == tx && p.ty == ty) return false;
    }
    return true;
}

int townGateAt(const TownDef& t, int tx, int ty) {
    for (int i = 0; i < static_cast<int>(t.gates.size()); ++i) {
        const auto& g = t.gates[i];
        if (g.dir == 0 || g.dir == 2) {
            if (ty == g.ty && (tx == g.tx || tx == g.tx + 1)) return i;
            if (g.dir == 0 && ty == 1 && (tx == g.tx || tx == g.tx + 1)) return i;
        } else {
            if (tx == g.tx && (ty == g.ty || ty == g.ty + 1)) return i;
        }
    }
    return -1;
}

int townDoorAt(const TownDef& t, int tx, int ty) {
    for (int i = 0; i < static_cast<int>(t.buildings.size()); ++i) {
        const auto& b = t.buildings[i];
        if (tx == b.doorTx && (ty == b.doorTy || ty == b.ty)) return i;
    }
    return -1;
}

TownDef townGenerate(std::uint32_t worldSeed, const OwSiteInfo& site) {
    TownDef t;
    t.worldSeed = worldSeed;
    t.owTx = site.tx;
    t.owTy = site.ty;
    t.townSeed = owHash2(site.tx, site.ty, worldSeed ^ 0x70A470A4u);
    t.tier = site.isStartTown ? TIER_TOWN : townTierForSite(site.type);
    t.climate = site.climate;
    t.isStartTown = site.isStartTown;
    t.dangerTier = owDangerTier(site.tx, site.ty);
    t.name = site.name.empty() ? owSettlementName(worldSeed, site.tx, site.ty, site.type, site.climate) : site.name;

    Rng rng(t.townSeed);

    // 1. Dimensions, layout archetype & primary axes per tier
    enum TownLayout {
        TL_CROSSROADS = 0,       // classic central square crossroad
        TL_VERT_CANAL = 1,       // Lufia II Elcid-style vertical river canal + twin bridges
        TL_RING_PARK = 2,        // loop boulevard wrapping lush central island pond & park
        TL_ACROPOLIS = 3,        // off-center grand civic courtyard + winding side lanes
        TL_HORIZ_CANAL = 4,      // Venetian E-W stone canal + 3 wide bridges
        TL_STEPPED_TERRACE = 5,  // staggered organic building terraces + twin mini-plazas + pond
        TL_LAKESIDE_COVE = 6,    // curved scenic bay corner + jutting wooden fishing pier
        TL_FOREST_GLADE = 7,     // rounded woodland clearing + curving dirt paths + campfire ring
        TL_MARKET_BOULEVARD = 8, // wide grand bazaar promenade lined with flower & goods stalls
        TL_TWIN_ISLANDS = 9      // intersecting N-S & E-W canals + 4-bridge central island plaza
    };
    TownLayout layout = TL_CROSSROADS;
    if (!t.isStartTown) {
        if (t.tier == TIER_HAMLET) {
            static const TownLayout kHamletPool[7] = {
                TL_CROSSROADS, TL_VERT_CANAL, TL_RING_PARK, TL_STEPPED_TERRACE,
                TL_LAKESIDE_COVE, TL_FOREST_GLADE, TL_MARKET_BOULEVARD
            };
            layout = kHamletPool[rng.range(0, 6)];
        } else {
            layout = static_cast<TownLayout>(rng.range(0, 9));
        }
    }
    t.layoutStyle = static_cast<std::uint8_t>(layout);

    // Choose cohesive organic perimeter border style (no harsh dark stone box walls!)
    // 0 = lush woodland treeline, 1 = flowering garden hedges + shade trees,
    // 2 = rustic timber fences + trees/bushes, 3 = natural biome rocks + pines/oaks
    if (t.climate == OWC_SAND) {
        t.borderStyle = (layout == TL_MARKET_BOULEVARD || t.tier == TIER_CITY) ? 2 : 3;
    } else if (t.climate == OWC_SNOW) {
        t.borderStyle = (rng.range(0, 2) == 0) ? 3 : 0;
    } else if (layout == TL_FOREST_GLADE) {
        t.borderStyle = 0;
    } else if (layout == TL_MARKET_BOULEVARD || layout == TL_ACROPOLIS || t.tier == TIER_CITY) {
        t.borderStyle = 1;
    } else if (t.isStartTown) {
        t.borderStyle = 0; // Elmswick: lush Lufia II sunlit oak/pine & flowering hedge border
    } else {
        t.borderStyle = static_cast<std::uint8_t>(rng.range(0, 2));
    }

    int mainX = 0;       // N-S boulevard left column (2 tiles wide: mainX, mainX+1)
    int mainY = 0;       // E-W main avenue top row (2 tiles tall: mainY, mainY+1)
    int southLaneY = 0;  // lower residential street row
    bool hasHorizCanal = false;
    int horizCanalY = 0;
    bool hasVertCanal = false;
    int vertCanalX = 0;
    bool hasCove = (layout == TL_LAKESIDE_COVE);
    bool coveEast = ((t.townSeed >> 5) & 1u) != 0u;
    int coveX0 = 0, coveX1 = 0, coveY0 = 0, coveY1 = 0;

    if (t.tier == TIER_HAMLET) {
        t.w = (layout == TL_VERT_CANAL) ? 38 : (layout == TL_LAKESIDE_COVE ? 40 : 34);
        t.h = (layout == TL_RING_PARK || layout == TL_STEPPED_TERRACE || layout == TL_LAKESIDE_COVE) ? 26
            : (layout == TL_FOREST_GLADE ? 24 : 22);
        mainX = (layout == TL_ACROPOLIS) ? 12
              : (layout == TL_LAKESIDE_COVE ? (coveEast ? 14 : t.w - 16) : (t.w / 2 - 1));
        mainY = (layout == TL_RING_PARK || layout == TL_MARKET_BOULEVARD) ? 11 : 10;
        southLaneY = t.h - 3;
        if (layout == TL_VERT_CANAL) {
            hasVertCanal = true;
            vertCanalX = (rng.range(0, 1) == 0) ? (mainX + 3) : (mainX - 4);
        }
    } else if (t.tier == TIER_TOWN) {
        t.w = (layout == TL_VERT_CANAL || layout == TL_TWIN_ISLANDS) ? 52
            : ((layout == TL_RING_PARK || layout == TL_LAKESIDE_COVE || layout == TL_MARKET_BOULEVARD) ? 50 : 48);
        t.h = (layout == TL_HORIZ_CANAL || layout == TL_TWIN_ISLANDS) ? 34
            : ((layout == TL_RING_PARK || layout == TL_STEPPED_TERRACE || layout == TL_LAKESIDE_COVE) ? 32 : 28);
        if (layout == TL_ACROPOLIS) {
            mainX = (rng.range(0, 1) == 0) ? 16 : (t.w - 18);
        } else if (layout == TL_LAKESIDE_COVE) {
            mainX = coveEast ? 18 : (t.w - 20);
        } else if ((layout == TL_CROSSROADS || layout == TL_FOREST_GLADE) && !t.isStartTown) {
            mainX = t.w / 2 - 1 + rng.range(-2, 2);
        } else {
            mainX = t.w / 2 - 1;
        }
        mainY = (layout == TL_MARKET_BOULEVARD) ? 13 : 12;
        southLaneY = t.h - 4;
        if (layout == TL_HORIZ_CANAL) {
            hasHorizCanal = true;
            horizCanalY = 18;
        } else if (layout == TL_VERT_CANAL) {
            hasVertCanal = true;
            vertCanalX = (rng.range(0, 1) == 0) ? (mainX + 3) : (mainX - 4);
        } else if (layout == TL_TWIN_ISLANDS) {
            hasHorizCanal = true;
            horizCanalY = 18;
            hasVertCanal = true;
            vertCanalX = (rng.range(0, 1) == 0) ? (mainX + 4) : (mainX - 5);
        }
    } else {
        t.w = (layout == TL_VERT_CANAL || layout == TL_TWIN_ISLANDS) ? 60 : 56;
        t.h = (layout == TL_RING_PARK || layout == TL_TWIN_ISLANDS) ? 38 : 36;
        mainX = (layout == TL_ACROPOLIS) ? ((rng.range(0, 1) == 0) ? 19 : (t.w - 21))
              : (layout == TL_LAKESIDE_COVE ? (coveEast ? 22 : t.w - 24) : (t.w / 2 - 1));
        mainY = 13;
        southLaneY = t.h - 4;
        if (layout == TL_VERT_CANAL) {
            hasVertCanal = true;
            vertCanalX = (rng.range(0, 1) == 0) ? (mainX + 3) : (mainX - 4);
        } else if (layout == TL_TWIN_ISLANDS) {
            hasHorizCanal = true;
            horizCanalY = 20;
            hasVertCanal = true;
            vertCanalX = (rng.range(0, 1) == 0) ? (mainX + 4) : (mainX - 5);
        } else if (layout == TL_HORIZ_CANAL || layout == TL_CROSSROADS) {
            hasHorizCanal = true;
            horizCanalY = 19;
        }
    }
    if (hasCove) {
        int coveW = (t.tier == TIER_HAMLET) ? 11 : (t.tier == TIER_TOWN ? 14 : 17);
        coveX0 = coveEast ? (t.w - 2 - coveW) : 2;
        coveX1 = coveEast ? (t.w - 2) : (1 + coveW);
        coveY0 = mainY + 4;
        coveY1 = t.h - 2;
    }

    t.tiles.assign(static_cast<std::size_t>(t.w) * static_cast<std::size_t>(t.h), TT_GRASS);
    t.tileVar.resize(static_cast<std::size_t>(t.w) * static_cast<std::size_t>(t.h));
    for (int y = 0; y < t.h; ++y)
        for (int x = 0; x < t.w; ++x)
            t.tileVar[static_cast<std::size_t>(y) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(x)] =
                static_cast<std::uint8_t>(owHash2(x, y, t.townSeed ^ 0x51A1u) & 7u);

    // 2. Non-walkable organic perimeter boundary (rendered as lush Lufia II treelines,
    //    flowering hedges, rustic timber fences, or biome boulders — never harsh grey castle walls!)
    for (int x = 0; x < t.w; ++x) {
        setTile(t, x, 0, TT_WALL_TOP);
        setTile(t, x, 1, TT_WALL_FACE);
        setTile(t, x, t.h - 1, TT_WALL_FACE);
    }
    for (int y = 1; y < t.h; ++y) {
        setTile(t, 0, y, TT_WALL_FACE);
        setTile(t, t.w - 1, y, TT_WALL_FACE);
    }

    // 3. Street Spine, Archetype Waterways, Ring Park, Lakeside Cove & Plazas
    TownTileKind street = (t.tier == TIER_HAMLET || layout == TL_FOREST_GLADE) ? TT_ROAD
                        : ((layout == TL_STEPPED_TERRACE && (t.townSeed & 1u)) ? TT_ROAD : TT_COBBLE);
    TownTileKind laneKind = (layout == TL_ACROPOLIS || layout == TL_HORIZ_CANAL ||
                             layout == TL_MARKET_BOULEVARD || layout == TL_TWIN_ISLANDS)
                          ? TT_COBBLE : TT_ROAD;

    // Main E-W avenue
    fillRect(t, 1, mainY, t.w - 2, mainY + 1, street);
    // Main N-S boulevard
    fillRect(t, mainX, 2, mainX + 1, t.h - 2, street);
    // South residential street connecting south-row doorsteps to N-S boulevard
    fillRect(t, 2, southLaneY, t.w - 3, southLaneY + 1, laneKind);
    // Side vertical walkways near west & east quarters
    int westWalk = 2, eastWalk = t.w - 3;
    fillRect(t, westWalk, mainY, westWalk, southLaneY, laneKind);
    fillRect(t, eastWalk, mainY, eastWalk, southLaneY, laneKind);

    // Central Town Square plaza (sized and sculpted per archetype!)
    int px0 = mainX - (t.tier == TIER_HAMLET ? 2 : 3);
    int px1 = mainX + 1 + (t.tier == TIER_HAMLET ? 2 : 3);
    int py0 = mainY - 1;
    int py1 = mainY + 2;

    if (layout == TL_ACROPOLIS) {
        // Grand asymmetric flagstone courtyard framing the civic quarter
        px0 = std::max(3, mainX - (t.tier == TIER_HAMLET ? 3 : 6));
        px1 = std::min(t.w - 4, mainX + 1 + (t.tier == TIER_HAMLET ? 3 : 6));
        py0 = mainY - 2;
        py1 = mainY + 3;
        fillRect(t, px0, py0, px1, py1, TT_COBBLE);
        int midY = (mainY + southLaneY) / 2;
        int farX0 = (mainX < t.w / 2) ? (px1 + 2) : 4;
        int farX1 = (mainX < t.w / 2) ? (t.w - 4) : (px0 - 2);
        fillRect(t, farX0, midY, farX1, midY, TT_ROAD);
        int joinX = (mainX < t.w / 2) ? (px1 + 2) : (px0 - 2);
        fillRect(t, joinX, mainY, joinX, southLaneY, TT_ROAD);
    } else if (layout == TL_RING_PARK) {
        // Lush central island park + ornamental duck pond wrapped by a cobble ring boulevard!
        int rx0 = std::max(5, mainX - (t.tier == TIER_HAMLET ? 4 : 6));
        int rx1 = std::min(t.w - 6, mainX + 1 + (t.tier == TIER_HAMLET ? 4 : 6));
        int ry0 = mainY + 1;
        int ry1 = std::min(southLaneY - 6, mainY + (t.tier == TIER_HAMLET ? 6 : 8));
        if (ry1 - ry0 >= 4) {
            fillRect(t, rx0 - 1, ry0 - 1, rx1 + 1, ry1 + 1, TT_COBBLE);
            fillRect(t, rx0 + 1, ry0 + 1, rx1 - 1, ry1 - 1, TT_GRASS);
            int pondX0 = mainX - (t.tier == TIER_HAMLET ? 2 : 3);
            int pondX1 = mainX + 1 + (t.tier == TIER_HAMLET ? 2 : 3);
            int pondY0 = (ry0 + ry1) / 2 - 1;
            int pondY1 = (ry0 + ry1) / 2;
            fillRect(t, pondX0, pondY0, pondX1, pondY1, TT_WATER);
            fillRect(t, mainX, pondY0, mainX + 1, pondY1, TT_BRIDGE);
            fillRect(t, mainX, ry0, mainX + 1, pondY0 - 1, TT_COBBLE);
            fillRect(t, mainX, pondY1 + 1, mainX + 1, ry1, TT_COBBLE);
        }
        px0 = rx0 - 1; px1 = rx1 + 1;
        py0 = mainY - 1; py1 = mainY + 1;
    } else if (layout == TL_STEPPED_TERRACE) {
        // Twin mini-plazas on west & east flanks linked by winding promenade
        int wpX = std::max(6, mainX / 2);
        int epX = std::min(t.w - 7, (mainX + t.w) / 2);
        fillRect(t, wpX - 2, mainY - 1, wpX + 2, mainY + 2, TT_COBBLE);
        fillRect(t, epX - 2, mainY - 1, epX + 2, mainY + 2, TT_COBBLE);
        fillRect(t, px0, py0, px1, py1, TT_COBBLE);
        int midY = mainY + 4;
        if (midY + 3 < southLaneY - 4) {
            fillRect(t, wpX, mainY + 2, wpX, midY + 1, TT_ROAD);
            fillRect(t, epX, mainY + 2, epX, midY + 1, TT_ROAD);
            fillRect(t, wpX, midY, epX, midY, TT_ROAD);
            int pSide = (t.townSeed & 2u) ? (wpX + 3) : (epX - 6);
            if (pSide > 3 && pSide + 3 < t.w - 3 && std::abs(pSide + 1 - mainX) > 3) {
                fillRect(t, pSide, midY + 1, pSide + 3, midY + 2, TT_WATER);
                addPropSafe(t, TP_FLOWERBED, pSide - 1, midY + 1, false);
                addPropSafe(t, TP_FLOWERBED, pSide + 4, midY + 1, false);
            }
        }
    } else if (layout == TL_MARKET_BOULEVARD) {
        // Bustling wide cobblestone bazaar promenade spanning across the heart of town!
        fillRect(t, 4, mainY - 1, t.w - 5, mainY + 2, TT_COBBLE);
        px0 = std::max(4, mainX - 4);
        px1 = std::min(t.w - 5, mainX + 5);
        py0 = mainY - 2;
        py1 = mainY + 3;
        fillRect(t, px0, py0, px1, py1, TT_COBBLE);
    } else if (layout == TL_FOREST_GLADE) {
        // Cozy organic woodland clearing with rounded dirt square & shaded meadow ring
        fillRect(t, px0 - 1, py0 - 1, px1 + 1, py1 + 1, TT_GRASS_DARK);
        fillRect(t, px0, py0, px1, py1, TT_ROAD);
        // Inner warm stone hearth patch around the wishing well / campfire
        fillRect(t, mainX - 1, mainY, mainX + 2, mainY + 1, TT_COBBLE);
        if (mainY + 4 < southLaneY - 2) {
            int cx = mainX + ((t.townSeed & 4u) ? 4 : -4);
            if (cx > 5 && cx < t.w - 6) {
                fillRect(t, cx - 1, mainY + 3, cx + 1, mainY + 4, TT_ROAD);
                addPropSafe(t, TP_CAMPFIRE, cx, mainY + 3, true);
                addPropSafe(t, TP_BENCH, cx - 1, mainY + 4, false);
            }
        }
    } else if (layout == TL_LAKESIDE_COVE) {
        // Crescent village square overlooking a scenic curved cove + wooden fishing pier!
        fillRect(t, px0, py0, px1, py1, TT_COBBLE);
        for (int y = coveY0; y <= coveY1; ++y) {
            for (int x = coveX0; x <= coveX1; ++x) {
                // Softly round the inner shore corner closest to plaza
                int dx = coveEast ? (x - coveX0) : (coveX1 - x);
                int dy = y - coveY0;
                if (dx + dy < 3) continue;
                setTile(t, x, y, TT_WATER);
            }
        }
        // Cobblestone boardwalk along the north edge of the bay
        int bwY = coveY0 - 1;
        if (bwY > mainY + 1) {
            fillRect(t, std::max(2, coveX0 - 1), bwY, std::min(t.w - 3, coveX1), bwY, TT_COBBLE);
        }
        // Keep side lane along the inner vertical bank dry
        int bankX = coveEast ? (coveX0 - 1) : (coveX1 + 1);
        if (bankX > 2 && bankX < t.w - 3) {
            fillRect(t, bankX, mainY, bankX, southLaneY, TT_COBBLE);
        }
        // Jutting wooden fishing pier right out over the sparkling bay!
        int pierX = (coveX0 + coveX1) / 2;
        int pierEndY = std::min(coveY1 - 2, coveY0 + 4);
        if (pierEndY >= coveY0 + 1) {
            fillRect(t, pierX, coveY0 - 1, pierX + 1, pierEndY, TT_BRIDGE);
            addPropSafe(t, TP_GATE_POST, pierX - 1, coveY0 - 1, true);
            addPropSafe(t, TP_BARREL, pierX + 2, coveY0 - 1, true);
        }
        // Stop south residential lane neatly at the dry lakeside quay (no stray 1-tile bridge stub!)
        if (bankX > 2 && bankX < t.w - 3) {
            setTile(t, bankX, southLaneY, TT_COBBLE);
            setTile(t, bankX, southLaneY + 1, TT_COBBLE);
        }
    } else {
        fillRect(t, px0, py0, px1, py1, TT_COBBLE);
    }

    // Ornamental horizontal stone canal with 3 wide wooden bridges (Cities, TL_HORIZ_CANAL, TL_TWIN_ISLANDS)
    if (hasHorizCanal) {
        fillRect(t, 1, horizCanalY, t.w - 2, horizCanalY + 1, TT_WATER);
        fillRect(t, mainX, horizCanalY, mainX + 1, horizCanalY + 1, TT_BRIDGE);
        fillRect(t, westWalk, horizCanalY, westWalk + 1, horizCanalY + 1, TT_BRIDGE);
        fillRect(t, eastWalk - 1, horizCanalY, eastWalk, horizCanalY + 1, TT_BRIDGE);
        fillRect(t, 2, horizCanalY - 1, t.w - 3, horizCanalY - 1, TT_COBBLE);
        fillRect(t, 2, horizCanalY + 2, t.w - 3, horizCanalY + 2, TT_COBBLE);
        addPropSafe(t, TP_TORCH, mainX - 1, horizCanalY - 1, false);
        addPropSafe(t, TP_TORCH, mainX + 2, horizCanalY - 1, false);
    }

    // Lufia II Elcid-style vertical river canal with twin arched bridges & stone quays!
    if (hasVertCanal) {
        fillRect(t, vertCanalX, 2, vertCanalX + 1, t.h - 2, TT_WATER);
        if (vertCanalX - 1 > 1) fillRect(t, vertCanalX - 1, 2, vertCanalX - 1, t.h - 2, TT_COBBLE);
        if (vertCanalX + 2 < t.w - 2) fillRect(t, vertCanalX + 2, 2, vertCanalX + 2, t.h - 2, TT_COBBLE);
        fillRect(t, vertCanalX, mainY, vertCanalX + 1, mainY + 1, TT_BRIDGE);
        fillRect(t, vertCanalX, southLaneY, vertCanalX + 1, southLaneY + 1, TT_BRIDGE);
        int midBridgeY = (mainY + southLaneY) / 2;
        if (!hasHorizCanal && midBridgeY > mainY + 2 && midBridgeY < southLaneY - 2) {
            fillRect(t, vertCanalX, midBridgeY, vertCanalX + 1, midBridgeY, TT_BRIDGE);
        }
        // Re-bridge intersecting horizontal canal cleanly to form a central 4-bridge stone island!
        if (layout == TL_TWIN_ISLANDS && hasHorizCanal) {
            int ix0 = vertCanalX - 1, ix1 = vertCanalX + 2;
            int iy0 = horizCanalY - 1, iy1 = horizCanalY + 2;
            fillRect(t, ix0 - 1, iy0 - 1, ix1 + 1, iy1 + 1, TT_WATER);
            fillRect(t, ix0, iy0, ix1, iy1, TT_COBBLE);
            // 4 wooden arched bridges connecting the stone island to all 4 quarters!
            fillRect(t, vertCanalX, iy0 - 1, vertCanalX + 1, iy0 - 1, TT_BRIDGE);
            fillRect(t, vertCanalX, iy1 + 1, vertCanalX + 1, iy1 + 1, TT_BRIDGE);
            fillRect(t, ix0 - 1, horizCanalY, ix0 - 1, horizCanalY + 1, TT_BRIDGE);
            fillRect(t, ix1 + 1, horizCanalY, ix1 + 1, horizCanalY + 1, TT_BRIDGE);
            addPropSafe(t, TP_FLOWERBED, ix0, iy0, false);
            addPropSafe(t, TP_FLOWERBED, ix1, iy0, false);
            addPropSafe(t, TP_TORCH, ix0, iy1, false);
            addPropSafe(t, TP_TORCH, ix1, iy1, false);
            addPropSafe(t, TP_STATUE, vertCanalX, horizCanalY, true);
        }
        addPropSafe(t, TP_TORCH, vertCanalX - 1, mainY - 1, false);
        addPropSafe(t, TP_TORCH, vertCanalX + 2, mainY - 1, false);
    }

    // 4. Open Cardinal Town Gates (South gate ALWAYS open!) framed by warm lantern posts
    std::uint8_t gmask = static_cast<std::uint8_t>(site.gateMask | 0x04u);
    if (gmask & 0x04u) { // South gate
        setTile(t, mainX, t.h - 1, TT_GATE_FLOOR);
        setTile(t, mainX + 1, t.h - 1, TT_GATE_FLOOR);
        t.gates.push_back(TownGate{2, mainX, t.h - 1, mainX, t.h - 3});
        addPropSafe(t, TP_GATE_POST, mainX - 1, t.h - 2, false);
        addPropSafe(t, TP_GATE_POST, mainX + 2, t.h - 2, false);
    }
    if (gmask & 0x01u) { // North gate
        setTile(t, mainX, 0, TT_GATE_FLOOR);
        setTile(t, mainX + 1, 0, TT_GATE_FLOOR);
        setTile(t, mainX, 1, TT_GATE_FLOOR);
        setTile(t, mainX + 1, 1, TT_GATE_FLOOR);
        t.gates.push_back(TownGate{0, mainX, 0, mainX, 3});
        addPropSafe(t, TP_GATE_POST, mainX - 1, 2, false);
        addPropSafe(t, TP_GATE_POST, mainX + 2, 2, false);
    }
    if (gmask & 0x08u) { // West gate
        setTile(t, 0, mainY, TT_GATE_FLOOR);
        setTile(t, 0, mainY + 1, TT_GATE_FLOOR);
        t.gates.push_back(TownGate{3, 0, mainY, 2, mainY});
        addPropSafe(t, TP_GATE_POST, 1, mainY - 1, false);
        addPropSafe(t, TP_GATE_POST, 1, mainY + 2, false);
    }
    if (gmask & 0x02u) { // East gate
        setTile(t, t.w - 1, mainY, TT_GATE_FLOOR);
        setTile(t, t.w - 1, mainY + 1, TT_GATE_FLOOR);
        t.gates.push_back(TownGate{1, t.w - 1, mainY, t.w - 3, mainY});
        addPropSafe(t, TP_GATE_POST, t.w - 2, mainY - 1, false);
        addPropSafe(t, TP_GATE_POST, t.w - 2, mainY + 2, false);
    }

    t.spawnTx = mainX;
    t.spawnTy = t.h - 3;

    // 5. Plaza Landmarks — varied cohesive centerpieces (roofed wishing well,
    //    tiered limestone fountain, or sunlit spring basin), all interactive!
    //    variant: 0 = well.png, 1 = fountain.png, 2 = tidewell.png
    std::uint8_t wellVar = 0;
    if (t.isStartTown) {
        wellVar = 0; // Elmswick: classic terracotta-roofed wishing well!
    } else if (layout == TL_MARKET_BOULEVARD || layout == TL_ACROPOLIS ||
               layout == TL_HORIZ_CANAL || t.tier == TIER_CITY) {
        wellVar = 1; // Tiered sparkling limestone plaza fountain
    } else if (layout == TL_LAKESIDE_COVE || layout == TL_RING_PARK || layout == TL_TWIN_ISLANDS) {
        wellVar = ((t.townSeed & 1u) ? 2 : 1); // Spring basin or fountain
    } else if (layout == TL_VERT_CANAL) {
        wellVar = ((t.townSeed & 1u) ? 2 : 0);
    } else {
        wellVar = 0; // Hamlets, crossroads, stepped terrace, forest glade: cozy roofed well
    }

    auto addDryPlaza = [&](TownPropKind pk, int x, int y, bool solid, std::uint8_t var = 0) -> bool {
        TownTileKind tk = townTileAt(t, x, y);
        if (tk == TT_WATER || tk == TT_BRIDGE) return false;
        if (hasVertCanal && x >= vertCanalX - 1 && x <= vertCanalX + 2) return false;
        addPropSafe(t, pk, x, y, solid, var);
        return true;
    };
    int wellX = (layout == TL_MARKET_BOULEVARD || layout == TL_ACROPOLIS) ? (mainX - 2) : px0;
    if (!addDryPlaza(TP_WELL, wellX, py1, true, wellVar))
        addDryPlaza(TP_WELL, mainX + 2, py1, true, wellVar);
    if (!addDryPlaza(TP_NOTICEBOARD, px1, py1, true))
        addDryPlaza(TP_NOTICEBOARD, mainX - 1, py1, true);
    addDryPlaza(TP_TORCH, px0, py0, false);
    addDryPlaza(TP_TORCH, px1, py0, false);
    if (t.tier != TIER_HAMLET) {
        addDryPlaza(TP_FLOWERBED, px0 - 1, py1, false);
        addDryPlaza(TP_FLOWERBED, px1 + 1, py1, false);
        addDryPlaza(TP_BENCH, px0 - 2, py1, true);
        addDryPlaza(TP_BENCH, px1 + 2, py1, true);
        if (t.borderStyle == 1 || t.isStartTown) {
            addDryPlaza(TP_HEDGE_FLOWER, px0 - 1, py0, true);
            addDryPlaza(TP_HEDGE_FLOWER, px1 + 1, py0, true);
        }
    }

    // 6. Define Structured Non-Overlapping Building Lots (computed around mainX & any vertical canal!)
    std::vector<LotSlot> northLots;
    std::vector<LotSlot> southLots;
    northLots.reserve(10);
    southLots.reserve(10);

    int nYBase = (t.tier == TIER_HAMLET) ? 7 : ((t.tier == TIER_TOWN) ? 8 : 9);
    int sYBase = southLaneY - 2;

    if (t.isStartTown) {
        northLots = {
            {3,  6, nYBase, true, 6},
            {10, 5, nYBase, true, 5},
            {16, 5, nYBase, true, 5},
            {27, 5, nYBase, true, 5},
            {33, 5, nYBase, true, 5},
            {39, 6, nYBase, true, 6}
        };
        southLots = {
            {3,  6, sYBase, false, 6},
            {10, 5, sYBase, false, 5},
            {16, 5, sYBase, false, 5},
            {27, 5, sYBase, false, 5},
            {33, 5, sYBase, false, 5},
            {39, 6, sYBase, false, 6}
        };
    } else {
        // Dynamically pack clean non-overlapping lots into the open horizontal bands
        // around mainX (boulevard), vertCanalX (river canal), and any lakeside cove!
        auto colBlocked = [&](int x, bool isNorth) {
            int pad = (layout == TL_FOREST_GLADE) ? 4 : 3;
            if (x < pad || x > t.w - 1 - pad) return true;
            if (x >= mainX - 1 && x <= mainX + 2) return true;
            if (hasVertCanal && x >= vertCanalX - 1 && x <= vertCanalX + 2) return true;
            if (hasCove && !isNorth && x >= coveX0 - 2 && x <= coveX1 + 1) return true;
            return false;
        };
        auto packRow = [&](std::vector<LotSlot>& out, int baseY, bool isNorth, int maxSlots, int minW, int prefW) {
            // Find contiguous free column spans [s0, s1]
            int x = 3;
            std::vector<std::pair<int, int>> spans;
            while (x <= t.w - 4) {
                while (x <= t.w - 4 && colBlocked(x, isNorth)) ++x;
                int s0 = x;
                while (x <= t.w - 4 && !colBlocked(x, isNorth)) ++x;
                int s1 = x - 1;
                if (s1 - s0 + 1 >= minW) spans.push_back({s0, s1});
            }
            for (const auto& sp : spans) {
                int cur = sp.first;
                while (cur + minW - 1 <= sp.second && (int)out.size() < maxSlots) {
                    int rem = sp.second - cur + 1;
                    int w = prefW;
                    if (rem < w) w = rem;
                    else if (rem >= minW + 1 + minW && rem < prefW + 1 + minW) w = minW;
                    if (w > 7) w = 7;
                    int ly = baseY;
                    if (layout == TL_STEPPED_TERRACE || layout == TL_FOREST_GLADE) {
                        // Organic staggered terrace / clearing heights! Doorsteps drop cleanly to lane.
                        int step = ((int)out.size() & 1) ? -1 : 1;
                        if (isNorth) ly = std::max(6, std::min(mainY - 2, baseY + step));
                        else ly = std::max(mainY + 7, std::min(southLaneY - 1, baseY - ((int)out.size() & 1)));
                    } else if ((layout == TL_ACROPOLIS || layout == TL_MARKET_BOULEVARD) && isNorth) {
                        // Slightly prouder setback around the grand courtyard / bazaar
                        if (cur + w >= px0 && cur <= px1) ly = std::max(6, baseY - 1);
                    }
                    out.push_back({cur, w, ly, isNorth, w});
                    cur += w + 1;
                }
            }
            // Also keep jitter across remaining slack inside each span
            for (std::size_t i = 0; i < out.size(); ++i) {
                int lo = (i > 0 && out[i - 1].x0 + out[i - 1].width < out[i].x0 + 1)
                       ? out[i - 1].x0 + out[i - 1].width + 1 : 3;
                int hi = (i + 1 < out.size()) ? out[i + 1].x0 - out[i].width - 1 : (t.w - 3 - out[i].width);
                int want = out[i].x0 + rng.range(-1, 1);
                if (want >= lo && want <= hi) {
                    bool ok = true;
                    for (int cx = want; cx < want + out[i].width; ++cx)
                        if (colBlocked(cx, isNorth)) { ok = false; break; }
                    if (ok) out[i].x0 = want;
                }
            }
        };
        int maxSlots = (t.tier == TIER_HAMLET) ? 4 : 6;
        int minW = (t.tier == TIER_CITY) ? 6 : 5;
        int prefW = (t.tier == TIER_CITY) ? 7 : 6;
        packRow(northLots, nYBase, true, maxSlots, minW, prefW);
        packRow(southLots, sYBase, false, maxSlots, minW, prefW);

        // Fallback guarantee: always keep at least 2 north slots & 1 dry south slot
        if (northLots.size() < 2) {
            northLots = { {3, 5, nYBase, true, 5}, {t.w - 8, 5, nYBase, true, 5} };
        }
        if (southLots.empty()) {
            int sx = (hasCove && !coveEast) ? (t.w - 9) : 3;
            southLots = { {sx, 5, sYBase, false, 5} };
        }
    }

    // 7. Assign Required Civic Buildings + Houses deterministically with seed variation
    int houseCounter = 0;
    auto pickHouseKind = [&]() -> TownBuildingKind {
        return static_cast<TownBuildingKind>(TB_HOUSE0 + rng.range(0, 4));
    };

    // Build north-row roster (civic heart of town!)
    std::vector<TownBuildingKind> northRoster;
    if (t.tier == TIER_HAMLET) {
        northRoster = { TB_SHOP, TB_INN, pickHouseKind(), pickHouseKind() };
    } else if (t.tier == TIER_TOWN) {
        northRoster = { TB_SHOP, TB_INN, TB_MANOR, TB_TEMPLE, TB_SMITHY, pickHouseKind() };
    } else {
        northRoster = { TB_CASTLE, TB_MANOR, TB_TEMPLE, TB_SHOP, TB_INN, TB_SMITHY };
    }

    // Deterministic Fisher-Yates shuffle on non-start towns (and keep Castle on widest slot!)
    std::vector<TownBuildingKind> southCivics;
    if (!t.isStartTown) {
        for (int i = static_cast<int>(northRoster.size()) - 1; i > 0; --i) {
            int j = rng.range(0, i);
            std::swap(northRoster[i], northRoster[j]);
        }
        // If north row has fewer lots than required civic buildings (e.g. canal town),
        // spill overflow civic buildings onto south-side lots (just like Lufia II Elcid!)
        while (northRoster.size() > northLots.size()) {
            southCivics.push_back(northRoster.back());
            northRoster.pop_back();
        }
        // Even when all fit north, organically move 1-2 civic shops/inns south in half of towns
        // so towns never feel like identical "all civic north, all houses south" strips!
        if (t.tier != TIER_HAMLET && southLots.size() >= 3 && northRoster.size() >= 4 &&
            (layout == TL_VERT_CANAL || layout == TL_STEPPED_TERRACE || layout == TL_RING_PARK || rng.range(0, 1) == 0)) {
            int swaps = (southCivics.empty() && rng.range(0, 1) == 0) ? 2 : 1;
            for (int sw = 0; sw < swaps && (int)southCivics.size() < (int)southLots.size() - 1; ++sw) {
                for (std::size_t k = 0; k < northRoster.size(); ++k) {
                    if (northRoster[k] == TB_SHOP || northRoster[k] == TB_INN || northRoster[k] == TB_SMITHY) {
                        southCivics.push_back(northRoster[k]);
                        northRoster[k] = pickHouseKind();
                        break;
                    }
                }
            }
        }
        // If City, ensure TB_CASTLE sits in the widest north slot
        if (t.tier == TIER_CITY) {
            // Pull castle back into northRoster if it spilled
            for (std::size_t k = 0; k < southCivics.size(); ++k) {
                if (southCivics[k] == TB_CASTLE && !northRoster.empty()) {
                    std::swap(southCivics[k], northRoster[0]);
                }
            }
            std::size_t bestSlot = 0;
            for (std::size_t s = 1; s < northLots.size(); ++s)
                if (northLots[s].width > northLots[bestSlot].width) bestSlot = s;
            for (std::size_t i = 0; i < northRoster.size(); ++i) {
                if (northRoster[i] == TB_CASTLE && bestSlot < northRoster.size()) {
                    std::swap(northRoster[i], northRoster[bestSlot]);
                    break;
                }
            }
        }
    } else {
        // Elmswick iconic arrangement: Shop, Inn, Elder's Hall (left of plaza) |
        // Sanctuary, Smithy, Weaver's Cottage (right of plaza)
        northRoster = { TB_SHOP, TB_INN, TB_MANOR, TB_TEMPLE, TB_SMITHY, TB_HOUSE0 };
    }

    for (std::size_t i = 0; i < northLots.size() && i < northRoster.size(); ++i) {
        placeBuildingInLot(t, northLots[i], northRoster[i], mainY, houseCounter, t.isStartTown);
    }

    // South-row lots: any spilled/swapped civic buildings + cottages + garden/market/park
    std::vector<int> southRoles;
    if (t.tier == TIER_HAMLET) {
        southRoles = { -1, 0, 1, 2 }; // 1 cottage, 1 turnip garden, 1 market, 1 park
    } else if (t.isStartTown) {
        // Elmswick south row: Cottage, Turnip Garden, Market, Cottage, Cottage, Park
        southRoles = { -1, 0, 1, -1, -1, 2 };
    } else {
        // Town/City: cottages + garden + market + park
        southRoles = { -1, -1, -1, 0, 1, 2 };
    }
    if (!t.isStartTown) {
        for (int i = static_cast<int>(southRoles.size()) - 1; i > 0; --i) {
            int j = rng.range(0, i);
            std::swap(southRoles[i], southRoles[j]);
        }
    }

    std::size_t scIdx = 0;
    for (std::size_t i = 0; i < southLots.size(); ++i) {
        if (scIdx < southCivics.size()) {
            placeBuildingInLot(t, southLots[i], southCivics[scIdx++], southLaneY, houseCounter, t.isStartTown);
            continue;
        }
        int role = (i < southRoles.size()) ? southRoles[i] : -1;
        if (role < 0) {
            placeBuildingInLot(t, southLots[i], pickHouseKind(), southLaneY, houseCounter, t.isStartTown);
        } else {
            decorateOpenLot(t, southLots[i], role, rng);
        }
    }

    // 8. Lush Perimeter & Lawn Greenery: rounded tallgrass meadow patches + sculpted oaks,
    // pines, and flowering bushes placed strictly inside open pure-grass pockets (never
    // blocking roads, doors, gates, or building roof facades).
    TownPropKind edgeTree = (t.climate == OWC_SNOW) ? TP_PINE : TP_TREE;
    auto isPureGrassPocket = [&](int cx, int cy, int rad) {
        if (cx - rad < 1 || cy - rad < 2 || cx + rad >= t.w - 1 || cy + rad >= t.h - 2) return false;
        if (std::abs(cx - mainX) <= 2) return false;
        for (int dy = -rad; dy <= rad; ++dy) {
            for (int dx = -rad; dx <= rad; ++dx) {
                int nx = cx + dx, ny = cy + dy;
                TownTileKind k = townTileAt(t, nx, ny);
                if (k != TT_GRASS && k != TT_GRASS_DARK) return false;
                if (!townCellWalkable(t, nx, ny)) return false;
                if (townDoorAt(t, nx, ny) >= 0) return false;
            }
        }
        return true;
    };
    // Paint organic 2x2 / 3x2 rounded TT_GRASS_DARK meadow islands on open grass lawns
    for (int gy = 4; gy < t.h - 4; gy += 3) {
        for (int gx = 3; gx < t.w - 4; gx += 4) {
            if ((owHash2(gx, gy, t.townSeed ^ 0x67A55u) % 3u) != 0u) continue;
            if (!isPureGrassPocket(gx, gy, 1)) continue;
            int pw = (owHash2(gx, gy, t.townSeed ^ 1u) & 1u) ? 3 : 2;
            int ph = 2;
            for (int dy = 0; dy < ph; ++dy)
                for (int dx = 0; dx < pw; ++dx)
                    if (townInBounds(t, gx + dx, gy + dy) &&
                        townTileAt(t, gx + dx, gy + dy) == TT_GRASS &&
                        townCellWalkable(t, gx + dx, gy + dy))
                        t.tiles[static_cast<std::size_t>(gy + dy) * t.w + (gx + dx)] = TT_GRASS_DARK;
        }
    }
    int decoCandidates[10][2] = {
        {2, 3}, {t.w - 3, 3}, {2, t.h - 3}, {t.w - 3, t.h - 3},
        {mainX - 3, 3}, {mainX + 4, 3},
        {2, mainY - 3}, {t.w - 3, mainY - 3},
        {2, mainY + 4}, {t.w - 3, mainY + 4}
    };
    for (int i = 0; i < 10; ++i) {
        int tx = decoCandidates[i][0], ty = decoCandidates[i][1];
        if (townCellWalkable(t, tx, ty) &&
            (townTileAt(t, tx, ty) == TT_GRASS || townTileAt(t, tx, ty) == TT_GRASS_DARK) &&
            townDoorAt(t, tx, ty) < 0 && std::abs(tx - mainX) > 2) {
            TownPropKind pk = (i == 4 || i == 5) ? TP_BUSH : ((i & 1) && t.climate != OWC_SAND ? TP_PINE : edgeTree);
            addPropSafe(t, pk, tx, ty, true, static_cast<std::uint8_t>(i % 3));
        }
    }
    // Scatter spaced lawn trees & bushes strictly inside wide clear grass pockets
    // (avoiding south building roofs directly beneath).
    for (int ly = mainY + 3; ly <= t.h - 6; ly += 2) {
        for (int lx = 4; lx <= t.w - 5; lx += 5) {
            uint32_t lh = owHash2(lx, ly, t.townSeed ^ 0x77EE5u);
            if ((lh % 3u) != 0u) continue;
            if (!isPureGrassPocket(lx, ly, 1)) continue;
            // Don't obscure a building right north of this tile
            bool nearBld = false;
            for (const auto& b : t.buildings) {
                if (std::abs(lx - b.tx) <= (b.w / 2 + 1) && ly >= b.ty - 3 && ly <= b.ty + 2) {
                    nearBld = true; break;
                }
            }
            if (nearBld) continue;
            TownPropKind pk = ((lh / 3u) % 3u == 0u) ? TP_BUSH : (((lh / 9u) & 1u) ? edgeTree : TP_PINE);
            addPropSafe(t, pk, lx, ly, true, static_cast<std::uint8_t>(lh % 3u));
        }
    }

    // 8a. Lush organic Lufia II perimeter border props along the non-walkable edge
    //     (replaces the old dark grey castle stone box walls!)
    auto isNearGateGap = [&](int x, int y) {
        for (const auto& g : t.gates) {
            if (g.dir == 0 && y <= 1 && x >= g.tx - 1 && x <= g.tx + 2) return true;
            if (g.dir == 2 && y >= t.h - 2 && x >= g.tx - 1 && x <= g.tx + 2) return true;
            if (g.dir == 3 && x <= 1 && y >= g.ty - 1 && y <= g.ty + 2) return true;
            if (g.dir == 1 && x >= t.w - 2 && y >= g.ty - 1 && y <= g.ty + 2) return true;
        }
        if (hasVertCanal && (x == vertCanalX || x == vertCanalX + 1)) return true;
        if (hasHorizCanal && (y == horizCanalY || y == horizCanalY + 1)) return true;
        if (hasCove && x >= coveX0 && x <= coveX1 && y >= coveY0 && y <= coveY1) return true;
        return false;
    };
    auto addBorderProp = [&](int x, int y, bool horizEdge) {
        if (isNearGateGap(x, y)) return;
        std::uint32_t bh = owHash2(x, y, t.townSeed ^ 0xB07DE7u);
        std::uint8_t var = static_cast<std::uint8_t>(bh % 3u);
        if (t.borderStyle == 0) {
            // Woodland treeline: layered oaks, pines & biome-matched shrubs/hedges
            if (horizEdge) {
                if ((x % 2) == 0)
                    addPropSafe(t, ((bh & 3u) == 0u && t.climate != OWC_SAND) ? TP_PINE : edgeTree, x, y, false, var);
                else if (t.climate == OWC_SNOW)
                    addPropSafe(t, (bh & 1u) ? TP_ROCK : TP_PINE, x, y, false, var);
                else if ((bh % 3u) == 0u)
                    addPropSafe(t, TP_BUSH, x, y, false, static_cast<std::uint8_t>(bh & 1u));
                else
                    addPropSafe(t, (bh & 4u) ? TP_HEDGE_FLOWER : TP_HEDGE, x, y, false);
            } else {
                if ((y % 2) == 0)
                    addPropSafe(t, ((bh & 1u) && t.climate != OWC_SAND) ? TP_PINE : edgeTree, x, y, false, var);
                else if (t.climate == OWC_SNOW)
                    addPropSafe(t, TP_ROCK, x, y, false, var);
                else
                    addPropSafe(t, TP_BUSH, x, y, false, static_cast<std::uint8_t>(bh & 1u));
            }
        } else if (t.borderStyle == 1) {
            // Grand garden border: crisp trimmed flowering hedges punctuated by shade trees!
            bool cornerOrInterval = (horizEdge ? ((x % 6) == 0 || x == 0 || x == t.w - 1)
                                               : ((y % 5) == 0 || y == 1 || y == t.h - 1));
            if (cornerOrInterval)
                addPropSafe(t, ((bh & 2u) ? edgeTree : TP_PINE), x, y, false, var);
            else
                addPropSafe(t, ((bh % 3u) == 0u) ? TP_HEDGE_FLOWER : TP_HEDGE, x, y, false);
        } else if (t.borderStyle == 2) {
            // Rustic timber rail fence interspersed with corner trees & garden shrubs
            bool postTree = (horizEdge ? ((x % 5) == 0 || x == 0 || x == t.w - 1)
                                       : ((y % 4) == 0 || y == 1 || y == t.h - 1));
            if (postTree)
                addPropSafe(t, (t.climate == OWC_SAND && (bh & 1u)) ? TP_ROCK : edgeTree, x, y, false, var);
            else if (horizEdge)
                addPropSafe(t, ((bh % 4u) == 0u) ? TP_BUSH : TP_FENCE_H, x, y, false, static_cast<std::uint8_t>(bh & 1u));
            else
                addPropSafe(t, ((bh % 2u) == 0u) ? TP_FENCE_POST : TP_BUSH, x, y, false, static_cast<std::uint8_t>(bh & 1u));
        } else {
            // Natural biome rocks, alpine pines / desert oasis boulders & shrubs
            if ((bh % 3u) == 0u)
                addPropSafe(t, TP_ROCK, x, y, false, var);
            else if ((bh % 3u) == 1u)
                addPropSafe(t, (t.climate == OWC_SAND) ? TP_BUSH : ((bh & 4u) ? edgeTree : TP_PINE), x, y, false, var);
            else if (horizEdge && t.climate == OWC_SAND)
                addPropSafe(t, TP_FENCE_H, x, y, false);
            else
                addPropSafe(t, (t.climate == OWC_SNOW) ? edgeTree : TP_ROCK, x, y, false, var);
        }
    };
    for (int x = 0; x < t.w; ++x) {
        addBorderProp(x, 1, true);
        addBorderProp(x, t.h - 1, true);
    }
    for (int y = 2; y < t.h - 1; ++y) {
        addBorderProp(0, y, false);
        addBorderProp(t.w - 1, y, false);
    }
    // Rounded woodland corner groves for TL_FOREST_GLADE!
    if (layout == TL_FOREST_GLADE) {
        int r = (t.tier == TIER_HAMLET) ? 3 : 4;
        for (int cy = 2; cy < t.h - 1; ++cy) {
            for (int cx = 1; cx < t.w - 1; ++cx) {
                int dx = std::min(cx - 1, (t.w - 2) - cx);
                int dy = std::min(cy - 2, (t.h - 2) - cy);
                if (dx + dy < r && townCellWalkable(t, cx, cy) &&
                    townTileAt(t, cx, cy) == TT_GRASS && townDoorAt(t, cx, cy) < 0 &&
                    !isNearGateGap(cx, cy)) {
                    setTile(t, cx, cy, TT_GRASS_DARK);
                    if (((cx + cy) & 1) == 0)
                        addPropSafe(t, ((cx * 3 + cy) & 2) ? edgeTree : TP_PINE, cx, cy, true,
                                    static_cast<std::uint8_t>((cx + cy) % 3));
                    else if (dx + dy == r - 1)
                        addPropSafe(t, TP_BUSH, cx, cy, false, static_cast<std::uint8_t>(cx & 1));
                }
            }
        }
    }

    // Populate colorful bazaar stalls AFTER buildings on TL_MARKET_BOULEVARD (keeping lanes/doors open!)
    if (layout == TL_MARKET_BOULEVARD) {
        int sIdx = 0;
        for (int mx = 5; mx <= t.w - 6; mx += 3) {
            if (mx >= px0 - 1 && mx <= px1 + 1) continue;
            // Place south-apron stalls along mainY+2 only where clear of buildings, doors & vertical lanes
            if (townTileAt(t, mx, mainY + 2) == TT_COBBLE &&
                townCellWalkable(t, mx, mainY + 2) &&
                townDoorAt(t, mx, mainY + 2) < 0 &&
                townDoorAt(t, mx, mainY + 1) < 0 &&
                std::abs(mx - mainX) > 2) {
                TownPropKind stall = (sIdx % 3 == 0) ? TP_MARKET_FLOWERS_RED
                                   : ((sIdx % 3 == 1) ? TP_MARKET_FLOWERS_ORANGE : TP_MARKET_SACKS);
                addPropSafe(t, stall, mx, mainY + 2, true);
                if (mx + 1 < px0 - 1 || mx + 1 > px1 + 1) {
                    if (townCellWalkable(t, mx + 1, mainY + 2) && townDoorAt(t, mx + 1, mainY + 2) < 0)
                        addPropSafe(t, (sIdx & 1) ? TP_BARREL : TP_CRATE, mx + 1, mainY + 2, true);
                }
                ++sIdx;
            }
            // Also place occasional decorative crates/stalls on north bazaar edge mainY-1 between doorways
            if ((mx % 6) == 1 && townTileAt(t, mx, mainY - 1) == TT_COBBLE &&
                townCellWalkable(t, mx, mainY - 1) &&
                townDoorAt(t, mx, mainY - 1) < 0 &&
                townDoorAt(t, mx - 1, mainY - 1) < 0 &&
                townDoorAt(t, mx + 1, mainY - 1) < 0 &&
                townDoorAt(t, mx, mainY - 2) < 0) {
                TownPropKind nStall = ((sIdx & 1) == 0) ? TP_MARKET_FLOWERS_ORANGE : TP_MARKET_FLOWERS_RED;
                addPropSafe(t, nStall, mx, mainY - 1, true);
            }
        }
    }

    // 8b. Pit lane: park machines cleanly along outer paddock bay aprons near
    // the gates/flanks so central mainX/mainY spawn avenues, centerpiece & doorways stay wide open.
    {
        auto pitSpotOk = [&](int tx, int ty) {
            if (!townInBounds(t, tx, ty)) return false;
            TownTileKind k = townTileAt(t, tx, ty);
            if (k != TT_COBBLE && k != TT_ROAD) return false;
            if (!townCellWalkable(t, tx, ty)) return false;
            if (townDoorAt(t, tx, ty) >= 0) return false;
            if (townGateAt(t, tx, ty) >= 0) return false;
            if (std::abs(tx - t.spawnTx) <= 3 && std::abs(ty - t.spawnTy) <= 2) return false;
            for (const auto& pr : t.props) {
                if (pr.kind == TP_WELL && std::abs(pr.tx - tx) <= 2 && std::abs(pr.ty - ty) <= 2)
                    return false;
            }
            return true;
        };
        int carCount = (t.tier == TIER_HAMLET) ? 1 : (t.tier == TIER_CITY ? 3 : 2);
        int avenueXs[4] = { mainX - 13, mainX + 13, mainX - 9, mainX + 9 };
        int placed = 0;
        std::vector<std::pair<int, int>> carTiles;
        auto bayClear = [&](int tx, int ty) {
            for (auto& c : carTiles)
                if (std::abs(c.first - tx) <= 3 && std::abs(c.second - ty) <= 1) return false;
            return true;
        };
        for (int i = 0; i < 4 && placed < carCount; ++i) {
            int tx = avenueXs[i];
            int ty = mainY + 1; // outer south curb bay, leaving main north walking lane wide open
            if (!pitSpotOk(tx, ty) || !bayClear(tx, ty)) continue;
            int carIdx = rng.range(0, 5);
            addPropSafe(t, TP_CAR, tx, ty, true,
                        static_cast<std::uint8_t>(carIdx * 2 + 1)); // east-west
            carTiles.push_back({ tx, ty });
            ++placed;
            if (pitSpotOk(tx - 2, ty) && rng.range(0, 1) == 0)
                addPropSafe(t, TP_CONE, tx - 2, ty, false);
        }
        // One neatly tucked south-gate boulevard car off to the side
        if (t.tier != TIER_HAMLET) {
            int tx = mainX + 1;
            int ty = std::min(t.h - 4, mainY + 7);
            if (pitSpotOk(tx, ty) && bayClear(tx, ty)) {
                int carIdx = rng.range(0, 5);
                addPropSafe(t, TP_CAR, tx, ty, true,
                            static_cast<std::uint8_t>(carIdx * 2 + 0));
                if (pitSpotOk(tx + 1, ty))
                    addPropSafe(t, TP_TIRES, tx + 1, ty, true);
            }
        }
    }

    // Precompute BFS reachability from spawn so hidden chests & NPCs NEVER land in enclosed
    // woodland pockets, across coves, or behind props!
    std::vector<std::uint8_t> spawnVis(static_cast<std::size_t>(t.w) * static_cast<std::size_t>(t.h), 0);
    {
        std::queue<std::pair<int, int>> bq;
        if (townCellWalkable(t, t.spawnTx, t.spawnTy)) {
            spawnVis[static_cast<std::size_t>(t.spawnTy) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(t.spawnTx)] = 1;
            bq.push({t.spawnTx, t.spawnTy});
        }
        static const int kDx4[4] = { 1, -1, 0, 0 };
        static const int kDy4[4] = { 0, 0, 1, -1 };
        while (!bq.empty()) {
            auto [bx, by] = bq.front();
            bq.pop();
            for (int d = 0; d < 4; ++d) {
                int nx = bx + kDx4[d], ny = by + kDy4[d];
                if (!townInBounds(t, nx, ny)) continue;
                std::size_t idx = static_cast<std::size_t>(ny) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(nx);
                if (spawnVis[idx] || !townCellWalkable(t, nx, ny)) continue;
                spawnVis[idx] = 1;
                bq.push({nx, ny});
            }
        }
    }
    auto isSpawnReach = [&](int x, int y) -> bool {
        if (!townInBounds(t, x, y)) return false;
        return spawnVis[static_cast<std::size_t>(y) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(x)] != 0;
    };

    // 9. Hidden Town Chests (1 in Hamlet, 2 in Town, 3 in City) — classic Lufia II town loot!
    const int chestCount = (t.tier == TIER_HAMLET) ? 1 : (t.tier == TIER_TOWN ? 2 : 3);
    int chestSpots[4][2] = {
        {2, 4},
        {t.w - 3, 4},
        {3, t.h - 3},
        {t.w - 4, t.h - 3}
    };
    for (int i = 0; i < chestCount; ++i) {
        int cx = chestSpots[i][0];
        int cy = chestSpots[i][1];
        bool okChest = isSpawnReach(cx, cy) && townDoorAt(t, cx, cy) < 0 && townGateAt(t, cx, cy) < 0;
        // Spiral outward to nearest reachable dry tile if occupied or cornered by grove/cove
        for (int r = 1; r <= 5 && !okChest; ++r) {
            for (int dy = -r; dy <= r && !okChest; ++dy) {
                for (int dx = -r; dx <= r && !okChest; ++dx) {
                    int nx = chestSpots[i][0] + dx, ny = chestSpots[i][1] + dy;
                    if (!isSpawnReach(nx, ny)) continue;
                    if (townDoorAt(t, nx, ny) >= 0 || townGateAt(t, nx, ny) >= 0) continue;
                    if (nx == t.spawnTx && ny == t.spawnTy) continue;
                    bool dup = false;
                    for (const auto& ec : t.chests) if (ec.tx == nx && ec.ty == ny) dup = true;
                    if (dup) continue;
                    cx = nx; cy = ny; okChest = true;
                }
            }
        }
        if (!okChest) continue;

        TownChest ch;
        ch.id = (static_cast<std::uint64_t>(t.townSeed) << 32) | static_cast<std::uint64_t>(0xC000u + i);
        ch.tx = cx;
        ch.ty = cy;
        std::uint32_t lh = owHash2(cx, cy, t.townSeed ^ 0x1007u);
        if ((lh % 3u) == 0u) {
            ch.item = -1;
            ch.gil = 25 + t.dangerTier * 20 + static_cast<int>(lh % 30u);
        } else {
            // ItemId indices in game.hpp: 0=Potion, 6=Antidote, 3=Ether, 1=Hi-Potion, 7=Remedy, 8=Phoenix Down
            static const int kItems[6] = { 0, 6, 3, 1, 7, 8 };
            ch.item = kItems[(lh >> 4) % (t.dangerTier >= 3 ? 6u : 3u)];
            ch.amount = 1;
        }
        t.chests.push_back(ch);
    }

    // 10. Populate Living Town NPCs
    auto addNpc = [&](TownNpcArchetype arch, int tx, int ty, int spriteVar, int questId, const std::string& name) {
        // Find nearest spawn-reachable non-door tile within radius 4
        int bestX = tx, bestY = ty;
        bool ok = false;
        for (int r = 0; r <= 4 && !ok; ++r) {
            for (int dy = -r; dy <= r && !ok; ++dy) {
                for (int dx = -r; dx <= r && !ok; ++dx) {
                    int nx = tx + dx, ny = ty + dy;
                    if (!isSpawnReach(nx, ny)) continue;
                    if (townDoorAt(t, nx, ny) >= 0) continue;
                    if (townGateAt(t, nx, ny) >= 0) continue;
                    bool clash = false;
                    for (const auto& ex : t.npcs)
                        if (ex.tx == nx && ex.ty == ny) { clash = true; break; }
                    if (clash) continue;
                    bestX = nx; bestY = ny; ok = true;
                }
            }
        }
        if (!ok) return;
        TownNpcSpec n;
        n.id = (static_cast<std::uint64_t>(t.townSeed) << 32) | static_cast<std::uint64_t>(t.npcs.size() + 1);
        n.archetype = arch;
        n.tx = bestX;
        n.ty = bestY;
        n.spriteVariant = spriteVar;
        n.questId = questId;
        n.name = name;
        t.npcs.push_back(n);
    };

    // South gate guard
    addNpc(TNPC_GUARD, mainX - 1, t.h - 3, 2, -1, "Gate Guard");
    if (t.tier != TIER_HAMLET)
        addNpc(TNPC_GUARD, mainX + 2, t.h - 3, 2, -1, "Town Watch");

    // Elder / Mayor in the town square (QuestId: 0=SLIMES, 1=LOCKET, 2=CROWN, 3=DEEP, 4=TIDE)
    addNpc(TNPC_ELDER, mainX + 1, mainY, 0, t.isStartTown ? 2 : -1,
           t.isStartTown ? "Elder Rowan" : ("Mayor of " + t.name));

    if (t.isStartTown) {
        // Core Elmswick story NPCs!
        addNpc(TNPC_FARMER,   12, southLaneY - 1, 3, 0, "Farmer Hale");
        addNpc(TNPC_VILLAGER, mainX - 2, mainY + 1, 1, 1, "Maren");
        addNpc(TNPC_VILLAGER, mainX + 9, mainY - 2, 5, 3, "Nell");
        addNpc(TNPC_FERRYMAN, mainX + 2, t.h - 5, 4, 4, "Ferryman Bel");
        addNpc(TNPC_CHILD,    mainX - 5, mainY + 1, 6, -1, "Pip");
        addNpc(TNPC_MERCHANT, mainX + 5, mainY,     4, -1, "Peddler");
    } else {
        static const char* kNames[8] = { "Hanna", "Corin", "Bram", "Lina", "Toby", "Sera", "Oswin", "Dora" };
        addNpc(TNPC_MERCHANT, mainX - 3, mainY + 1, 4, -1, "Market Vendor");
        addNpc(TNPC_VILLAGER, mainX + 4, mainY + 1, 1, -1, kNames[rng.range(0, 7)]);
        addNpc(TNPC_FARMER,   6,         southLaneY, 3, -1, kNames[rng.range(0, 7)]);
        addNpc(TNPC_CHILD,    mainX - 4, southLaneY, 6, -1, kNames[rng.range(0, 7)]);
        if (t.tier != TIER_HAMLET) {
            addNpc(TNPC_VILLAGER, t.w - 7, mainY,      5, -1, kNames[rng.range(0, 7)]);
            addNpc(TNPC_VILLAGER, t.w - 9, southLaneY, 1, -1, kNames[rng.range(0, 7)]);
        }
    }
    // Town animal (dog / cat / chicken)
    addNpc(TNPC_ANIMAL, mainX + 3, mainY + 2, rng.range(0, 2), -1, "Town Pet");

    return t;
}

TownDef townGenerateFromCoords(std::uint32_t worldSeed, int owTx, int owTy) {
    OwSiteInfo site;
    if (owSiteAtTile(worldSeed, owTx, owTy, site) && owIsSettlement(site.type)) {
        return townGenerate(worldSeed, site);
    }
    site.type = OWS_TOWN;
    site.tx = owTx;
    site.ty = owTy;
    site.gateMask = 0x0F;
    site.isStartTown = (owTx == 0 && owTy == 0);
    site.name = site.isStartTown ? "Elmswick" : owSettlementName(worldSeed, owTx, owTy, OWS_TOWN, OWC_TEMPERATE);
    return townGenerate(worldSeed, site);
}

bool townVerify(const TownDef& t, std::string* reason) {
    auto fail = [&](const std::string& msg) {
        if (reason) *reason = msg;
        return false;
    };

    if (t.w < 24 || t.h < 20) return fail("town dimensions too small");
    if (t.gates.empty()) return fail("town has no exit gates");
    if (t.buildings.size() < 4) return fail("town has fewer than 4 buildings");
    if (!townCellWalkable(t, t.spawnTx, t.spawnTy)) return fail("town spawn tile is blocked");

    // Verify required civic services exist
    bool hasShop = false, hasInn = false;
    for (const auto& b : t.buildings) {
        if (b.kind == TB_SHOP) hasShop = true;
        if (b.kind == TB_INN)  hasInn = true;
    }
    if (!hasShop || !hasInn) return fail("town missing required Shop or Inn");

    // Verify no two building solid footprints overlap
    for (std::size_t i = 0; i < t.buildings.size(); ++i) {
        const auto& a = t.buildings[i];
        int ax0 = a.tx - a.w / 2, ax1 = ax0 + a.w - 1;
        int ay0 = a.ty - a.h + 1, ay1 = a.ty;
        if (ax0 <= 0 || ax1 >= t.w - 1 || ay0 <= 1 || ay1 >= t.h - 2)
            return fail("building " + a.label + " clips perimeter wall");
        for (std::size_t j = i + 1; j < t.buildings.size(); ++j) {
            const auto& b = t.buildings[j];
            int bx0 = b.tx - b.w / 2, bx1 = bx0 + b.w - 1;
            int by0 = b.ty - b.h + 1, by1 = b.ty;
            if (ax0 <= bx1 && ax1 >= bx0 && ay0 <= by1 && ay1 >= by0)
                return fail("buildings overlap: " + a.label + " and " + b.label);
        }
    }

    // BFS flood-fill from spawn tile on walkable cells
    std::vector<std::uint8_t> vis(static_cast<std::size_t>(t.w) * static_cast<std::size_t>(t.h), 0);
    std::queue<std::pair<int, int>> q;
    auto mark = [&](int x, int y) {
        vis[static_cast<std::size_t>(y) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(x)] = 1;
        q.push({x, y});
    };
    mark(t.spawnTx, t.spawnTy);

    static const int kDx[4] = { 1, -1, 0, 0 };
    static const int kDy[4] = { 0, 0, 1, -1 };
    while (!q.empty()) {
        auto [x, y] = q.front();
        q.pop();
        for (int d = 0; d < 4; ++d) {
            int nx = x + kDx[d], ny = y + kDy[d];
            if (!townInBounds(t, nx, ny)) continue;
            std::size_t idx = static_cast<std::size_t>(ny) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(nx);
            if (vis[idx]) continue;
            if (!townCellWalkable(t, nx, ny)) continue;
            vis[idx] = 1;
            q.push({nx, ny});
        }
    }

    auto reachable = [&](int x, int y) {
        if (!townInBounds(t, x, y)) return false;
        return vis[static_cast<std::size_t>(y) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(x)] != 0;
    };

    // Every active gate threshold must be reachable
    for (const auto& g : t.gates) {
        if (!reachable(g.tx, g.ty) && !reachable(g.spawnTx, g.spawnTy))
            return fail("gate dir " + std::to_string(g.dir) + " unreachable from spawn");
    }

    // Every building doorstep must be reachable
    for (const auto& b : t.buildings) {
        if (!reachable(b.doorTx, b.doorTy))
            return fail("building door unreachable: " + b.label);
    }

    // Every NPC spawn must be reachable
    for (const auto& n : t.npcs) {
        if (!reachable(n.tx, n.ty))
            return fail("NPC unreachable: " + n.name);
    }

    // Every town chest must be reachable
    for (const auto& c : t.chests) {
        if (!reachable(c.tx, c.ty))
            return fail("town chest unreachable at (" + std::to_string(c.tx) + "," + std::to_string(c.ty) + ")");
    }

    return true;
}

} // namespace apfa
