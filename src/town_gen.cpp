// town_gen.cpp — pure, deterministic, bounded Lufia II-style procedural town generator.
//
// A town is grown from its gates inward instead of being filled into a fixed
// template. Gate count and position, the street graph (bends, lanes, dead-end
// stubs), plaza shape, canal or pond, the walled compound of a city, lot sizes
// and rosters, kitchen gardens, street furniture and the woodland or stone
// boundary are all decided per seed, so two towns of the same tier never share
// a skeleton. Every door is joined to the street network by a doorstep path,
// and a final reachability pass clears any prop that sealed a target off.
#include "town_gen.hpp"

#include <algorithm>
#include <cmath>
#include <queue>
#include <utility>

namespace apfa {
namespace {

constexpr int kDx[4] = { 0, 1, 0, -1 };   // N, E, S, W
constexpr int kDy[4] = { -1, 0, 1, 0 };

struct Rng {
    using result_type = std::uint32_t;
    std::uint32_t s;
    explicit Rng(std::uint32_t seed) : s(seed ? seed : 0x9E3779B9u) {}
    std::uint32_t next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    static constexpr result_type min() { return 0u; }
    static constexpr result_type max() { return 0xFFFFFFFFu; }
    result_type operator()() { return next(); }
    int range(int lo, int hi) {
        if (hi <= lo) return lo;
        return lo + static_cast<int>(next() % static_cast<std::size_t>(hi - lo + 1));
    }
    bool chance(int pct) { return static_cast<int>(next() % 100u) < pct; }
};

inline void setTile(TownDef& t, int tx, int ty, TownTileKind k) {
    if (tx < 0 || ty < 0 || tx >= t.w || ty >= t.h) return;
    t.tiles[static_cast<std::size_t>(ty) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(tx)] = k;
}

void addPropSafe(TownDef& t, TownPropKind kind, int tx, int ty, bool solid, std::uint8_t var = 0) {
    if (!townInBounds(t, tx, ty)) return;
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

bool isCivicKind(TownBuildingKind k) {
    return k >= TB_SHOP;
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
                "Crew Quarters", "Tire Tech Bay", "Telemetry Room",
                "Fuel & Gear Nook", "Pit Crew Bunk"
            };
            return std::string(kCottage[houseIdx % 5]) + (isStartTown ? "" : " " + std::to_string(houseIdx + 1));
        }
    }
}

bool occupiedFootprint(const TownDef& t, int tx, int ty) {
    for (const auto& b : t.buildings) {
        int leftX = b.tx - b.w / 2;
        int rightX = leftX + b.w - 1;
        int topY = b.ty - b.h + 1;
        if (tx >= leftX && tx <= rightX && ty >= topY && ty <= b.ty) return true;
    }
    return false;
}

// Planner flags: what each cell is reserved for while the town is grown.
enum : std::uint16_t {
    OC_STREET = 1,    // street, lane, bridge or plaza tile
    OC_PATH   = 2,    // doorstep path
    OC_PAVED  = 4,    // plaza / court paving
    OC_WATER  = 8,
    OC_WALL   = 16,   // boundary or compound masonry: never paved, never built on
    OC_LOT    = 32,   // building footprint plus side margins
    OC_ROOF   = 64,   // roof overhang zone: never paved or built
    OC_APRON  = 128,  // doorstep apron: never a prop or NPC
    OC_YARD   = 256   // fenced kitchen garden
};

constexpr std::uint16_t kBlocking = OC_STREET | OC_PATH | OC_PAVED | OC_WATER | OC_WALL |
                                    OC_LOT | OC_ROOF | OC_APRON | OC_YARD;

struct SegH { int y, width, x0, x1; };
struct SegV { int x, width, y0, y1; };

struct Gen {
    TownDef& t;
    Rng& rng;
    std::vector<std::uint16_t> oc;
    std::vector<std::uint8_t> propAny;
    std::vector<std::uint8_t> propSolid;
    std::vector<std::uint8_t> foot;        // building footprint cells
    std::vector<std::pair<int, int>> streetCells;
    std::vector<std::pair<int, int>> junctions;
    std::vector<std::pair<int, int>> doorJoin;   // per building: street tile its path meets
    std::vector<std::pair<int, int>> chestSpots;
    std::vector<std::pair<int, int>> gardenGates;
    std::vector<SegH> segsH;
    std::vector<SegV> segsV;

    TownTileKind mainK = TT_ROAD, laneK = TT_DIRT, plazaK = TT_COBBLE, apronK = TT_DIRT;
    bool wallN = true, wallS = true, wallW = true, wallE = true;
    bool snow = false, sand = false;
    int vx = 0, vxTop = 0, jogY = -1, hy = 0, hyE = 0, jogX = -1;
    int yTop = 0;
    int px0 = 0, py0 = 0, px1 = 0, py1 = 0;
    int compX0 = -1, compX1 = -1, compBot = -1;
    int houseCounter = 0;

    std::vector<int> bfsDist;
    std::vector<int> bfsParent;
    int bfsStamp = 0;

    Gen(TownDef& t_, Rng& r_) : t(t_), rng(r_) {
        const std::size_t n = static_cast<std::size_t>(t.w) * static_cast<std::size_t>(t.h);
        oc.assign(n, 0);
        propAny.assign(n, 0);
        propSolid.assign(n, 0);
        foot.assign(n, 0);
        bfsDist.assign(n, 0);
        bfsParent.assign(n, -1);
    }

    bool in(int x, int y) const { return x >= 0 && y >= 0 && x < t.w && y < t.h; }
    std::size_t idx(int x, int y) const { return static_cast<std::size_t>(y) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(x); }
    std::uint16_t at(int x, int y) const { return in(x, y) ? oc[idx(x, y)] : 0xFFFF; }
    TownTileKind tile(int x, int y) const { return townTileAt(t, x, y); }
    void mark(int x, int y, std::uint16_t b) { if (in(x, y)) oc[idx(x, y)] |= b; }
    void unmark(int x, int y, std::uint16_t b) { if (in(x, y)) oc[idx(x, y)] &= static_cast<std::uint16_t>(~b); }
    bool hasProp(int x, int y) const { return in(x, y) && propAny[idx(x, y)] != 0; }

    // Same contract as townCellWalkable, answered from the planner grids.
    bool isWalkableTile(int x, int y) const {
        if (!in(x, y)) return false;
        std::size_t i = idx(x, y);
        if (foot[i] || propSolid[i]) return false;
        TownTileKind k = t.tiles[i];
        return k != TT_WALL_TOP && k != TT_WALL_FACE && k != TT_WATER && k != TT_QUAY;
    }

    bool freeGrass(int x, int y) const {
        if (!in(x, y)) return false;
        const std::size_t i = idx(x, y);
        if (oc[i] != 0 || propAny[i]) return false;
        TownTileKind k = t.tiles[i];
        return k == TT_GRASS || k == TT_GRASS_DARK;
    }

    void prop(TownPropKind k, int x, int y, bool solid, unsigned var = 0) {
        addPropSafe(t, k, x, y, solid, static_cast<std::uint8_t>(var));
        if (in(x, y)) {
            propAny[idx(x, y)] = 1;
            if (solid) propSolid[idx(x, y)] = 1;
        }
    }

    void pave(int x, int y, TownTileKind k, std::uint16_t flag) {
        if (!in(x, y)) return;
        const std::size_t i = idx(x, y);
        if (oc[i] & (OC_WALL | OC_WATER | OC_YARD | OC_LOT | OC_ROOF | OC_APRON)) return;
        t.tiles[i] = k;
        if (!(oc[i] & OC_STREET) && (flag & OC_STREET)) streetCells.push_back({x, y});
        oc[i] |= flag;
    }
    void paveH(int x0, int x1, int y, int width, TownTileKind k, std::uint16_t flag) {
        if (x0 > x1) std::swap(x0, x1);
        for (int yy = y; yy < y + width; ++yy)
            for (int x = x0; x <= x1; ++x)
                pave(x, yy, k, flag);
    }
    void paveV(int x, int y0, int y1, int width, TownTileKind k, std::uint16_t flag) {
        if (y0 > y1) std::swap(y0, y1);
        for (int xx = x; xx < x + width; ++xx)
            for (int y = y0; y <= y1; ++y)
                pave(xx, y, k, flag);
    }

    TownPropKind treeKind(unsigned h) const {
        if (snow) return (h % 5 == 0) ? TP_TREE : TP_PINE;
        if (sand) return (h % 3 == 0) ? TP_DEADTREE : TP_YUCCA;
        return (h % 4 == 3) ? TP_PINE : TP_TREE;
    }
    unsigned treeVariant(unsigned h) const { return h % 3; }

    int clampi(int v, int lo, int hi) const { return std::max(lo, std::min(hi, v)); }
    void markFootprint(int cx, int bottom, int fw, int fh) {
        int left = cx - fw / 2;
        for (int y = bottom - fh + 1; y <= bottom; ++y)
            for (int x = left; x < left + fw; ++x)
                if (in(x, y)) foot[idx(x, y)] = 1;
    }
};

// ---------------------------------------------------------------- boundary
void layoutBoundary(Gen& g) {
    TownDef& t = g.t;
    const int w = t.w, h = t.h;
    int r = g.rng.range(0, 9);
    if (t.tier == TIER_CITY) {
        g.wallN = g.wallS = g.wallW = g.wallE = true;
    } else if (t.tier == TIER_TOWN) {
        g.wallN = true;
        g.wallS = g.wallW = g.wallE = (r < 2) || (g.sand && r < 6);
    } else {
        g.wallN = (r < 3) || g.sand;
        g.wallS = g.wallW = g.wallE = (r < 1) || (g.sand && r < 5);
    }

    // North: 2 rows (walkway cap + face) for walls, 2 rows of woodland otherwise.
    for (int x = 0; x < w; ++x) {
        g.mark(x, 0, OC_WALL);
        g.mark(x, 1, OC_WALL);
        if (g.wallN) { setTile(t, x, 0, TT_WALL_TOP); setTile(t, x, 1, TT_WALL_FACE); }
        else { setTile(t, x, 0, TT_GRASS_DARK); setTile(t, x, 1, TT_GRASS_DARK); if (g.tile(x, 2) == TT_GRASS) setTile(t, x, 2, TT_GRASS_DARK); }
    }
    for (int x = 0; x < w; ++x) {
        g.mark(x, h - 1, OC_WALL);
        if (g.wallS) setTile(t, x, h - 1, TT_WALL_FACE);
        else {
            setTile(t, x, h - 1, TT_GRASS_DARK); g.mark(x, h - 2, OC_WALL); setTile(t, x, h - 2, TT_GRASS_DARK);
            if (g.tile(x, h - 3) == TT_GRASS) setTile(t, x, h - 3, TT_GRASS_DARK);
        }
    }
    for (int y = 0; y < h; ++y) {
        g.mark(0, y, OC_WALL);
        g.mark(w - 1, y, OC_WALL);
        if (g.wallW) setTile(t, 0, y, TT_WALL_FACE);
        else { setTile(t, 0, y, TT_GRASS_DARK); g.mark(1, y, OC_WALL); setTile(t, 1, y, TT_GRASS_DARK); if (g.tile(2, y) == TT_GRASS) setTile(t, 2, y, TT_GRASS_DARK); }
        if (g.wallE) setTile(t, w - 1, y, TT_WALL_FACE);
        else { setTile(t, w - 1, y, TT_GRASS_DARK); g.mark(w - 2, y, OC_WALL); setTile(t, w - 2, y, TT_GRASS_DARK); if (g.tile(w - 3, y) == TT_GRASS) setTile(t, w - 3, y, TT_GRASS_DARK); }
    }
    if (g.wallN && g.wallW) g.prop(TP_TURRET, 0, 1, false);
    if (g.wallN && g.wallE) g.prop(TP_TURRET, w - 1, 1, false);
    if (g.wallS && g.wallW) g.prop(TP_TURRET, 0, h - 1, false);
    if (g.wallS && g.wallE) g.prop(TP_TURRET, w - 1, h - 1, false);
    if (g.wallN && !g.sand && !g.snow) {
        for (int x = 4; x < w - 4; x += 7)
            if (g.rng.chance(55)) g.prop(TP_WALL_IVY, x, 1, false);
    }
}

