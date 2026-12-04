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
        TL_CROSSROADS = 0,      // classic central square crossroad
        TL_VERT_CANAL = 1,      // Lufia II Elcid-style vertical river canal + twin bridges
        TL_RING_PARK = 2,       // loop boulevard wrapping lush central island pond & park
        TL_ACROPOLIS = 3,       // off-center grand civic courtyard + winding side lanes
        TL_HORIZ_CANAL = 4,     // Venetian E-W stone canal + 3 wide bridges
        TL_STEPPED_TERRACE = 5  // staggered organic building terraces + twin mini-plazas + pond
    };
    TownLayout layout = TL_CROSSROADS;
    if (!t.isStartTown) {
        if (t.tier == TIER_HAMLET) {
            static const TownLayout kHamletPool[4] = {
                TL_CROSSROADS, TL_VERT_CANAL, TL_RING_PARK, TL_STEPPED_TERRACE
            };
            layout = kHamletPool[rng.range(0, 3)];
        } else {
            layout = static_cast<TownLayout>(rng.range(0, 5));
        }
    }

    int mainX = 0;       // N-S boulevard left column (2 tiles wide: mainX, mainX+1)
    int mainY = 0;       // E-W main avenue top row (2 tiles tall: mainY, mainY+1)
    int southLaneY = 0;  // lower residential street row
    bool hasHorizCanal = false;
    int horizCanalY = 0;
    bool hasVertCanal = false;
    int vertCanalX = 0;

    if (t.tier == TIER_HAMLET) {
        t.w = (layout == TL_VERT_CANAL) ? 38 : 34;
        t.h = (layout == TL_RING_PARK || layout == TL_STEPPED_TERRACE) ? 26 : 22;
        mainX = (layout == TL_ACROPOLIS) ? 12 : (t.w / 2 - 1);
        mainY = (layout == TL_RING_PARK) ? 11 : 10;
        southLaneY = t.h - 3;
        if (layout == TL_VERT_CANAL) {
            hasVertCanal = true;
            vertCanalX = (rng.range(0, 1) == 0) ? (mainX + 3) : (mainX - 4);
        }
    } else if (t.tier == TIER_TOWN) {
        t.w = (layout == TL_VERT_CANAL) ? 52 : ((layout == TL_RING_PARK) ? 50 : 48);
        t.h = (layout == TL_HORIZ_CANAL) ? 34 : ((layout == TL_RING_PARK || layout == TL_STEPPED_TERRACE) ? 32 : 28);
        if (layout == TL_ACROPOLIS) {
            mainX = (rng.range(0, 1) == 0) ? 16 : (t.w - 18);
        } else if (layout == TL_CROSSROADS && !t.isStartTown) {
            mainX = t.w / 2 - 1 + rng.range(-2, 2);
        } else {
            mainX = t.w / 2 - 1;
        }
        mainY = (layout == TL_HORIZ_CANAL) ? 12 : ((layout == TL_RING_PARK) ? 12 : 12);
        southLaneY = t.h - 4;
        if (layout == TL_HORIZ_CANAL) {
            hasHorizCanal = true;
            horizCanalY = 18;
        } else if (layout == TL_VERT_CANAL) {
            hasVertCanal = true;
            vertCanalX = (rng.range(0, 1) == 0) ? (mainX + 3) : (mainX - 4);
        }
    } else {
        t.w = (layout == TL_VERT_CANAL) ? 60 : 56;
        t.h = (layout == TL_RING_PARK) ? 38 : 36;
        mainX = (layout == TL_ACROPOLIS) ? ((rng.range(0, 1) == 0) ? 19 : (t.w - 21)) : (t.w / 2 - 1);
        mainY = 13;
        southLaneY = t.h - 4;
        if (layout == TL_VERT_CANAL) {
            hasVertCanal = true;
            vertCanalX = (rng.range(0, 1) == 0) ? (mainX + 3) : (mainX - 4);
        } else if (layout == TL_HORIZ_CANAL || layout == TL_CROSSROADS) {
            hasHorizCanal = true;
            horizCanalY = 19;
        }
    }

    t.tiles.assign(static_cast<std::size_t>(t.w) * static_cast<std::size_t>(t.h), TT_GRASS);
    t.tileVar.resize(static_cast<std::size_t>(t.w) * static_cast<std::size_t>(t.h));
    for (int y = 0; y < t.h; ++y)
        for (int x = 0; x < t.w; ++x)
            t.tileVar[static_cast<std::size_t>(y) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(x)] =
                static_cast<std::uint8_t>(owHash2(x, y, t.townSeed ^ 0x51A1u) & 7u);

    // 2. Perimeter stone fortifications (2-row north wall for SNES 3/4 depth)
    for (int x = 0; x < t.w; ++x) {
        setTile(t, x, 0, TT_WALL_TOP);
        setTile(t, x, 1, TT_WALL_FACE);
        setTile(t, x, t.h - 1, TT_WALL_FACE);
    }
    for (int y = 1; y < t.h; ++y) {
        setTile(t, 0, y, TT_WALL_FACE);
        setTile(t, t.w - 1, y, TT_WALL_FACE);
    }
    // Corner turrets + ivy accents on temperate masonry
    addPropSafe(t, TP_TURRET, 0, 1, false);
    addPropSafe(t, TP_TURRET, t.w - 1, 1, false);
    addPropSafe(t, TP_TURRET, 0, t.h - 1, false);
    addPropSafe(t, TP_TURRET, t.w - 1, t.h - 1, false);
    if (t.climate == OWC_TEMPERATE) {
        for (int x = 4; x < t.w - 4; x += 7) {
            if (std::abs(x - mainX) > 3 && (owHash2(x, 1, t.townSeed) & 1u))
                addPropSafe(t, TP_WALL_IVY, x, 1, false);
        }
    }

    // 3. Street Spine, Archetype Waterways, Ring Park & Plazas
    TownTileKind street = (t.tier == TIER_HAMLET) ? TT_ROAD
                        : ((layout == TL_STEPPED_TERRACE && (t.townSeed & 1u)) ? TT_ROAD : TT_COBBLE);
    TownTileKind laneKind = (layout == TL_ACROPOLIS || layout == TL_HORIZ_CANAL) ? TT_COBBLE : TT_ROAD;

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
        // Connecting diagonal-stepped walkway to far quarter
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
            // Outer cobblestone ring road
            fillRect(t, rx0 - 1, ry0 - 1, rx1 + 1, ry1 + 1, TT_COBBLE);
            // Lush interior meadow island
            fillRect(t, rx0 + 1, ry0 + 1, rx1 - 1, ry1 - 1, TT_GRASS);
            // Scenic miniature pond in heart of island (bridged by N-S walkway!)
            int pondX0 = mainX - (t.tier == TIER_HAMLET ? 2 : 3);
            int pondX1 = mainX + 1 + (t.tier == TIER_HAMLET ? 2 : 3);
            int pondY0 = (ry0 + ry1) / 2 - 1;
            int pondY1 = (ry0 + ry1) / 2;
            fillRect(t, pondX0, pondY0, pondX1, pondY1, TT_WATER);
            fillRect(t, mainX, pondY0, mainX + 1, pondY1, TT_BRIDGE);
            // Keep N-S walk open right across the central park island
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
        // Secondary mid-town lane + scenic lily pond between the twin quarters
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
    } else {
        fillRect(t, px0, py0, px1, py1, TT_COBBLE);
    }

    // Ornamental horizontal stone canal with 3 wide wooden bridges (Cities & TL_HORIZ_CANAL Towns)
    if (hasHorizCanal) {
        fillRect(t, 1, horizCanalY, t.w - 2, horizCanalY + 1, TT_WATER);
        fillRect(t, mainX, horizCanalY, mainX + 1, horizCanalY + 1, TT_BRIDGE);
        fillRect(t, westWalk, horizCanalY, westWalk + 1, horizCanalY + 1, TT_BRIDGE);
        fillRect(t, eastWalk - 1, horizCanalY, eastWalk, horizCanalY + 1, TT_BRIDGE);
        // Stone quay promenade along north & south banks
        fillRect(t, 2, horizCanalY - 1, t.w - 3, horizCanalY - 1, TT_COBBLE);
        fillRect(t, 2, horizCanalY + 2, t.w - 3, horizCanalY + 2, TT_COBBLE);
        addPropSafe(t, TP_TORCH, mainX - 1, horizCanalY - 1, false);
        addPropSafe(t, TP_TORCH, mainX + 2, horizCanalY - 1, false);
    }

    // Lufia II Elcid-style vertical river canal with twin arched bridges & stone quays!
    if (hasVertCanal) {
        fillRect(t, vertCanalX, 2, vertCanalX + 1, t.h - 2, TT_WATER);
        // Narrow stone quays along both banks
        if (vertCanalX - 1 > 1) fillRect(t, vertCanalX - 1, 2, vertCanalX - 1, t.h - 2, TT_COBBLE);
        if (vertCanalX + 2 < t.w - 2) fillRect(t, vertCanalX + 2, 2, vertCanalX + 2, t.h - 2, TT_COBBLE);
        // Main avenue bridge & south lane bridge
        fillRect(t, vertCanalX, mainY, vertCanalX + 1, mainY + 1, TT_BRIDGE);
        fillRect(t, vertCanalX, southLaneY, vertCanalX + 1, southLaneY + 1, TT_BRIDGE);
        // Optional mid-canal pedestrian footbridge
        int midBridgeY = (mainY + southLaneY) / 2;
        if (midBridgeY > mainY + 2 && midBridgeY < southLaneY - 2) {
            fillRect(t, vertCanalX, midBridgeY, vertCanalX + 1, midBridgeY, TT_BRIDGE);
        }
        addPropSafe(t, TP_TORCH, vertCanalX - 1, mainY - 1, false);
        addPropSafe(t, TP_TORCH, vertCanalX + 2, mainY - 1, false);
    }

    // 4. Open Cardinal Town Gates (South gate ALWAYS open!)
    std::uint8_t gmask = static_cast<std::uint8_t>(site.gateMask | 0x04u);
    if (gmask & 0x04u) { // South gate
        setTile(t, mainX, t.h - 1, TT_GATE_FLOOR);
        setTile(t, mainX + 1, t.h - 1, TT_GATE_FLOOR);
        t.gates.push_back(TownGate{2, mainX, t.h - 1, mainX, t.h - 3});
        addPropSafe(t, TP_TORCH, mainX - 1, t.h - 2, false);
        addPropSafe(t, TP_TORCH, mainX + 2, t.h - 2, false);
    }
    if (gmask & 0x01u) { // North gate
        setTile(t, mainX, 0, TT_GATE_FLOOR);
        setTile(t, mainX + 1, 0, TT_GATE_FLOOR);
        setTile(t, mainX, 1, TT_GATE_FLOOR);
        setTile(t, mainX + 1, 1, TT_GATE_FLOOR);
        t.gates.push_back(TownGate{0, mainX, 0, mainX, 3});
        addPropSafe(t, TP_GATE_DOUBLE, mainX, 1, false);
        addPropSafe(t, TP_BANNER_SHORT, mainX - 1, 1, false);
        addPropSafe(t, TP_BANNER_SHORT, mainX + 2, 1, false);
    }
    if (gmask & 0x08u) { // West gate
        setTile(t, 0, mainY, TT_GATE_FLOOR);
        setTile(t, 0, mainY + 1, TT_GATE_FLOOR);
        t.gates.push_back(TownGate{3, 0, mainY, 2, mainY});
        addPropSafe(t, TP_TORCH, 1, mainY - 1, false);
    }
    if (gmask & 0x02u) { // East gate
        setTile(t, t.w - 1, mainY, TT_GATE_FLOOR);
        setTile(t, t.w - 1, mainY + 1, TT_GATE_FLOOR);
        t.gates.push_back(TownGate{1, t.w - 1, mainY, t.w - 3, mainY});
        addPropSafe(t, TP_TORCH, t.w - 2, mainY - 1, false);
    }

    t.spawnTx = mainX;
    t.spawnTy = t.h - 3;

    // 5. Plaza Landmarks (Well, Noticeboard, Benches, Lanterns — strictly on dry plaza
    //    tiles, never blocking canal bridges or north-row building facades!)
    auto addDryPlaza = [&](TownPropKind pk, int x, int y, bool solid) -> bool {
        TownTileKind tk = townTileAt(t, x, y);
        if (tk == TT_WATER || tk == TT_BRIDGE) return false;
        if (hasVertCanal && x >= vertCanalX - 1 && x <= vertCanalX + 2) return false;
        addPropSafe(t, pk, x, y, solid);
        return true;
    };
    if (!addDryPlaza(TP_WELL, px0, py1, true))
        addDryPlaza(TP_WELL, mainX + 2, py1, true);
    if (!addDryPlaza(TP_NOTICEBOARD, px1, py1, true))
        addDryPlaza(TP_NOTICEBOARD, mainX - 1, py1, true);
    addDryPlaza(TP_TORCH, px0, py0, false);
    addDryPlaza(TP_TORCH, px1, py0, false);
    if (t.tier != TIER_HAMLET) {
        addDryPlaza(TP_FLOWERBED, px0 - 1, py1, false);
        addDryPlaza(TP_FLOWERBED, px1 + 1, py1, false);
        addDryPlaza(TP_BENCH, px0 - 2, py1, true);
        addDryPlaza(TP_BENCH, px1 + 2, py1, true);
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
        // around mainX (boulevard) and vertCanalX (river canal + stone quays)!
        auto colBlocked = [&](int x) {
            if (x < 3 || x > t.w - 4) return true;
            if (x >= mainX - 1 && x <= mainX + 2) return true;
            if (hasVertCanal && x >= vertCanalX - 1 && x <= vertCanalX + 2) return true;
            return false;
        };
        auto packRow = [&](std::vector<LotSlot>& out, int baseY, bool isNorth, int maxSlots, int minW, int prefW) {
            // Find contiguous free column spans [s0, s1]
            int x = 3;
            std::vector<std::pair<int, int>> spans;
            while (x <= t.w - 4) {
                while (x <= t.w - 4 && colBlocked(x)) ++x;
                int s0 = x;
                while (x <= t.w - 4 && !colBlocked(x)) ++x;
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
                    if (layout == TL_STEPPED_TERRACE) {
                        // Organic staggered terrace heights! Doorsteps drop cleanly to the lane.
                        int step = ((int)out.size() & 1) ? -1 : 1;
                        if (isNorth) ly = std::max(6, std::min(mainY - 2, baseY + step));
                        else ly = std::max(mainY + 7, std::min(southLaneY - 1, baseY - ((int)out.size() & 1)));
                    } else if (layout == TL_ACROPOLIS && isNorth) {
                        // Slightly prouder setback around the grand acropolis courtyard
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
                        if (colBlocked(cx)) { ok = false; break; }
                    if (ok) out[i].x0 = want;
                }
            }
        };
        int maxSlots = (t.tier == TIER_HAMLET) ? 4 : 6;
        int minW = (t.tier == TIER_CITY) ? 6 : 5;
        int prefW = (t.tier == TIER_CITY) ? 7 : 6;
        packRow(northLots, nYBase, true, maxSlots, minW, prefW);
        packRow(southLots, sYBase, false, maxSlots, minW, prefW);

        // Fallback guarantee: always keep at least 2 north slots & 2 south slots
        if (northLots.size() < 2) {
            northLots = { {3, 5, nYBase, true, 5}, {t.w - 8, 5, nYBase, true, 5} };
        }
        if (southLots.size() < 2) {
            southLots = { {3, 5, sYBase, false, 5}, {t.w - 8, 5, sYBase, false, 5} };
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

    // 8b. Pit lane: park machines cleanly along outer paddock bay aprons near
    // the gates/flanks so central mainX/mainY spawn avenues & doorways stay wide open.
    {
        auto pitSpotOk = [&](int tx, int ty) {
            if (!townInBounds(t, tx, ty)) return false;
            TownTileKind k = townTileAt(t, tx, ty);
            if (k != TT_COBBLE && k != TT_ROAD) return false;
            if (!townCellWalkable(t, tx, ty)) return false;
            if (townDoorAt(t, tx, ty) >= 0) return false;
            if (townGateAt(t, tx, ty) >= 0) return false;
            if (std::abs(tx - t.spawnTx) <= 3 && std::abs(ty - t.spawnTy) <= 2) return false;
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

    // 9. Hidden Town Chests (1 in Hamlet, 2 in Town, 3 in City) — classic Lufia II town loot!
    const int chestCount = (t.tier == TIER_HAMLET) ? 1 : (t.tier == TIER_TOWN ? 2 : 3);
    int chestSpots[4][2] = {
        {2, 4},
        {t.w - 3, 4},
        {3, t.h - 3},
        {t.w - 4, t.h - 3}
    };
    // Match ItemId indices in game.hpp: 0=Potion, 1=Hi-Potion, 2=Ether, 3=Antidote, 4=Phoenix Feather
    for (int i = 0; i < chestCount; ++i) {
        int cx = chestSpots[i][0];
        int cy = chestSpots[i][1];
        // Nudge onto nearest walkable grass/road tile if occupied
        for (int dy = 0; dy <= 3 && !townCellWalkable(t, cx, cy); ++dy)
            for (int dx = -2; dx <= 2 && !townCellWalkable(t, cx, cy); ++dx)
                if (townCellWalkable(t, chestSpots[i][0] + dx, chestSpots[i][1] + dy)) {
                    cx = chestSpots[i][0] + dx;
                    cy = chestSpots[i][1] + dy;
                }
        if (!townCellWalkable(t, cx, cy)) continue;

        TownChest ch;
        ch.id = (static_cast<std::uint64_t>(t.townSeed) << 32) | static_cast<std::uint64_t>(0xC000u + i);
        ch.tx = cx;
        ch.ty = cy;
        std::uint32_t lh = owHash2(cx, cy, t.townSeed ^ 0x1007u);
        if ((lh % 3u) == 0u) {
            ch.item = -1;
            ch.gil = 25 + t.dangerTier * 20 + static_cast<int>(lh % 30u);
        } else {
            static const int kItems[5] = { 0, 3, 2, 1, 4 };
            ch.item = kItems[(lh >> 4) % (t.dangerTier >= 3 ? 5u : 3u)];
            ch.amount = 1;
        }
        t.chests.push_back(ch);
    }

    // 10. Populate Living Town NPCs
    auto addNpc = [&](TownNpcArchetype arch, int tx, int ty, int spriteVar, int questId, const std::string& name) {
        // Find nearest walkable non-door tile within radius 3
        int bestX = tx, bestY = ty;
        bool ok = false;
        for (int r = 0; r <= 3 && !ok; ++r) {
            for (int dy = -r; dy <= r && !ok; ++dy) {
                for (int dx = -r; dx <= r && !ok; ++dx) {
                    int nx = tx + dx, ny = ty + dy;
                    if (!townCellWalkable(t, nx, ny)) continue;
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
