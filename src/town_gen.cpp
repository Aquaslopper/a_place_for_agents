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
    // Never overwrite another prop on the exact same tile (including right tile of 2-tile fountains)
    for (const auto& p : t.props) {
        if (p.tx == tx && p.ty == ty) return;
        if (p.kind == TP_WELL && p.variant == 1 && p.tx + 1 == tx && p.ty == ty) return;
        if (kind == TP_WELL && var == 1 && p.tx == tx + 1 && p.ty == ty) return;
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
        default:        return {5, 2}; // house_0..4.png are 80px (5.00 tiles) wide!
    }
}

std::string buildingLabel(TownBuildingKind k, const std::string& townName, bool isStartTown, int houseIdx) {
    switch (k) {
        case TB_SHOP:   return isStartTown ? "Mira's Pit Parts" : (townName + " Parts Counter");
        case TB_INN:    return isStartTown ? "Apex Lodge & Inn" : (townName + " Driver Lodge");
        case TB_SMITHY: return isStartTown ? "Bram's Works Garage" : (townName + " Tuning Bay");
        case TB_TEMPLE: return isStartTown ? "Last Corner Shrine" : (townName + " Timing Shrine");
        case TB_MANOR:  return isStartTown ? "Race Control Hall" : (townName + " Stewards Hall");
        case TB_CASTLE: return isStartTown ? "Elmswick Royal Keep" : (townName + " Royal Keep");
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

    // Pave courtyard under civic halls & guarantee crisp tight Lufia II doorstep apron
    TownTileKind apron = (kind == TB_TEMPLE || kind == TB_MANOR || kind == TB_CASTLE)
        ? TT_COURT : (t.tier == TIER_HAMLET ? TT_ROAD : TT_COBBLE);
    auto paveSafe = [&](int x, int y, TownTileKind k) {
        if (!townInBounds(t, x, y)) return;
        TownTileKind cur = townTileAt(t, x, y);
        if (cur == TT_WATER || cur == TT_BRIDGE || cur == TT_STAIRS || cur == TT_WALL_TOP || cur == TT_WALL_FACE) return;
        if (cur == TT_LEDGE) return;
        setTile(t, x, y, k);
    };
    if (kind == TB_TEMPLE || kind == TB_MANOR || kind == TB_CASTLE) {
        for (int y = baseTy - fh + 1; y <= baseTy + 2; ++y)
            for (int x = leftX; x <= leftX + fw - 1; ++x)
                paveSafe(x, y, TT_COURT);
    } else {
        for (int y = baseTy + 1; y <= baseTy + 2; ++y)
            for (int x = b.doorTx - 1; x <= b.doorTx + 1; ++x)
                paveSafe(x, y, apron);
    }
    // Always guarantee the immediate doorstep tile itself is open paved ground
    setTile(t, b.doorTx, b.doorTy, apron);
    // Connect doorstep cleanly to its street lane (building stone stairs across any terrace ledge!)
    int y0 = std::min(b.doorTy, laneY);
    int y1 = std::max(b.doorTy, laneY);
    for (int y = y0; y <= y1; ++y) {
        TownTileKind cur = townTileAt(t, b.doorTx, y);
        if (cur == TT_LEDGE) {
            setTile(t, b.doorTx, y, TT_STAIRS);
        } else if (cur == TT_WATER) {
            setTile(t, b.doorTx, y, TT_BRIDGE);
        } else if (cur != TT_COBBLE && cur != TT_COURT && cur != TT_BRIDGE && cur != TT_STAIRS && cur != TT_GATE_FLOOR) {
            if (cur != TT_WALL_TOP && cur != TT_WALL_FACE)
                setTile(t, b.doorTx, y, apron);
        }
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
    if (k == TT_WALL_TOP || k == TT_WALL_FACE || k == TT_WATER || k == TT_LEDGE ||
        k == TT_CASTLE_WALL || k == TT_CASTLE_ROOF || k == TT_WATERFALL) return false;
    if (occupiedByBuilding(t, tx, ty)) return false;
    for (const auto& p : t.props) {
        if (!p.solid) continue;
        if (p.tx == tx && p.ty == ty) return false;
        // Tiered limestone fountain (34x34 = 2.12 tiles) spans p.tx..p.tx+1 centered on avenue
        if (p.kind == TP_WELL && p.variant == 1 && p.tx + 1 == tx && p.ty == ty) return false;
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

static bool isChokepointTile(TownTileKind k) {
    return k == TT_BRIDGE || k == TT_STAIRS || k == TT_CASTLE_ARCH || k == TT_GATE_FLOOR;
}

// Verify every gate, building door, and chest stays reachable from spawn when all placed
// NPCs (plus optional extra tile (extraX, extraY)) are treated as solid obstacles.
static bool townAllTargetsReachableWithNpcs(const TownDef& t, int extraX = -1, int extraY = -1,
                                            std::string* reason = nullptr) {
    const std::size_t N = static_cast<std::size_t>(t.w) * static_cast<std::size_t>(t.h);
    std::vector<std::uint8_t> blocked(N, 0);
    for (const auto& n : t.npcs) {
        if (townInBounds(t, n.tx, n.ty))
            blocked[static_cast<std::size_t>(n.ty) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(n.tx)] = 1;
    }
    if (townInBounds(t, extraX, extraY))
        blocked[static_cast<std::size_t>(extraY) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(extraX)] = 1;

    if (!townInBounds(t, t.spawnTx, t.spawnTy)) return false;
    std::size_t sIdx = static_cast<std::size_t>(t.spawnTy) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(t.spawnTx);
    if (blocked[sIdx] || !townCellWalkable(t, t.spawnTx, t.spawnTy)) {
        if (reason) *reason = "NPC blocks spawn tile";
        return false;
    }

    std::vector<std::uint8_t> vis(N, 0);
    std::queue<std::pair<int, int>> q;
    vis[sIdx] = 1;
    q.push({t.spawnTx, t.spawnTy});
    static const int kDx[4] = { 1, -1, 0, 0 };
    static const int kDy[4] = { 0, 0, 1, -1 };
    while (!q.empty()) {
        auto [x, y] = q.front();
        q.pop();
        for (int d = 0; d < 4; ++d) {
            int nx = x + kDx[d], ny = y + kDy[d];
            if (!townInBounds(t, nx, ny)) continue;
            std::size_t idx = static_cast<std::size_t>(ny) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(nx);
            if (vis[idx] || blocked[idx] || !townCellWalkable(t, nx, ny)) continue;
            vis[idx] = 1;
            q.push({nx, ny});
        }
    }
    auto canReach = [&](int x, int y) {
        return townInBounds(t, x, y) &&
               vis[static_cast<std::size_t>(y) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(x)] != 0;
    };
    for (const auto& g : t.gates) {
        if (!canReach(g.tx, g.ty) && !canReach(g.spawnTx, g.spawnTy)) {
            if (reason) *reason = "NPC blocks gate dir " + std::to_string(g.dir);
            return false;
        }
    }
    for (const auto& b : t.buildings) {
        if (!canReach(b.doorTx, b.doorTy)) {
            if (reason) *reason = "NPC blocks building door: " + b.label;
            return false;
        }
    }
    for (const auto& c : t.chests) {
        if (!canReach(c.tx, c.ty)) {
            if (reason) *reason = "NPC blocks chest at (" + std::to_string(c.tx) + "," + std::to_string(c.ty) + ")";
            return false;
        }
    }
    return true;
}

// Place an NPC on the nearest spawn-reachable tile that NEVER stands on a bridge/stair/gate/arch/door,
// avoids narrow 1-tile corridors and choke approaches, and preserves BFS reachability to every door,
// gate, and chest with all NPCs treated as solid obstacles!
static void addNpcNonBlocking(TownDef& t, const std::vector<std::uint8_t>& spawnVis,
                              TownNpcArchetype arch, int tx, int ty, int spriteVar,
                              int questId, const std::string& name) {
    auto freeCell = [&](int x, int y) {
        if (!townCellWalkable(t, x, y)) return false;
        for (const auto& ex : t.npcs) if (ex.tx == x && ex.ty == y) return false;
        return true;
    };
    auto tryFind = [&](bool strict, int maxR, int& outX, int& outY) -> bool {
        for (int r = 0; r <= maxR; ++r) {
            for (int dy = -r; dy <= r; ++dy) {
                for (int dx = -r; dx <= r; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
                    int nx = tx + dx, ny = ty + dy;
                    if (!townInBounds(t, nx, ny)) continue;
                    if (!spawnVis[static_cast<std::size_t>(ny) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(nx)]) continue;
                    if (nx == t.spawnTx && ny == t.spawnTy) continue;
                    if (isChokepointTile(townTileAt(t, nx, ny))) continue;
                    if (townDoorAt(t, nx, ny) >= 0 || townGateAt(t, nx, ny) >= 0) continue;
                    bool clash = false;
                    for (const auto& ex : t.npcs)
                        if (ex.tx == nx && ex.ty == ny) { clash = true; break; }
                    for (const auto& ch : t.chests)
                        if (ch.tx == nx && ch.ty == ny) { clash = true; break; }
                    if (clash) continue;
                    if (strict) {
                        // Never plug right beside a bridge/stair/arch/door/gate or pinch a 1-tile lane
                        static const int kDx[4] = { 1, -1, 0, 0 };
                        static const int kDy[4] = { 0, 0, 1, -1 };
                        bool adjChoke = false;
                        for (int d = 0; d < 4; ++d) {
                            int ax = nx + kDx[d], ay = ny + kDy[d];
                            if (!townInBounds(t, ax, ay)) continue;
                            if (isChokepointTile(townTileAt(t, ax, ay)) ||
                                townDoorAt(t, ax, ay) >= 0 ||
                                townGateAt(t, ax, ay) >= 0) {
                                adjChoke = true; break;
                            }
                        }
                        if (adjChoke) continue;
                        bool wL = freeCell(nx - 1, ny), wR = freeCell(nx + 1, ny);
                        bool wU = freeCell(nx, ny - 1), wD = freeCell(nx, ny + 1);
                        if ((!wL && !wR) || (!wU && !wD)) continue;
                    }
                    if (!townAllTargetsReachableWithNpcs(t, nx, ny)) continue;
                    outX = nx; outY = ny;
                    return true;
                }
            }
        }
        return false;
    };

    int bx = tx, by = ty;
    if (!tryFind(true, 7, bx, by) && !tryFind(false, 9, bx, by)) return;
    TownNpcSpec n;
    n.id = (static_cast<std::uint64_t>(t.townSeed) << 32) | static_cast<std::uint64_t>(t.npcs.size() + 1);
    n.archetype = arch;
    n.tx = bx;
    n.ty = by;
    n.spriteVariant = spriteVar;
    n.questId = questId;
    n.name = name;
    t.npcs.push_back(n);
}

// Harbor: two houses, an inn and a plank pier running out into the sea, where
// a boat seller stands. The sea fills the north; the only exit is the south gate.
static void buildHarbor(TownDef& t, Rng& rng) {
    t.w = 32;
    t.h = 28;
    t.layoutStyle = 13; // harbor
    t.borderStyle = 0;
    t.roofPalette = static_cast<std::uint8_t>(rng.range(0, 4));
    t.tiles.assign(static_cast<std::size_t>(t.w) * static_cast<std::size_t>(t.h), TT_GRASS);
    t.tileVar.resize(static_cast<std::size_t>(t.w) * static_cast<std::size_t>(t.h));
    for (int y = 0; y < t.h; ++y)
        for (int x = 0; x < t.w; ++x)
            t.tileVar[static_cast<std::size_t>(y) * t.w + x] =
                static_cast<std::uint8_t>(owHash2(x, y, t.townSeed ^ 0xCA571Eu) & 7u);

    const int mainX = 15;   // 2-tile road from the south gate up to the quay and the pier
    fillRect(t, 0, 0, t.w - 1, 8, TT_WATER);
    for (int y = 9; y < t.h; ++y) {
        setTile(t, 0, y, TT_WALL_FACE);
        setTile(t, t.w - 1, y, TT_WALL_FACE);
    }
    for (int x = 0; x < t.w; ++x) setTile(t, x, t.h - 1, TT_WALL_FACE);

    fillRect(t, 1, 9, t.w - 2, 10, TT_COBBLE);                 // quay
    fillRect(t, mainX, 9, mainX + 1, t.h - 2, TT_COBBLE);       // road
    fillRect(t, 2, 16, t.w - 3, 16, TT_COBBLE);                 // upper lane
    fillRect(t, 2, 24, t.w - 3, 24, TT_COBBLE);                 // lower lane
    fillRect(t, mainX, 2, mainX + 1, 8, TT_BRIDGE);             // pier
    fillRect(t, mainX - 2, 2, mainX + 3, 3, TT_BRIDGE);         // pier head

    auto addBuilding = [&](TownBuildingKind kind, int tx, int ty, int houseIdx) {
        auto [fw, fh] = footprintForKind(kind);
        TownBuilding b;
        b.kind = kind;
        b.tx = tx; b.ty = ty; b.w = fw; b.h = fh;
        b.doorTx = tx; b.doorTy = ty + 1;
        b.index = static_cast<int>(t.buildings.size());
        b.label = buildingLabel(kind, t.name, false, houseIdx);
        setTile(t, b.doorTx, b.doorTy, TT_COBBLE);
        t.buildings.push_back(b);
    };
    addBuilding(TB_HOUSE0, 7, 14, 0);
    addBuilding(TB_INN, 24, 14, 0);
    addBuilding(TB_HOUSE1, 24, 22, 1);
    addPropSafe(t, TP_TORCH, 26, 15, false);

    setTile(t, mainX, t.h - 1, TT_GATE_FLOOR);
    setTile(t, mainX + 1, t.h - 1, TT_GATE_FLOOR);
    t.gates.push_back(TownGate{2, mainX, t.h - 1, mainX, t.h - 3});
    addPropSafe(t, TP_GATE_POST, mainX - 1, t.h - 2, false);
    addPropSafe(t, TP_GATE_POST, mainX + 2, t.h - 2, false);
    t.spawnTx = mainX;
    t.spawnTy = t.h - 3;

    addPropSafe(t, TP_TORCH, mainX - 2, 2, false);
    addPropSafe(t, TP_TORCH, mainX + 3, 2, false);
    addPropSafe(t, TP_CRATE, mainX - 2, 3, true);
    addPropSafe(t, TP_BARREL, mainX + 3, 3, true);
    addPropSafe(t, TP_CRATE, mainX - 3, 10, true);
    addPropSafe(t, TP_BARREL, mainX + 4, 10, true);

    TownPropKind edgeTree = (t.climate == OWC_SNOW) ? TP_PINE : TP_TREE;
    for (int x = 1; x < t.w - 1; ++x)
        if (x < mainX - 1 || x > mainX + 2)
            addPropSafe(t, edgeTree, x, t.h - 1, false,
                        static_cast<std::uint8_t>(owHash2(x, t.h - 1, t.townSeed ^ 0xB08u) % 3u));
    for (int y = 11; y < t.h - 1; ++y) {
        addPropSafe(t, edgeTree, 0, y, false, static_cast<std::uint8_t>(owHash2(0, y, t.townSeed ^ 0xB09u) % 3u));
        addPropSafe(t, edgeTree, t.w - 1, y, false, static_cast<std::uint8_t>(owHash2(t.w - 1, y, t.townSeed ^ 0xB0Au) % 3u));
    }

    TownNpcSpec seller;
    seller.id = (static_cast<std::uint64_t>(t.townSeed) << 32) | 1u;
    seller.archetype = TNPC_FERRYMAN;
    seller.tx = mainX - 1;
    seller.ty = 3;
    seller.spriteVariant = 4;
    seller.name = "Boatwright Odo";
    t.npcs.push_back(seller);
    if (t.name == "Gullhaven" || t.name == "Hollow Quay") {
        TownNpcSpec c;
        c.id = (static_cast<std::uint64_t>(t.townSeed) << 32) | 2u;
        c.archetype = TNPC_FERRYMAN;
        c.tx = mainX + 2; c.ty = 4; c.spriteVariant = 4;
        if (t.name == "Gullhaven") { c.name = "Captain Sef"; c.questId = 100; }
        else { c.name = "Kerrin of the Quays"; c.questId = 102; c.tx = mainX - 2; }
        t.npcs.push_back(c);
    }
}

// =========================================================================
// Lufia II Parcelyte-inspired Royal Castle Citadel & Grand Capital City
// (68x54 compact SNES scale — 25 enterable buildings across a 3-tier walled
// castle precinct with twin animated waterfalls & reflecting pool, round &
// crimson-spire turrets, 2-tile castle moat canal + 3 arched stone bridges,
// West Botanical Park, East Royal Orchard, Fountain Market Square, and 4
// tight staggered residential/guild quarters inside a carved pine forest!)
// =========================================================================
static void buildRoyalCitadelCity(TownDef& t, const OwSiteInfo& site, Rng& rng) {
    t.w = 68;
    t.h = 54;
    t.tier = TIER_CITY;
    t.layoutStyle = 12; // TL_ROYAL_CITADEL
    t.borderStyle = (t.climate == OWC_SAND) ? 3 : 0;
    if (t.isStartTown) {
        t.roofPalette = 0; // Warm Parcelyte terracotta-brick & crimson roofs!
    } else if (t.climate == OWC_SNOW) {
        t.roofPalette = (rng.range(0, 1) == 0) ? 1 : 3;
    } else if (t.climate == OWC_SAND) {
        t.roofPalette = (rng.range(0, 1) == 0) ? 4 : 0;
    } else {
        static const std::uint8_t kPal[4] = { 0, 1, 2, 0 };
        t.roofPalette = kPal[rng.range(0, 3)];
    }

    t.tiles.assign(static_cast<std::size_t>(t.w) * static_cast<std::size_t>(t.h), TT_GRASS);
    t.tileVar.resize(static_cast<std::size_t>(t.w) * static_cast<std::size_t>(t.h));
    for (int y = 0; y < t.h; ++y)
        for (int x = 0; x < t.w; ++x)
            t.tileVar[static_cast<std::size_t>(y) * t.w + x] =
                static_cast<std::uint8_t>(owHash2(x, y, t.townSeed ^ 0xCA571Eu) & 7u);

    const int mainX = 33;       // 2-tile royal spine: cols 33, 34
    const int mainY = 38;       // lower city E-W grand boulevard: rows 38, 39
    const int canalY = 28;      // 2-tile castle moat canal: rows 28, 29
    const int southLaneY = 49;  // lower residential terrace lane
    const std::uint8_t gmask = static_cast<std::uint8_t>(site.gateMask | 0x04u);

    // 1. Outer non-walkable treeline perimeter
    for (int x = 0; x < t.w; ++x) {
        setTile(t, x, 0, TT_WALL_TOP);
        setTile(t, x, 1, TT_WALL_FACE);
        setTile(t, x, t.h - 1, TT_WALL_FACE);
    }
    for (int y = 1; y < t.h; ++y) {
        setTile(t, 0, y, TT_WALL_FACE);
        setTile(t, t.w - 1, y, TT_WALL_FACE);
    }

    // 2. Multi-Tiered Parcelyte Castle Citadel Precinct (x = 16..51, y = 4..26)
    const int cX0 = 16, cX1 = 51, cY0 = 4, cY1 = 26;
    // Blue-slate royal flagstone court across entire castle interior
    fillRect(t, cX0 + 1, cY0 + 1, cX1 - 1, cY1 - 1, TT_COURT);
    // Outer north/south/west/east crenellated castle curtain walls
    fillRect(t, cX0, cY0, cX1, cY0, TT_CASTLE_WALL);
    fillRect(t, cX0, cY1, cX1, cY1, TT_CASTLE_WALL);
    fillRect(t, cX0, cY0, cX0, cY1, TT_CASTLE_WALL);
    fillRect(t, cX1, cY0, cX1, cY1, TT_CASTLE_WALL);
    // Crimson-shingled inner north parapet eave flanking the summit keep!
    fillRect(t, cX0 + 1, cY0 + 1, 25, cY0 + 1, TT_CASTLE_ROOF);
    fillRect(t, 42, cY0 + 1, cX1 - 1, cY0 + 1, TT_CASTLE_ROOF);
    // Double-stepped dramatic inner side buttress wings (image-7.png outer flank depth!)
    fillRect(t, cX0 + 1, 13, cX0 + 1, 21, TT_CASTLE_WALL);
    fillRect(t, cX1 - 1, 13, cX1 - 1, 21, TT_CASTLE_WALL);
    fillRect(t, cX0 + 1, 12, cX0 + 1, 12, TT_CASTLE_ROOF);
    fillRect(t, cX1 - 1, 12, cX1 - 1, 12, TT_CASTLE_ROOF);

    // Tier 3 -> Tier 2 Waterfall Terrace Retaining Wall (y = 13..14)
    fillRect(t, cX0 + 1, 13, cX1 - 1, 13, TT_CASTLE_ROOF);
    fillRect(t, cX0 + 1, 14, cX1 - 1, 14, TT_CASTLE_WALL);
    // Twin wide chiseled blue-stone staircases ascending to the Royal Keep summit!
    fillRect(t, 26, 13, 27, 14, TT_STAIRS);
    fillRect(t, 40, 13, 41, 14, TT_STAIRS);
    // Iconic Parcelyte Twin Animated Waterfalls & Sapphire Reflecting Basin (x=30..37, y=13..16)!
    fillRect(t, 30, 13, 37, 14, TT_CASTLE_WALL);
    fillRect(t, 31, 13, 31, 14, TT_WATERFALL);
    fillRect(t, 36, 13, 36, 14, TT_WATERFALL);
    fillRect(t, 30, 15, 37, 16, TT_WATER);

    // Tier 2 -> Tier 1 Inner Gatehouse Rampart (y = 21..22)
    fillRect(t, cX0 + 1, 21, cX1 - 1, 21, TT_CASTLE_ROOF);
    fillRect(t, cX0 + 1, 22, cX1 - 1, 22, TT_CASTLE_WALL);
    // Open Inner Castle Archway (walkable!)
    fillRect(t, mainX, 21, mainX + 1, 22, TT_CASTLE_ARCH);
    setTile(t, mainX, 23, TT_STAIRS);
    setTile(t, mainX + 1, 23, TT_STAIRS);

    // Outer South Castle Grand Gatehouse Archway (y = 26, walkable!)
    fillRect(t, mainX, cY1, mainX + 1, cY1, TT_CASTLE_ARCH);
    // Approach steps leading straight off the royal moat bridge
    fillRect(t, mainX - 1, cY1 + 1, mainX + 2, cY1 + 1, TT_COURT);

    // Castle Cylindrical Round Turrets (var 0 = flat crenellated battlement, var 1 = crimson conical spire!)
    auto addTurret = [&](int tx, int ty, std::uint8_t var) {
        addPropSafe(t, TP_TURRET, tx, ty, false, var);
    };
    // Outer 4 grand corner bastions + mid-flank watchtowers
    addTurret(cX0, cY0, 0);     addTurret(cX1, cY0, 0);
    addTurret(cX0, 13,  0);     addTurret(cX1, 13,  0);
    addTurret(cX0, 21,  1);     addTurret(cX1, 21,  1);
    addTurret(cX0, cY1, 0);     addTurret(cX1, cY1, 0);
    // Upper keep parapet conical spires
    addTurret(26,  cY0, 1);     addTurret(41,  cY0, 1);
    addTurret(28,  14,  1);     addTurret(39,  14,  1);
    // Inner gatehouse flanking battlement towers
    addTurret(31,  22,  0);     addTurret(36,  22,  0);
    addTurret(23,  22,  0);     addTurret(44,  22,  0);
    // Grand South Gatehouse flanking crimson conical-spire towers (Parcelyte signature!)
    addTurret(31,  cY1, 1);     addTurret(36,  cY1, 1);
    addTurret(23,  cY1, 0);     addTurret(44,  cY1, 0);

    // Royal heraldic crimson banners, statues, torches & courtyard flowerbeds inside the castle!
    addPropSafe(t, TP_BANNER_VERT, 33, 14, false);
    addPropSafe(t, TP_BANNER_VERT, 34, 14, false);
    addPropSafe(t, TP_BANNER_VERT, 29, 22, false);
    addPropSafe(t, TP_BANNER_VERT, 38, 22, false);
    addPropSafe(t, TP_BANNER_SHORT, 29, cY1, false);
    addPropSafe(t, TP_BANNER_SHORT, 38, cY1, false);
    addPropSafe(t, TP_STATUE, 29, 17, true);
    addPropSafe(t, TP_STATUE, 38, 17, true);
    addPropSafe(t, TP_STATUE, 27, 24, true);
    addPropSafe(t, TP_STATUE, 40, 24, true);
    addPropSafe(t, TP_FLOWERBED, 24, 18, false);
    addPropSafe(t, TP_FLOWERBED, 43, 18, false);
    addPropSafe(t, TP_FLOWERBED, 22, 24, false);
    addPropSafe(t, TP_FLOWERBED, 45, 24, false);
    addPropSafe(t, TP_HEDGE_FLOWER, 20, 24, true);
    addPropSafe(t, TP_HEDGE_FLOWER, 47, 24, true);
    addPropSafe(t, TP_TORCH, 32, 25, false);
    addPropSafe(t, TP_TORCH, 35, 25, false);
    addPropSafe(t, TP_TORCH, 25, 15, false);
    addPropSafe(t, TP_TORCH, 42, 15, false);
    addPropSafe(t, TP_BENCH, 25, 19, true);
    addPropSafe(t, TP_BENCH, 42, 19, true);

    // 3. Castle Moat Canal (y = 28..29) + Stone Quays + 3 Arched Bridges!
    fillRect(t, 1, canalY, t.w - 2, canalY + 1, TT_WATER);
    fillRect(t, 3, canalY - 1, t.w - 4, canalY - 1, TT_COBBLE);
    fillRect(t, 3, canalY + 2, t.w - 4, canalY + 2, TT_COBBLE);
    // West Park Bridge (10..11), Grand Royal Bridge (33..34), East Orchard Bridge (56..57)
    fillRect(t, 10, canalY, 11, canalY + 1, TT_BRIDGE);
    fillRect(t, mainX, canalY, mainX + 1, canalY + 1, TT_BRIDGE);
    fillRect(t, 56, canalY, 57, canalY + 1, TT_BRIDGE);
    addPropSafe(t, TP_TORCH, mainX - 1, canalY - 1, false);
    addPropSafe(t, TP_TORCH, mainX + 2, canalY - 1, false);
    addPropSafe(t, TP_TORCH, mainX - 1, canalY + 2, false);
    addPropSafe(t, TP_TORCH, mainX + 2, canalY + 2, false);
    addPropSafe(t, TP_STATUE, mainX - 2, canalY + 2, true);
    addPropSafe(t, TP_STATUE, mainX + 3, canalY + 2, true);

    // 4. Lower City Streets, Grand Fountain Market Plaza & Scenic Castle Park Walks!
    // Royal N-S causeway from Castle Gate straight to South City Gate
    fillRect(t, mainX, canalY + 2, mainX + 1, t.h - 2, TT_COBBLE);
    // Main E-W boulevard (extends to outer edge only where gate is open!)
    int ewX0 = (gmask & 0x08u) ? 1 : 6;
    int ewX1 = (gmask & 0x02u) ? (t.w - 2) : (t.w - 7);
    fillRect(t, ewX0, mainY, ewX1, mainY + 1, TT_COBBLE);
    // Grand Central Fountain & Market Plaza (x=28..39, y=36..41)
    fillRect(t, 28, 36, 39, 41, TT_COURT);
    fillRect(t, 29, 37, 38, 40, TT_COBBLE);
    // Inner south residential terrace street
    fillRect(t, 10, southLaneY, t.w - 11, southLaneY, TT_COBBLE);
    // Vertical quarter side avenues linking bridges down to lower city
    fillRect(t, 10, canalY + 2, 11, mainY, TT_COBBLE);
    fillRect(t, 56, canalY + 2, 57, mainY, TT_COBBLE);
    fillRect(t, 19, mainY + 1, 19, southLaneY, TT_COBBLE);
    fillRect(t, 48, mainY + 1, 48, southLaneY, TT_COBBLE);

    // Lower city stepped retaining wall accents (TT_LEDGE + TT_STAIRS at y=40 on flanks!)
    for (int x = 7; x <= 26; ++x) {
        if (x == 19 || x == 12 || x == 13) setTile(t, x, 40, TT_STAIRS);
        else if (townTileAt(t, x, 40) == TT_GRASS) setTile(t, x, 40, TT_LEDGE);
    }
    for (int x = 41; x <= 60; ++x) {
        if (x == 48 || x == 54 || x == 55) setTile(t, x, 40, TT_STAIRS);
        else if (townTileAt(t, x, 40) == TT_GRASS) setTile(t, x, 40, TT_LEDGE);
    }

    // Scenic North Rampart Forest Walk connecting North Gate cleanly around the unbroken castle keep!
    if (gmask & 0x01u) {
        fillRect(t, 13, 2, 54, 2, TT_ROAD);
        fillRect(t, mainX, 2, mainX + 1, 3, TT_COBBLE);
    }
    // West Botanical Park curving stroll path & duck pond (x = 4..14, y = 4..27)
    fillRect(t, 13, 2, 13, 27, TT_ROAD);
    fillRect(t, 10, 21, 13, 21, TT_ROAD);
    fillRect(t, 10, 21, 11, 27, TT_COBBLE);
    fillRect(t, 6, 13, 9, 17, TT_WATER);
    setTile(t, 6, 13, TT_GRASS); setTile(t, 9, 17, TT_GRASS); // softly rounded pond
    fillRect(t, 7, 15, 8, 15, TT_BRIDGE);
    fillRect(t, 5, 15, 6, 15, TT_ROAD);
    fillRect(t, 9, 15, 12, 15, TT_ROAD);
    addPropSafe(t, TP_BENCH, 7, 12, true);
    addPropSafe(t, TP_BENCH, 8, 18, true);
    addPropSafe(t, TP_FLOWERBED, 6, 12, false);
    addPropSafe(t, TP_FLOWERBED, 9, 12, false);
    addPropSafe(t, TP_HEDGE_FLOWER, 5, 18, true);
    addPropSafe(t, TP_HEDGE_FLOWER, 10, 18, true);
    addPropSafe(t, TP_WELL, 11, 11, true, 0); // cozy shaded park well

    // East Royal Orchard & Botanical Garden (x = 53..63, y = 4..27)
    fillRect(t, 54, 2, 54, 27, TT_ROAD);
    fillRect(t, 54, 21, 57, 21, TT_ROAD);
    fillRect(t, 56, 21, 57, 27, TT_COBBLE);
    fillRect(t, 57, 13, 61, 17, TT_COURT);
    addPropSafe(t, TP_WELL, 59, 15, true, 2); // sparkling Tidewell spring basin!
    addPropSafe(t, TP_FLOWERBED, 57, 13, false);
    addPropSafe(t, TP_FLOWERBED, 61, 13, false);
    addPropSafe(t, TP_FLOWERBED, 57, 17, false);
    addPropSafe(t, TP_FLOWERBED, 61, 17, false);
    addPropSafe(t, TP_BENCH, 59, 12, true);
    addPropSafe(t, TP_BENCH, 59, 18, true);
    fillRect(t, 55, 15, 56, 15, TT_ROAD);
    // Royal kitchen turnip orchard tucked north of the spring
    fillRect(t, 57, 8, 61, 10, TT_SOIL);
    for (int fx = 57; fx <= 61; ++fx) addPropSafe(t, TP_FENCE_H, fx, 7, true);

    // 5. Open Cardinal City Gates (South ALWAYS open!)
    if (gmask & 0x04u) {
        setTile(t, mainX, t.h - 1, TT_GATE_FLOOR);
        setTile(t, mainX + 1, t.h - 1, TT_GATE_FLOOR);
        t.gates.push_back(TownGate{2, mainX, t.h - 1, mainX, t.h - 3});
        addPropSafe(t, TP_GATE_POST, mainX - 1, t.h - 2, false);
        addPropSafe(t, TP_GATE_POST, mainX + 2, t.h - 2, false);
    }
    if (gmask & 0x01u) {
        setTile(t, mainX, 0, TT_GATE_FLOOR);
        setTile(t, mainX + 1, 0, TT_GATE_FLOOR);
        setTile(t, mainX, 1, TT_GATE_FLOOR);
        setTile(t, mainX + 1, 1, TT_GATE_FLOOR);
        t.gates.push_back(TownGate{0, mainX, 0, mainX, 2});
        addPropSafe(t, TP_GATE_POST, mainX - 1, 2, false);
        addPropSafe(t, TP_GATE_POST, mainX + 2, 2, false);
    }
    if (gmask & 0x08u) {
        setTile(t, 0, mainY, TT_GATE_FLOOR);
        setTile(t, 0, mainY + 1, TT_GATE_FLOOR);
        t.gates.push_back(TownGate{3, 0, mainY, 2, mainY});
        addPropSafe(t, TP_GATE_POST, 1, mainY - 1, false);
        addPropSafe(t, TP_GATE_POST, 1, mainY + 2, false);
    }
    if (gmask & 0x02u) {
        setTile(t, t.w - 1, mainY, TT_GATE_FLOOR);
        setTile(t, t.w - 1, mainY + 1, TT_GATE_FLOOR);
        t.gates.push_back(TownGate{1, t.w - 1, mainY, t.w - 3, mainY});
        addPropSafe(t, TP_GATE_POST, t.w - 2, mainY - 1, false);
        addPropSafe(t, TP_GATE_POST, t.w - 2, mainY + 2, false);
    }

    t.spawnTx = mainX;
    t.spawnTy = t.h - 3;

    // 6. Grand Fountain Market Square Centerpiece (dead-centered on x=28..39, y=36..41!)
    //    Fountain sprite (34x34) anchors at (33,39) shifted +8px right to center on 33..34, 38..39.
    addPropSafe(t, TP_WELL, 33, 39, true, 1); // sparkling tiered limestone fountain!
    addPropSafe(t, TP_NOTICEBOARD, 37, 37, true);
    addPropSafe(t, TP_STATUE, 30, 37, true);
    addPropSafe(t, TP_TORCH, 29, 36, false);
    addPropSafe(t, TP_TORCH, 38, 36, false);
    addPropSafe(t, TP_TORCH, 29, 41, false);
    addPropSafe(t, TP_TORCH, 38, 41, false);
    addPropSafe(t, TP_FLOWERBED, 28, 37, false);
    addPropSafe(t, TP_FLOWERBED, 39, 37, false);
    addPropSafe(t, TP_FLOWERBED, 28, 40, false);
    addPropSafe(t, TP_FLOWERBED, 39, 40, false);
    addPropSafe(t, TP_BENCH, 31, 36, true);
    addPropSafe(t, TP_BENCH, 36, 36, true);
    addPropSafe(t, TP_MARKET_FLOWERS_RED,    30, 41, true);
    addPropSafe(t, TP_MARKET_SACKS,          31, 41, true);
    addPropSafe(t, TP_MARKET_FLOWERS_ORANGE, 37, 41, true);
    addPropSafe(t, TP_BARREL,                36, 41, true);

    // 7. Place 25 Tightly Clustered Enterable Buildings (5 inside Castle + 2 Park + 18 Lower City!)
    int houseCounter = 0;
    auto pickH = [&](int defIdx) -> TownBuildingKind {
        int idx = t.isStartTown ? (defIdx % 5) : rng.range(0, 4);
        return static_cast<TownBuildingKind>(TB_HOUSE0 + idx);
    };
    auto placeCityBld = [&](int centerX, int baseTy, TownBuildingKind kind, int laneY, const char* customLabel = nullptr) {
        auto [fw, fh] = footprintForKind(kind);
        int leftX = centerX - fw / 2;
        LotSlot slot{ leftX, fw, baseTy, baseTy < mainY, fw };
        placeBuildingInLot(t, slot, kind, laneY, houseCounter, t.isStartTown);
        if (customLabel && !t.buildings.empty())
            t.buildings.back().label = customLabel;
        // Connect doorstep smoothly horizontally if sitting in a lower staggered pocket
        const auto& pb = t.buildings.back();
        int targetY = laneY;
        int y0 = std::min(pb.doorTy, targetY), y1 = std::max(pb.doorTy, targetY);
        for (int y = y0; y <= y1; ++y) {
            TownTileKind cur = townTileAt(t, pb.doorTx, y);
            if (cur == TT_LEDGE) setTile(t, pb.doorTx, y, TT_STAIRS);
            else if (cur == TT_GRASS || cur == TT_GRASS_DARK) setTile(t, pb.doorTx, y, TT_COBBLE);
        }
    };

    // --- CASTLE PRECINCT (5 enterable buildings!) ---
    // Shift summit buildings to ty=10 (door at y=11) so BOTH y=11 and y=12 form an open
    // 2-tile-deep panoramic promenade above the twin waterfalls (never a 1-tile pinch!).
    placeCityBld(33, 10, TB_CASTLE, 12,
                 t.isStartTown ? "Elmswick Royal Keep" : nullptr);
    placeCityBld(22, 10, TB_MANOR, 12,
                 t.isStartTown ? "Royal Archive & Council" : nullptr);
    placeCityBld(45, 10, TB_TEMPLE, 12,
                 t.isStartTown ? "Cathedral of the Dawn" : nullptr);
    placeCityBld(21, 19, pickH(0), 20, "West Knight Barracks");
    placeCityBld(46, 19, pickH(1), 20, "East Royal Armory");

    // Re-stamp castle blue-slate courtyard pads, Tier 3->2 twin waterfall wall, AND Tier 2->1
    // crimson parapet roof cleanly so placeBuildingInLot's cobble apron never cuts into ramparts!
    for (int cx = cX0 + 2; cx <= cX1 - 2; ++cx) {
        if (townTileAt(t, cx, 11) == TT_COBBLE) setTile(t, cx, 11, TT_COURT);
        if (townTileAt(t, cx, 12) == TT_COBBLE) setTile(t, cx, 12, TT_COURT);
        if (townTileAt(t, cx, 20) == TT_COBBLE) setTile(t, cx, 20, TT_COURT);
    }
    fillRect(t, cX0 + 1, 13, cX1 - 1, 13, TT_CASTLE_ROOF);
    fillRect(t, cX0 + 1, 14, cX1 - 1, 14, TT_CASTLE_WALL);
    fillRect(t, 26, 13, 27, 14, TT_STAIRS);
    fillRect(t, 40, 13, 41, 14, TT_STAIRS);
    fillRect(t, 30, 13, 37, 14, TT_CASTLE_WALL);
    fillRect(t, 31, 13, 31, 14, TT_WATERFALL);
    fillRect(t, 36, 13, 36, 14, TT_WATERFALL);
    fillRect(t, 30, 15, 37, 16, TT_WATER);
    fillRect(t, cX0 + 1, 21, cX1 - 1, 21, TT_CASTLE_ROOF);
    fillRect(t, mainX, 21, mainX + 1, 22, TT_CASTLE_ARCH);
    // Keep keep-front statues symmetric flanking the keep towers (y=10) leaving y=11..12 wide open!
    t.props.erase(std::remove_if(t.props.begin(), t.props.end(), [&](const TownProp& p) {
        if ((p.ty == 11 || p.ty == 12) && p.kind == TP_STATUE && (p.tx == 31 || p.tx == 35)) return true;
        if (p.ty == 20 && (p.tx == 21 || p.tx == 46) && p.solid) return true;
        return false;
    }), t.props.end());
    addPropSafe(t, TP_STATUE, 29, 10, true);
    addPropSafe(t, TP_STATUE, 37, 10, true);

    // --- SIDE ROYAL PARK COTTAGES (2 enterable buildings!) ---
    placeCityBld(7,  24, pickH(2), 27, "Park Keeper's Cottage");
    placeCityBld(60, 24, pickH(3), 27, "Royal Gardener's House");

    // --- LOWER CITY UPPER ROW (8 staggered buildings south of canal!) ---
    TownBuildingKind nwCivicA = TB_INN, nwCivicB = TB_SHOP, neCivic = TB_SMITHY;
    if (!t.isStartTown && rng.range(0, 1) == 0) {
        std::swap(nwCivicA, neCivic);
    }
    placeCityBld(6,  35, pickH(4), mainY);
    placeCityBld(16, 34, nwCivicA, mainY);
    placeCityBld(22, 35, nwCivicB, mainY);
    placeCityBld(27, 34, pickH(0), mainY);

    placeCityBld(40, 34, pickH(1), mainY);
    placeCityBld(45, 35, neCivic,  mainY);
    placeCityBld(51, 34, pickH(2), mainY);
    placeCityBld(61, 35, pickH(3), mainY);

    // --- LOWER CITY SW & SE TERRACE QUARTERS (10 tight staggered buildings + 0-gap pairs!) ---
    int stag = t.isStartTown ? 0 : rng.range(-1, 1);
    placeCityBld(9,  44,          pickH(0), southLaneY);
    placeCityBld(14, 43,          pickH(1), southLaneY); // paired 0-gap (5-tile cottages)!
    placeCityBld(23, 44 + (stag>0?0:-1), pickH(2), southLaneY);
    placeCityBld(15, 48,          pickH(3), southLaneY);
    placeCityBld(26, 48,          pickH(4), southLaneY);

    placeCityBld(44, 43 + (stag<0?0:1), pickH(4), southLaneY);
    placeCityBld(53, 44,          pickH(0), southLaneY);
    placeCityBld(58, 43,          pickH(1), southLaneY); // paired 0-gap (5-tile cottages)!
    placeCityBld(41, 48,          pickH(2), southLaneY);
    placeCityBld(52, 48,          pickH(3), southLaneY);

    // Cozy SW turnip garden + campfire nook & SE bustling open-air market bazaar
    fillRect(t, 6, 46, 9, 48, TT_SOIL);
    for (int fx = 6; fx <= 9; ++fx) addPropSafe(t, TP_FENCE_H, fx, 45, true);
    addPropSafe(t, TP_CAMPFIRE, 29, 46, true);
    addPropSafe(t, TP_BENCH, 28, 47, false);

    fillRect(t, 56, 46, 61, 48, TT_COBBLE);
    addPropSafe(t, TP_MARKET_FLOWERS_RED,    57, 46, true);
    addPropSafe(t, TP_MARKET_FLOWERS_ORANGE, 59, 46, true);
    addPropSafe(t, TP_MARKET_SACKS,          61, 46, true);
    addPropSafe(t, TP_BARREL, 57, 48, true);
    addPropSafe(t, TP_CRATE,  60, 48, true);

    // 8. Lush Organic Carved Woodland Corners & Perimeter Treeline (non-cubic jewel in the vale!)
    TownPropKind edgeTree = (t.climate == OWC_SNOW) ? TP_PINE : TP_TREE;
    auto isNearGate = [&](int x, int y) {
        for (const auto& g : t.gates) {
            if (g.dir == 0 && y <= 2 && x >= g.tx - 1 && x <= g.tx + 2) return true;
            if (g.dir == 2 && y >= t.h - 2 && x >= g.tx - 1 && x <= g.tx + 2) return true;
            if (g.dir == 3 && x <= 2 && y >= g.ty - 1 && y <= g.ty + 2) return true;
            if (g.dir == 1 && x >= t.w - 3 && y >= g.ty - 1 && y <= g.ty + 2) return true;
        }
        if (y == canalY || y == canalY + 1) return true;
        return false;
    };
    for (int x = 0; x < t.w; ++x) {
        if (!isNearGate(x, 1)) {
            std::uint32_t bh = owHash2(x, 1, t.townSeed ^ 0xB07u);
            addPropSafe(t, ((bh & 1u) && t.climate != OWC_SAND) ? TP_PINE : edgeTree, x, 1, false, (std::uint8_t)(bh % 3u));
        }
        if (!isNearGate(x, t.h - 1)) {
            std::uint32_t bh = owHash2(x, t.h - 1, t.townSeed ^ 0xB08u);
            addPropSafe(t, ((bh & 1u) && t.climate != OWC_SAND) ? TP_PINE : edgeTree, x, t.h - 1, false, (std::uint8_t)(bh % 3u));
        }
    }
    for (int y = 2; y < t.h - 1; ++y) {
        if (!isNearGate(0, y)) {
            std::uint32_t bh = owHash2(0, y, t.townSeed ^ 0xB09u);
            addPropSafe(t, ((bh & 1u) && t.climate != OWC_SAND) ? TP_PINE : edgeTree, 0, y, false, (std::uint8_t)(bh % 3u));
        }
        if (!isNearGate(t.w - 1, y)) {
            std::uint32_t bh = owHash2(t.w - 1, y, t.townSeed ^ 0xB0Au);
            addPropSafe(t, ((bh & 1u) && t.climate != OWC_SAND) ? TP_PINE : edgeTree, t.w - 1, y, false, (std::uint8_t)(bh % 3u));
        }
    }

    // Thick organic pine/oak groves carving the 4 outer capital corners + framing the castle flanks!
    for (int y = 2; y < t.h - 1; ++y) {
        for (int x = 1; x < t.w - 1; ++x) {
            if (x >= cX0 - 1 && x <= cX1 + 1 && y >= cY0 - 1 && y <= cY1 + 1) continue;
            if (townTileAt(t, x, y) != TT_GRASS || !townCellWalkable(t, x, y)) continue;
            if (isNearGate(x, y)) continue;
            bool nearBld = false;
            for (const auto& b : t.buildings) {
                int bL = b.tx - b.w / 2;
                if (x >= bL - 1 && x <= bL + b.w && y >= b.ty - b.h - 1 && y <= b.doorTy + 1) {
                    nearBld = true; break;
                }
            }
            if (nearBld) continue;
            int dL = x - 1, dR = (t.w - 2) - x, dT = y - 2, dB = (t.h - 2) - y;
            int jit = (int)(owHash2(x / 2, y / 2, t.townSeed ^ 0xC17Au) % 3u) - 1;
            bool grove = (dL + dT < 13 + jit) || (dR + dT < 13 + jit) ||
                         (dL + dB < 10 + jit) || (dR + dB < 10 + jit) ||
                         (dL <= 2 && y < 27 && ((y + jit) % 2 == 0 || dL <= 1)) ||
                         (dR <= 2 && y < 27 && ((y + jit) % 2 == 0 || dR <= 1)) ||
                         (y == 51 && (dL < 22 || dR < 22));
            if (!grove) continue;
            setTile(t, x, y, TT_GRASS_DARK);
            std::uint32_t ch = owHash2(x, y, t.townSeed ^ 0xF07Eu);
            if (t.climate == OWC_SAND) {
                if (((x + y) & 1) == 0) addPropSafe(t, (ch & 2u) ? TP_ROCK : TP_BUSH, x, y, true, (std::uint8_t)(ch % 3u));
            } else {
                addPropSafe(t, (ch & 1u) ? TP_PINE : edgeTree, x, y, true, (std::uint8_t)(ch % 3u));
            }
        }
    }

    // Scattered park shade trees & meadow islands inside open park turf
    static const int kParkTrees[8][2] = {
        {4, 10}, {11, 7}, {4, 19}, {14, 9},
        {55, 6}, {63, 11}, {63, 19}, {54, 18}
    };
    for (int i = 0; i < 8; ++i) {
        int px = kParkTrees[i][0], py = kParkTrees[i][1];
        if (townTileAt(t, px, py) == TT_GRASS && townCellWalkable(t, px, py))
            addPropSafe(t, (i & 1) ? TP_PINE : edgeTree, px, py, true, (std::uint8_t)(i % 3));
    }

    // 9. Belt-and-suspenders BFS reachability verification & auto-repair
    auto clearSolidAt = [&](int tx, int ty) {
        t.props.erase(std::remove_if(t.props.begin(), t.props.end(),
            [&](const TownProp& p) { return p.solid && p.tx == tx && p.ty == ty; }),
            t.props.end());
    };
    auto openTile = [&](int tx, int ty) {
        if (!townInBounds(t, tx, ty) || occupiedByBuilding(t, tx, ty)) return;
        clearSolidAt(tx, ty);
        TownTileKind k = townTileAt(t, tx, ty);
        if (k == TT_WATER) setTile(t, tx, ty, TT_BRIDGE);
        else if (k == TT_LEDGE) setTile(t, tx, ty, TT_STAIRS);
        else if (k == TT_CASTLE_WALL || k == TT_CASTLE_ROOF) setTile(t, tx, ty, TT_CASTLE_ARCH);
        else if (k == TT_WALL_TOP || k == TT_WALL_FACE) setTile(t, tx, ty, TT_COBBLE);
        else if (k == TT_GRASS || k == TT_GRASS_DARK) setTile(t, tx, ty, TT_COBBLE);
    };
    std::vector<std::uint8_t> spawnVis(static_cast<std::size_t>(t.w) * t.h, 0);
    auto rebuildVis = [&]() {
        std::fill(spawnVis.begin(), spawnVis.end(), 0);
        std::queue<std::pair<int, int>> q;
        if (townCellWalkable(t, t.spawnTx, t.spawnTy)) {
            spawnVis[static_cast<std::size_t>(t.spawnTy) * t.w + t.spawnTx] = 1;
            q.push({t.spawnTx, t.spawnTy});
        }
        static const int dx4[4] = { 1, -1, 0, 0 }, dy4[4] = { 0, 0, 1, -1 };
        while (!q.empty()) {
            auto [bx, by] = q.front(); q.pop();
            for (int d = 0; d < 4; ++d) {
                int nx = bx + dx4[d], ny = by + dy4[d];
                if (!townInBounds(t, nx, ny)) continue;
                std::size_t i = static_cast<std::size_t>(ny) * t.w + nx;
                if (spawnVis[i] || !townCellWalkable(t, nx, ny)) continue;
                spawnVis[i] = 1;
                q.push({nx, ny});
            }
        }
    };
    clearSolidAt(t.spawnTx, t.spawnTy);
    rebuildVis();
    auto ensureReach = [&](int gx, int gy) {
        if (!townInBounds(t, gx, gy)) return;
        clearSolidAt(gx, gy);
        if (!townCellWalkable(t, gx, gy)) openTile(gx, gy);
        if (spawnVis[static_cast<std::size_t>(gy) * t.w + gx]) return;
        const std::size_t N = static_cast<std::size_t>(t.w) * t.h;
        std::vector<int> prev(N, -1);
        std::queue<int> q;
        int start = gy * t.w + gx;
        prev[start] = start; q.push(start);
        int hit = -1;
        static const int dx4[4] = { 1, -1, 0, 0 }, dy4[4] = { 0, 0, 1, -1 };
        while (!q.empty()) {
            int cur = q.front(); q.pop();
            if (spawnVis[cur]) { hit = cur; break; }
            int cx = cur % t.w, cy = cur / t.w;
            for (int d = 0; d < 4; ++d) {
                int nx = cx + dx4[d], ny = cy + dy4[d];
                if ((nx < 1 || ny < 2 || nx >= t.w - 1 || ny >= t.h - 1) &&
                    !(townInBounds(t, nx, ny) && townTileAt(t, nx, ny) == TT_GATE_FLOOR)) continue;
                int ni = ny * t.w + nx;
                if (prev[ni] >= 0 || occupiedByBuilding(t, nx, ny)) continue;
                prev[ni] = cur; q.push(ni);
            }
        }
        if (hit >= 0) {
            for (int p = hit; p != start; p = prev[p]) openTile(p % t.w, p / t.w);
            openTile(gx, gy);
            rebuildVis();
        }
    };
    for (const auto& b : t.buildings) ensureReach(b.doorTx, b.doorTy);
    for (const auto& g : t.gates)     ensureReach(g.tx, g.ty);
    auto isReach = [&](int x, int y) {
        return townInBounds(t, x, y) && spawnVis[static_cast<std::size_t>(y) * t.w + x] != 0;
    };

    // 10. 4 Hidden Royal Capital Chests (Castle Bailey, West Park, East Orchard, SE Alley!)
    static const int kChestSpots[4][2] = {
        { 18, 24 }, // Castle Lower Bailey bastion corner
        { 5,  16 }, // West Botanical Park pond nook
        { 62, 15 }, // East Royal Orchard spring alcove
        { 49, 12 }, // Castle Upper Keep East corner terrace
    };
    for (int ci = 0; ci < 4; ++ci) {
        int tx = kChestSpots[ci][0], ty = kChestSpots[ci][1];
        if (!isReach(tx, ty) || townDoorAt(t, tx, ty) >= 0) continue;
        TownChest ch;
        ch.id = (static_cast<std::uint64_t>(t.townSeed) << 32) ^ (0x54E57000u + static_cast<std::uint64_t>(ci));
        ch.tx = tx; ch.ty = ty;
        if (ci == 0)      { ch.gil = 120 + t.dangerTier * 20; }
        else if (ci == 1) { ch.item = 0; ch.amount = 2; } // Potions
        else if (ci == 2) { ch.item = 2; ch.amount = 1; } // Ether / Tonic
        else              { ch.gil = 200 + t.dangerTier * 30; }
        t.chests.push_back(ch);
    }

    // 11. Living Royal Capital NPCs (Story anchors + Castle Guards + Nobles + Townfolk!)
    auto addNpc = [&](TownNpcArchetype arch, int tx, int ty, int sprVar, int questId, const std::string& name) {
        addNpcNonBlocking(t, spawnVis, arch, tx, ty, sprVar, questId, name);
    };

    // South city gate guards + Castle gatehouse & upper terrace royal knights!
    addNpc(TNPC_GUARD, mainX - 1, t.h - 3, 2, -1, "Gate Guard");
    addNpc(TNPC_GUARD, mainX + 2, t.h - 3, 2, -1, "City Watch");
    addNpc(TNPC_GUARD, 31, 24, 2, -1, "Royal Guard");
    addNpc(TNPC_GUARD, 36, 24, 2, -1, "Royal Guard");
    addNpc(TNPC_GUARD, 31, 18, 2, -1, "Palace Knight");
    addNpc(TNPC_GUARD, 38, 10, 2, -1, "Captain Vane");
    // Castle nobles & scholars strolling the waterfall terrace
    addNpc(TNPC_VILLAGER, 26, 17, 5, -1, "Lady Isolde");
    addNpc(TNPC_VILLAGER, 41, 17, 1, -1, "Royal Scribe");
    addNpc(TNPC_VILLAGER, 9,  16, 3, -1, "Park Botanist");
    addNpc(TNPC_FARMER,   58, 11, 3, -1, "Royal Gardener");
    // Plaza Elder & story NPCs!
    addNpc(TNPC_ELDER, mainX + 1, mainY, 0, t.isStartTown ? 2 : -1,
           t.isStartTown ? "Elder Rowan" : ("Lord Mayor of " + t.name));
    if (t.isStartTown) {
        addNpc(TNPC_FARMER,   11, 47,        3, 0, "Farmer Hale");
        addNpc(TNPC_VILLAGER, mainX - 2, mainY + 1, 1, 1, "Maren");
        addNpc(TNPC_VILLAGER, 42, mainY - 1, 5, 3, "Nell");
        addNpc(TNPC_FERRYMAN, mainX + 2, t.h - 5, 4, 4, "Ferryman Bel");
        addNpc(TNPC_CHILD,    mainX - 4, mainY, 6, -1, "Pip");
        addNpc(TNPC_MERCHANT, mainX + 5, mainY, 4, -1, "Peddler");
    } else {
        addNpc(TNPC_MERCHANT, mainX - 4, mainY + 1, 4, -1, "Market Vendor");
        addNpc(TNPC_MERCHANT, 58, 47, 4, -1, "Silk Merchant");
        addNpc(TNPC_VILLAGER, 22, mainY + 1, 1, -1, "Sera");
        addNpc(TNPC_VILLAGER, 46, mainY + 1, 5, -1, "Corin");
        addNpc(TNPC_CHILD,    mainX - 3, southLaneY, 6, -1, "Toby");
        // Canon commission givers (questId 100+CQ_*; town.cpp speaks for them)
        if (t.name == "Aurenhold") {
            addNpc(TNPC_VILLAGER, mainX - 3, mainY - 1, 5, 100, "Mother Sella");
            addNpc(TNPC_VILLAGER, mainX + 4, mainY - 1, 3, 106, "Petra Vale");
        } else if (t.name == "Alderhelm") {
            addNpc(TNPC_VILLAGER, mainX + 3, mainY - 1, 3, 107, "Tola Renwick");
        } else if (t.name == "Ironhold") {
            addNpc(TNPC_GUARD, mainX + 4, mainY + 1, 2, 103, "Captain Dreya");
        } else if (t.name == "Emberwatch") {
            addNpc(TNPC_VILLAGER, mainX - 3, mainY + 1, 3, 105, "Petra Vale");
        }
    }
    addNpc(TNPC_ANIMAL, mainX + 3, mainY + 2, rng.range(0, 2), -1, "Royal Hound");
    addNpc(TNPC_ANIMAL, 11, 16, rng.range(0, 2), -1, "Park Cat");
}

TownDef townGenerate(std::uint32_t worldSeed, const OwSiteInfo& site) {
    TownDef t;
    t.worldSeed = worldSeed;
    t.owTx = site.tx;
    t.owTy = site.ty;
    t.townSeed = owHash2(site.tx, site.ty, worldSeed ^ 0x70A470A4u);
    t.tier = site.isStartTown ? TIER_CITY : townTierForSite(site.type);
    t.climate = site.climate;
    t.isStartTown = site.isStartTown;
    t.dangerTier = owDangerTier(site.tx, site.ty);
    t.name = site.name.empty() ? owSettlementName(worldSeed, site.tx, site.ty, site.type, site.climate) : site.name;

    Rng rng(t.townSeed);

    if (site.type == OWS_HARBOR) {
        buildHarbor(t, rng);
        return t;
    }

    // Elmswick (start capital!) & ~40% of world TIER_CITY capitals use the grand
    // Parcelyte-style multi-tiered Royal Castle Citadel + 25-building city!
    if (t.isStartTown || (t.tier == TIER_CITY && (rng.range(0, 4) < 2))) {
        buildRoyalCitadelCity(t, site, rng);
        return t;
    }

    // 1. Dimensions, layout archetype & primary axes per tier
    //    Compact classic Lufia II SNES proportions: tight alleys, rich multi-tier clusters,
    //    varied non-cubic silhouettes, MORE buildings instead of bloated empty lawns!
    enum TownLayout {
        TL_CROSSROADS = 0,       // tight central square crossroad + staggered clusters
        TL_VERT_CANAL = 1,       // Lufia II Elcid-style vertical river canal + terrace wall + twin bridges
        TL_RING_PARK = 2,        // compact loop boulevard wrapping central island pond & park
        TL_ACROPOLIS = 3,        // off-center elevated stone terrace court + winding side lanes
        TL_HORIZ_CANAL = 4,      // Venetian E-W stone canal + 3 wide bridges
        TL_STEPPED_TERRACE = 5,  // staggered multi-elevation retaining-wall terraces + twin plazas
        TL_LAKESIDE_COVE = 6,    // curved scenic bay corner + jutting wooden fishing pier
        TL_FOREST_GLADE = 7,     // carved woodland clearing + curving paths + campfire ring
        TL_MARKET_BOULEVARD = 8, // cozy bustling bazaar promenade lined with flower & goods stalls
        TL_TWIN_ISLANDS = 9,     // intersecting N-S & E-W canals + 4-bridge central island plaza
        TL_MOAT_BASTION = 10,    // Lufia II walled fortress town wrapped by a 2-tile sapphire moat + bridges
        TL_HILL_TERRACE = 11     // Lufia II tapered pine hill-town with stepped retaining wall + church crown
    };
    TownLayout layout = TL_HILL_TERRACE; // Elmswick: iconic terraced pine-clearing hometown!
    if (!t.isStartTown) {
        if (t.tier == TIER_HAMLET) {
            static const TownLayout kHamletPool[9] = {
                TL_VERT_CANAL, TL_MOAT_BASTION, TL_HILL_TERRACE,
                TL_FOREST_GLADE, TL_STEPPED_TERRACE, TL_LAKESIDE_COVE,
                TL_RING_PARK, TL_CROSSROADS, TL_MARKET_BOULEVARD
            };
            layout = kHamletPool[rng.range(0, 8)];
        } else {
            // Bias slightly toward the most distinctive non-cubic Lufia II silhouettes
            static const TownLayout kTownPool[15] = {
                TL_VERT_CANAL, TL_MOAT_BASTION, TL_HILL_TERRACE,
                TL_VERT_CANAL, TL_MOAT_BASTION, TL_HILL_TERRACE,
                TL_STEPPED_TERRACE, TL_LAKESIDE_COVE, TL_FOREST_GLADE,
                TL_ACROPOLIS, TL_RING_PARK, TL_HORIZ_CANAL,
                TL_MARKET_BOULEVARD, TL_TWIN_ISLANDS, TL_CROSSROADS
            };
            layout = kTownPool[rng.range(0, 14)];
        }
    }
    t.layoutStyle = static_cast<std::uint8_t>(layout);

    // Distinct per-town Lufia II roof/facade accent palette:
    // 0=warm terracotta (Elcid), 1=slate blue (walled moat town), 2=indigo violet (hill town),
    // 3=alpine spruce green, 4=sunlit warm ochre
    if (t.isStartTown) {
        t.roofPalette = 0;
    } else if (layout == TL_MOAT_BASTION) {
        t.roofPalette = (rng.range(0, 2) == 0) ? 2 : 1; // iconic slate-blue / indigo roofs
    } else if (layout == TL_HILL_TERRACE) {
        t.roofPalette = (rng.range(0, 2) == 0) ? 0 : 2; // indigo-violet / warm terracotta roofs
    } else if (t.climate == OWC_SNOW) {
        t.roofPalette = (rng.range(0, 1) == 0) ? 1 : 3;
    } else if (t.climate == OWC_SAND) {
        t.roofPalette = (rng.range(0, 1) == 0) ? 4 : 0;
    } else {
        t.roofPalette = static_cast<std::uint8_t>(rng.range(0, 4));
    }

    // Choose cohesive perimeter border style:
    // 0 = lush woodland pine/oak clearing, 1 = flowering garden hedges + shade trees,
    // 2 = rustic timber fences + trees/bushes, 3 = natural biome rocks + pines/oaks,
    // 4 = Lufia II stepped stone bastion wall + wrap-around sapphire moat
    if (layout == TL_MOAT_BASTION) {
        t.borderStyle = 4;
    } else if (t.climate == OWC_SAND) {
        t.borderStyle = (layout == TL_MARKET_BOULEVARD || t.tier == TIER_CITY) ? 2 : 3;
    } else if (t.climate == OWC_SNOW) {
        t.borderStyle = (rng.range(0, 2) == 0) ? 3 : 0;
    } else if (layout == TL_FOREST_GLADE || layout == TL_HILL_TERRACE || layout == TL_VERT_CANAL) {
        t.borderStyle = 0;
    } else if (layout == TL_MARKET_BOULEVARD || layout == TL_ACROPOLIS || t.tier == TIER_CITY) {
        t.borderStyle = (rng.range(0, 2) == 0) ? 0 : 1;
    } else if (t.isStartTown) {
        t.borderStyle = 0;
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
    bool hasMoat = (layout == TL_MOAT_BASTION);
    int moatPad = 4;     // outer grass (0..1) + 2-tile moat (2..3) + bastion wall (4)
    bool hasCove = (layout == TL_LAKESIDE_COVE);
    bool coveEast = ((t.townSeed >> 5) & 1u) != 0u;
    int coveX0 = 0, coveX1 = 0, coveY0 = 0, coveY1 = 0;

    // Tighter classic SNES town footprints — expanded by BUILDING COUNT & TIERS, not sprawl!
    if (t.tier == TIER_HAMLET) {
        t.w = (layout == TL_MOAT_BASTION) ? 38
            : ((layout == TL_VERT_CANAL || layout == TL_LAKESIDE_COVE) ? 36 : 34);
        t.h = (layout == TL_MOAT_BASTION) ? 28
            : ((layout == TL_RING_PARK || layout == TL_STEPPED_TERRACE || layout == TL_LAKESIDE_COVE || layout == TL_HILL_TERRACE) ? 26 : 24);
        mainX = (layout == TL_ACROPOLIS) ? 12
              : (layout == TL_LAKESIDE_COVE ? (coveEast ? 13 : t.w - 15)
              : (layout == TL_VERT_CANAL ? (t.w / 2 - 3) : (t.w / 2 - 1)));
        mainY = (layout == TL_HILL_TERRACE) ? 12
              : ((layout == TL_MOAT_BASTION) ? 14 : 11);
        southLaneY = hasMoat ? (t.h - moatPad - 3) : (t.h - 4);
        if (layout == TL_VERT_CANAL) {
            hasVertCanal = true;
            vertCanalX = (rng.range(0, 1) == 0) ? (mainX + 4) : (mainX - 4);
        }
    } else if (t.tier == TIER_TOWN) {
        t.w = (layout == TL_MOAT_BASTION) ? 48
            : ((layout == TL_VERT_CANAL || layout == TL_TWIN_ISLANDS) ? 46 : 44);
        t.h = (layout == TL_MOAT_BASTION) ? 34
            : ((layout == TL_HORIZ_CANAL || layout == TL_TWIN_ISLANDS) ? 32 : 30);
        if (layout == TL_ACROPOLIS) {
            mainX = (rng.range(0, 1) == 0) ? 15 : (t.w - 17);
        } else if (layout == TL_LAKESIDE_COVE) {
            mainX = coveEast ? 16 : (t.w - 18);
        } else if (layout == TL_VERT_CANAL) {
            mainX = t.w / 2 - 2 + rng.range(-1, 1);
        } else if ((layout == TL_CROSSROADS || layout == TL_FOREST_GLADE || layout == TL_STEPPED_TERRACE) && !t.isStartTown) {
            mainX = t.w / 2 - 1 + rng.range(-2, 2);
        } else {
            mainX = t.w / 2 - 1;
        }
        mainY = (layout == TL_MOAT_BASTION) ? 16
              : ((layout == TL_HILL_TERRACE) ? 13 : 12);
        southLaneY = hasMoat ? (t.h - moatPad - 3) : (t.h - 4);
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
            vertCanalX = (rng.range(0, 1) == 0) ? (mainX + 3) : (mainX - 4);
        }
    } else {
        t.w = (layout == TL_MOAT_BASTION) ? 56
            : ((layout == TL_VERT_CANAL || layout == TL_TWIN_ISLANDS) ? 54 : 50);
        t.h = (layout == TL_MOAT_BASTION) ? 38
            : ((layout == TL_RING_PARK || layout == TL_TWIN_ISLANDS) ? 36 : 34);
        mainX = (layout == TL_ACROPOLIS) ? ((rng.range(0, 1) == 0) ? 17 : (t.w - 19))
              : (layout == TL_LAKESIDE_COVE ? (coveEast ? 19 : t.w - 21) : (t.w / 2 - 1));
        mainY = (layout == TL_MOAT_BASTION) ? 17 : 13;
        southLaneY = hasMoat ? (t.h - moatPad - 3) : (t.h - 4);
        if (layout == TL_VERT_CANAL) {
            hasVertCanal = true;
            vertCanalX = (rng.range(0, 1) == 0) ? (mainX + 3) : (mainX - 4);
        } else if (layout == TL_TWIN_ISLANDS) {
            hasHorizCanal = true;
            horizCanalY = 19;
            hasVertCanal = true;
            vertCanalX = (rng.range(0, 1) == 0) ? (mainX + 3) : (mainX - 4);
        } else if (layout == TL_HORIZ_CANAL) {
            hasHorizCanal = true;
            horizCanalY = 19;
        }
    }
    if (hasCove) {
        int coveW = (t.tier == TIER_HAMLET) ? 10 : (t.tier == TIER_TOWN ? 13 : 15);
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

    // 3. Organic Lufia II Street Spine (NO artificial edge-hugging rectangular perimeter box!)
    //    Only extend cardinal exit roads all the way to the map edge when that gate is open!
    std::uint8_t earlyGmask = static_cast<std::uint8_t>(site.gateMask | 0x04u);
    TownTileKind street = (t.tier == TIER_HAMLET || layout == TL_FOREST_GLADE) ? TT_ROAD
                        : ((layout == TL_STEPPED_TERRACE && (t.townSeed & 1u)) ? TT_ROAD : TT_COBBLE);
    TownTileKind laneKind = hasMoat ? TT_COBBLE : street;

    int ewX0 = (earlyGmask & 0x08u) ? 1 : (hasMoat ? (moatPad + 3) : 6);
    int ewX1 = (earlyGmask & 0x02u) ? (t.w - 2) : (hasMoat ? (t.w - moatPad - 4) : (t.w - 7));
    int nsY0 = (earlyGmask & 0x01u) ? 2 : (hasMoat ? (moatPad + 3) : std::max(5, mainY - 5));
    // Main E-W avenue (stops organically at outer clusters when gate is closed!)
    fillRect(t, ewX0, mainY, ewX1, mainY + 1, street);
    // Main N-S boulevard (always reaches South gate; stops at crown plaza when North gate closed!)
    fillRect(t, mainX, nsY0, mainX + 1, t.h - 2, street);
    // Compact inner south residential lane (trimmed inward so corners carve organically!)
    int sInset = hasMoat ? (moatPad + 4) : ((t.tier == TIER_HAMLET) ? 6 : 7);
    if (sInset < t.w - 1 - sInset) {
        fillRect(t, sInset, southLaneY, t.w - 1 - sInset, southLaneY, laneKind);
    }
    // Bridge anchor columns for horizontal canals (no full-height rectangular perimeter frame!)
    int westWalk = std::max(5, mainX - (t.tier == TIER_HAMLET ? 8 : 11));
    int eastWalk = std::min(t.w - 6, mainX + (t.tier == TIER_HAMLET ? 9 : 12));
    if (hasHorizCanal) {
        fillRect(t, westWalk, mainY, westWalk, southLaneY, laneKind);
        fillRect(t, eastWalk, mainY, eastWalk, southLaneY, laneKind);
    }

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
    t.spawnTy = hasMoat ? (t.h - moatPad - 3) : (t.h - 3);

    // 4b. Lufia II Moat Bastion Ring (Map 2: stepped stone fortification wall wrapped by a 2-tile
    //     sapphire water moat + outer pine-dotted grass berm + arched gate bridges!)
    auto inBastionIsland = [&](int x, int y, int inset) -> bool {
        int x0 = moatPad + inset;
        int x1 = t.w - 1 - moatPad - inset;
        int y0 = moatPad + inset;
        int y1 = t.h - 1 - moatPad - inset;
        if (x < x0 || x > x1 || y < y0 || y > y1) return false;
        int notch = (t.tier == TIER_HAMLET) ? 2 : 3;
        int dx = std::min(x - x0, x1 - x);
        int dy = std::min(y - y0, y1 - y);
        return (dx + dy) >= notch;
    };
    if (hasMoat) {
        // Clear outer area to lush meadow, carve 2-tile sapphire moat, erect 1-tile stone bastion wall!
        for (int y = 2; y < t.h - 1; ++y) {
            for (int x = 1; x < t.w - 1; ++x) {
                bool inInner = inBastionIsland(x, y, 1);
                bool inWall  = inBastionIsland(x, y, 0) && !inInner;
                bool inMoat  = !inBastionIsland(x, y, 0) && inBastionIsland(x, y, -2);
                if (inWall) {
                    setTile(t, x, y, TT_WALL_FACE);
                } else if (inMoat) {
                    setTile(t, x, y, TT_WATER);
                } else if (!inInner) {
                    // Outer grass berm outside the moat
                    setTile(t, x, y, ((owHash2(x, y, t.townSeed ^ 0xBEE1u) % 5u) == 0u) ? TT_GRASS_DARK : TT_GRASS);
                }
            }
        }
        // Promote north-facing wall tops slightly for crisp 3/4 bastion cap
        for (int y = 2; y < t.h - 2; ++y) {
            for (int x = 1; x < t.w - 1; ++x) {
                if (townTileAt(t, x, y) == TT_WALL_FACE && townTileAt(t, x, y + 1) == TT_WALL_FACE) {
                    setTile(t, x, y, TT_WALL_TOP);
                }
            }
        }
        // Carve crisp 2-tile cobblestone approaches + arched stone moat bridges at every open gate!
        for (auto& g : t.gates) {
            if (g.dir == 2) { // South gate
                for (int y = t.h - 2; y >= southLaneY; --y) {
                    for (int dx = 0; dx <= 1; ++dx) {
                        TownTileKind cur = townTileAt(t, mainX + dx, y);
                        setTile(t, mainX + dx, y, (cur == TT_WATER) ? TT_BRIDGE : TT_COBBLE);
                    }
                }
                g.spawnTx = mainX;
                g.spawnTy = t.h - 2;
                addPropSafe(t, TP_TORCH, mainX - 1, t.h - 1 - moatPad, false);
                addPropSafe(t, TP_TORCH, mainX + 2, t.h - 1 - moatPad, false);
            } else if (g.dir == 0) { // North gate
                for (int y = 2; y <= mainY; ++y) {
                    for (int dx = 0; dx <= 1; ++dx) {
                        TownTileKind cur = townTileAt(t, mainX + dx, y);
                        setTile(t, mainX + dx, y, (cur == TT_WATER) ? TT_BRIDGE : TT_COBBLE);
                    }
                }
                g.spawnTx = mainX;
                g.spawnTy = 2;
                addPropSafe(t, TP_TORCH, mainX - 1, moatPad, false);
                addPropSafe(t, TP_TORCH, mainX + 2, moatPad, false);
            } else if (g.dir == 3) { // West gate
                for (int x = 1; x <= mainX; ++x) {
                    for (int dy = 0; dy <= 1; ++dy) {
                        TownTileKind cur = townTileAt(t, x, mainY + dy);
                        setTile(t, x, mainY + dy, (cur == TT_WATER) ? TT_BRIDGE : TT_COBBLE);
                    }
                }
                g.spawnTx = 1;
                g.spawnTy = mainY;
                addPropSafe(t, TP_TORCH, moatPad, mainY - 1, false);
                addPropSafe(t, TP_TORCH, moatPad, mainY + 2, false);
            } else if (g.dir == 1) { // East gate
                for (int x = t.w - 2; x >= mainX + 1; --x) {
                    for (int dy = 0; dy <= 1; ++dy) {
                        TownTileKind cur = townTileAt(t, x, mainY + dy);
                        setTile(t, x, mainY + dy, (cur == TT_WATER) ? TT_BRIDGE : TT_COBBLE);
                    }
                }
                g.spawnTx = t.w - 2;
                g.spawnTy = mainY;
                addPropSafe(t, TP_TORCH, t.w - 1 - moatPad, mainY - 1, false);
                addPropSafe(t, TP_TORCH, t.w - 1 - moatPad, mainY + 2, false);
            }
        }
        // Scatter cozy pines & bushes along the outer grassy bank around the moat!
        for (int y = 2; y < t.h - 1; ++y) {
            for (int x = 1; x < t.w - 1; ++x) {
                if (inBastionIsland(x, y, -2)) continue;
                TownTileKind tk = townTileAt(t, x, y);
                if (tk != TT_GRASS && tk != TT_GRASS_DARK) continue;
                if (std::abs(x - mainX) <= 2 || std::abs(y - mainY) <= 2) continue;
                std::uint32_t oh = owHash2(x, y, t.townSeed ^ 0x40A7u);
                if ((oh % 3u) == 0u) {
                    TownPropKind pk = (t.climate == OWC_SAND) ? TP_ROCK
                                    : ((oh & 4u) ? TP_PINE : TP_TREE);
                    addPropSafe(t, pk, x, y, true, static_cast<std::uint8_t>(oh % 3u));
                } else if ((oh % 5u) == 1u) {
                    addPropSafe(t, TP_BUSH, x, y, false, static_cast<std::uint8_t>(oh & 1u));
                }
            }
        }
        // Trim street lanes strictly inside the inner bastion ring
        for (int x = moatPad + 2; x <= t.w - moatPad - 3; ++x) {
            if (inBastionIsland(x, southLaneY, 1) && townTileAt(t, x, southLaneY) == TT_GRASS)
                setTile(t, x, southLaneY, TT_COBBLE);
        }
    }

    // 4c. Lufia II Stone Terrace Retaining Walls (TT_LEDGE) & Chiseled Stairs (TT_STAIRS)!
    //     Creates crisp multi-elevation SNES diorama depth like Map 1 (Elcid) & Map 3 (hill-town).
    bool hasNorthTerrace = false;
    int northLedgeY = mainY - 2;
    if (!hasMoat && (layout == TL_HILL_TERRACE || layout == TL_VERT_CANAL ||
                     layout == TL_STEPPED_TERRACE || layout == TL_ACROPOLIS)) {
        hasNorthTerrace = true;
        int lx0 = (layout == TL_HILL_TERRACE) ? std::max(5, mainX - (t.tier == TIER_HAMLET ? 9 : 13))
                : (layout == TL_ACROPOLIS ? std::max(3, mainX - 10) : 3);
        int lx1 = (layout == TL_HILL_TERRACE) ? std::min(t.w - 6, mainX + (t.tier == TIER_HAMLET ? 10 : 14))
                : (layout == TL_ACROPOLIS ? std::min(t.w - 4, mainX + 11) : t.w - 4);
        northLedgeY = (layout == TL_HILL_TERRACE) ? (mainY - 2) : (mainY - 1);
        for (int x = lx0; x <= lx1; ++x) {
            TownTileKind cur = townTileAt(t, x, northLedgeY);
            if (cur == TT_WATER || cur == TT_BRIDGE || cur == TT_WALL_TOP || cur == TT_WALL_FACE) continue;
            if (x == mainX || x == mainX + 1) {
                setTile(t, x, northLedgeY, TT_STAIRS);
            } else {
                setTile(t, x, northLedgeY, TT_LEDGE);
            }
        }
        // Carve crisp flanking side stair flights so lateral terraces connect smoothly!
        int sideStepW = (lx0 + mainX) / 2;
        int sideStepE = (mainX + 1 + lx1) / 2;
        for (int sx : { sideStepW, sideStepE }) {
            if (sx > lx0 + 1 && sx < lx1 - 1 &&
                townTileAt(t, sx, northLedgeY) == TT_LEDGE &&
                (!hasVertCanal || sx < vertCanalX - 1 || sx > vertCanalX + 2)) {
                setTile(t, sx, northLedgeY, TT_STAIRS);
                if (sx + 1 < lx1 - 1 && townTileAt(t, sx + 1, northLedgeY) == TT_LEDGE &&
                    (!hasVertCanal || sx + 1 < vertCanalX - 1 || sx + 1 > vertCanalX + 2)) {
                    setTile(t, sx + 1, northLedgeY, TT_STAIRS);
                }
            }
        }
        // Symmetrical Lufia II hill-town flowerbeds flanking the grand central staircase!
        if (layout == TL_HILL_TERRACE) {
            if (townTileAt(t, mainX - 2, northLedgeY + 1) != TT_WATER)
                addPropSafe(t, TP_FLOWERBED, mainX - 2, northLedgeY + 1, false);
            if (townTileAt(t, mainX + 3, northLedgeY + 1) != TT_WATER)
                addPropSafe(t, TP_FLOWERBED, mainX + 3, northLedgeY + 1, false);
            if (townTileAt(t, mainX - 1, northLedgeY - 1) != TT_WATER)
                addPropSafe(t, TP_FLOWERBED, mainX - 1, northLedgeY - 1, false);
            if (townTileAt(t, mainX + 2, northLedgeY - 1) != TT_WATER)
                addPropSafe(t, TP_FLOWERBED, mainX + 2, northLedgeY - 1, false);
        }
    }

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
    // Center the fountain/well landmark inside the town square crossroads rather than
    // tucking it onto the bottom-left curb. Variant 1 (fountain.png, 34x34) spans 2 tiles
    // (mainX..mainX+1) centered symmetrically over the 2-tile avenue.
    int wellY = (layout == TL_RING_PARK || py1 < mainY + 2) ? mainY : (mainY + 1);
    auto canPlaceCenterWell = [&](int wx, int wy) -> bool {
        TownTileKind tk = townTileAt(t, wx, wy);
        if (tk == TT_WATER || tk == TT_BRIDGE) return false;
        if (hasVertCanal && wx >= vertCanalX - 1 && wx <= vertCanalX + 2) return false;
        if (wellVar == 1) {
            TownTileKind tk2 = townTileAt(t, wx + 1, wy);
            if (tk2 == TT_WATER || tk2 == TT_BRIDGE) return false;
            if (hasVertCanal && wx + 1 >= vertCanalX - 1 && wx + 1 <= vertCanalX + 2) return false;
        }
        return true;
    };
    if (canPlaceCenterWell(mainX, wellY)) {
        addPropSafe(t, TP_WELL, mainX, wellY, true, wellVar);
    } else if (canPlaceCenterWell((px0 + mainX) / 2, wellY)) {
        addPropSafe(t, TP_WELL, (px0 + mainX) / 2, wellY, true, wellVar);
    } else if (canPlaceCenterWell(mainX + 2, wellY)) {
        addPropSafe(t, TP_WELL, mainX + 2, wellY, true, wellVar);
    } else {
        addDryPlaza(TP_WELL, px0, wellY, true, wellVar);
    }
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

    // 6. Tight, Multi-Tier Staggered Lufia II Building Placement!
    //    Replaces the rigid single-line north row + distant south row with 3 organic vertical tiers
    //    (upper/crown, mid-flank terraces, lower gate-lane) + tight side-by-side paired townhouses
    //    (0-gap clusters like Lufia II Maps 1 & 3) and MORE buildings inside compact footprints!
    std::vector<LotSlot> northLots;
    std::vector<LotSlot> midLots;
    std::vector<LotSlot> southLots;
    northLots.reserve(10);
    midLots.reserve(8);
    southLots.reserve(10);

    // Strict geometric clearance check: bounds, moat island, waterways, ledges, overlap & roof-to-door gap
    auto canFitBuilding = [&](int leftX, int baseTy, int fw, int fh) -> bool {
        int rightX = leftX + fw - 1;
        int topY   = baseTy - fh + 1;
        int doorX  = leftX + fw / 2;
        int doorY  = baseTy + 1;
        if (leftX < 2 || rightX > t.w - 3 || topY < 3 || baseTy > t.h - 4) return false;
        if (doorY > t.h - 2) return false;
        if (hasMoat) {
            for (int y = topY; y <= doorY; ++y)
                for (int x = leftX; x <= rightX; ++x)
                    if (!inBastionIsland(x, y, 1)) return false;
        }
        // Keep central gate approach corridors open
        if (leftX <= mainX + 1 && rightX >= mainX && topY <= t.h - 2 && doorY >= 2) {
            // Allow north crown centerpiece right above mainX ONLY when there is no north gate!
            bool hasNorthGate = (gmask & 0x01u) != 0u;
            if (hasNorthGate || baseTy >= mainY - 2) return false;
        }
        // Never overlap main E-W avenue when West/East gate passes through
        if (topY <= mainY + 1 && baseTy >= mainY) return false;
        // Never overlap solid plaza landmark props
        for (const auto& pr : t.props) {
            if (!pr.solid) continue;
            if (pr.tx >= leftX && pr.tx <= rightX && pr.ty >= topY && pr.ty <= doorY) return false;
        }
        // Never build on water, bridges, walls, ledges, stairs, or gate exits
        for (int y = topY; y <= baseTy; ++y) {
            for (int x = leftX; x <= rightX; ++x) {
                TownTileKind k = townTileAt(t, x, y);
                if (k == TT_WATER || k == TT_BRIDGE || k == TT_WALL_TOP ||
                    k == TT_WALL_FACE || k == TT_LEDGE || k == TT_STAIRS || k == TT_GATE_FLOOR)
                    return false;
            }
        }
        TownTileKind dk = townTileAt(t, doorX, doorY);
        if (dk == TT_WATER || dk == TT_WALL_TOP || dk == TT_WALL_FACE || dk == TT_LEDGE || dk == TT_GATE_FLOOR)
            return false;
        // Also ensure at least one tile above door on top roof band doesn't sit in water/wall for neat framing
        if (hasVertCanal && leftX <= vertCanalX + 1 && rightX >= vertCanalX) return false;
        if (hasHorizCanal && topY <= horizCanalY + 1 && doorY >= horizCanalY) return false;
        // Check against already-placed buildings (0-tile side-by-side OK for paired cottages; keep roof off doors!)
        for (const auto& b : t.buildings) {
            int bL = b.tx - b.w / 2;
            int bR = bL + b.w - 1;
            int bT = b.ty - b.h + 1;
            bool xOverlap = (leftX <= bR && rightX >= bL);
            if (!xOverlap) continue;
            // Strict vertical overlap or insufficient visual roof-to-door clearance (need >= 2 tiles below doorTy!)
            if (topY <= b.doorTy + 1 && doorY + 1 >= bT) return false;
            if (b.doorTx >= leftX && b.doorTx <= rightX && topY <= b.doorTy + 2 && baseTy >= b.ty) return false;
            if (doorX >= bL && doorX <= bR && bT <= doorY + 2 && b.ty >= baseTy) return false;
        }
        return true;
    };

    auto tryPlaceAt = [&](int x0, int w, int yBase, TownBuildingKind kind, int laneY, int& houseCounter) -> bool {
        auto [fw, fh] = footprintForKind(kind);
        if (fw > w) w = fw;
        int leftX = x0 + (w - fw) / 2;
        if (!canFitBuilding(leftX, yBase, fw, fh)) {
            // Try gentle ±1 tile local nudge for tight packing
            static const int kNudge[6][2] = { {0,-1}, {0,1}, {-1,0}, {1,0}, {-2,0}, {2,0} };
            bool found = false;
            for (const auto& nd : kNudge) {
                if (canFitBuilding(leftX + nd[0], yBase + nd[1], fw, fh)) {
                    leftX += nd[0];
                    yBase += nd[1];
                    found = true;
                    break;
                }
            }
            if (!found) return false;
        }
        LotSlot slot{ leftX, fw, yBase, yBase < mainY, fw };
        placeBuildingInLot(t, slot, kind, laneY, houseCounter, t.isStartTown);
        // Connect doorstep horizontally toward mainX or nearest road lane for tight Lufia II cobble yards
        const auto& placed = t.buildings.back();
        TownTileKind apron = (t.tier == TIER_HAMLET && layout == TL_FOREST_GLADE) ? TT_ROAD : TT_COBBLE;
        int targetY = (laneY >= 2 && laneY < t.h - 1) ? laneY : mainY;
        int sy0 = std::min(placed.doorTy, targetY);
        int sy1 = std::max(placed.doorTy, targetY);
        for (int y = sy0; y <= sy1; ++y) {
            TownTileKind cur = townTileAt(t, placed.doorTx, y);
            if (cur == TT_LEDGE) setTile(t, placed.doorTx, y, TT_STAIRS);
            else if (cur == TT_WATER) setTile(t, placed.doorTx, y, TT_BRIDGE);
            else if (cur == TT_GRASS || cur == TT_GRASS_DARK) setTile(t, placed.doorTx, y, apron);
        }
        // Keep horizontal link back to mainX on mid-tier clusters
        if (yBase > mainY + 1 && yBase < southLaneY - 3) {
            int hx0 = std::min(placed.doorTx, mainX);
            int hx1 = std::max(placed.doorTx, mainX);
            int linkY = placed.doorTy + 1;
            if (linkY < t.h - 2) {
                for (int x = hx0; x <= hx1; ++x) {
                    if (occupiedByBuilding(t, x, linkY)) break;
                    TownTileKind cur = townTileAt(t, x, linkY);
                    if (cur == TT_WALL_TOP || cur == TT_WALL_FACE) break;
                    if (cur == TT_WATER) setTile(t, x, linkY, TT_BRIDGE);
                    else if (cur == TT_GRASS || cur == TT_GRASS_DARK) setTile(t, x, linkY, apron);
                }
            }
        }
        return true;
    };

    int nYBase = hasMoat ? (moatPad + 4)
               : (hasNorthTerrace ? std::max(6, northLedgeY - 2)
               : ((t.tier == TIER_HAMLET) ? 7 : ((t.tier == TIER_TOWN) ? 8 : 9)));
    int sYBase = southLaneY - 2;
    int midYBase = (mainY + 1 + sYBase - 2) / 2;
    if (midYBase < mainY + 4) midYBase = mainY + 4;

    int houseCounter = 0;
    auto pickHouseKind = [&]() -> TownBuildingKind {
        return static_cast<TownBuildingKind>(TB_HOUSE0 + rng.range(0, 4));
    };

    if (t.isStartTown) {
        // Elmswick (44x30, TL_HILL_TERRACE): iconic tight Lufia II multi-tier terraced pine village!
        // Tier 1 — Elevated northern stone terrace crown (above TT_LEDGE + stairs!)
        tryPlaceAt(mainX - 7, 5, 7, TB_MANOR, mainY, houseCounter);
        tryPlaceAt(mainX + 4, 5, 7, TB_TEMPLE, mainY, houseCounter);
        // Tier 2 — Staggered upper terrace shoulders (stepping diagonally out like Map 3!)
        tryPlaceAt(7,  5, 9, TB_SHOP, mainY, houseCounter);
        tryPlaceAt(32, 5, 9, TB_SMITHY, mainY, houseCounter);
        // Tier 3 — Cozy mid-town flanks (eliminating empty side lawns!)
        tryPlaceAt(5,  5, mainY + 5, TB_INN, mainY + 1, houseCounter);
        tryPlaceAt(10, 4, mainY + 6, TB_HOUSE0, mainY + 1, houseCounter); // paired 0-gap neighbor!
        tryPlaceAt(31, 4, mainY + 5, TB_HOUSE1, mainY + 1, houseCounter);
        tryPlaceAt(35, 4, mainY + 6, TB_HOUSE2, mainY + 1, houseCounter); // paired 0-gap neighbor!
        // Tier 4 — Lower staggered gate-lane houses + lush garden/market corners
        tryPlaceAt(7,  4, sYBase,     TB_HOUSE3, southLaneY, houseCounter);
        tryPlaceAt(14, 4, sYBase - 1, TB_HOUSE4, southLaneY, houseCounter);
        tryPlaceAt(27, 4, sYBase - 1, TB_HOUSE0, southLaneY, houseCounter);
        tryPlaceAt(33, 4, sYBase,     TB_HOUSE1, southLaneY, houseCounter);
        // Cozy open-lot turnip garden & market stall tucked right beside the south lane
        if (townCellWalkable(t, 12, sYBase)) {
            addPropSafe(t, TP_MARKET_FLOWERS_RED, mainX - 4, mainY + 3, true);
            addPropSafe(t, TP_MARKET_FLOWERS_ORANGE, mainX + 5, mainY + 3, true);
            addPropSafe(t, TP_BARREL, 12, sYBase, true);
            addPropSafe(t, TP_FLOWERBED, 13, sYBase + 1, false);
        }
    } else {
        // Dynamically pack tight, non-uniform, staggered lots across 3 vertical tiers!
        auto colBlocked = [&](int x, int tierRow) {
            int basePad = hasMoat ? (moatPad + 2)
                        : ((layout == TL_FOREST_GLADE) ? 4
                        : ((layout == TL_HILL_TERRACE && tierRow == 0) ? 6 : 3));
            if (x < basePad || x > t.w - 1 - basePad) return true;
            if (x >= mainX - 1 && x <= mainX + 2) return true;
            if (hasVertCanal && x >= vertCanalX - 1 && x <= vertCanalX + 2) return true;
            if (hasCove && tierRow >= 1 && x >= coveX0 - 2 && x <= coveX1 + 1) return true;
            // Ring park keeps its central pond & boulevard open on mid-tier
            if (layout == TL_RING_PARK && tierRow == 1 &&
                x >= mainX - 6 && x <= mainX + 7) return true;
            return false;
        };

        auto packStaggeredRow = [&](std::vector<LotSlot>& out, int baseY, int tierRow,
                                    int maxSlots, int minW, int prefW, bool allowTightPair) {
            int x = 2;
            std::vector<std::pair<int, int>> spans;
            while (x <= t.w - 3) {
                while (x <= t.w - 3 && colBlocked(x, tierRow)) ++x;
                int s0 = x;
                while (x <= t.w - 3 && !colBlocked(x, tierRow)) ++x;
                int s1 = x - 1;
                if (s1 - s0 + 1 >= minW) spans.push_back({s0, s1});
            }
            // Asymmetrical per-town slope direction so rows cascade naturally instead of forming a flat line!
            int slopeDir = ((t.townSeed >> (3 + tierRow)) & 1u) ? 1 : -1;
            for (const auto& sp : spans) {
                int cur = sp.first;
                int idxInSpan = 0;
                while (cur + minW - 1 <= sp.second && (int)out.size() < maxSlots) {
                    int rem = sp.second - cur + 1;
                    int w = prefW;
                    if (rem < w) w = rem;
                    else if (rem >= minW + minW && rem < prefW + 1 + minW) w = minW;
                    if (w > 7) w = 7;

                    // Compute dramatic but readable organic Y-stagger per archetype!
                    int distFromCenter = std::abs((cur + w / 2) - mainX);
                    int ly = baseY;
                    if (tierRow == 0) {
                        if (layout == TL_HILL_TERRACE) {
                            // Cascading bell/pyramid: high crown near mainX, stepping down outward!
                            ly = baseY + std::min(3, distFromCenter / 5);
                        } else if (layout == TL_VERT_CANAL || layout == TL_TWIN_ISLANDS) {
                            // Elcid-style asymmetric cluster heights across both canal banks
                            bool eastBank = (cur > vertCanalX);
                            ly = baseY + (eastBank ? ((idxInSpan & 1) ? 0 : -1) : ((idxInSpan & 1) ? 2 : 0));
                        } else if (layout == TL_MOAT_BASTION) {
                            // Tightly hugging stepped bastion wall with ±1/2 cluster offset
                            ly = baseY + ((distFromCenter > 9) ? 2 : ((idxInSpan & 1) ? 1 : 0));
                        } else if (layout == TL_ACROPOLIS) {
                            ly = baseY + ((distFromCenter <= 8) ? -1 : 2);
                        } else {
                            // Every remaining layout STILL breaks the flat single-line top row!
                            int wave = ((idxInSpan % 3) == 1) ? 2 : (((idxInSpan % 3) == 2) ? -1 : 0);
                            ly = baseY + wave * slopeDir + (distFromCenter > 13 ? 1 : 0);
                        }
                        int loY = hasMoat ? (moatPad + 3) : 5;
                        int hiY = hasNorthTerrace ? std::max(loY, northLedgeY - 1) : std::max(loY, mainY - 2);
                        ly = std::max(loY, std::min(hiY, ly));
                    } else if (tierRow == 1) {
                        // Mid-flank tier tucked snugly between mainY and southLaneY
                        ly = baseY + ((idxInSpan & 1) ? 1 : -1) * slopeDir;
                        ly = std::max(mainY + 4, std::min(southLaneY - 5, ly));
                    } else {
                        // South tier staggered ±2 tiles
                        int step = ((idxInSpan & 1) ? -2 : 0) + ((layout == TL_HILL_TERRACE && distFromCenter > 10) ? -1 : 0);
                        ly = std::max(mainY + 6, std::min(southLaneY - 1, baseY + step));
                    }

                    out.push_back({cur, w, ly, tierRow == 0, w});
                    // Allow authentic Lufia II 0-tile side-by-side paired townhouses (like C+D & E+F)!
                    int gap = (allowTightPair && (idxInSpan % 2 == 0) && rng.range(0, 2) != 0) ? 0 : 1;
                    cur += w + gap;
                    ++idxInSpan;
                }
            }
        };

        int maxNorth = (t.tier == TIER_HAMLET) ? 5 : (t.tier == TIER_TOWN ? 6 : 7);
        int maxMid   = (t.tier == TIER_HAMLET) ? 2 : (t.tier == TIER_TOWN ? 4 : 6);
        int maxSouth = (t.tier == TIER_HAMLET) ? 4 : (t.tier == TIER_TOWN ? 6 : 7);
        packStaggeredRow(northLots, nYBase, 0, maxNorth, 4, (t.tier == TIER_CITY ? 6 : 5), true);
        if (southLaneY - mainY >= 10 && !hasHorizCanal) {
            packStaggeredRow(midLots, midYBase, 1, maxMid, 4, 5, true);
        }
        packStaggeredRow(southLots, sYBase, 2, maxSouth, 4, 5, true);

        // Build complete building roster (MORE tight cozy buildings per town than before!)
        //   Hamlet: 5-6 buildings (Shop, Inn, + 3-4 houses)
        //   Town:   9-11 buildings (Shop, Inn, Manor, Temple, Smithy, + 4-6 houses)
        //   City:  12-15 buildings (Castle, Manor, Temple, Shop, Inn, Smithy, + 6-9 houses)
        std::vector<TownBuildingKind> mustPlace;
        int extraHouses = 0;
        if (t.tier == TIER_HAMLET) {
            mustPlace = { TB_SHOP, TB_INN, pickHouseKind(), pickHouseKind() };
            extraHouses = rng.range(1, 2);
        } else if (t.tier == TIER_TOWN) {
            mustPlace = { TB_TEMPLE, TB_MANOR, TB_SHOP, TB_INN, TB_SMITHY };
            extraHouses = rng.range(4, 6);
        } else {
            mustPlace = { TB_CASTLE, TB_TEMPLE, TB_MANOR, TB_SHOP, TB_INN, TB_SMITHY };
            extraHouses = rng.range(6, 9);
        }

        // Assemble candidate slots in organic priority order:
        // Crown centerpiece (if no north gate on hill-town / acropolis / castle city!) -> north -> mid -> south
        struct TimedLot { LotSlot slot; int laneY; int tierRow; };
        std::vector<TimedLot> pool;
        pool.reserve(northLots.size() + midLots.size() + southLots.size() + 2);

        // Special iconic Lufia II Map 3 northern crown church/castle centered directly at the top of the stairs!
        if ((gmask & 0x01u) == 0u && !hasMoat &&
            (layout == TL_HILL_TERRACE || layout == TL_ACROPOLIS || t.tier == TIER_CITY)) {
            int cw = (t.tier == TIER_CITY) ? 7 : 5;
            int cy = hasNorthTerrace ? std::max(5, northLedgeY - 2) : 6;
            pool.push_back({ LotSlot{ mainX + 1 - cw / 2, cw, cy, true, cw }, mainY, 0 });
        }

        // Shuffle within each tier slightly so civic buildings don't always repeat left-to-right!
        auto shuffleLots = [&](std::vector<LotSlot>& v) {
            for (int i = (int)v.size() - 1; i > 0; --i)
                std::swap(v[i], v[rng.range(0, i)]);
        };
        shuffleLots(northLots);
        shuffleLots(midLots);
        shuffleLots(southLots);

        // Interleave tiers so shops/inns/smithies naturally appear in mid & south quarters too!
        std::size_t ni = 0, mi = 0, si = 0;
        if (ni < northLots.size()) pool.push_back({ northLots[ni++], mainY, 0 });
        if (ni < northLots.size()) pool.push_back({ northLots[ni++], mainY, 0 });
        while (ni < northLots.size() || mi < midLots.size() || si < southLots.size()) {
            if (mi < midLots.size())   pool.push_back({ midLots[mi++], mainY + 1, 1 });
            if (ni < northLots.size()) pool.push_back({ northLots[ni++], mainY, 0 });
            if (si < southLots.size()) pool.push_back({ southLots[si++], southLaneY, 2 });
        }

        // Place Castle/Temple/Manor first on best upper/wide lots, then shuffle Shop/Inn/Smithy across pool
        std::vector<bool> used(pool.size(), false);
        auto placeOne = [&](TownBuildingKind k, bool preferUpper) -> bool {
            auto [fw, fh] = footprintForKind(k);
            // Pass 1: matching tier preference & width
            for (std::size_t i = 0; i < pool.size(); ++i) {
                if (used[i]) continue;
                if (preferUpper && pool[i].tierRow != 0) continue;
                if (pool[i].slot.width < fw) continue;
                if (tryPlaceAt(pool[i].slot.x0, pool[i].slot.width, pool[i].slot.yBase, k, pool[i].laneY, houseCounter)) {
                    used[i] = true;
                    return true;
                }
            }
            // Pass 2: any open lot in pool
            for (std::size_t i = 0; i < pool.size(); ++i) {
                if (used[i]) continue;
                if (tryPlaceAt(pool[i].slot.x0, std::max(pool[i].slot.width, fw), pool[i].slot.yBase, k, pool[i].laneY, houseCounter)) {
                    used[i] = true;
                    return true;
                }
            }
            // Pass 3: deterministic grid scan fallback so Shop/Inn/Temple NEVER fail to place!
            int yMin = hasMoat ? (moatPad + 3) : 5;
            int yMax = hasMoat ? (t.h - moatPad - 3) : (t.h - 4);
            int xMin = hasMoat ? (moatPad + 2) : 2;
            int xMax = hasMoat ? (t.w - moatPad - 2 - fw) : (t.w - 2 - fw);
            for (int y = yMin; y <= yMax; y += 2) {
                for (int x = xMin; x <= xMax; x += 2) {
                    int lane = (y < mainY) ? mainY : ((y < southLaneY - 3) ? (mainY + 1) : southLaneY);
                    if (tryPlaceAt(x, fw, y, k, lane, houseCounter)) return true;
                }
            }
            return false;
        };

        // Shuffle Shop/Inn/Smithy order slightly while keeping Castle/Temple/Manor majestic up north
        for (TownBuildingKind k : mustPlace) {
            bool preferUp = (k == TB_CASTLE || k == TB_TEMPLE || k == TB_MANOR);
            placeOne(k, preferUp);
        }
        int housesPlaced = 0;
        for (int h = 0; h < extraHouses; ++h) {
            if (placeOne(pickHouseKind(), false)) ++housesPlaced;
        }
        // Always satisfy townVerify() minimum 4 buildings
        while (t.buildings.size() < 4) {
            if (!placeOne(pickHouseKind(), false)) break;
        }
        (void)housesPlaced;

        // Turn up to 2 remaining unused open lots into cozy turnip gardens / market stalls / mini-parks!
        int decoKind = 0;
        for (std::size_t i = 0; i < pool.size() && decoKind < 3; ++i) {
            if (used[i]) continue;
            const auto& sl = pool[i].slot;
            if (sl.width < 4 || sl.yBase - 3 < 3 || sl.yBase >= t.h - 2) continue;
            bool clear = true;
            for (int y = sl.yBase - 3; y <= sl.yBase + 1 && clear; ++y) {
                for (int x = sl.x0; x < sl.x0 + sl.width && clear; ++x) {
                    if (hasMoat && !inBastionIsland(x, y, 1)) clear = false;
                    if (occupiedByBuilding(t, x, y)) clear = false;
                    TownTileKind tk = townTileAt(t, x, y);
                    if (tk != TT_GRASS && tk != TT_GRASS_DARK) clear = false;
                }
            }
            if (clear) {
                decorateOpenLot(t, sl, decoKind++, rng);
            }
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
        if (t.borderStyle == 0 || t.borderStyle == 4) {
            // Woodland treeline: layered oaks, pines & biome-matched shrubs/hedges
            if (horizEdge) {
                if ((x % 2) == 0)
                    addPropSafe(t, ((bh & 3u) != 0u && t.climate != OWC_SAND) ? TP_PINE : edgeTree, x, y, false, var);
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
    // 8a-ii. Non-Cubic Lufia II Carved Organic Perimeter Silhouettes!
    //        Every non-moat town carves thick pine/oak/rock groves deeply into its outer corners
    //        & unused flanks so NO town ever looks like the same flat rectangular cube!
    //        Shapes: 0 = Tapered Hilltop Bell (Map 3), 1 = Irregular Elcid Clearing (Map 1),
    //                2 = Rounded Elliptical Glade, 3 = Diagonal Asymmetric L-Notch, 4 = Clover Bevel
    if (!hasMoat) {
        int shapeMode = 0;
        if (layout == TL_HILL_TERRACE)      shapeMode = 0;
        else if (layout == TL_VERT_CANAL)   shapeMode = 1;
        else if (layout == TL_FOREST_GLADE) shapeMode = 2;
        else                                shapeMode = static_cast<int>((t.townSeed >> 7) % 5u);

        bool flipX = ((t.townSeed >> 11) & 1u) != 0u;
        int scale = (t.tier == TIER_HAMLET) ? 0 : (t.tier == TIER_TOWN ? 1 : 2);

        // Protect buildings (+1 roof/side pad, +2 door apron), gate corridors, plaza, canals & ledges
        std::vector<std::uint8_t> keepOpen(static_cast<std::size_t>(t.w) * static_cast<std::size_t>(t.h), 0);
        auto markKeep = [&](int x0, int y0, int x1, int y1) {
            for (int y = std::max(0, y0); y <= std::min(t.h - 1, y1); ++y)
                for (int x = std::max(0, x0); x <= std::min(t.w - 1, x1); ++x)
                    keepOpen[static_cast<std::size_t>(y) * t.w + x] = 1;
        };
        for (const auto& b : t.buildings) {
            int bL = b.tx - b.w / 2;
            markKeep(bL - 1, b.ty - b.h - 1, bL + b.w, b.doorTy + 1);
        }
        markKeep(px0 - 2, py0 - 2, px1 + 2, py1 + 2);
        // Protect open gate avenues cleanly
        for (const auto& g : t.gates) {
            if (g.dir == 0) markKeep(g.tx - 1, 0, g.tx + 2, mainY + 1);
            if (g.dir == 2) markKeep(g.tx - 1, mainY, g.tx + 2, t.h - 1);
            if (g.dir == 3) markKeep(0, g.ty - 1, mainX + 1, g.ty + 2);
            if (g.dir == 1) markKeep(mainX, g.ty - 1, t.w - 1, g.ty + 2);
        }
        if (hasVertCanal) markKeep(vertCanalX - 2, 0, vertCanalX + 3, t.h - 1);
        if (hasHorizCanal) markKeep(0, horizCanalY - 2, t.w - 1, horizCanalY + 3);
        if (hasCove) markKeep(coveX0 - 2, coveY0 - 2, coveX1 + 2, coveY1 + 2);
        for (int y = 2; y < t.h - 1; ++y) {
            for (int x = 1; x < t.w - 1; ++x) {
                TownTileKind tk = townTileAt(t, x, y);
                if (tk == TT_COBBLE || tk == TT_ROAD || tk == TT_COURT ||
                    tk == TT_BRIDGE || tk == TT_STAIRS || tk == TT_LEDGE ||
                    tk == TT_SOIL || tk == TT_WATER || tk == TT_GATE_FLOOR) {
                    keepOpen[static_cast<std::size_t>(y) * t.w + x] = 1;
                }
            }
        }
        // Keep interior garden/market/landmark props untouched (don't punch bright holes around corner trees!)
        for (const auto& p : t.props) {
            if (p.kind == TP_TREE || p.kind == TP_PINE || p.kind == TP_BUSH) continue;
            if (p.tx >= 2 && p.tx <= t.w - 3 && p.ty >= 3 && p.ty <= t.h - 3)
                markKeep(p.tx - 1, p.ty - 1, p.tx + 1, p.ty + 1);
        }

        for (int cy = 2; cy < t.h - 1; ++cy) {
            for (int cx = 1; cx < t.w - 1; ++cx) {
                if (keepOpen[static_cast<std::size_t>(cy) * t.w + cx]) continue;
                int ex = flipX ? ((t.w - 1) - cx) : cx;
                int dL = ex - 1;
                int dR = (t.w - 2) - ex;
                int dT = cy - 2;
                int dB = (t.h - 2) - cy;
                int dX = std::min(dL, dR);
                int dY = std::min(dT, dB);
                int jitter = static_cast<int>(owHash2(cx / 2, cy / 2, t.townSeed ^ 0xCA77Eu) % 3u) - 1;

                bool carve = false;
                if (shapeMode == 0) {
                    // Tapered hilltop bell / pine clearing (Map 3 — deep NW & NE shoulders, rounded south bevel,
                    // lush northern pine woodland framing the roofs!)
                    int northShoulder = 14 + scale * 3 + jitter;
                    int southBevel    = 9 + scale * 2 + jitter;
                    if (dL + dT * 2 < northShoulder || dR + dT * 2 < northShoulder) carve = true;
                    if (dL + dB < southBevel || dR + dB < southBevel) carve = true;
                    if (dT <= 2 + (jitter > 0 ? 1 : 0)) carve = true;
                    if (dX <= 2 + ((cy + jitter) & 1)) carve = true;
                } else if (shapeMode == 1) {
                    // Irregular Elcid forest clearing (Map 1 — thick hugging asymmetric woodland corners!)
                    if (dL + dT < 11 + scale * 2 + jitter) carve = true;
                    if (dR + dB < 12 + scale * 2 + jitter) carve = true;
                    if (dR + dT < 8 + scale * 2 + jitter) carve = true;
                    if (dL + dB < 8 + scale * 2 + jitter) carve = true;
                    if (dT <= 1 + ((cx / 3) & 1)) carve = true;
                    if (dX <= 2 && ((cy + jitter) % 3 != 0)) carve = true;
                } else if (shapeMode == 2) {
                    // Deep rounded elliptical woodland glade
                    float nx = (float)(cx - t.w * 0.5f) / (float)(t.w * 0.43f);
                    float ny = (float)(cy - t.h * 0.5f) / (float)(t.h * 0.42f);
                    if (nx * nx + ny * ny > 0.78f + jitter * 0.05f) carve = true;
                } else if (shapeMode == 3) {
                    // Dramatic diagonal asymmetric L-notch clearing
                    if (dL + dT < 15 + scale * 3 + jitter) carve = true;
                    if (dR + dB < 14 + scale * 3 + jitter) carve = true;
                    if (dX + dY < 6 + scale + jitter) carve = true;
                    if (dT <= 1) carve = true;
                } else {
                    // Deep octagonal clover clearing + wooded side inlets
                    if (dX + dY < 10 + scale * 2 + jitter) carve = true;
                    if (dX <= 3 && std::abs(cy - (mainY + 5)) <= 3) carve = true;
                    if (dT <= 1) carve = true;
                }

                if (!carve) continue;
                setTile(t, cx, cy, TT_GRASS_DARK);
                std::uint32_t ch = owHash2(cx, cy, t.townSeed ^ 0xF07E57u);
                std::uint8_t var = static_cast<std::uint8_t>(ch % 3u);
                // Thick solid forest/rock edge! Alternating pines & oaks for authentic Lufia II canopy depth
                if (t.climate == OWC_SAND) {
                    if (((cx + cy) & 1) == 0 || dX <= 1 || dY <= 1)
                        addPropSafe(t, (ch & 2u) ? TP_ROCK : TP_BUSH, cx, cy, true, var);
                } else if (t.borderStyle == 3) {
                    addPropSafe(t, ((ch % 3u) == 0u) ? TP_PINE : TP_ROCK, cx, cy, true, var);
                } else {
                    bool deepForest = (dX <= 3 || dY <= 3 || (dX + dY <= 8));
                    if (deepForest || ((cx + cy) & 1) == 0) {
                        TownPropKind treeP = (layout == TL_HILL_TERRACE || t.climate == OWC_SNOW || (ch & 1u))
                                           ? TP_PINE : edgeTree;
                        addPropSafe(t, treeP, cx, cy, true, var);
                    } else {
                        addPropSafe(t, (ch & 2u) ? TP_PINE : TP_BUSH, cx, cy, true,
                                    static_cast<std::uint8_t>(ch % 2u));
                    }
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

    // Precompute BFS reachability from spawn & guarantee EVERY gate & building door is reachable!
    auto clearSolidPropAt = [&](int tx, int ty) {
        t.props.erase(std::remove_if(t.props.begin(), t.props.end(),
            [&](const TownProp& p) { return p.solid && p.tx == tx && p.ty == ty; }),
            t.props.end());
    };
    auto openConnectorTile = [&](int tx, int ty) {
        if (!townInBounds(t, tx, ty) || occupiedByBuilding(t, tx, ty)) return;
        clearSolidPropAt(tx, ty);
        TownTileKind k = townTileAt(t, tx, ty);
        if (k == TT_WATER) setTile(t, tx, ty, TT_BRIDGE);
        else if (k == TT_LEDGE) setTile(t, tx, ty, TT_STAIRS);
        else if (k == TT_WALL_TOP || k == TT_WALL_FACE) setTile(t, tx, ty, TT_COBBLE);
        else if (k == TT_GRASS || k == TT_GRASS_DARK) setTile(t, tx, ty, (t.tier == TIER_HAMLET ? TT_ROAD : TT_COBBLE));
    };
    clearSolidPropAt(t.spawnTx, t.spawnTy);
    if (!townCellWalkable(t, t.spawnTx, t.spawnTy)) openConnectorTile(t.spawnTx, t.spawnTy);

    std::vector<std::uint8_t> spawnVis(static_cast<std::size_t>(t.w) * static_cast<std::size_t>(t.h), 0);
    auto rebuildSpawnVis = [&]() {
        std::fill(spawnVis.begin(), spawnVis.end(), 0);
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
    };
    rebuildSpawnVis();

    // Ensure every building doorstep & gate exit connects cleanly (carving stairs/bridge if isolated!)
    auto ensureReach = [&](int gx, int gy) {
        if (!townInBounds(t, gx, gy)) return;
        clearSolidPropAt(gx, gy);
        if (!townCellWalkable(t, gx, gy)) openConnectorTile(gx, gy);
        if (spawnVis[static_cast<std::size_t>(gy) * t.w + gx]) return;
        // Shortest building-avoiding path from (gx, gy) to any tile currently in spawnVis
        const std::size_t N = static_cast<std::size_t>(t.w) * static_cast<std::size_t>(t.h);
        std::vector<int> prev(N, -1);
        std::queue<int> q;
        int start = gy * t.w + gx;
        prev[start] = start;
        q.push(start);
        int hit = -1;
        static const int kDx4[4] = { 1, -1, 0, 0 };
        static const int kDy4[4] = { 0, 0, 1, -1 };
        while (!q.empty()) {
            int cur = q.front(); q.pop();
            if (spawnVis[cur]) { hit = cur; break; }
            int cx = cur % t.w, cy = cur / t.w;
            for (int d = 0; d < 4; ++d) {
                int nx = cx + kDx4[d], ny = cy + kDy4[d];
                if ((nx < 1 || ny < 2 || nx >= t.w - 1 || ny >= t.h - 1) &&
                    !(townInBounds(t, nx, ny) && townTileAt(t, nx, ny) == TT_GATE_FLOOR)) continue;
                int ni = ny * t.w + nx;
                if (prev[ni] >= 0 || occupiedByBuilding(t, nx, ny)) continue;
                prev[ni] = cur;
                q.push(ni);
            }
        }
        if (hit >= 0) {
            int p = hit;
            while (p != start) {
                openConnectorTile(p % t.w, p / t.w);
                p = prev[p];
            }
            openConnectorTile(gx, gy);
            rebuildSpawnVis();
        }
    };
    for (const auto& b : t.buildings) ensureReach(b.doorTx, b.doorTy);
    for (const auto& g : t.gates)     ensureReach(g.tx, g.ty);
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

    // 10. Populate Living Town NPCs (strictly non-blocking: never plugs bridges, stairs, gates, or doors!)
    auto addNpc = [&](TownNpcArchetype arch, int tx, int ty, int spriteVar, int questId, const std::string& name) {
        addNpcNonBlocking(t, spawnVis, arch, tx, ty, spriteVar, questId, name);
    };

    // South gate guard (on walled moat towns, post guards cleanly inside the bastion bridgehead!)
    int guardY = (layout == TL_MOAT_BASTION) ? std::max(mainY + 2, t.h - 7) : (t.h - 3);
    addNpc(TNPC_GUARD, mainX - 2, guardY, 2, -1, "Gate Guard");
    if (t.tier != TIER_HAMLET)
        addNpc(TNPC_GUARD, mainX + 3, guardY, 2, -1, "Town Watch");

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
        // Canon commission givers (questId 100+CQ_*; town.cpp speaks for them)
        if (t.name == "Aurenhold") {
            addNpc(TNPC_VILLAGER, mainX - 4, mainY - 1, 5, 100, "Mother Sella");
            addNpc(TNPC_VILLAGER, mainX + 5, mainY - 1, 3, 106, "Petra Vale");
        } else if (t.name == "Alderhelm") {
            addNpc(TNPC_VILLAGER, mainX + 4, mainY - 1, 3, 107, "Tola Renwick");
        } else if (t.name == "Ironhold") {
            addNpc(TNPC_GUARD, mainX + 4, mainY + 1, 2, 103, "Captain Dreya");
        } else if (t.name == "Emberwatch") {
            addNpc(TNPC_VILLAGER, mainX - 4, mainY + 1, 3, 105, "Petra Vale");
        } else if (t.name == "Barrowgate") {
            addNpc(TNPC_GUARD, mainX - 4, mainY + 1, 2, 101, "Ansel");
        } else if (t.name == "The Lamp Shore") {
            addNpc(TNPC_VILLAGER, mainX - 2, mainY + 1, 1, 104, "Maren");
        }
    }
    // Town animal (dog / cat / chicken)
    addNpc(TNPC_ANIMAL, mainX + 3, mainY + 2, rng.range(0, 2), -1, "Town Pet");

    return t;
}

TownDef townGenerateFromCoords(std::uint32_t worldSeed, int owTx, int owTy) {
    OwSiteInfo site;
    if (owSiteAtTile(worldSeed, owTx, owTy, site) && (owIsSettlement(site.type) || site.type == OWS_HARBOR)) {
        return townGenerate(worldSeed, site);
    }
    site.type = (owTx == 0 && owTy == 0) ? OWS_CITY : OWS_TOWN;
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

    // Every NPC spawn must be reachable and never occupy a bridge, stair, gate, arch, or doorway
    for (const auto& n : t.npcs) {
        if (!reachable(n.tx, n.ty))
            return fail("NPC unreachable: " + n.name);
        if (isChokepointTile(townTileAt(t, n.tx, n.ty)))
            return fail("NPC occupies chokepoint tile: " + n.name);
        if (townDoorAt(t, n.tx, n.ty) >= 0)
            return fail("NPC occupies building door: " + n.name);
    }

    // Every town chest must be reachable
    for (const auto& c : t.chests) {
        if (!reachable(c.tx, c.ty))
            return fail("town chest unreachable at (" + std::to_string(c.tx) + "," + std::to_string(c.ty) + ")");
    }

    // Verify all gates, building doors, and chests remain reachable even with ALL NPCs solid!
    std::string npcErr;
    if (!townAllTargetsReachableWithNpcs(t, -1, -1, &npcErr))
        return fail(npcErr);

    return true;
}

} // namespace apfa