// ---------------------------------------------------------------- streets
struct StreetPlan {
    bool gN = false, gE = false, gW = false;
    bool templeCourt = false;
    int compH = 0;
};

StreetPlan planStreets(Gen& g) {
    StreetPlan p;
    const int w = g.t.w, h = g.t.h;
    const TownTier tier = g.t.tier;

    p.templeCourt = (tier == TIER_TOWN) && (g.t.isStartTown || g.rng.chance(55));
    p.gN = (tier != TIER_CITY) && !p.templeCourt && g.rng.chance(tier == TIER_HAMLET ? 25 : 45);
    const int ewPct = tier == TIER_HAMLET ? 35 : (tier == TIER_TOWN ? 55 : 70);
    p.gE = g.rng.chance(ewPct);
    p.gW = g.rng.chance(ewPct);
    if (tier != TIER_HAMLET && !p.gN && !p.gE && !p.gW) {
        if (g.rng.chance(50)) p.gE = true; else p.gW = true;
    }
    p.compH = 10 + g.rng.range(0, 3);

    g.vx = g.clampi(g.rng.range(w * 35 / 100, w * 60 / 100), 6, w - 8);
    g.vxTop = g.vx;
    g.jogY = -1;
    g.jogX = -1;

    // North end of the main N-S street: compound gate, shrine court, north
    // gate, or a short stub that ends in the woodland.
    if (tier == TIER_CITY)       g.yTop = p.compH + 3;
    else if (p.templeCourt)      g.yTop = 9 + g.rng.range(0, 2);
    else if (p.gN)               g.yTop = 2;
    else if (tier == TIER_HAMLET) g.yTop = 4 + g.rng.range(0, 1);
    else                         g.yTop = 6 + g.rng.range(0, 2);

    int hyLo = std::max(7, g.yTop + (tier == TIER_HAMLET ? 4 : 5));
    // Nothing can be built within six rows south of a street (roof
    // clearance), so the avenue sits above the middle and the map's lower
    // half can still carry a lane and a row of houses.
    int hyHi = tier == TIER_HAMLET ? h - 13 : h - 9;
    int hyPctLo = tier == TIER_HAMLET ? 40 : 40, hyPctHi = tier == TIER_HAMLET ? 50 : 54;
    g.hy = g.clampi(g.rng.range(h * hyPctLo / 100, h * hyPctHi / 100), hyLo, std::max(hyLo, hyHi));
    g.hyE = g.hy;

    // A single bend north of the plaza breaks the ruler-straight spine.
    if (tier != TIER_HAMLET && g.rng.chance(45) && g.yTop + 4 <= g.hy - 6) {
        int jogY = g.rng.range(g.yTop + 3, g.hy - 5);
        int d = g.rng.range(1, 2) * (g.rng.chance(50) ? 1 : -1);
        int nx = g.clampi(g.vx + d, 6, w - 8);
        if (nx != g.vx) { g.jogY = jogY; g.vxTop = nx; }
    }
    return p;
}

void carveMainStreets(Gen& g, const StreetPlan& p) {
    const int w = g.t.w, h = g.t.h;
    const int yBottom = h - 2;
    const TownTileKind K = g.mainK;

    if (g.jogY > 0) {
        g.paveV(g.vx, g.jogY + 1, yBottom, 2, K, OC_STREET);
        g.paveH(std::min(g.vx, g.vxTop), std::max(g.vx, g.vxTop) + 1, g.jogY, 2, K, OC_STREET);
        g.paveV(g.vxTop, g.yTop, g.jogY - 1, 2, K, OC_STREET);
        g.segsV.push_back({g.vx, 2, g.jogY + 1, yBottom});
        g.segsV.push_back({g.vxTop, 2, g.yTop, g.jogY - 1});
    } else {
        g.paveV(g.vx, g.yTop, yBottom, 2, K, OC_STREET);
        g.segsV.push_back({g.vx, 2, g.yTop, yBottom});
    }

    int x0 = p.gW ? 1 : g.rng.range(3, std::max(3, g.vx - 5));
    int x1 = p.gE ? w - 2 : g.rng.range(std::min(w - 4, g.vx + 6), w - 4);

    if (g.t.tier != TIER_HAMLET && g.rng.chance(40) && x1 - 4 > g.vx + 5) {
        int jogX = g.rng.range(g.vx + 4, x1 - 3);
        int d = g.rng.range(1, 2) * (g.rng.chance(50) ? 1 : -1);
        int ny = g.clampi(g.hy + d, 5, h - 6);
        if (ny != g.hy) {
            g.jogX = jogX;
            g.hyE = ny;
            g.paveH(x0, jogX - 1, g.hy, 2, K, OC_STREET);
            g.paveV(jogX, std::min(g.hy, g.hyE), std::max(g.hy, g.hyE) + 1, 2, K, OC_STREET);
            g.paveH(jogX + 2, x1, g.hyE, 2, K, OC_STREET);
            g.segsH.push_back({g.hy, 2, x0, jogX + 1});
            g.segsH.push_back({g.hyE, 2, jogX, x1});
            return;
        }
    }
    g.paveH(x0, x1, g.hy, 2, K, OC_STREET);
    g.segsH.push_back({g.hy, 2, x0, x1});
}

// 1-wide lanes: start on a perpendicular street, run until they join another
// street (junction) or reach their length (dead-end stub). Some bend a tile.
void laneH(Gen& g, int y, int xStart, int dir, int maxLen) {
    int x = xStart, len = 0, yCur = y;
    int bendAt = g.rng.chance(35) ? g.rng.range(2, std::max(3, maxLen / 2)) : -1;
    int xa = xStart, xb = xStart;
    while (len < maxLen) {
        int nx = x + dir;
        if (!g.in(nx, yCur) || (g.at(nx, yCur) & OC_WALL)) break;
        if (nx < 4 || nx > g.t.w - 5) break;            // keep the wooded fringe intact
        if (g.at(nx, yCur) & OC_STREET) { g.junctions.push_back({nx, yCur}); break; }
        if (!g.freeGrass(nx, yCur)) break;
        g.pave(nx, yCur, g.laneK, OC_STREET);
        x = nx; ++len;
        xa = std::min(xa, x); xb = std::max(xb, x);
        if (len == bendAt) {
            int ny = yCur + (g.rng.chance(50) ? 1 : -1);
            if (g.freeGrass(x, ny)) { g.pave(x, ny, g.laneK, OC_STREET); yCur = ny; }
        }
    }
    if (len > 0) g.segsH.push_back({y, 1, xa, xb});
}

void laneV(Gen& g, int x, int yStart, int dir, int maxLen) {
    int y = yStart, len = 0, xCur = x;
    int bendAt = g.rng.chance(35) ? g.rng.range(2, std::max(3, maxLen / 2)) : -1;
    int ya = yStart, yb = yStart;
    while (len < maxLen) {
        int ny = y + dir;
        if (!g.in(xCur, ny) || (g.at(xCur, ny) & OC_WALL)) break;
        if (ny < 8 || ny > g.t.h - 5) break;            // leave room for a house to cap the lane
        if (g.at(xCur, ny) & OC_STREET) { g.junctions.push_back({xCur, ny}); break; }
        if (!g.freeGrass(xCur, ny)) break;
        g.pave(xCur, ny, g.laneK, OC_STREET);
        y = ny; ++len;
        ya = std::min(ya, y); yb = std::max(yb, y);
        if (len == bendAt) {
            int nx = xCur + (g.rng.chance(50) ? 1 : -1);
            if (g.freeGrass(nx, y)) { g.pave(nx, y, g.laneK, OC_STREET); xCur = nx; }
        }
    }
    if (len > 0) g.segsV.push_back({x, 1, ya, yb});
}

void carveLanes(Gen& g) {
    const int w = g.t.w, h = g.t.h;
    const TownTier tier = g.t.tier;
    std::vector<int> rowsUsed = { g.hy, g.hyE };
    std::vector<int> colsUsed = { g.vx, g.vxTop };

    auto addHLane = [&](int y) {
        rowsUsed.push_back(y);
        std::vector<const SegV*> spanning;
        for (const auto& s : g.segsV) if (y >= s.y0 && y <= s.y1) spanning.push_back(&s);
        if (spanning.empty()) return;
        const SegV* s = spanning[g.rng.range(0, static_cast<int>(spanning.size()) - 1)];
        const int maxLen = g.rng.range(5, std::max(6, (w - 6) / 2));
        const int dir = g.rng.chance(50) ? 1 : -1;
        if (dir > 0) laneH(g, y, s->x + s->width, 1, maxLen);
        else         laneH(g, y, s->x - 1, -1, maxLen);
        if (g.rng.chance(60)) {
            if (dir > 0) laneH(g, y, s->x - 1, -1, maxLen);
            else         laneH(g, y, s->x + s->width, 1, maxLen);
        }
    };

    // A lower street nine rows under the avenue leaves exactly one row of
    // cottages between the two; without it the whole southern half of a
    // small map is dead ground (roof clearance forbids building there).
    const int southY = g.hy + 9;
    if (southY <= h - 6 && (tier == TIER_HAMLET || g.rng.chance(tier == TIER_TOWN ? 60 : 40))) addHLane(southY);

    const int nH = tier == TIER_HAMLET ? g.rng.range(0, 1) : (tier == TIER_TOWN ? g.rng.range(1, 3) : g.rng.range(2, 4));
    for (int i = 0; i < nH; ++i) {
        std::vector<int> cands;
        for (int y = 4; y <= h - 6; ++y) {
            if (g.compBot > 0 && y <= g.compBot + 2) continue;
            bool ok = true;
            for (int r : rowsUsed) if (std::abs(y - r) < 9) ok = false;
            if (ok) cands.push_back(y);
        }
        if (cands.empty()) break;
        addHLane(cands[g.rng.range(0, static_cast<int>(cands.size()) - 1)]);
    }

    const int nV = tier == TIER_HAMLET ? g.rng.range(0, 1) : (tier == TIER_TOWN ? g.rng.range(2, 3) : g.rng.range(3, 4));
    for (int i = 0; i < nV; ++i) {
        std::vector<int> cands;
        for (int x = 3; x <= w - 4; ++x) {
            if (g.compX0 >= 0 && x >= g.compX0 - 1 && x <= g.compX1 + 1) continue;
            bool ok = true;
            for (int c : colsUsed) if (std::abs(x - c) < 9) ok = false;
            if (ok) cands.push_back(x);
        }
        if (cands.empty()) break;
        int x = cands[g.rng.range(0, static_cast<int>(cands.size()) - 1)];
        colsUsed.push_back(x);
        std::vector<const SegH*> spanning;
        for (const auto& s : g.segsH) if (x >= s.x0 && x <= s.x1) spanning.push_back(&s);
        if (spanning.empty()) continue;
        const SegH* s = spanning[g.rng.range(0, static_cast<int>(spanning.size()) - 1)];
        int maxLen = g.rng.range(4, std::max(5, (h - 6) / 2));
        int dir = g.rng.chance(50) ? 1 : -1;
        if (dir > 0) laneV(g, x, s->y + s->width, 1, maxLen);
        else         laneV(g, x, s->y - 1, -1, maxLen);
        if (g.rng.chance(60)) {
            if (dir > 0) laneV(g, x, s->y - 1, -1, maxLen);
            else         laneV(g, x, s->y + s->width, 1, maxLen);
        }
    }
}

// ---------------------------------------------------------------- plaza
void carvePlaza(Gen& g) {
    TownDef& t = g.t;
    const TownTier tier = t.tier;
    auto ext = [&]() {
        if (tier == TIER_HAMLET) return g.rng.range(0, 1);   // a widening at the crossroads
        if (tier == TIER_TOWN) return g.rng.range(2, 3);
        return g.rng.range(3, 4);
    };
    int a = ext(), b = ext();
    int c = tier == TIER_HAMLET ? g.rng.range(0, 1) : g.rng.range(1, 3);
    int d = c;
    g.px0 = g.clampi(g.vx - a, 2, t.w - 3);
    g.px1 = g.clampi(std::max(g.vx + 1 + b, g.px0 + 2), g.px0 + 2, t.w - 3);
    g.py0 = g.clampi(g.hy - c, 3, t.h - 4);
    g.py1 = g.clampi(std::max(g.hy + 1 + d, g.py0 + 2), g.py0 + 2, t.h - 4);
    g.paveH(g.px0, g.px1, g.py0, g.py1 - g.py0 + 1, g.plazaK, OC_STREET | OC_PAVED);
    t.plazaTx = g.vx;
    t.plazaTy = g.hy;
}

void furnishPlaza(Gen& g) {
    const int qw = std::max(1, (g.px1 - g.px0) / 4);
    const int qh = std::max(1, (g.py1 - g.py0) / 4);
    // Landmark in the north-west quadrant, board diagonally opposite: the
    // two street axes through the square stay completely clear.
    int lx = std::min(g.px0 + qw, g.vx - 1), ly = std::min(g.py0 + qh, g.hy - 1);
    int bx = std::max(g.px1 - qw, g.vx + 2), by = std::max(g.py1 - qh, g.hy + 2);
    if (g.t.tier == TIER_CITY) {
        g.prop(TP_MONUMENT, lx, ly, true);
        if (g.px1 - g.px0 >= 7) g.prop(TP_WELL, g.px0, g.py1 - 1, true);
    } else {
        g.prop(TP_WELL, lx, ly, true);
    }
    g.prop(TP_NOTICEBOARD, bx, by, true);
    g.prop(TP_TORCH, g.px0, g.py0, false);
    g.prop(TP_TORCH, g.px1, g.py0, false);
    if (g.t.tier != TIER_HAMLET) {
        g.prop(TP_BENCH, g.px0, g.py1, true);
        g.prop(TP_BENCH, g.px1, g.py1, true);
        if (g.px1 - g.px0 >= 7) {
            g.prop(TP_FLOWERBED, g.px0, g.py1 - 1, false);
            g.prop(TP_FLOWERBED, g.px1, g.py1 - 1, false);
        }
    }
    // Market stalls along the north edge (shop fronts face the square here).
    if (g.t.tier != TIER_HAMLET) {
        static const TownPropKind stalls[3] = { TP_MARKET_FLOWERS_RED, TP_MARKET_SACKS, TP_MARKET_FLOWERS_ORANGE };
        int n = g.rng.range(2, 3);
        for (int i = 0; i < n; ++i) {
            int x = g.px0 + 1 + i * 2;
            if (x >= g.px1 || x == g.vx || x == g.vx + 1) continue;
            g.prop(stalls[(i + g.rng.range(0, 2)) % 3], x, g.py0, true);
        }
    }
}

// ---------------------------------------------------------------- water
void carveCanal(Gen& g) {
    TownDef& t = g.t;
    const int w = t.w, h = t.h;
    bool horiz = g.rng.chance(50);
    std::vector<int> rowsUsed, colsUsed;
    for (const auto& s : g.segsH) rowsUsed.push_back(s.y);
    for (const auto& s : g.segsV) colsUsed.push_back(s.x);
    // No paving, lot or roof may sit inside the 4-tile canal band.
    auto bandClear = [&](bool horizontal, int c) {
        for (int i = 0; i < (horizontal ? w : h); ++i)
            for (int d = -1; d <= 2; ++d) {
                int x = horizontal ? i : c + d, y = horizontal ? c + d : i;
                if (!g.in(x, y)) continue;
                if (g.at(x, y) & (OC_PAVED | OC_LOT | OC_ROOF | OC_APRON | OC_YARD)) return false;
            }
        return true;
    };
    auto carveBand = [&](bool horizontal, int c) {
        for (int i = 1; i < (horizontal ? w : h) - 1; ++i) {
            int sx = horizontal ? i : c, sy = horizontal ? c : i;
            bool bridge = (g.at(sx, sy) & OC_STREET) != 0;
            for (int d = -1; d <= 2; ++d) {
                int x = horizontal ? i : c + d, y = horizontal ? c + d : i;
                if (!g.in(x, y) || (g.at(x, y) & OC_WALL)) continue;
                if (bridge) { t.tiles[g.idx(x, y)] = TT_BRIDGE; g.mark(x, y, OC_STREET); g.streetCells.push_back({x, y}); }
                else {
                    t.tiles[g.idx(x, y)] = (d == -1 || d == 2) ? TT_QUAY : TT_WATER;
                    g.mark(x, y, OC_WALL);
                    if (d == 0 || d == 1) g.mark(x, y, OC_WATER);
                }
            }
        }
    };

    if (horiz) {
        // A horizontal canal needs a building row between it and the main
        // avenue (10 rows) and must lie across the N-S street so a bridge
        // joins both banks.
        std::vector<int> cands;
        for (int cy = 4; cy <= h - 7; ++cy) {
            if (cy - 1 < g.yTop || cy + 2 > h - 2) continue;
            // A row of houses (roof, footprint, doorstep, margin) has to fit
            // between the canal and the avenue on whichever side it lies.
            if (cy > g.hy ? (cy - 1) - (std::max(g.hy, g.hyE) + 1) < 8
                          : std::min(g.hy, g.hyE) - (cy + 2) < 8) continue;
            if (g.compBot > 0 && cy - 1 <= g.compBot + 1) continue;
            if (!(cy - 1 > g.py1 + 1 || cy + 2 < g.py0 - 1)) continue;
            bool ok = true;
            for (int r : rowsUsed) if (std::abs(r - cy) < 4 || std::abs(r - (cy + 1)) < 4) ok = false;
            if (ok && bandClear(true, cy)) cands.push_back(cy);
        }
        if (cands.empty()) return;
        carveBand(true, cands[g.rng.range(0, static_cast<int>(cands.size()) - 1)]);
    } else {
        // A vertical canal keeps 10 columns from the N-S avenue(s) so the
        // house lots beside them survive, and must be crossed by the E-W
        // avenue.
        std::vector<int> cands;
        for (int cx = 5; cx <= w - 7; ++cx) {
            // Houses facing the spine need nine columns between it and the quay.
            if (std::abs(cx - g.vx) < 9 || std::abs(cx - g.vxTop) < 9) continue;
            if (g.compX0 >= 0 && cx + 2 >= g.compX0 - 1 && cx - 1 <= g.compX1 + 1) continue;
            if (!(cx - 1 > g.px1 + 1 || cx + 2 < g.px0 - 1)) continue;
            bool crosses = false;
            for (const auto& s : g.segsH) if (s.width >= 2 && cx >= s.x0 && cx + 1 <= s.x1) crosses = true;
            if (!crosses) continue;
            bool ok = true;
            for (int c : colsUsed) if (std::abs(c - cx) < 4 || std::abs(c - (cx + 1)) < 4) ok = false;
            if (ok && bandClear(false, cx)) cands.push_back(cx);
        }
        if (cands.empty()) return;
        carveBand(false, cands[g.rng.range(0, static_cast<int>(cands.size()) - 1)]);
    }
}

void carvePond(Gen& g) {
    TownDef& t = g.t;
    for (int attempt = 0; attempt < 40; ++attempt) {
        float cx = (float)g.rng.range(6, t.w - 7);
        float cy = (float)g.rng.range(5, t.h - 7);
        float rx = 1.5f + 0.5f * (float)g.rng.range(0, 2);
        float ry = 1.0f + 0.5f * (float)g.rng.range(0, 1);
        std::vector<std::pair<int, int>> cells, ring;
        for (int y = (int)std::floor(cy - ry - 1.5f); y <= (int)std::ceil(cy + ry + 1.5f); ++y)
            for (int x = (int)std::floor(cx - rx - 1.5f); x <= (int)std::ceil(cx + rx + 1.5f); ++x) {
                float dx = ((float)x - cx) / rx, dy = ((float)y - cy) / ry;
                float d = dx * dx + dy * dy;
                if (d <= 1.0f) cells.push_back({x, y});
                else if (d <= 1.0f + 2.2f / std::max(rx, ry)) ring.push_back({x, y});
            }
        bool ok = cells.size() >= 4;
        for (auto& c : cells) if (!g.freeGrass(c.first, c.second)) ok = false;
        for (auto& c : ring)  if (!g.freeGrass(c.first, c.second)) ok = false;
        if (!ok) continue;
        for (auto& c : cells) {
            t.tiles[g.idx(c.first, c.second)] = TT_WATER;
            g.mark(c.first, c.second, OC_WALL | OC_WATER);
        }
        int reeds = 0;
        for (auto& c : ring) {
            bool shore = false;
            for (int d = 0; d < 4 && !shore; ++d)
                if (g.tile(c.first + kDx[d], c.second + kDy[d]) == TT_WATER) shore = true;
            if (!shore) continue;
            int roll = static_cast<int>(owHash2(c.first, c.second, t.townSeed ^ 0x90DDu) % 100u);
            if (roll < 22 && reeds < 3) { g.prop(TP_REEDS, c.first, c.second, true); ++reeds; }
            else if (roll < 30) g.prop(g.sand ? TP_YUCCA : TP_WILLOW, c.first, c.second, true);
            else if (roll < 38) g.prop(TP_BENCH, c.first, c.second, true);
            else if (roll < 50) g.prop(TP_FLOWERBED, c.first, c.second, false);
        }
        return;
    }
}

// ---------------------------------------------------------------- compound & shrine court
void buildCompound(Gen& g, const StreetPlan& p) {
    TownDef& t = g.t;
    const int cw = 13 + 2 * g.rng.range(0, 2);
    const int cx0 = g.vxTop - cw / 2, cx1 = cx0 + cw - 1;
    const int cyTop = 2, cyBot = cyTop + p.compH - 1;
    if (cx0 < 3 || cx1 > t.w - 4 || cyBot + 3 > t.h - 4) return;
    g.compX0 = cx0; g.compX1 = cx1; g.compBot = cyBot;

    for (int x = cx0; x <= cx1; ++x) {
        setTile(t, x, 0, TT_WALL_TOP);  setTile(t, x, 1, TT_WALL_FACE);
        g.mark(x, 0, OC_WALL);          g.mark(x, 1, OC_WALL);
        setTile(t, x, cyBot - 1, TT_WALL_TOP); setTile(t, x, cyBot, TT_WALL_FACE);
        g.mark(x, cyBot - 1, OC_WALL);  g.mark(x, cyBot, OC_WALL);
    }
    for (int y = cyTop; y <= cyBot; ++y) {
        setTile(t, cx0, y, TT_WALL_FACE); g.mark(cx0, y, OC_WALL);
        setTile(t, cx1, y, TT_WALL_FACE); g.mark(cx1, y, OC_WALL);
    }
    for (int y = cyTop; y <= cyBot - 2; ++y)
        for (int x = cx0 + 1; x <= cx1 - 1; ++x) {
            t.tiles[g.idx(x, y)] = TT_COURT;
            g.oc[g.idx(x, y)] = OC_PAVED | OC_STREET;
            g.streetCells.push_back({x, y});
        }
    // Gate opening aligned with the main street.
    for (int y = cyBot - 1; y <= cyBot; ++y)
        for (int x = g.vxTop; x <= g.vxTop + 1; ++x) {
            t.tiles[g.idx(x, y)] = TT_COURT;
            g.oc[g.idx(x, y)] = OC_PAVED | OC_STREET;
        }
    g.prop(TP_TURRET, cx0, cyBot, false);
    g.prop(TP_TURRET, cx1, cyBot, false);
    g.prop(TP_TOWER, cx0 + 1, cyBot - 2, true);
    g.prop(TP_TOWER, cx1 - 1, cyBot - 2, true);
    g.prop(TP_BANNER_VERT, g.vxTop - 1, cyBot, false);
    g.prop(TP_BANNER_VERT, g.vxTop + 2, cyBot, false);
    if (g.freeGrass(g.vxTop - 1, cyBot + 1)) g.prop(TP_TORCH, g.vxTop - 1, cyBot + 1, false);
    if (g.freeGrass(g.vxTop + 2, cyBot + 1)) g.prop(TP_TORCH, g.vxTop + 2, cyBot + 1, false);
    g.chestSpots.push_back({cx0 + 1, cyBot - 3});
    g.chestSpots.push_back({cx1 - 1, cyBot - 3});

    // The castle (works HQ) backs onto the north wall, door onto the court.
    const int doorX = g.vxTop, doorY = cyTop + 4;
    TownBuilding b;
    b.kind = TB_CASTLE;
    b.tx = doorX; b.ty = doorY - 1; b.w = 7; b.h = 3;
    b.doorTx = doorX; b.doorTy = doorY;
    b.index = static_cast<int>(t.buildings.size());
    b.label = buildingLabel(TB_CASTLE, t.name, t.isStartTown, 0);
    t.buildings.push_back(b);
    g.markFootprint(doorX, doorY - 1, 7, 3);
    for (int y = doorY - 3; y <= doorY - 1; ++y)
        for (int x = doorX - 3; x <= doorX + 3; ++x) g.mark(x, y, OC_LOT);
    g.doorJoin.push_back({doorX, doorY + 1});
    g.prop(TP_STATUE, doorX - 2, doorY, true);
    g.prop(TP_STATUE, doorX + 2, doorY, true);
    g.prop(TP_BANNER_VERT, doorX - 3, doorY, false);
    g.prop(TP_BANNER_VERT, doorX + 3, doorY, false);
}

bool buildTempleCourt(Gen& g) {
    TownDef& t = g.t;
    const int trow = g.yTop, cx = g.vxTop;
    for (int y = trow - 4; y <= trow - 1; ++y)
        for (int x = cx - 2; x <= cx + 2; ++x)
            if (!g.freeGrass(x, y)) return false;
    for (int y = trow - 7; y <= trow - 5; ++y) {
        if (y < 2) return false;
        for (int x = cx - 3; x <= cx + 3; ++x)
            if (!g.freeGrass(x, y)) return false;
    }
    for (int y = trow - 4; y <= trow - 1; ++y)
        for (int x = cx - 2; x <= cx + 2; ++x) {
            t.tiles[g.idx(x, y)] = TT_COURT;
            g.oc[g.idx(x, y)] = OC_PAVED | OC_STREET;
            g.streetCells.push_back({x, y});
        }
    for (int y = trow - 7; y <= trow - 5; ++y)
        for (int x = cx - 3; x <= cx + 3; ++x) g.mark(x, y, OC_LOT);
    for (int y = trow - 11; y <= trow - 8; ++y)
        for (int x = cx - 3; x <= cx + 3; ++x) g.mark(x, y, OC_ROOF);
    TownBuilding b;
    b.kind = TB_TEMPLE;
    b.tx = cx; b.ty = trow - 5; b.w = 5; b.h = 3;
    b.doorTx = cx; b.doorTy = trow - 4;
    b.index = static_cast<int>(t.buildings.size());
    b.label = buildingLabel(TB_TEMPLE, t.name, t.isStartTown, 0);
    t.buildings.push_back(b);
    g.markFootprint(cx, trow - 5, 5, 3);
    g.doorJoin.push_back({cx, trow});
    g.prop(TP_BANNER_VERT, cx - 2, trow - 4, false);
    g.prop(TP_BANNER_VERT, cx + 2, trow - 4, false);
    g.prop(TP_TORCH, cx - 2, trow - 1, false);
    g.prop(TP_TORCH, cx + 2, trow - 1, false);
    return true;
}

// ---------------------------------------------------------------- lots
struct Cand { int x, y, k, score; };

// Breadth-first path from the doorstep to the nearest street tile through
// free grass and the building's own apron. Returns false when none within
// reach; on success carves the path (lane material) and records the join.
bool carveDoorPath(Gen& g, int dx, int dy) {
    const int W = g.t.w;
    g.bfsStamp += 2;
    const int stamp = g.bfsStamp;
    std::queue<int> q;
    auto push = [&](int x, int y, int from) {
        const std::size_t i = g.idx(x, y);
        g.bfsDist[i] = stamp;
        g.bfsParent[i] = from;
        q.push(static_cast<int>(i));
    };
    push(dx, dy, -1);
    const std::uint16_t forbidden = OC_LOT | OC_ROOF | OC_WATER | OC_WALL | OC_YARD | OC_APRON | OC_PAVED;
    int goal = -1;
    while (!q.empty() && goal < 0) {
        int cur = q.front(); q.pop();
        int cx = cur % W, cy = cur / W;
        for (int d = 0; d < 4; ++d) {
            int nx = cx + kDx[d], ny = cy + kDy[d];
            if (!g.in(nx, ny)) continue;
            std::size_t ni = g.idx(nx, ny);
            if (g.bfsDist[ni] == stamp) continue;
            std::uint16_t f = g.at(nx, ny);
            if (f & OC_STREET) {
                if (g.propSolid[ni]) continue;
                g.bfsDist[ni] = stamp; g.bfsParent[ni] = cur;
                goal = static_cast<int>(ni);
                break;
            }
            if (f & forbidden) continue;
            if (g.propSolid[ni]) continue;
            if (!g.freeGrass(nx, ny)) continue;
            push(nx, ny, cur);
        }
    }
    if (goal < 0) return false;
    std::vector<std::pair<int, int>> path;
    int cur = g.bfsParent[goal];
    int guard = 0;
    while (cur >= 0 && guard++ < 64) {
        int x = cur % W, y = cur / W;
        if (x == dx && y == dy) break;
        path.push_back({x, y});
        cur = g.bfsParent[cur];
    }
    if (cur < 0 || path.size() > 10) return false;
    TownTileKind walkK = g.tile(goal % W, goal / W);
    if (walkK == TT_BRIDGE || walkK == TT_GATE_FLOOR) walkK = g.laneK;
    for (auto& c : path) g.pave(c.first, c.second, walkK, OC_PATH | OC_STREET);
    g.doorJoin.push_back({goal % W, goal / W});
    return true;
}

// Geometric test for a building whose door cell is (dx,dy): footprint and
// side margins on clear grass, the four rows of roof overhang above it free
// of paving, water and reservations, and a doorstep apron that may lie on
// street or plaza paving but never on a prop.
bool canSite(Gen& g, TownBuildingKind kind, int dx, int dy) {
    TownDef& t = g.t;
    auto [fw, fh] = footprintForKind(kind);
    const int left = dx - fw / 2, right = left + fw - 1;
    const int top = dy - fh, bottom = dy - 1;
    // The boundary itself (masonry or woodland) is caught by the flag checks
    // below; these only keep the rectangle inside the map.
    if (left - 1 < 1 || right + 1 > t.w - 2 || top - 4 < 0 || dy + 1 > t.h - 2) return false;
    for (int y = top; y <= bottom; ++y)
        for (int x = left - 1; x <= right + 1; ++x)
            if (!g.freeGrass(x, y)) return false;
    for (int y = top - 4; y <= top - 1; ++y)
        for (int x = left - 1; x <= right + 1; ++x)
            if (g.at(x, y) & kBlocking) return false;
    for (int y = dy; y <= dy + 1; ++y)
        for (int x = dx - 1; x <= dx + 1; ++x) {
            std::uint16_t f = g.at(x, y);
            if (f & (kBlocking & ~(OC_STREET | OC_PAVED))) return false;
            if (g.hasProp(x, y)) return false;
            TownTileKind k = g.tile(x, y);
            if (k != TT_GRASS && k != TT_GRASS_DARK && !(f & (OC_STREET | OC_PAVED))) return false;
        }
    return true;
}

bool tryPlaceBuilding(Gen& g, TownBuildingKind kind, int dx, int dy) {
    TownDef& t = g.t;
    if (!canSite(g, kind, dx, dy)) return false;
    auto [fw, fh] = footprintForKind(kind);
    const int left = dx - fw / 2, right = left + fw - 1;
    const int top = dy - fh, bottom = dy - 1;

    const std::size_t joinsBefore = g.doorJoin.size();
    if (!carveDoorPath(g, dx, dy)) { g.doorJoin.resize(joinsBefore); return false; }
    // The walk from the door takes the material of the street it meets.
    const TownTileKind streetK = g.tile(g.doorJoin.back().first, g.doorJoin.back().second);

    for (int y = top; y <= bottom; ++y)
        for (int x = left - 1; x <= right + 1; ++x) g.mark(x, y, OC_LOT);
    for (int y = top - 4; y <= top - 1; ++y)
        for (int x = left - 1; x <= right + 1; ++x) g.mark(x, y, OC_ROOF);
    const TownTileKind apron = isCivicKind(kind) ? g.plazaK : streetK;
    for (int y = dy; y <= dy + 1; ++y)
        for (int x = dx - 1; x <= dx + 1; ++x) {
            if (g.at(x, y) & (OC_STREET | OC_PAVED)) continue;
            if (g.tile(x, y) == TT_GRASS || g.tile(x, y) == TT_GRASS_DARK) setTile(t, x, y, apron);
            g.mark(x, y, OC_APRON);
        }


    TownBuilding b;
    b.kind = kind;
    b.tx = dx; b.ty = bottom; b.w = fw; b.h = fh;
    b.doorTx = dx; b.doorTy = dy;
    b.index = static_cast<int>(t.buildings.size());
    b.label = buildingLabel(kind, t.name, t.isStartTown, g.houseCounter);
    if (kind <= TB_HOUSE4) ++g.houseCounter;
    t.buildings.push_back(b);
    g.markFootprint(dx, bottom, fw, fh);

    // Role signage and base props stand beside the door, never on the apron.
    const int signX = left, propX = right;   // both two tiles off the door column
    switch (kind) {
        case TB_SHOP:
            g.prop(TP_SIGN_GOODS, propX, dy, true);
            if (g.rng.chance(60)) g.prop(TP_CRATE, left - 1, bottom, true);
            if (g.rng.chance(50)) g.prop(TP_CRATE, right + 1, bottom, true);
            break;
        case TB_INN:
            g.prop(TP_SIGN_INN, propX, dy, true);
            if (g.rng.chance(60)) g.prop(TP_BARREL, left - 1, bottom, true);
            g.prop(TP_LANTERN, signX, dy, true);
            break;
        case TB_SMITHY:
            g.prop(TP_SIGN_WEAPON, propX, dy, true);
            g.prop(TP_BARREL, left - 1, bottom, true);
            g.prop(TP_KEG, right + 1, bottom, true);
            break;
        case TB_MANOR:
            g.prop(TP_TORCH, signX, dy, false);
            g.prop(TP_TORCH, propX, dy, false);
            g.prop(TP_PILLAR, left - 1, bottom, true);
            g.prop(TP_PILLAR, right + 1, bottom, true);
            break;
        case TB_TEMPLE:
            g.prop(TP_BANNER_VERT, signX, dy, false);
            g.prop(TP_BANNER_VERT, propX, dy, false);
            break;
        default:
            if (b.index % 3 == 0)      g.prop(TP_FLOWERBED, signX, dy, false);
            else if (b.index % 3 == 1) g.prop(TP_BARREL, left - 1, bottom, true);
            else                       g.prop(TP_POTTED, signX, dy, true);
            if (g.rng.chance(40)) g.prop(TP_MAILBOX, propX, dy, true);
            else if (g.rng.chance(50)) g.prop(TP_LANTERN, propX, dy, true);
            if (g.rng.chance(40)) g.prop(TP_CRATE, right + 1, bottom, true);
            if (g.rng.chance(30)) g.prop(g.sand ? TP_URN : TP_STUMP, left - 1, bottom, true);
            break;
    }
    return true;
}

// Every free grass cell is a possible doorstep; a multi-source search from
// the street network through free grass gives the length of the shortest
// walk from each cell to a street. Civic buildings gravitate to the square,
// cottages hug the lanes, and a per-seed jitter keeps the rows from lining
// up the same way twice.
void placeRoster(Gen& g, const std::vector<TownBuildingKind>& roster) {
    const int w = g.t.w, h = g.t.h;
    const std::size_t n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    std::vector<int> walk(n, -1);
    std::queue<int> q;
    for (const auto& c : g.streetCells) {
        const std::size_t i = g.idx(c.first, c.second);
        if (walk[i] < 0) { walk[i] = 0; q.push(static_cast<int>(i)); }
    }
    while (!q.empty()) {
        const int cur = q.front(); q.pop();
        const int cx = cur % w, cy = cur / w;
        for (int d = 0; d < 4; ++d) {
            const int nx = cx + kDx[d], ny = cy + kDy[d];
            if (!g.in(nx, ny)) continue;
            const std::size_t ni = g.idx(nx, ny);
            if (walk[ni] >= 0 || !g.freeGrass(nx, ny)) continue;
            walk[ni] = walk[cur] + 1;
            q.push(static_cast<int>(ni));
        }
    }
    for (TownBuildingKind kind : roster) {
        const bool civic = isCivicKind(kind);
        std::vector<Cand> cands;
        for (int y = 2; y <= h - 4; ++y) {
            for (int x = 3; x <= w - 4; ++x) {
                // The doorstep is grass, or the lane itself (door straight onto the path).
                if (!g.freeGrass(x, y) && !(g.at(x, y) & OC_STREET)) continue;
                const int k = walk[g.idx(x, y)];   // 0 = the door opens straight onto the lane
                if (k < 0 || k > 8) continue;
                if (!canSite(g, kind, x, y)) continue;
                cands.push_back({x, y, k, 0});
            }
        }
        for (auto& c : cands)
            c.score = (civic ? (std::abs(c.x - g.vx) + std::abs(c.y - g.hy)) * 3 : 0)
                    + c.k * 4 + g.rng.range(0, civic ? 6 : 14);
        std::stable_sort(cands.begin(), cands.end(),
                         [](const Cand& a, const Cand& b) { return a.score < b.score; });
        for (const auto& c : cands)
            if (tryPlaceBuilding(g, kind, c.x, c.y)) break;
    }
}

// ---------------------------------------------------------------- gardens
void plantGardens(Gen& g) {
    TownDef& t = g.t;
    for (const auto& b : t.buildings) {
        if (b.kind > TB_HOUSE4) continue;
        if (!t.isStartTown && !g.rng.chance(45)) continue;
        int left = b.tx - b.w / 2, right = left + b.w - 1, bottom = b.ty;
        int gw = g.rng.range(3, 4), gh = g.rng.range(2, 3);
        bool first = g.rng.chance(50);
        for (int side = 0; side < 2; ++side) {
            bool east = (side == 0) == first;
            int gx1 = east ? right + 1 + gw : left - 2;
            int gx0 = gx1 - gw + 1;
            int gy0 = bottom - gh + 1, gy1 = bottom;
            if (gx0 - 1 < 2 || gx1 + 1 > t.w - 3 || gy0 - 1 < 2 || gy1 + 1 > t.h - 3) continue;
            bool ok = true;
            for (int y = gy0 - 1; y <= gy1 + 1 && ok; ++y)
                for (int x = gx0 - 1; x <= gx1 + 1 && ok; ++x)
                    if (!g.freeGrass(x, y)) ok = false;
            if (!ok) continue;
            for (int y = gy0; y <= gy1; ++y)
                for (int x = gx0; x <= gx1; ++x) {
                    t.tiles[g.idx(x, y)] = TT_SOIL;
                    g.mark(x, y, OC_YARD);
                }
            int gateX = g.rng.range(gx0, gx1);
            for (int x = gx0; x <= gx1; ++x) {
                if (x == gateX) { g.prop(TP_FENCE_GATE, x, gy1 + 1, false); g.gardenGates.push_back({x, gy1 + 2}); }
                else g.prop(TP_FENCE_H, x, gy1 + 1, true);
            }
            g.prop(TP_FENCE_POST, gx0 - 1, gy1 + 1, true);
            g.prop(TP_FENCE_POST, gx1 + 1, gy1 + 1, true);
            g.prop(TP_BUSH, gx0 - 1, gy0, true);
            g.prop(TP_BUSH, gx1 + 1, gy0, true);
            if (g.rng.chance(50)) g.prop(g.sand ? TP_URN : TP_BARREL, gx0 - 1, gy1, true);
            if (g.rng.chance(50)) g.prop(TP_CRATE, gx1 + 1, gy1, true);
            for (int y = gy0; y <= gy1; ++y)
                for (int x = gx0; x <= gx1; ++x)
                    if (owHash2(x, y, t.townSeed ^ 0x6A2Du) % 3u == 0u)
                        g.chestSpots.push_back({x, y});
            break;
        }
    }
}

// ---------------------------------------------------------------- gates
void makeGates(Gen& g, const StreetPlan& p) {
    TownDef& t = g.t;
    const int w = t.w, h = t.h;
    auto throat = [&](int x, int y) {
        g.unmark(x, y, OC_WALL);
        g.pave(x, y, g.mainK, OC_STREET);
    };
    // South gate (always open)
    for (int x = g.vx; x <= g.vx + 1; ++x) { throat(x, h - 2); setTile(t, x, h - 1, TT_GATE_FLOOR); }
    t.gates.push_back(TownGate{2, g.vx, h - 1, g.vx, h - 3});
    if (g.wallS) {
        if (g.freeGrass(g.vx - 1, h - 2)) g.prop(TP_TORCH, g.vx - 1, h - 2, false);
        if (g.freeGrass(g.vx + 2, h - 2)) g.prop(TP_TORCH, g.vx + 2, h - 2, false);
        g.prop(TP_GATE_DOUBLE, g.vx, h - 2, false);
    } else {
        g.prop(TP_GATE, g.vx, h - 2, false);
    }
    if (p.gN) {
        for (int y = 0; y <= 1; ++y) { setTile(t, g.vxTop, y, TT_GATE_FLOOR); setTile(t, g.vxTop + 1, y, TT_GATE_FLOOR); }
        throat(g.vxTop, 2); throat(g.vxTop + 1, 2);
        t.gates.push_back(TownGate{0, g.vxTop, 0, g.vxTop, 3});
        if (g.wallN) {
            g.prop(TP_GATE_DOUBLE, g.vxTop, 1, false);
            g.prop(TP_BANNER_SHORT, g.vxTop - 1, 1, false);
            g.prop(TP_BANNER_SHORT, g.vxTop + 2, 1, false);
            g.prop(TP_TOWER, g.vxTop - 2, 1, true);
            g.prop(TP_TOWER, g.vxTop + 3, 1, true);
        } else {
            g.prop(TP_GATE, g.vxTop, 2, false);
        }
    }
    if (p.gW) {
        setTile(t, 0, g.hy, TT_GATE_FLOOR); setTile(t, 0, g.hy + 1, TT_GATE_FLOOR);
        t.gates.push_back(TownGate{3, 0, g.hy, 2, g.hy});
        if (g.wallW) { if (g.freeGrass(1, g.hy - 1)) g.prop(TP_TORCH, 1, g.hy - 1, false); }
        else g.prop(TP_GATE, 1, g.hy, false);
    }
    if (p.gE) {
        setTile(t, w - 1, g.hyE, TT_GATE_FLOOR); setTile(t, w - 1, g.hyE + 1, TT_GATE_FLOOR);
        t.gates.push_back(TownGate{1, w - 1, g.hyE, w - 3, g.hyE});
        if (g.wallE) { if (g.freeGrass(w - 2, g.hyE - 1)) g.prop(TP_TORCH, w - 2, g.hyE - 1, false); }
        else g.prop(TP_GATE, w - 2, g.hyE, false);
    }
    t.spawnTx = g.vx;
    t.spawnTy = h - 3;
}

// ---------------------------------------------------------------- greenery & furniture
void plantWoods(Gen& g) {
    TownDef& t = g.t;
    const int w = t.w, h = t.h;
    auto ring = [&](int x, int y, bool inner) {
        if (!g.in(x, y)) return;
        if (!(g.at(x, y) & OC_WALL)) return;
        if (g.tile(x, y) != TT_GRASS_DARK) return;
        if (g.hasProp(x, y)) return;
        std::uint32_t hsh = owHash2(x, y, t.townSeed ^ 0x7EEEu);
        unsigned kind = static_cast<unsigned>((hsh >> 8) & 0xFF);
        if (inner && (hsh & 0xFFFFu) < 0x2E00u) return;
        TownPropKind k = g.treeKind(kind);
        if (g.sand) {
            switch (kind % 4u) {
                case 0: k = TP_BOULDER; break;
                case 1: k = TP_ROCK; break;
                case 2: k = TP_YUCCA; break;
                default: k = TP_DEADTREE; break;
            }
        }
        g.prop(k, x, y, true, g.sand ? ((hsh >> 16) % 3u) : g.treeVariant(kind));
    };
    for (int x = 0; x < w; ++x) {
        if (!g.wallN) { ring(x, 0, false); ring(x, 1, false); ring(x, 2, true); }
        if (!g.wallS) { ring(x, h - 1, false); ring(x, h - 2, false); ring(x, h - 3, true); }
    }
    for (int y = 0; y < h; ++y) {
        if (!g.wallW) { ring(0, y, false); ring(1, y, false); ring(2, y, true); }
        if (!g.wallE) { ring(w - 1, y, false); ring(w - 2, y, false); ring(w - 3, y, true); }
    }
}

void plantInfill(Gen& g) {
    TownDef& t = g.t;
    const int w = t.w, h = t.h;
    // Distance from the street network (through anything): groves thicken
    // away from the lanes and toward the boundary, as in a woodland clearing.
    std::vector<int> dist(static_cast<std::size_t>(w) * h, -1);
    std::queue<int> q;
    for (const auto& c : g.streetCells) {
        std::size_t i = g.idx(c.first, c.second);
        if (dist[i] < 0) { dist[i] = 0; q.push(static_cast<int>(i)); }
    }
    while (!q.empty()) {
        int cur = q.front(); q.pop();
        int cx = cur % w, cy = cur / w;
        for (int d = 0; d < 4; ++d) {
            int nx = cx + kDx[d], ny = cy + kDy[d];
            if (!g.in(nx, ny)) continue;
            std::size_t ni = g.idx(nx, ny);
            if (dist[ni] >= 0) continue;
            dist[ni] = dist[cur] + 1;
            q.push(static_cast<int>(ni));
        }
    }
    // Woods creep in from whichever sides are tree-lined rather than walled;
    // sand towns get a sparser fringe so they read as open desert.
    const float sandScale = g.sand ? 0.35f : 1.0f;
    auto sideBoost = [&](bool woods, int dSide) {
        if (!woods) return 0.0f;
        if (dSide <= 0) return 0.70f * sandScale;
        if (dSide == 1) return 0.40f * sandScale;
        return 0.0f;
    };
    for (int y = 2; y < h - 2; ++y) {
        for (int x = 2; x < w - 2; ++x) {
            if (!g.freeGrass(x, y)) continue;
            int d = dist[g.idx(x, y)];
            if (d < 1) continue;
            float fringe = std::max(std::max(sideBoost(!g.wallN, y - 3), sideBoost(!g.wallS, (h - 4) - y)),
                                    std::max(sideBoost(!g.wallW, x - 3), sideBoost(!g.wallE, (w - 4) - x)));
            if (d < 2) fringe = 0.0f;              // never a trunk hard against the kerb
            else if (d == 2) fringe *= 0.5f;
            float p = std::max(fringe, std::min(0.38f, 0.03f + 0.06f * (float)(d - 1)) * sandScale);
            float clump = owHashF(x >> 1, y >> 1, t.townSeed ^ 0x5EEDu);
            p *= 0.35f + 1.3f * clump;
            std::uint32_t hsh = owHash2(x, y, t.townSeed ^ 0x1EAFu);
            float roll = (float)(hsh & 0xFFFFu) / 65535.0f;
            if (roll < p) {
                unsigned kind = static_cast<unsigned>((hsh >> 8) & 0xFF);
                TownPropKind k = g.treeKind(kind);
                if (g.sand) {
                    switch (kind % 5u) {
                        case 0: case 1: k = TP_YUCCA; break;
                        case 2: k = TP_DEADTREE; break;
                        case 3: k = TP_ROCK; break;
                        default: k = TP_BOULDER; break;
                    }
                }
                g.prop(k, x, y, true, g.treeVariant(kind));
            } else if (d >= 2 && ((hsh >> 16) & 0xFFu) < 4u) {
                TownPropKind k = g.sand ? TP_ROCK : ((((hsh >> 24) & 3u) == 0) ? TP_MUSHROOM : TP_BUSH);
                g.prop(k, x, y, true, g.treeVariant(static_cast<unsigned>(hsh >> 20)));
            }
        }
    }
}

void furnishStreets(Gen& g) {
    // Lanterns down the main avenues, signposts where lanes meet them.
    auto lanternOk = [&](int x, int y) {
        if (!g.freeGrass(x, y)) return false;
        for (int d = 0; d < 4; ++d)
            if (g.at(x + kDx[d], y + kDy[d]) & (OC_PATH | OC_APRON)) return false;
        return true;
    };
    for (const auto& s : g.segsH) {
        if (s.width < 2) continue;
        for (int x = s.x0 + 3; x <= s.x1 - 2; x += 7)
            if (lanternOk(x, s.y - 1)) g.prop(TP_LANTERN, x, s.y - 1, true);
    }
    for (const auto& s : g.segsV) {
        if (s.width < 2) continue;
        for (int y = s.y0 + 3; y <= s.y1 - 2; y += 7)
            if (lanternOk(s.x - 1, y)) g.prop(TP_LANTERN, s.x - 1, y, true);
    }
    int signs = 0;
    for (const auto& j : g.junctions) {
        if (signs >= 2) break;
        for (int d = 0; d < 4; ++d) {
            int x = j.first + kDx[d], y = j.second + kDy[d];
            if (lanternOk(x, y)) { g.prop(TP_SIGNPOST, x, y, true); ++signs; break; }
        }
    }
}

// ---------------------------------------------------------------- pit lane
void parkMachines(Gen& g) {
    TownDef& t = g.t;
    const int count = t.tier == TIER_HAMLET ? g.rng.range(0, 1) : (t.tier == TIER_TOWN ? g.rng.range(1, 2) : g.rng.range(2, 3));
    std::vector<std::pair<int, int>> cars;
    auto bayClear = [&](int x, int y) {
        for (auto& c : cars)
            if (std::abs(c.first - x) <= 3 && std::abs(c.second - y) <= 1) return false;
        return true;
    };
    // A bay needs the street tile itself, the lane beside it still open, and
    // no doorstep path or apron depending on either tile.
    auto bayOk = [&](int x, int y, int x2, int y2) {
        if (!g.in(x, y) || !g.in(x2, y2)) return false;
        std::uint16_t f1 = g.at(x, y), f2 = g.at(x2, y2);
        if (!(f1 & OC_STREET) || !(f2 & OC_STREET)) return false;
        if ((f1 | f2) & (OC_PAVED | OC_PATH | OC_APRON)) return false;
        if (g.hasProp(x, y)) return false;
        if (x == t.spawnTx && y == t.spawnTy) return false;
        if (townGateAt(t, x, y) >= 0 || townGateAt(t, x2, y2) >= 0) return false;
        for (int d = 0; d < 4; ++d) {
            if (g.at(x + kDx[d], y + kDy[d]) & (OC_PATH | OC_APRON)) return false;
            if (g.at(x2 + kDx[d], y2 + kDy[d]) & (OC_PATH | OC_APRON)) return false;
        }
        return bayClear(x, y);
    };
    auto shoulderOk = [&](int x, int y) { return g.freeGrass(x, y); };
    int placed = 0;
    for (const auto& s : g.segsH) {
        if (placed >= count || s.width < 2) break;
        for (int x = s.x0 + 2; x <= s.x1 - 1 && placed < count; ++x) {
            if (((x + s.y) & 3) != 0) continue;
            if (!bayOk(x, s.y, x, s.y + 1)) continue;
            g.prop(TP_CAR, x, s.y, true, static_cast<unsigned>(g.rng.range(0, 5) * 2 + 1));
            cars.push_back({x, s.y});
            ++placed;
            if (shoulderOk(x - 2, s.y - 1)) g.prop(TP_CONE, x - 2, s.y - 1, false);
            if (shoulderOk(x + 2, s.y - 1)) g.prop(TP_TIRES, x + 2, s.y - 1, true);
            x += 3;
        }
    }
    if (placed < count && t.tier != TIER_HAMLET) {
        for (const auto& s : g.segsV) {
            if (placed >= count || s.width < 2) break;
            for (int y = s.y0 + 3; y <= s.y1 - 1 && placed < count; ++y) {
                if (((y + s.x) & 3) != 0) continue;
                if (!bayOk(s.x, y, s.x + 1, y)) continue;
                g.prop(TP_CAR, s.x, y, true, static_cast<unsigned>(g.rng.range(0, 5) * 2 + 0));
                cars.push_back({s.x, y});
                ++placed;
                if (shoulderOk(s.x - 1, y - 1)) g.prop(TP_CONE, s.x - 1, y - 1, false);
                if (shoulderOk(s.x + 2, y - 1)) g.prop(TP_TIRES, s.x + 2, y - 1, true);
                y += 3;
            }
        }
    }
}

// ---------------------------------------------------------------- chests
void placeChests(Gen& g) {
    TownDef& t = g.t;
    const int want = t.tier == TIER_HAMLET ? 1 : (t.tier == TIER_TOWN ? 2 : 3);
    std::vector<std::pair<int, int>> taken;
    auto farEnough = [&](int x, int y) {
        for (auto& c : taken) if (std::abs(c.first - x) + std::abs(c.second - y) < 6) return false;
        return true;
    };
    auto chestOk = [&](int x, int y) {
        if (!g.isWalkableTile(x, y)) return false;
        if (townDoorAt(t, x, y) >= 0 || townGateAt(t, x, y) >= 0) return false;
        if (g.at(x, y) & OC_APRON) return false;
        TownTileKind k = g.tile(x, y);
        return k == TT_GRASS || k == TT_GRASS_DARK || k == TT_SOIL || k == g.laneK || k == TT_DIRT;
    };
    // Enclosed spots first (gardens, compound corners), then quiet nooks.
    std::shuffle(g.chestSpots.begin(), g.chestSpots.end(), g.rng);
    for (auto& c : g.chestSpots) {
        if ((int)t.chests.size() >= want) break;
        if (chestOk(c.first, c.second) && farEnough(c.first, c.second)) {
            taken.push_back(c);
            t.chests.push_back(TownChest{0, c.first, c.second, -1, 1, 0});
        }
    }
    if ((int)t.chests.size() < want) {
        struct Nook { int x, y, score; };
        std::vector<Nook> nooks;
        for (int y = 2; y < t.h - 2; ++y) {
            for (int x = 2; x < t.w - 2; ++x) {
                if (!chestOk(x, y) || !farEnough(x, y) || g.hasProp(x, y)) continue;
                int blocked = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        if ((dx || dy) && !g.isWalkableTile(x + dx, y + dy)) ++blocked;
                if (blocked < 2) continue;
                int dPlaza = std::abs(x - g.vx) + std::abs(y - g.hy);
                nooks.push_back({x, y, blocked * 3 + dPlaza / 2 + g.rng.range(0, 5)});
            }
        }
        std::sort(nooks.begin(), nooks.end(), [](const Nook& a, const Nook& b) { return a.score > b.score; });
        for (auto& nk : nooks) {
            if ((int)t.chests.size() >= want) break;
            if (!farEnough(nk.x, nk.y)) continue;
            taken.push_back({nk.x, nk.y});
            t.chests.push_back(TownChest{0, nk.x, nk.y, -1, 1, 0});
        }
    }
    for (std::size_t i = 0; i < t.chests.size(); ++i) {
        TownChest& ch = t.chests[i];
        ch.id = (static_cast<std::uint64_t>(t.townSeed) << 32) | static_cast<std::uint64_t>(0xC000u + i);
        std::uint32_t lh = owHash2(ch.tx, ch.ty, t.townSeed ^ 0x1007u);
        if ((lh % 3u) == 0u) {
            ch.item = -1;
            ch.gil = 25 + t.dangerTier * 20 + static_cast<int>(lh % 30u);
        } else {
            static const int kItems[5] = { 0, 3, 2, 1, 4 };
            ch.item = kItems[(lh >> 4) % (t.dangerTier >= 3 ? 5u : 3u)];
            ch.amount = 1;
        }
    }
}

// ---------------------------------------------------------------- people
void populate(Gen& g) {
    TownDef& t = g.t;
    auto addNpc = [&](TownNpcArchetype arch, int tx, int ty, int spriteVar, int questId, const std::string& name) {
        int bestX = tx, bestY = ty;
        bool ok = false;
        for (int r = 0; r <= 3 && !ok; ++r) {
            for (int dy = -r; dy <= r && !ok; ++dy) {
                for (int dx = -r; dx <= r && !ok; ++dx) {
                    int nx = tx + dx, ny = ty + dy;
                    if (!g.isWalkableTile(nx, ny)) continue;
                    if (townDoorAt(t, nx, ny) >= 0 || townGateAt(t, nx, ny) >= 0) continue;
                    if (g.at(nx, ny) & OC_APRON) continue;
                    if (nx == t.spawnTx && ny == t.spawnTy) continue;
                    bool clash = false;
                    for (const auto& ex : t.npcs) if (ex.tx == nx && ex.ty == ny) clash = true;
                    for (const auto& c : t.chests) if (c.tx == nx && c.ty == ny) clash = true;
                    if (clash) continue;
                    bestX = nx; bestY = ny; ok = true;
                }
            }
        }
        if (!ok) return;
        TownNpcSpec n;
        n.id = (static_cast<std::uint64_t>(t.townSeed) << 32) | static_cast<std::uint64_t>(t.npcs.size() + 1);
        n.archetype = arch;
        n.tx = bestX; n.ty = bestY;
        n.spriteVariant = spriteVar;
        n.questId = questId;
        n.name = name;
        t.npcs.push_back(n);
    };
    auto plazaSpot = [&](int fx, int fy) {
        return std::make_pair(g.px0 + (g.px1 - g.px0) * fx / 4, g.py0 + (g.py1 - g.py0) * fy / 4);
    };
    auto nearDoor = [&](std::size_t bi, int fx, int fy) {
        if (bi >= g.doorJoin.size()) return plazaSpot(fx, fy);
        auto j = g.doorJoin[bi];
        return std::make_pair(j.first + fx, j.second + fy);
    };

    // Watch at every open gate.
    addNpc(TNPC_GUARD, g.vx - 1, t.h - 3, 2, -1, "Gate Guard");
    if (t.tier != TIER_HAMLET) addNpc(TNPC_GUARD, g.vx + 2, t.h - 3, 2, -1, "Town Watch");
    for (const auto& gt : t.gates) {
        if (gt.dir == 2) continue;
        int gx = gt.spawnTx + (gt.dir == 1 ? -1 : (gt.dir == 3 ? 1 : 0));
        int gy = gt.spawnTy + (gt.dir == 0 ? 1 : 0);
        addNpc(TNPC_GUARD, gx, gy, 2, -1, gt.dir == 0 ? "North Watch" : (gt.dir == 1 ? "East Watch" : "West Watch"));
    }

    // Elder / mayor by the square's landmark.
    auto e = plazaSpot(3, 1);
    addNpc(TNPC_ELDER, e.first, e.second, 0, t.isStartTown ? 2 : -1,
           t.isStartTown ? "Elder Rowan" : ("Mayor of " + t.name));

    auto findKind = [&](TownBuildingKind k) -> int {
        for (std::size_t i = 0; i < t.buildings.size(); ++i) if (t.buildings[i].kind == k) return static_cast<int>(i);
        return -1;
    };
    int shopI = findKind(TB_SHOP), innI = findKind(TB_INN);
    int eastHouse = -1, westHouse = -1;
    for (std::size_t i = 0; i < t.buildings.size(); ++i) {
        if (t.buildings[i].kind > TB_HOUSE4) continue;
        if (eastHouse < 0 || t.buildings[i].tx > t.buildings[eastHouse].tx) eastHouse = static_cast<int>(i);
        if (westHouse < 0 || t.buildings[i].tx < t.buildings[westHouse].tx) westHouse = static_cast<int>(i);
    }

    static const char* kNames[8] = { "Hanna", "Corin", "Bram", "Lina", "Toby", "Sera", "Oswin", "Dora" };
    auto pickName = [&]() { return std::string(kNames[g.rng.range(0, 7)]); };

    if (t.tier != TIER_HAMLET) {
        auto m = plazaSpot(1, 1);
        addNpc(TNPC_MERCHANT, m.first, m.second, 4, -1, t.isStartTown ? "Peddler" : "Market Vendor");
    } else if (shopI >= 0) {
        auto s = nearDoor(static_cast<std::size_t>(shopI), 0, 0);
        addNpc(TNPC_MERCHANT, s.first, s.second, 4, -1, "Market Vendor");
    }

    if (t.isStartTown) {
        auto w = plazaSpot(0, 2);
        addNpc(TNPC_VILLAGER, w.first, w.second, 1, 1, "Maren");
        if (eastHouse >= 0) { auto s = nearDoor(static_cast<std::size_t>(eastHouse), 0, 0); addNpc(TNPC_VILLAGER, s.first, s.second, 5, 3, "Nell"); }
        auto c = plazaSpot(2, 2);
        addNpc(TNPC_CHILD, c.first, c.second, 6, -1, "Pip");
        auto f = !g.gardenGates.empty() ? g.gardenGates[0] : plazaSpot(4, 3);
        addNpc(TNPC_FARMER, f.first, f.second, 3, 0, "Farmer Hale");
        int wx = g.px0, wy = g.py1 + 2;
        for (int y = 2; y < t.h - 2; ++y)
            for (int x = 2; x < t.w - 2; ++x)
                if (g.tile(x, y) == TT_WATER && g.tile(x, y + 1) != TT_WATER && g.tile(x, y + 1) != TT_QUAY) { wx = x; wy = y + 1; }
        addNpc(TNPC_FERRYMAN, wx, wy, 4, 4, "Ferryman Bel");
    } else {
        int n = t.tier == TIER_HAMLET ? g.rng.range(1, 2) : g.rng.range(2, 3);
        for (int i = 0; i < n; ++i) {
            auto s = plazaSpot(g.rng.range(0, 4), g.rng.range(0, 4));
            addNpc(TNPC_VILLAGER, s.first, s.second, 1 + (i & 3), -1, pickName());
        }
        if (innI >= 0) { auto s = nearDoor(static_cast<std::size_t>(innI), 0, 1); addNpc(TNPC_VILLAGER, s.first, s.second, 4, -1, pickName()); }
        if (t.tier != TIER_HAMLET && westHouse >= 0) { auto s = nearDoor(static_cast<std::size_t>(westHouse), 0, 1); addNpc(TNPC_VILLAGER, s.first, s.second, 2, -1, pickName()); }
        auto f = !g.gardenGates.empty() ? g.gardenGates[g.rng.range(0, static_cast<int>(g.gardenGates.size()) - 1)]
                                        : plazaSpot(4, 0);
        addNpc(TNPC_FARMER, f.first, f.second, 3, -1, pickName());
        auto c = plazaSpot(2, 3);
        addNpc(TNPC_CHILD, c.first, c.second, 6, -1, pickName());
    }
    auto a = plazaSpot(2, 2);
    addNpc(TNPC_ANIMAL, a.first, a.second, g.rng.range(0, 2), -1, "Town Pet");
}

// ---------------------------------------------------------------- repair
// Every door, gate, chest and NPC must be reachable from the spawn. If a
// tree or fence sealed a pocket, clear the cheapest line of props to it.
void connectivityRepair(Gen& g) {
    TownDef& t = g.t;
    const int W = t.w, H = t.h;
    const std::size_t N = static_cast<std::size_t>(W) * H;
    auto flood = [&](std::vector<std::uint8_t>& seen) {
        seen.assign(N, 0);
        if (!g.isWalkableTile(t.spawnTx, t.spawnTy)) return;
        std::queue<int> q;
        seen[g.idx(t.spawnTx, t.spawnTy)] = 1;
        q.push(static_cast<int>(g.idx(t.spawnTx, t.spawnTy)));
        while (!q.empty()) {
            int cur = q.front(); q.pop();
            int cx = cur % W, cy = cur / W;
            for (int d = 0; d < 4; ++d) {
                int nx = cx + kDx[d], ny = cy + kDy[d];
                if (!g.in(nx, ny)) continue;
                std::size_t ni = g.idx(nx, ny);
                if (seen[ni] || !g.isWalkableTile(nx, ny)) continue;
                seen[ni] = 1;
                q.push(static_cast<int>(ni));
            }
        }
    };
    std::vector<std::uint8_t> seen;
    std::vector<std::pair<int, int>> targets;
    for (const auto& b : t.buildings) targets.push_back({b.doorTx, b.doorTy});
    for (const auto& gt : t.gates) targets.push_back({gt.tx, gt.ty});
    for (const auto& c : t.chests) targets.push_back({c.tx, c.ty});
    for (const auto& n : t.npcs) targets.push_back({n.tx, n.ty});

    for (int pass = 0; pass < 24; ++pass) {
        flood(seen);
        int tx = -1, ty = -1;
        for (auto& tg : targets) {
            if (g.in(tg.first, tg.second) && !seen[g.idx(tg.first, tg.second)]) { tx = tg.first; ty = tg.second; break; }
        }
        if (tx < 0) return;
        // Dijkstra from the target: walkable cells cost 0, cells holding a
        // removable solid prop cost 1; stop at the first reachable cell.
        std::vector<int> cost(N, -1);
        std::vector<int> par(N, -1);
        using Item = std::pair<int, int>;
        std::priority_queue<Item, std::vector<Item>, std::greater<Item>> pq;
        std::size_t si = g.idx(tx, ty);
        cost[si] = g.propSolid[si] ? 1 : 0;
        pq.push({cost[si], static_cast<int>(si)});
        int goal = -1;
        while (!pq.empty()) {
            auto [c, cur] = pq.top(); pq.pop();
            if (cost[cur] != c) continue;
            if (seen[static_cast<std::size_t>(cur)]) { goal = cur; break; }
            int cx = cur % W, cy = cur / W;
            for (int d = 0; d < 4; ++d) {
                int nx = cx + kDx[d], ny = cy + kDy[d];
                if (!g.in(nx, ny)) continue;
                std::size_t ni = g.idx(nx, ny);
                if (g.foot[ni]) continue;
                TownTileKind k = t.tiles[ni];
                if (k == TT_WALL_TOP || k == TT_WALL_FACE || k == TT_WATER || k == TT_QUAY) continue;
                int nc = c + (g.propSolid[ni] ? 1 : 0);
                if (cost[ni] < 0 || nc < cost[ni]) { cost[ni] = nc; par[ni] = cur; pq.push({nc, static_cast<int>(ni)}); }
            }
        }
        if (goal < 0) {
            for (std::size_t i = 0; i < targets.size(); ++i)
                if (targets[i].first == tx && targets[i].second == ty) { targets.erase(targets.begin() + static_cast<long>(i)); break; }
            continue;
        }
        int cur = goal;
        while (cur >= 0) {
            std::size_t ci = static_cast<std::size_t>(cur);
            if (g.propSolid[ci]) {
                int x = cur % W, y = cur / W;
                for (std::size_t i = 0; i < t.props.size(); ++i)
                    if (t.props[i].tx == x && t.props[i].ty == y) { t.props.erase(t.props.begin() + static_cast<long>(i)); break; }
                g.propSolid[ci] = 0;
                g.propAny[ci] = 0;
            }
            cur = par[ci];
        }
    }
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
    if (k == TT_WALL_TOP || k == TT_WALL_FACE || k == TT_WATER || k == TT_QUAY) return false;
    if (occupiedFootprint(t, tx, ty)) return false;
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

    // 1. Footprint per tier, with seed slack so even the frame differs.
    if (t.tier == TIER_HAMLET)      { t.w = 30 + rng.range(0, 8);  t.h = 24 + rng.range(0, 4); }
    else if (t.tier == TIER_TOWN)   { t.w = 44 + rng.range(0, 12); t.h = 28 + rng.range(0, 6); }
    else                            { t.w = 52 + rng.range(0, 12); t.h = 34 + rng.range(0, 8); }

    Gen g(t, rng);
    g.snow = (t.climate == OWC_SNOW);
    g.sand = (t.climate == OWC_SAND);

    t.tiles.assign(static_cast<std::size_t>(t.w) * static_cast<std::size_t>(t.h), TT_GRASS);
    t.tileVar.resize(t.tiles.size());
    for (int y = 0; y < t.h; ++y)
        for (int x = 0; x < t.w; ++x)
            t.tileVar[static_cast<std::size_t>(y) * static_cast<std::size_t>(t.w) + static_cast<std::size_t>(x)] =
                static_cast<std::uint8_t>(owHash2(x, y, t.townSeed ^ 0x51A1u) & 7u);

    // 2. Materials: hamlets lean on packed earth, cities on cut stone.
    const bool dirtStreets = (t.tier == TIER_HAMLET && rng.chance(55)) || (t.tier == TIER_TOWN && !g.snow && rng.chance(20));
    g.mainK  = dirtStreets ? TT_DIRT : TT_ROAD;
    g.laneK  = (t.tier == TIER_CITY || g.snow) ? TT_ROAD : TT_DIRT;
    g.plazaK = (t.tier == TIER_CITY || g.sand) ? TT_COURT : TT_COBBLE;
    g.apronK = g.laneK;

    // 3. Boundary, street plan, water, compound / shrine court, gates, plaza.
    layoutBoundary(g);
    StreetPlan plan = planStreets(g);
    carveMainStreets(g, plan);
    carvePlaza(g);
    bool templePlaced = false;
    if (t.tier == TIER_CITY) buildCompound(g, plan);
    else if (plan.templeCourt) templePlaced = buildTempleCourt(g);
    carveLanes(g);
    bool hasCanal = false;
    if (t.tier == TIER_CITY ? rng.chance(75) : (t.tier == TIER_TOWN ? rng.chance(35) : false)) {
        const auto isWater = [](TownTileKind k) { return k == TT_WATER; };
        const std::size_t waterBefore = static_cast<std::size_t>(std::count_if(t.tiles.begin(), t.tiles.end(), isWater));
        carveCanal(g);
        hasCanal = static_cast<std::size_t>(std::count_if(t.tiles.begin(), t.tiles.end(), isWater)) > waterBefore;
    }
    makeGates(g, plan);
    furnishPlaza(g);

    // 4. Roster: the civic core first (it gravitates to the square), then homes.
    std::vector<TownBuildingKind> roster;
    auto house = [&]() { return static_cast<TownBuildingKind>(TB_HOUSE0 + rng.range(0, 4)); };
    if (t.isStartTown) {
        roster = { TB_SHOP, TB_INN, TB_MANOR, TB_SMITHY, TB_HOUSE0, TB_HOUSE1, TB_HOUSE2, TB_HOUSE3, TB_HOUSE4 };
    } else if (t.tier == TIER_HAMLET) {
        roster = { TB_SHOP, TB_INN };
        if (rng.chance(50)) roster.push_back(TB_SMITHY);
        if (rng.chance(35)) roster.push_back(TB_TEMPLE);
        int n = rng.range(2, 4);
        for (int i = 0; i < n; ++i) roster.push_back(house());
    } else if (t.tier == TIER_TOWN) {
        roster = { TB_SHOP, TB_INN };
        if (rng.chance(60)) roster.push_back(TB_MANOR);
        if (!templePlaced) roster.push_back(TB_TEMPLE);
        roster.push_back(TB_SMITHY);
        int n = rng.range(4, 6);
        for (int i = 0; i < n; ++i) roster.push_back(house());
    } else {
        roster = { TB_TEMPLE, TB_SHOP, TB_INN, TB_MANOR, TB_SMITHY };
        int n = rng.range(6, 9);
        for (int i = 0; i < n; ++i) roster.push_back(house());
    }
    // Shuffle, then order by how indispensable the building is: the shop and
    // inn every town must have go first, then the shrine and gentry houses,
    // the smithy, and finally the cottages, whose internal order still varies
    // per seed.
    auto priority = [](TownBuildingKind k) {
        switch (k) {
            case TB_SHOP:   return 0;
            case TB_INN:    return 1;
            case TB_TEMPLE: return 2;
            case TB_MANOR:  return 3;
            case TB_SMITHY: return 4;
            default:        return 5 + (static_cast<int>(k) % 3);
        }
    };
    for (int i = static_cast<int>(roster.size()) - 1; i > 0; --i) {
        int j = rng.range(0, i);
        std::swap(roster[i], roster[j]);
    }
    std::stable_sort(roster.begin(), roster.end(), [&](TownBuildingKind a, TownBuildingKind b) {
        return priority(a) < priority(b);
    });
    placeRoster(g, roster);

    // 5. Gardens, then a pond in whatever meadow is left (the start town
    //    always gets one for the ferryman), then greenery, furniture, pit
    //    lane, loot, people.
    plantGardens(g);
    if (!hasCanal && (t.isStartTown || rng.chance(t.tier == TIER_HAMLET ? 40 : 35))) carvePond(g);
    plantWoods(g);
    plantInfill(g);
    furnishStreets(g);
    parkMachines(g);
    placeChests(g);
    populate(g);

    // 6. Guarantee the contract: everything reachable from the spawn.
    connectivityRepair(g);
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

    bool hasShop = false, hasInn = false;
    for (const auto& b : t.buildings) {
        if (b.kind == TB_SHOP) hasShop = true;
        if (b.kind == TB_INN)  hasInn = true;
    }
    if (!hasShop || !hasInn) return fail("town missing required Shop or Inn");

    for (std::size_t i = 0; i < t.buildings.size(); ++i) {
        const auto& a = t.buildings[i];
        int ax0 = a.tx - a.w / 2, ax1 = ax0 + a.w - 1;
        int ay0 = a.ty - a.h + 1, ay1 = a.ty;
        if (ax0 <= 0 || ax1 >= t.w - 1 || ay0 <= 1 || ay1 >= t.h - 2)
            return fail("building " + a.label + " clips perimeter wall");
        if (a.doorTx != a.tx || a.doorTy != a.ty + 1)
            return fail("building " + a.label + " door is not at bottom-centre");
        for (std::size_t j = i + 1; j < t.buildings.size(); ++j) {
            const auto& b = t.buildings[j];
            int bx0 = b.tx - b.w / 2, bx1 = bx0 + b.w - 1;
            int by0 = b.ty - b.h + 1, by1 = b.ty;
            if (ax0 <= bx1 && ax1 >= bx0 && ay0 <= by1 && ay1 >= by0)
                return fail("buildings overlap: " + a.label + " and " + b.label);
        }
    }

    // The perimeter is sealed except at gates.
    for (int x = 0; x < t.w; ++x) {
        for (int y : { 0, t.h - 1 })
            if (townCellWalkable(t, x, y) && townGateAt(t, x, y) < 0)
                return fail("perimeter leaks at (" + std::to_string(x) + "," + std::to_string(y) + ")");
    }
    for (int y = 0; y < t.h; ++y) {
        for (int x : { 0, t.w - 1 })
            if (townCellWalkable(t, x, y) && townGateAt(t, x, y) < 0)
                return fail("perimeter leaks at (" + std::to_string(x) + "," + std::to_string(y) + ")");
    }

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

    for (const auto& g : t.gates) {
        if (!reachable(g.tx, g.ty) && !reachable(g.spawnTx, g.spawnTy))
            return fail("gate dir " + std::to_string(g.dir) + " unreachable from spawn");
    }
    for (const auto& b : t.buildings) {
        if (!reachable(b.doorTx, b.doorTy))
            return fail("building door unreachable: " + b.label);
    }
    for (const auto& n : t.npcs) {
        if (!reachable(n.tx, n.ty))
            return fail("NPC unreachable: " + n.name);
    }
    for (const auto& c : t.chests) {
        if (!reachable(c.tx, c.ty))
            return fail("town chest unreachable at (" + std::to_string(c.tx) + "," + std::to_string(c.ty) + ")");
    }

    return true;
}

} // namespace apfa
