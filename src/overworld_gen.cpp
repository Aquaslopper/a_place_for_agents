// overworld_gen.cpp — seeded continent-scale overworld generator.
//
// The world is divided into REGION-sized continent cells; each cell is a pure
// function of (worldSeed, regionX, regionY) generating:
//   1. landmasses, bays, peninsulas and offshore islands;
//   2. mountain ranges with carved road passes;
//   3. rivers from highlands to coast with road bridges;
//   4. biomes from latitude, elevation and moisture;
//   5. dense settlements, dungeons, caves, towers, temples and ruins across
//      all continents and secondary islands;
//   6. a minimum-spanning road network routed around water and through passes.
#include "overworld_gen.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <climits>
#if !defined(PLATFORM_WEB)
#include <condition_variable>
#include <thread>
#endif
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <deque>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace apfa {
namespace {

// ---------------------------------------------------------------- constants
constexpr int REGION = 320;             // tiles on a side of one continent cell
constexpr int HALF = REGION / 2;
constexpr int N = REGION * REGION;

// A continent is ~200 tiles across: a dozen screens of coast and country.

inline int floorDiv(int a, int b) {
    int q = a / b;
    int r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) --q;
    return q;
}

inline int floorMod(int a, int b) {
    int r = a % b;
    if (r < 0) r += b;
    return r;
}

inline std::uint32_t mix32(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

float fadeCurve(float t) { return t * t * (3.0f - 2.0f * t); }

// splitmix64: deterministic, platform-stable, no global state.
struct Rng {
    std::uint64_t s;
    explicit Rng(std::uint64_t seed) : s(seed) {}
    std::uint32_t u32() {
        s += 0x9E3779B97F4A7C15ull;
        std::uint64_t z = s;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return static_cast<std::uint32_t>(z ^ (z >> 31));
    }
    float f() { return static_cast<float>(u32() >> 8) * (1.0f / 16777216.0f); }
    int range(int n) { return n <= 0 ? 0 : static_cast<int>(u32() % static_cast<std::uint32_t>(n)); }
    float frange(float a, float b) { return a + (b - a) * f(); }
    bool chance(float p) { return f() < p; }
};

inline int ridx(int lx, int ly) {
    return (ly + HALF) * REGION + (lx + HALF);
}
inline bool inRegion(int lx, int ly) {
    return lx >= -HALF && lx < HALF && ly >= -HALF && ly < HALF;
}

struct Province {
    int x = 0, y = 0;
    std::string name;
};

struct Region {
    int rx = 0, ry = 0;
    std::uint32_t seed = 0;              // world seed (for world-space fields)
    std::string name;
    std::vector<std::uint8_t> kind;      // OwTileKind
    std::vector<std::uint8_t> road;      // 1 where a road runs
    std::vector<std::uint8_t> river;     // 1 where a river or river-pool runs
    std::vector<std::uint8_t> lake;      // 1 where an inland lake tile runs
    std::vector<Province> provinces;
    std::vector<OwSiteInfo> sites;
};

// ---------------------------------------------------------------- noise
float hashF(int x, int y, std::uint32_t seed) {
    std::uint32_t h = seed ^ static_cast<std::uint32_t>(x) * 2654435761u ^
                      static_cast<std::uint32_t>(y) * 2246822519u;
    h ^= (static_cast<std::uint32_t>(x) * 374761393u +
          static_cast<std::uint32_t>(y) * 668265263u) * 3266489917u;
    return static_cast<float>(mix32(h)) / 4294967295.0f;
}

float smoothNoise(float x, float y, std::uint32_t seed) {
    int xi = static_cast<int>(std::floor(x));
    int yi = static_cast<int>(std::floor(y));
    float xf = x - xi;
    float yf = y - yi;
    float v00 = hashF(xi, yi, seed);
    float v10 = hashF(xi + 1, yi, seed);
    float v01 = hashF(xi, yi + 1, seed);
    float v11 = hashF(xi + 1, yi + 1, seed);
    float u = fadeCurve(xf);
    float v = fadeCurve(yf);
    return v00 + (v10 - v00) * u + (v01 - v00) * v + (v00 - v10 - v01 + v11) * u * v;
}

float fbm(float x, float y, std::uint32_t seed, int octaves) {
    float amp = 0.5f, freq = 1.0f, sum = 0.0f, norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += smoothNoise(x * freq, y * freq, seed + static_cast<std::uint32_t>(i) * 1013u) * amp;
        norm += amp;
        amp *= 0.5f;
        freq *= 2.0f;
    }
    return sum / norm;
}

// ---------------------------------------------------------------- climate
// Climate is a field of world position, not a property of a cell: broad
// Continuous 2D domain-warped temperature field in world space (zero latitude
// striping, zero cell-border seams, zero global origin bias). Snow (< 0.366)
// and desert (> 0.635) sit at opposite ends of one smooth field so a green
// temperate belt naturally buffers them everywhere (~63% green / ~19% desert /
// ~18% snow across seeds).
float temperatureAtWorld(std::uint32_t seed, float wx, float wy) {
    // Rotated coordinates avoid axis-aligned value-noise boxiness.
    float rx = wx * 0.8660254f + wy * 0.5000000f;
    float ry = wy * 0.8660254f - wx * 0.5000000f;
    float qwX = rx + (fbm(rx * 0.0058f + 13.0f, ry * 0.0058f - 7.0f, seed ^ 0xC11A7Eu, 2) - 0.5f) * 120.0f;
    float qwY = ry + (fbm(rx * 0.0058f - 19.0f, ry * 0.0058f + 29.0f, seed ^ 0x8F4D2u, 2) - 0.5f) * 120.0f;
    float t = fbm(qwX * 0.0076f + 5.0f, qwY * 0.0076f - 11.0f, seed ^ 0xB103Eu, 3);
    float jitter = (fbm(wx * 0.072f + 3.0f, wy * 0.072f - 8.0f, seed ^ 0x5EEDu, 2) - 0.5f) * 0.048f;
    float v = t + jitter;
    // Keep Elmswick's immediate starting vale green without shifting outer biomes.
    float d2 = wx * wx + wy * wy;
    if (d2 < 8100.0f) {
        float w = std::exp(-d2 / (2.0f * 28.0f * 28.0f));
        v = v * (1.0f - w) + 0.50f * w;
    }
    return v;
}

OwClimate climateAtWorld(std::uint32_t seed, float wx, float wy) {
    float v = temperatureAtWorld(seed, wx, wy);
    if (v < 0.366f) return OWC_SNOW;
    if (v > 0.635f) return OWC_SAND;
    return OWC_TEMPERATE;
}

OwClimate continentClimate(std::uint32_t seed, int rx, int ry) {
    // The cell's own weather, read from the same field at its heart. A little
    // hash keeps a cell that straddles a border from being decided by rounding.
    std::uint32_t h = owHash2(rx * 7 + 13, ry * 11 - 5, seed ^ 0xC11A7Eu);
    float jx = static_cast<float>(h % 60u) - 30.0f;
    float jy = static_cast<float>((h >> 8) % 60u) - 30.0f;
    return climateAtWorld(seed, static_cast<float>(rx * REGION) + jx,
                          static_cast<float>(ry * REGION) + jy);
}

OwTileKind plainForClimate(OwClimate c) {
    if (c == OWC_SNOW) return OWT_SNOW;
    if (c == OWC_SAND) return OWT_SAND;
    return OWT_GRASS;
}

bool isWaterKind(OwTileKind k) { return k == OWT_SEA || k == OWT_DEEP_SEA; }
bool isMountainKind(OwTileKind k) { return k == OWT_MOUNTAIN || k == OWT_MOUNTAIN_SNOW; }

// A "land" tile during continent construction (before rivers/mountains).
inline bool isLandKind(OwTileKind k) {
    return k != OWT_DEEP_SEA && k != OWT_SEA;
}

// ---------------------------------------------------------------- land shape
// Compact SNES Lufia II landmass scale: continuous endless continents,
// peninsulas and islands sliced naturally by winding sea channels and bays
// (~58% land / ~42% sea — neither endless mega-continents nor huge empty oceans).
constexpr float SEA_LEVEL = -0.105f;    // land above, water below
constexpr float LAND_GAIN = 3.10f;      // how strongly the mask decides land/sea

float landField(std::uint32_t seed, float wx, float wy) {
    // Domain warp bends coastlines into organic bays, straits and headlands.
    float qx = wx + (fbm(wx * 0.0056f + 53.0f, wy * 0.0056f + 7.0f, seed ^ 0x3F17u, 3) - 0.5f) * 140.0f;
    float qy = wy + (fbm(wx * 0.0056f - 19.0f, wy * 0.0056f - 41.0f, seed ^ 0x9A2Bu, 3) - 0.5f) * 140.0f;

    float c = (fbm(qx * 0.0076f + 3.0f, qy * 0.0076f - 9.0f, seed ^ 0x77B1u, 4) - 0.5f) * LAND_GAIN;

    // Ridged term lifts natural peninsulas, isthmuses and archipelago links so
    // oceans slice between landmasses instead of turning into huge barren voids.
    float r = fbm(qx * 0.0115f - 12.0f, qy * 0.0115f + 29.0f, seed ^ 0xB17Bu, 3);
    float ridge = 1.0f - std::abs(2.0f * r - 1.0f);
    c += (ridge - 0.58f) * 0.28f;

    // Compact origin lift so Elmswick and its starter story anchors sit on a
    // walkable landmass while natural seas surround it inside the homeland cell.
    float d2 = wx * wx + wy * wy;
    if (d2 < 14400.0f) {
        c += 0.82f * std::exp(-d2 / (2.0f * 46.0f * 46.0f));
    }

    return c;
}

// Land does not take a cell, a start flag or a dice: it is the field.
void buildLand(Region& R, std::uint32_t seed) {
    const int baseX = R.rx * REGION;
    const int baseY = R.ry * REGION;

    R.kind.assign(N, static_cast<std::uint8_t>(OWT_DEEP_SEA));

    for (int ly = -HALF; ly < HALF; ++ly) {
        for (int lx = -HALF; lx < HALF; ++lx) {
            float wxWorld = static_cast<float>(lx + baseX);
            float wyWorld = static_cast<float>(ly + baseY);
            float wx = wxWorld +
                       (fbm(wxWorld * 0.032f + 31.0f, wyWorld * 0.032f - 11.0f, seed ^ 0x51A9u, 2) - 0.5f) * 22.0f;
            float wy = wyWorld +
                       (fbm(wxWorld * 0.032f - 7.0f, wyWorld * 0.032f + 23.0f, seed ^ 0x77C3u, 2) - 0.5f) * 22.0f;

            // The continent field, read at the warped world position.
            float shape = landField(seed, wx, wy);

            // Coast detail keeps shorelines rugged without muddying narrow straits.
            float detail = (fbm(wxWorld * 0.085f + 5.0f, wyWorld * 0.085f + 17.0f, seed ^ 0xC0A57u, 3) - 0.5f) * 0.16f;
            float v = shape + detail;

            OwTileKind k = OWT_DEEP_SEA;
            if (v > SEA_LEVEL) {
                float depth = v - SEA_LEVEL;
                k = (depth < 0.060f) ? OWT_SEA : OWT_GRASS;
            }
            R.kind[ridx(lx, ly)] = static_cast<std::uint8_t>(k);
        }
    }


    for (int pass = 0; pass < 2; ++pass) {
        std::vector<std::uint8_t> next = R.kind;
        for (int ly = -HALF + 1; ly < HALF - 1; ++ly) {
            for (int lx = -HALF + 1; lx < HALF - 1; ++lx) {
                int landN = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        if (isLandKind(static_cast<OwTileKind>(R.kind[ridx(lx + dx, ly + dy)])))
                            ++landN;
                bool self = isLandKind(static_cast<OwTileKind>(R.kind[ridx(lx, ly)]));
                bool land = (landN >= 5);
                if (land && !self) next[ridx(lx, ly)] = static_cast<std::uint8_t>(OWT_GRASS);
                if (!land && self && landN <= 3) next[ridx(lx, ly)] = static_cast<std::uint8_t>(OWT_SEA);
            }
        }
        R.kind.swap(next);
    }


}

// The largest connected landmass (4-neighbour, ignoring mountains/rivers since
// those are carved later). Only this component is allowed to hold settlements.
std::vector<std::uint8_t> largestLandComponent(const std::vector<std::uint8_t>& land) {
    std::vector<std::uint8_t> seen(N, 0);
    std::vector<std::uint8_t> best(N, 0);
    std::vector<int> nodes;
    nodes.reserve(4096);
    int bestSize = 0;
    for (int ly = -HALF; ly < HALF; ++ly) {
        for (int lx = -HALF; lx < HALF; ++lx) {
            int start = ridx(lx, ly);
            if (seen[start] || !land[start]) continue;
            nodes.clear();
            nodes.push_back(start);
            seen[start] = 1;
            for (std::size_t head = 0; head < nodes.size(); ++head) {
                int cur = nodes[head];
                int cy = cur / REGION - HALF;
                int cx = cur % REGION - HALF;
                static const int dx4[4] = {1, -1, 0, 0};
                static const int dy4[4] = {0, 0, 1, -1};
                for (int d = 0; d < 4; ++d) {
                    int nx = cx + dx4[d], ny = cy + dy4[d];
                    if (!inRegion(nx, ny)) continue;
                    int ni = ridx(nx, ny);
                    if (seen[ni] || !land[ni]) continue;
                    seen[ni] = 1;
                    nodes.push_back(ni);
                }
            }
            if (static_cast<int>(nodes.size()) > bestSize) {
                bestSize = static_cast<int>(nodes.size());
                std::fill(best.begin(), best.end(), 0);
                for (int id : nodes) best[id] = 1;
            }
        }
    }
    return best;
}


std::vector<std::uint8_t> landComponentAt(const std::vector<std::uint8_t>& land, int sx, int sy) {
    std::vector<std::uint8_t> best(N, 0);
    if (!inRegion(sx, sy)) return best;
    int first = ridx(sx, sy);
    if (!land[first]) return best;
    std::vector<std::uint8_t> seen(N, 0);
    std::vector<int> nodes;
    nodes.reserve(8192);
    nodes.push_back(first);
    seen[first] = 1;
    static const int dx4[4] = {1, -1, 0, 0};
    static const int dy4[4] = {0, 0, 1, -1};
    for (std::size_t head = 0; head < nodes.size(); ++head) {
        int cur = nodes[head];
        int cy = cur / REGION - HALF;
        int cx = cur % REGION - HALF;
        for (int d = 0; d < 4; ++d) {
            int nx = cx + dx4[d], ny = cy + dy4[d];
            if (!inRegion(nx, ny)) continue;
            int ni = ridx(nx, ny);
            if (seen[ni] || !land[ni]) continue;
            seen[ni] = 1;
            nodes.push_back(ni);
            best[ni] = 1;
        }
    }
    best[first] = 1;
    return best;
}

// ---------------------------------------------------------------- mountain ranges
struct Pt {
    float x, y;
};

struct MountainArc {
    std::vector<Pt> spine;
    float width = 1.5f;
    float knotT = 0.5f;      // arc position [0,1] of the thickest peak knot
    float knotBoost = 0.0f;  // extra width near knotT
    float gapT = -1.0f;      // optional natural valley gap (< 0 = none)
    float gapHalf = 0.0f;    // half-width of valley gap in [0,1] arc space
};

std::vector<Pt> makeCurvedSpine(Rng& rng, float x0, float y0, float ang0,
                                float stepLen, int segs, float curv,
                                int flipAt, float jitterAmp) {
    std::vector<Pt> pts;
    pts.reserve(static_cast<std::size_t>(segs + 1));
    float x = x0, y = y0, ang = ang0;
    pts.push_back({x, y});
    for (int s = 1; s <= segs; ++s) {
        float turn = (flipAt > 0 && s > flipAt) ? -curv : curv;
        ang += turn + rng.frange(-0.18f, 0.18f);
        float len = stepLen * rng.frange(0.84f, 1.16f);
        x += std::cos(ang) * len;
        y += std::sin(ang) * len;
        float jx = (s < segs) ? rng.frange(-jitterAmp, jitterAmp) : 0.0f;
        float jy = (s < segs) ? rng.frange(-jitterAmp, jitterAmp) : 0.0f;
        pts.push_back({x + jx, y + jy});
    }
    // Center the polyline around (x0, y0) so lattice bounds stay symmetric.
    float mx = 0.0f, my = 0.0f;
    for (const Pt& p : pts) { mx += p.x; my += p.y; }
    mx /= static_cast<float>(pts.size());
    my /= static_cast<float>(pts.size());
    float dx = x0 - mx, dy = y0 - my;
    for (Pt& p : pts) { p.x += dx; p.y += dy; }
    return pts;
}

void stampMountainArc(Region& R, const MountainArc& arc) {
    if (arc.spine.size() < 2) return;
    const float offX = static_cast<float>(R.rx * REGION);
    const float offY = static_cast<float>(R.ry * REGION);
    const float maxW = arc.width + arc.knotBoost + 1.5f;

    float minX = arc.spine[0].x, maxX = minX;
    float minY = arc.spine[0].y, maxY = minY;
    for (const Pt& p : arc.spine) {
        minX = std::min(minX, p.x); maxX = std::max(maxX, p.x);
        minY = std::min(minY, p.y); maxY = std::max(maxY, p.y);
    }
    if (maxX - offX < -HALF - maxW || minX - offX > HALF + maxW ||
        maxY - offY < -HALF - maxW || minY - offY > HALF + maxW)
        return;

    const float invSegs = 1.0f / static_cast<float>(arc.spine.size() - 1);
    for (std::size_t i = 0; i + 1 < arc.spine.size(); ++i) {
        float ax = arc.spine[i].x - offX, ay = arc.spine[i].y - offY;
        float bx = arc.spine[i + 1].x - offX, by = arc.spine[i + 1].y - offY;
        float len = std::sqrt((bx - ax) * (bx - ax) + (by - ay) * (by - ay));
        int steps = std::max(1, static_cast<int>(len / 0.75f));
        for (int s = 0; s <= steps; ++s) {
            float t = static_cast<float>(s) / static_cast<float>(steps);
            float along = (static_cast<float>(i) + t) * invSegs;
            float gapTaper = 1.0f;
            if (arc.gapT >= 0.0f) {
                float gd = std::abs(along - arc.gapT);
                if (gd < arc.gapHalf) continue;
                gapTaper = std::min(1.0f, (gd - arc.gapHalf) * 6.5f);
            }
            float x = ax + (bx - ax) * t;
            float y = ay + (by - ay) * t;
            if (x < -HALF - maxW || x > HALF + maxW ||
                y < -HALF - maxW || y > HALF + maxW)
                continue;

            float endTaper = std::min(1.0f, std::min(along * 4.0f, (1.0f - along) * 4.0f));
            float taper = std::min(endTaper, gapTaper);
            float kd = along - arc.knotT;
            float knot = arc.knotBoost * std::exp(-kd * kd * 14.0f) * gapTaper;
            float w = arc.width * (0.46f + 0.54f * taper) + knot;
            int r = static_cast<int>(std::ceil(w + 1.2f));
            int ix = static_cast<int>(std::floor(x));
            int iy = static_cast<int>(std::floor(y));
            for (int dy = -r; dy <= r; ++dy) {
                int ty = iy + dy;
                if (ty < -HALF || ty >= HALF) continue;
                for (int dx = -r; dx <= r; ++dx) {
                    int tx = ix + dx;
                    if (tx < -HALF || tx >= HALF) continue;
                    int id = ridx(tx, ty);
                    OwTileKind cur = static_cast<OwTileKind>(R.kind[id]);
                    if (!isLandKind(cur) || isMountainKind(cur)) continue;
                    int wxi = tx + R.rx * REGION;
                    int wyi = ty + R.ry * REGION;
                    float wx = static_cast<float>(wxi);
                    float wy = static_cast<float>(wyi);
                    // World-space stepped edge jitter gives jagged SNES silhouettes
                    // instead of smooth round brush strokes, seamless across borders.
                    float edgeJitter =
                        (owHashF(wxi, wyi, R.seed ^ 0xA47E1u) - 0.5f) * 0.85f +
                        (fbm(wx * 0.22f, wy * 0.22f, R.seed ^ 0x4C2B9u, 1) - 0.5f) * 1.15f;
                    float d = std::sqrt(static_cast<float>(dx * dx + dy * dy));
                    if (d > w + edgeJitter) continue;
                    bool isSnow = climateAtWorld(R.seed, wx, wy) == OWC_SNOW;
                    R.kind[id] = static_cast<std::uint8_t>(isSnow ? OWT_MOUNTAIN_SNOW : OWT_MOUNTAIN);
                }
            }
        }
    }
}

inline Rng cellMountainRng(std::uint32_t seed, int i, int j, std::uint64_t salt) {
    return Rng(static_cast<std::uint64_t>(seed) * 0x9E3779B97F4A7C15ull ^
               (static_cast<std::uint64_t>(static_cast<std::uint32_t>(i)) << 32) ^
               (static_cast<std::uint64_t>(static_cast<std::uint32_t>(j)) * 0x85EBCA6Bull) ^
               salt);
}

// Smooth world-space tectonic field: groups mountains into bold Lufia II-style
// highland ranges & valley-framing crescents separated by calm open lowlands.
float highlandField(std::uint32_t seed, float wx, float wy) {
    float qx = wx + (fbm(wx * 0.0085f + 13.0f, wy * 0.0085f - 7.0f, seed ^ 0x62A3Du, 2) - 0.5f) * 52.0f;
    float qy = wy + (fbm(wx * 0.0085f - 21.0f, wy * 0.0085f + 19.0f, seed ^ 0x91C47u, 2) - 0.5f) * 52.0f;
    return fbm(qx * 0.0115f + 5.0f, qy * 0.0115f - 11.0f, seed ^ 0x4E8B2u, 3);
}

// Lufia II-style mountain geography, generated purely in world space so every
// seed is distinct and ranges flow cleanly across region borders with zero
// hardcoded walls or coast-to-coast stripes:
//   1. Highland-grouped sweeping C-arcs, S-curves & forked crescents (22-54
//      tiles, bending 55-135 deg without curling into round blobs) that wrap
//      around open valley basins and leave natural meadow passes.
//   2. Short broken ribs & staggered diagonal twin-ribs (7-16 tiles) that frame
//      coasts and valleys with walkable 2-4 tile corridors between them.
//   3. Compact boulder/crag clumps (3-6 tiles) frayed along highland flanks.
void latticeMountainArcs(std::uint32_t seed, float wx0, float wy0, float wx1, float wy1,
                         std::vector<MountainArc>& out) {
    constexpr float kTwoPi = 6.2831853f;

    // Layer 1: Primary sweeping crescent ranges & branching massif ridges
    constexpr float ARC_LATTICE = 46.0f;
    int ai0 = static_cast<int>(std::floor((wx0 - 66.0f) / ARC_LATTICE));
    int ai1 = static_cast<int>(std::floor((wx1 + 66.0f) / ARC_LATTICE));
    int aj0 = static_cast<int>(std::floor((wy0 - 66.0f) / ARC_LATTICE));
    int aj1 = static_cast<int>(std::floor((wy1 + 66.0f) / ARC_LATTICE));
    for (int j = aj0; j <= aj1; ++j) {
        for (int i = ai0; i <= ai1; ++i) {
            Rng rng = cellMountainRng(seed, i, j, 0x3D9E17A5ull);
            float cx = (static_cast<float>(i) + rng.frange(0.14f, 0.86f)) * ARC_LATTICE;
            float cy = (static_cast<float>(j) + rng.frange(0.14f, 0.86f)) * ARC_LATTICE;
            float hl = highlandField(seed, cx, cy);

            // Strong tectonic contrast: bold connected mountain provinces next
            // to wide, open green lowland valleys (never uniform speckling).
            bool inHighland = (hl > 0.49f);
            bool inFoothill = (hl > 0.42f);
            float spawnChance = inHighland ? 0.90f : (inFoothill ? 0.42f : 0.14f);
            if (!rng.chance(spawnChance)) continue;

            float ang0 = rng.frange(0.0f, kTwoPi);
            float scale = inHighland ? rng.frange(0.95f, 1.20f) : rng.frange(0.72f, 0.94f);

            if (rng.chance(0.76f)) {
                // Sweeping C-crescent / open horseshoe / S-curve chain.
                // Total bend is clamped to ~55-135 deg so arcs cradle valleys
                // gracefully instead of curling back on themselves into blobs.
                int segs = inHighland ? (9 + rng.range(6)) : (6 + rng.range(4));
                float stepLen = rng.frange(2.5f, 3.4f);
                float totalBend = rng.frange(0.95f, 2.30f) * (rng.chance(0.5f) ? 1.0f : -1.0f);
                float curv = totalBend / static_cast<float>(segs);
                int flipAt = rng.chance(0.38f) ? (segs / 2) : -1;
                if (flipAt > 0) curv *= 1.45f;

                MountainArc mainArc;
                mainArc.spine = makeCurvedSpine(rng, cx, cy, ang0, stepLen, segs, curv, flipAt, 1.05f);
                mainArc.width = rng.frange(1.85f, 2.75f) * scale;
                mainArc.knotT = rng.frange(0.22f, 0.78f);
                mainArc.knotBoost = rng.frange(0.85f, 1.70f) * scale;
                if (segs >= 10 && rng.chance(0.45f)) {
                    mainArc.gapT = rng.frange(0.32f, 0.68f);
                    mainArc.gapHalf = rng.frange(0.07f, 0.12f);
                }

                // 1-3 curved Y-spurs to enclose lush Lufia-style valley pockets
                int spurs = inHighland ? (1 + rng.range(3)) : (rng.chance(0.60f) ? 1 : 0);
                for (int sp = 0; sp < spurs; ++sp) {
                    int idx = 2 + rng.range(std::max(1, segs - 3));
                    float at = static_cast<float>(idx) / static_cast<float>(segs);
                    if (mainArc.gapT >= 0.0f && std::abs(at - mainArc.gapT) < mainArc.gapHalf + 0.08f)
                        continue;
                    const Pt& base = mainArc.spine[static_cast<std::size_t>(idx)];
                    const Pt& next = mainArc.spine[static_cast<std::size_t>(idx + 1)];
                    float tang = std::atan2(next.y - base.y, next.x - base.x);
                    float side = ((sp & 1) == 0 ? 1.0f : -1.0f) * (rng.chance(0.5f) ? 1.0f : -1.0f);
                    float fang = tang + side * rng.frange(0.75f, 1.48f);
                    int fsegs = 5 + rng.range(5);
                    float fstep = rng.frange(2.8f, 3.7f);
                    float fcurv = (rng.frange(0.55f, 1.55f) / static_cast<float>(fsegs))
                                * (rng.chance(0.5f) ? 1.0f : -1.0f);

                    std::vector<Pt> fspine;
                    fspine.reserve(static_cast<std::size_t>(fsegs + 1));
                    float fx = base.x, fy = base.y, fa = fang;
                    fspine.push_back({fx, fy});
                    for (int k = 1; k <= fsegs; ++k) {
                        fa += fcurv + rng.frange(-0.15f, 0.15f);
                        fx += std::cos(fa) * fstep;
                        fy += std::sin(fa) * fstep;
                        fspine.push_back({fx, fy});
                    }
                    MountainArc spur;
                    spur.spine = std::move(fspine);
                    spur.width = rng.frange(1.30f, 2.15f) * scale;
                    spur.knotT = rng.frange(0.25f, 0.65f);
                    spur.knotBoost = rng.frange(0.45f, 1.05f) * scale;
                    out.push_back(std::move(spur));
                }
                out.push_back(std::move(mainArc));
            } else {
                // Forked star-ridge massif: short curved spine + 3 reaching arms
                // framing distinct highland valleys around a central peak knot.
                MountainArc core;
                int csegs = 5 + rng.range(3);
                core.spine = makeCurvedSpine(rng, cx, cy, ang0, rng.frange(2.9f, 3.8f),
                                             csegs, rng.frange(-0.18f, 0.18f), -1, 0.9f);
                core.width = rng.frange(2.10f, 2.95f) * scale;
                core.knotT = rng.frange(0.30f, 0.70f);
                core.knotBoost = rng.frange(0.95f, 1.75f) * scale;
                out.push_back(std::move(core));

                int arms = inHighland ? (3 + rng.range(2)) : 2;
                float baseA = rng.frange(0.0f, kTwoPi);
                for (int a = 0; a < arms; ++a) {
                    float aa = baseA + kTwoPi * (static_cast<float>(a) / static_cast<float>(arms))
                             + rng.frange(-0.38f, 0.38f);
                    int asegs = 5 + rng.range(5);
                    float astep = rng.frange(2.7f, 3.6f);
                    float acurv = (rng.frange(0.55f, 1.65f) / static_cast<float>(asegs))
                                * (rng.chance(0.5f) ? 1.0f : -1.0f);
                    std::vector<Pt> aspine;
                    aspine.reserve(static_cast<std::size_t>(asegs + 1));
                    float ax = cx, ay = cy, fa = aa;
                    aspine.push_back({ax, ay});
                    for (int k = 1; k <= asegs; ++k) {
                        fa += acurv + rng.frange(-0.15f, 0.15f);
                        ax += std::cos(fa) * astep;
                        ay += std::sin(fa) * astep;
                        aspine.push_back({ax, ay});
                    }
                    MountainArc arm;
                    arm.spine = std::move(aspine);
                    arm.width = rng.frange(1.30f, 2.10f) * scale;
                    arm.knotT = rng.frange(0.25f, 0.65f);
                    arm.knotBoost = rng.frange(0.40f, 0.95f) * scale;
                    out.push_back(std::move(arm));
                }
            }
        }
    }

    // Layer 2: Broken Lufia rock ribs & staggered diagonal twin-ribs (8-16 tiles)
    // Gives walking screens diagonal corridors between chunky rock spurs.
    constexpr float RIB_LATTICE = 34.0f;
    int ri0 = static_cast<int>(std::floor((wx0 - 26.0f) / RIB_LATTICE));
    int ri1 = static_cast<int>(std::floor((wx1 + 26.0f) / RIB_LATTICE));
    int rj0 = static_cast<int>(std::floor((wy0 - 26.0f) / RIB_LATTICE));
    int rj1 = static_cast<int>(std::floor((wy1 + 26.0f) / RIB_LATTICE));
    for (int j = rj0; j <= rj1; ++j) {
        for (int i = ri0; i <= ri1; ++i) {
            Rng rng = cellMountainRng(seed, i, j, 0x7B214C93ull);
            float cx = (static_cast<float>(i) + rng.frange(0.16f, 0.84f)) * RIB_LATTICE;
            float cy = (static_cast<float>(j) + rng.frange(0.16f, 0.84f)) * RIB_LATTICE;
            float hl = highlandField(seed, cx, cy);
            float chance = (hl > 0.48f) ? 0.50f : (hl > 0.40f ? 0.24f : 0.10f);
            if (!rng.chance(chance)) continue;

            float ang = rng.frange(0.0f, kTwoPi);
            bool pair = rng.chance(0.52f);
            int count = pair ? 2 : 1;
            for (int p = 0; p < count; ++p) {
                float perp = pair ? ((p == 0 ? -1.0f : 1.0f) * rng.frange(3.0f, 4.4f)) : 0.0f;
                float shift = pair ? ((p == 0 ? -1.0f : 1.0f) * rng.frange(1.5f, 3.8f)) : 0.0f;
                float px = cx - std::sin(ang) * perp + std::cos(ang) * shift;
                float py = cy + std::cos(ang) * perp + std::sin(ang) * shift;
                int segs = pair ? (3 + rng.range(3)) : (3 + rng.range(4));
                float step = rng.frange(2.2f, 3.0f);
                MountainArc rib;
                rib.spine = makeCurvedSpine(rng, px, py, ang + rng.frange(-0.20f, 0.20f),
                                            step, segs, rng.frange(-0.18f, 0.18f), -1, 0.65f);
                rib.width = rng.frange(1.15f, 1.85f);
                rib.knotT = rng.frange(0.3f, 0.7f);
                rib.knotBoost = rng.frange(0.25f, 0.65f);
                out.push_back(std::move(rib));
            }
        }
    }

    // Layer 3: Compact boulder/crag clumps frayed along highland flanks (kept
    // sparse on calm plains & open deserts so ranges read cleanly, not noisy).
    constexpr float CRAG_LATTICE = 24.0f;
    int ci0 = static_cast<int>(std::floor((wx0 - 12.0f) / CRAG_LATTICE));
    int ci1 = static_cast<int>(std::floor((wx1 + 12.0f) / CRAG_LATTICE));
    int cj0 = static_cast<int>(std::floor((wy0 - 12.0f) / CRAG_LATTICE));
    int cj1 = static_cast<int>(std::floor((wy1 + 12.0f) / CRAG_LATTICE));
    for (int j = cj0; j <= cj1; ++j) {
        for (int i = ci0; i <= ci1; ++i) {
            Rng rng = cellMountainRng(seed, i, j, 0xC49F6E11ull);
            float cx = (static_cast<float>(i) + rng.frange(0.18f, 0.82f)) * CRAG_LATTICE;
            float cy = (static_cast<float>(j) + rng.frange(0.18f, 0.82f)) * CRAG_LATTICE;
            float hl = highlandField(seed, cx, cy);
            if (!rng.chance(hl > 0.47f ? 0.28f : 0.06f)) continue;
            MountainArc crag;
            crag.spine = makeCurvedSpine(rng, cx, cy, rng.frange(0.0f, kTwoPi),
                                         rng.frange(2.0f, 2.9f), 1 + rng.range(3),
                                         rng.frange(-0.25f, 0.25f), -1, 0.50f);
            crag.width = rng.frange(1.00f, 1.48f);
            out.push_back(std::move(crag));
        }
    }
}

void buildMountains(Region& R, Rng& rng, bool start, bool snowy) {
    (void)rng;
    (void)snowy;
    const float offX = static_cast<float>(R.rx * REGION);
    const float offY = static_cast<float>(R.ry * REGION);

    std::vector<MountainArc> arcs;
    latticeMountainArcs(R.seed, offX - HALF - 8.0f, offY - HALF - 8.0f,
                        offX + HALF + 8.0f, offY + HALF + 8.0f, arcs);
    for (const auto& arc : arcs) stampMountainArc(R, arc);

    // Carve small organic meadow hollows inside oversized solid mountain blocks
    // so thick massifs keep Lufia II's terraced pocket/ridge feel (never giant
    // solid blobs) and preserve seamless world-space coordinates across borders.
    for (int y = -HALF; y < HALF; ++y) {
        for (int x = -HALF; x < HALF; ++x) {
            int id = ridx(x, y);
            if (!isMountainKind(static_cast<OwTileKind>(R.kind[id]))) continue;
            float wx = static_cast<float>(x + R.rx * REGION);
            float wy = static_cast<float>(y + R.ry * REGION);
            float pocket = fbm(wx * 0.115f + 23.0f, wy * 0.115f - 17.0f, R.seed ^ 0x5A11Eu, 2);
            if (pocket > 0.72f)
                R.kind[id] = static_cast<std::uint8_t>(OWT_GRASS);
        }
    }

    // Drop completely isolated interior 1-tile specks (keep diagonal flank boulders).
    for (int y = -HALF + 2; y < HALF - 2; ++y) {
        for (int x = -HALF + 2; x < HALF - 2; ++x) {
            int id = ridx(x, y);
            if (!isMountainKind(static_cast<OwTileKind>(R.kind[id]))) continue;
            bool hasNeighbor = false;
            for (int dy = -2; dy <= 2 && !hasNeighbor; ++dy)
                for (int dx = -2; dx <= 2; ++dx) {
                    if (dx == 0 && dy == 0) continue;
                    if (isMountainKind(static_cast<OwTileKind>(R.kind[ridx(x + dx, y + dy)]))) {
                        hasNeighbor = true;
                        break;
                    }
                }
            if (!hasNeighbor) R.kind[id] = static_cast<std::uint8_t>(OWT_GRASS);
        }
    }

    // Keep Elmswick's gate and immediate paddock open with an organic clearing.
    if (start) {
        for (int y = -8; y <= 8; ++y) {
            for (int x = -8; x <= 8; ++x) {
                float d2 = static_cast<float>(x * x + y * y);
                float lim = 44.0f + (owHashF(x, y, R.seed ^ 0xE135u) - 0.5f) * 14.0f;
                if (d2 > lim) continue;
                int id = ridx(x, y);
                if (isMountainKind(static_cast<OwTileKind>(R.kind[id])))
                    R.kind[id] = static_cast<std::uint8_t>(OWT_GRASS);
            }
        }
    }
}

// ---------------------------------------------------------------- rivers
// Draw a smooth polyline from a highland source to a coastal mouth. Rivers are
// one tile wide with occasional two-tile pools; roads later bridge them.
void carveRiver(Region& R, Rng& rng, float sx, float sy, float mx, float my) {
    // The mouth snaps to the nearest sea tile so every river actually reaches
    // the sea instead of stopping in a meadow.
    int mouthX = static_cast<int>(mx), mouthY = static_cast<int>(my);
    bool foundMouth = false;
    for (int r = 0; r <= 110 && !foundMouth; ++r) {
        for (int dy = -r; dy <= r && !foundMouth; ++dy)
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
                int x = static_cast<int>(mx) + dx, y = static_cast<int>(my) + dy;
                if (!inRegion(x, y)) continue;
                if (isWaterKind(static_cast<OwTileKind>(R.kind[ridx(x, y)]))) {
                    mouthX = x;
                    mouthY = y;
                    foundMouth = true;
                    break;
                }
            }
    }
    if (!foundMouth) return;

    // Control points: source -> two meanders -> mouth.
    float j1x = sx + (mouthX - sx) * 0.33f + rng.frange(-22.0f, 22.0f);
    float j1y = sy + (mouthY - sy) * 0.33f + rng.frange(-16.0f, 16.0f);
    float j2x = sx + (mouthX - sx) * 0.66f + rng.frange(-22.0f, 22.0f);
    float j2y = sy + (mouthY - sy) * 0.66f + rng.frange(-16.0f, 16.0f);
    Pt ctrl[4] = {{sx, sy}, {j1x, j1y}, {j2x, j2y},
                  {static_cast<float>(mouthX), static_cast<float>(mouthY)}};

    auto stampRiverPoint = [&](float fx, float fy, bool pool) {
        int x = static_cast<int>(std::floor(fx));
        int y = static_cast<int>(std::floor(fy));
        int radius = pool ? 1 : 0;
        for (int dy = -radius; dy <= radius; ++dy)
            for (int dx = -radius; dx <= radius; ++dx) {
                int nx = x + dx, ny = y + dy;
                if (!inRegion(nx, ny)) continue;
                int id = ridx(nx, ny);
                if (!isLandKind(static_cast<OwTileKind>(R.kind[id]))) continue;
                if (isMountainKind(static_cast<OwTileKind>(R.kind[id]))) continue;
                R.kind[id] = static_cast<std::uint8_t>(OWT_SEA);
                R.river[id] = 1;
            }
    };

    // Sample a Catmull-Rom spline through the four control points, and stamp
    // every tile along each segment. Point sampling alone leaves dry gaps that
    // a road can walk through — and then there is no bridge and no reason for
    // one, which is how the old generator ended up with no water crossings.
    bool havePrev = false;
    float prevX = 0.0f, prevY = 0.0f;
    auto connect = [&](float x, float y, bool pool) {
        if (havePrev) {
            float dx = x - prevX, dy = y - prevY;
            float len = std::sqrt(dx * dx + dy * dy);
            int steps = std::max(1, static_cast<int>(std::ceil(len * 2.0f)));
            for (int i = 1; i <= steps; ++i) {
                float t = static_cast<float>(i) / steps;
                stampRiverPoint(prevX + dx * t, prevY + dy * t, pool);
            }
        } else {
            stampRiverPoint(x, y, pool);
        }
        prevX = x;
        prevY = y;
        havePrev = true;
    };

    for (int seg = 0; seg < 3; ++seg) {
        Pt p0 = ctrl[seg == 0 ? 0 : seg - 1];
        Pt p1 = ctrl[seg];
        Pt p2 = ctrl[seg + 1];
        Pt p3 = ctrl[seg + 2 > 3 ? 3 : seg + 2];
        int steps = 26;
        for (int s = 0; s < steps; ++s) {
            float t = static_cast<float>(s) / steps;
            float t2 = t * t, t3 = t2 * t;
            float x = 0.5f * ((2.0f * p1.x) + (-p0.x + p2.x) * t +
                              (2.0f * p0.x - 5.0f * p1.x + 4.0f * p2.x - p3.x) * t2 +
                              (-p0.x + 3.0f * p1.x - 3.0f * p2.x + p3.x) * t3);
            float y = 0.5f * ((2.0f * p1.y) + (-p0.y + p2.y) * t +
                              (2.0f * p0.y - 5.0f * p1.y + 4.0f * p2.y - p3.y) * t2 +
                              (-p0.y + 3.0f * p1.y - 3.0f * p2.y + p3.y) * t3);
            bool pool = (seg == 1 && (s == 8 || s == 9 || s == 10));
            connect(x, y, pool);
        }
    }
}

void carveLake(Region& R, float cx, float cy, float rx, float ry) {
    int ix0 = static_cast<int>(cx), iy0 = static_cast<int>(cy);
    int r = static_cast<int>(std::ceil(std::max(rx, ry))) + 2;
    for (int dy = -r; dy <= r; ++dy)
        for (int dx = -r; dx <= r; ++dx) {
            int x = ix0 + dx, y = iy0 + dy;
            if (!inRegion(x, y)) continue;
            float nx = static_cast<float>(dx) / rx;
            float ny = static_cast<float>(dy) / ry;
            float wobble = (fbm((x + R.rx * REGION) * 0.22f + 3.0f,
                               (y + R.ry * REGION) * 0.22f - 8.0f, 0x1A4E5u, 2) - 0.5f) * 0.35f;
            if (nx * nx + ny * ny + wobble > 1.0f) continue;
            int id = ridx(x, y);
            if (!isLandKind(static_cast<OwTileKind>(R.kind[id]))) continue;
            R.kind[id] = static_cast<std::uint8_t>(OWT_SEA);
            R.river[id] = 0;   // a lake is not a river: no bridge bookkeeping
            if (!R.lake.empty()) R.lake[id] = 1;  // inland: no ocean beach
        }
}

void buildRivers(Region& R, Rng& rng, bool start, OwClimate climate) {
    if (start) {
        // Rivers are seeded too: two or three run from the vale to the sea,
        // and one or two lakes sit in the hollows between the ranges. Only the
        // rule is authored — every river reaches salt water, every lake is
        // inland — never the course.
        int rivers = 2 + rng.range(2);
        for (int i = 0; i < rivers; ++i) {
            float sx = rng.frange(-58.0f, 58.0f);
            float sy = rng.frange(-26.0f, 12.0f);
            float mx = sx + rng.frange(-34.0f, 34.0f);
            float my = rng.frange(86.0f, 116.0f);
            carveRiver(R, rng, sx, sy, mx, my);
        }
        int lakes = 1 + rng.range(2);
        for (int i = 0; i < lakes; ++i) {
            for (int attempt = 0; attempt < 40; ++attempt) {
                float ang = rng.frange(0.0f, 6.2831853f);
                float dist = rng.frange(26.0f, 62.0f);
                int cx = static_cast<int>(std::cos(ang) * dist);
                int cy = static_cast<int>(std::sin(ang) * dist);
                if (std::abs(cx) < 14 && std::abs(cy) < 14) continue;
                if (!isLandKind(static_cast<OwTileKind>(R.kind[ridx(cx, cy)]))) continue;
                carveLake(R, static_cast<float>(cx), static_cast<float>(cy),
                          rng.frange(6.0f, 11.0f), rng.frange(4.0f, 8.0f));
                break;
            }
        }
        // The vale pond: one authored piece of water inside the opening
        // 32x18 view, east or west of the gate at mid height — never at the
        // bottom edge where the party HUD crops it into a rectangle. Without
        // it the generic lakes (kept outside the |14| ring) leave the first
        // screen with no shoreline at all.
        {
            int cx, cy;
            if (rng.chance(0.5f)) {
                cx = 6 + rng.range(5);    // east mid
                cy = -2 + rng.range(7);   // y in [-2, 4]
            } else {
                cx = -10 + rng.range(5);  // west mid
                cy = -2 + rng.range(7);
            }
            if (inRegion(cx, cy) &&
                isLandKind(static_cast<OwTileKind>(R.kind[ridx(cx, cy)]))) {
                carveLake(R, static_cast<float>(cx), static_cast<float>(cy),
                          rng.frange(2.8f, 4.2f), rng.frange(2.2f, 3.6f));
            }
        }
    } else {
        int count = 2 + rng.range(3);
        for (int i = 0; i < count; ++i) {
            // Pick a land source and a coast, then let the mouth snap to water.
            float sx = rng.frange(-110.0f, 110.0f);
            float sy = rng.frange(-110.0f, 90.0f);
            float mx = sx + rng.frange(-55.0f, 55.0f);
            float my = rng.frange(40.0f, 130.0f);
            if (climate == OWC_SNOW) my = rng.frange(-130.0f, -40.0f);
            carveRiver(R, rng, sx, sy, mx, my);
        }
        // Scenic inland lakes & desert oases on distant continents too
        int lakes = 2 + rng.range(3);
        for (int i = 0; i < lakes; ++i) {
            for (int attempt = 0; attempt < 30; ++attempt) {
                int cx = static_cast<int>(rng.frange(-125.0f, 125.0f));
                int cy = static_cast<int>(rng.frange(-125.0f, 125.0f));
                if (!inRegion(cx, cy)) continue;
                if (!isLandKind(static_cast<OwTileKind>(R.kind[ridx(cx, cy)]))) continue;
                carveLake(R, static_cast<float>(cx), static_cast<float>(cy),
                          rng.frange(5.0f, 12.0f), rng.frange(4.0f, 9.0f));
                break;
            }
        }
    }
}

// ---------------------------------------------------------------- biomes
void paintBiomes(Region& R) {
    // A single world-wide field: two neighbouring cells agree about where the
    // woods are, and no cell repeats another's forest pattern.
    const std::uint32_t seed = R.seed ^ 0x5EEDu;
    const int baseX = R.rx * REGION, baseY = R.ry * REGION;

    for (int ly = -HALF; ly < HALF; ++ly) {
        for (int lx = -HALF; lx < HALF; ++lx) {
            int id = ridx(lx, ly);
            OwTileKind k = static_cast<OwTileKind>(R.kind[id]);
            if (isWaterKind(k) || isMountainKind(k)) continue;

            float x = static_cast<float>(lx + baseX);
            float y = static_cast<float>(ly + baseY);
            float temp = temperatureAtWorld(R.seed, x, y);
            OwClimate climate = (temp < 0.366f) ? OWC_SNOW
                              : (temp > 0.635f ? OWC_SAND : OWC_TEMPERATE);
            // Rotated, higher-frequency fields: value noise on an axis-aligned
            // lattice reads as rectangles at low frequency, and rectangles are
            // exactly what a forest must not look like.
            float fx = x * 0.068f + y * 0.026f;
            float fy = y * 0.068f - x * 0.026f;
            float woods = fbm(fx + 9.0f, fy - 4.0f, seed ^ 0xF02E57u, 3);
            float moist = fbm(fx * 0.55f - 3.0f, fy * 0.55f + 12.0f, seed ^ 0x39A1Cu, 2);

            // Distance to the nearest water, cheaply: cardinal scan of 6 tiles.
            bool nearWater = false;
            for (int d = 1; d <= 6 && !nearWater; ++d) {
                int nx = lx + d, ny = ly + d;
                if (inRegion(nx, ly) && isWaterKind(static_cast<OwTileKind>(R.kind[ridx(nx, ly)])))
                    nearWater = true;
                if (inRegion(lx, ny) && isWaterKind(static_cast<OwTileKind>(R.kind[ridx(lx, ny)])))
                    nearWater = true;
                if (inRegion(lx - d, ly) && isWaterKind(static_cast<OwTileKind>(R.kind[ridx(lx - d, ly)])))
                    nearWater = true;
                if (inRegion(lx, ly - d) && isWaterKind(static_cast<OwTileKind>(R.kind[ridx(lx, ly - d)])))
                    nearWater = true;
            }

            OwTileKind out = plainForClimate(climate);
            if (climate == OWC_SNOW) {
                out = (woods > 0.57f) ? OWT_FOREST_SNOW : OWT_SNOW;
            } else if (climate == OWC_SAND) {
                // Clean Lufia-style desert basins with occasional verdant oases near water.
                out = (nearWater && moist > 0.58f) ? OWT_GRASS : OWT_SAND;
            } else {
                if (woods > 0.57f) {
                    // Pine thrives across cooler temperate belts (not just y < 20).
                    out = (temp < 0.465f || (temp < 0.515f && moist > 0.56f))
                        ? OWT_FOREST_PINE : OWT_FOREST_LEAF;
                } else if (nearWater && moist > 0.59f && woods < 0.54f && temp > 0.42f) {
                    out = OWT_SWAMP;
                } else {
                    out = OWT_GRASS;
                }
            }



            R.kind[id] = static_cast<std::uint8_t>(out);
        }
    }


    auto alignDown = [](int v, int step) {
        int q = (v >= 0) ? v / step : -(((-v) + step - 1) / step);
        return q * step;
    };
    int wgx0 = baseX - HALF - 7, wgx1 = baseX + HALF + 7;
    int wgy0 = baseY - HALF - 7, wgy1 = baseY + HALF + 7;
    for (int gy = alignDown(wgy0, 7); gy < wgy1; gy += 7) {
        for (int gx = alignDown(wgx0, 7); gx < wgx1; gx += 7) {
            std::uint32_t h = owHash2(gx, gy, seed ^ 0xB055u);
            if ((h % 100u) >= 34u) continue;
            int cx = gx + static_cast<int>((h >> 8) % 5u) - baseX;
            int cy = gy + static_cast<int>((h >> 12) % 5u) - baseY;
            float ct = temperatureAtWorld(R.seed, static_cast<float>(gx), static_cast<float>(gy));
            OwClimate cc = (ct < 0.366f) ? OWC_SNOW : (ct > 0.635f ? OWC_SAND : OWC_TEMPERATE);
            // Leave desert basins clean instead of polka-dotting 2x2 grass fleas across sand.
            if (cc == OWC_SAND) continue;
            OwTileKind base = plainForClimate(cc);
            OwTileKind forest = (cc == OWC_SNOW) ? OWT_FOREST_SNOW
                              : (ct < 0.465f ? OWT_FOREST_PINE : OWT_FOREST_LEAF);
            bool ok = true;
            for (int dy = 0; dy < 2 && ok; ++dy)
                for (int dx = 0; dx < 2; ++dx) {
                    int x = cx + dx, y = cy + dy;
                    if (!inRegion(x, y)) { ok = false; break; }
                    if (R.kind[ridx(x, y)] != static_cast<std::uint8_t>(base)) { ok = false; break; }
                }
            if (!ok) continue;
            for (int dy = 0; dy < 2; ++dy)
                for (int dx = 0; dx < 2; ++dx)
                    R.kind[ridx(cx + dx, cy + dy)] = static_cast<std::uint8_t>(forest);
        }
    }


    std::vector<std::uint8_t> next = R.kind;
    for (int ly = -HALF; ly < HALF; ++ly) {
        for (int lx = -HALF; lx < HALF; ++lx) {
            int id = ridx(lx, ly);
            OwTileKind k = static_cast<OwTileKind>(R.kind[id]);
            if (!isLandKind(k) || isMountainKind(k)) continue;
            bool seaSide = false;
            static const int dx4[4] = {1, -1, 0, 0};
            static const int dy4[4] = {0, 0, 1, -1};
            for (int d = 0; d < 4; ++d) {
                int nx = lx + dx4[d], ny = ly + dy4[d];
                if (!inRegion(nx, ny)) continue;
                int nid = ridx(nx, ny);
                OwTileKind nk = static_cast<OwTileKind>(R.kind[nid]);
                // Keep initial open-sea beach pass deterministic for site/road placement;
                // inland lake beaches & rounded diagonal beach corners are painted post-placement.
                if ((nk == OWT_SEA || nk == OWT_DEEP_SEA) &&
                    !R.river[nid] && (R.lake.empty() || !R.lake[nid]))
                    seaSide = true;
            }
            if (!seaSide) continue;
            OwClimate bc = climateAtWorld(R.seed, static_cast<float>(lx + baseX),
                                          static_cast<float>(ly + baseY));
            next[id] = static_cast<std::uint8_t>(bc == OWC_SNOW ? OWT_SNOW : OWT_SAND);
        }
    }
    R.kind.swap(next);
}

// ---------------------------------------------------------------- site placement
bool walkableGroundKind(OwTileKind k) {
    return isLandKind(k) && !isMountainKind(k);
}

bool sitePredicateOk(const Region& R, int lx, int ly, OwSiteType type) {
    if (!inRegion(lx, ly)) return false;
    OwTileKind k = static_cast<OwTileKind>(R.kind[ridx(lx, ly)]);
    if (!walkableGroundKind(k)) return false;
    if (type == OWS_CAVE || type == OWS_CASTLE) {
        bool nearCrag = false;
        for (int dy = -3; dy <= 3 && !nearCrag; ++dy)
            for (int dx = -3; dx <= 3; ++dx) {
                int x = lx + dx, y = ly + dy;
                if (inRegion(x, y) && isMountainKind(static_cast<OwTileKind>(R.kind[ridx(x, y)])))
                    nearCrag = true;
            }
        if (!nearCrag) {
            // A cave can also open in a deep wood; a castle cannot.
            if (type == OWS_CASTLE) return false;
            int forest = 0;
            for (int dy = -2; dy <= 2; ++dy)
                for (int dx = -2; dx <= 2; ++dx) {
                    int x = lx + dx, y = ly + dy;
                    if (!inRegion(x, y)) continue;
                    OwTileKind nk = static_cast<OwTileKind>(R.kind[ridx(x, y)]);
                    if (nk == OWT_FOREST_LEAF || nk == OWT_FOREST_PINE || nk == OWT_FOREST_SNOW)
                        ++forest;
                }
            if (forest < 12) return false;
        }
    }
    return true;
}

std::string uniqueSettlementName(std::uint32_t seed, int tx, int ty, OwSiteType type,
                                 OwClimate climate, int salt) {
    // Names come from the shared tables; the salt keeps two sites that happen
    // to share a coordinate-hash from also sharing a name inside one country.
    std::string name = owSettlementName(static_cast<std::uint32_t>(seed ^ (salt * 0x9E3779B9u)),
                                        tx, ty, type, climate);
    return name;
}

struct SitePlan {
    OwSiteType type;
    OwClimate climate;
    int x, y;
    std::uint32_t seed;
    bool story = false;
    bool island = false;
    int islandIdx = -1;
    int compId = 0;
    const char* fixedName = nullptr;
};

void addSite(Region& R, std::vector<SitePlan>& planned, const SitePlan& p) {
    (void)R;
    planned.push_back(p);
}

// Choose a handful of good settlement and dungeon positions inside the main
// land component. Settlements like riverbanks and coasts; dungeons like crags,
// deep woods and lonely corners.
void planGenericSites(Region& R, Rng& rng, OwClimate climate,
                      const std::vector<std::uint8_t>& mainLand,
                      std::vector<SitePlan>& out, float scale = 1.0f) {
    struct Candidate {
        int x, y;
        float score;
    };
    std::vector<Candidate> land;
    land.reserve(4096);
    for (int ly = -HALF + 4; ly < HALF - 4; ++ly) {
        for (int lx = -HALF + 4; lx < HALF - 4; ++lx) {
            int id = ridx(lx, ly);
            OwTileKind k = static_cast<OwTileKind>(R.kind[id]);
            if (!mainLand[id] || !walkableGroundKind(k)) continue;
            if (k == OWT_SWAMP) continue;
            float s = rng.f();
            land.push_back({lx, ly, s});
        }
    }
    if (land.empty()) return;

    auto nearWater = [&](int lx, int ly, int r) {
        for (int dy = -r; dy <= r; ++dy)
            for (int dx = -r; dx <= r; ++dx) {
                int x = lx + dx, y = ly + dy;
                if (!inRegion(x, y)) continue;
                if (isWaterKind(static_cast<OwTileKind>(R.kind[ridx(x, y)]))) return true;
            }
        return false;
    };
    auto nearCrag = [&](int lx, int ly, int r) {
        for (int dy = -r; dy <= r; ++dy)
            for (int dx = -r; dx <= r; ++dx) {
                int x = lx + dx, y = ly + dy;
                if (!inRegion(x, y)) continue;
                if (isMountainKind(static_cast<OwTileKind>(R.kind[ridx(x, y)]))) return true;
            }
        return false;
    };
    auto farFromSites = [&](int lx, int ly, int minD2) {
        for (const auto& p : out) {
            int dx = p.x - lx, dy = p.y - ly;
            if (dx * dx + dy * dy < minD2) return false;
        }
        return true;
    };

    // Two-pass blue-noise / sector-stratified site placement across ALL
    // procedural continents and islands so NO landmass or border strip is ever
    // left barren. Divides [-HALF+4, HALF-4) into 10x10 (~31x31 tile) sectors.
    constexpr int GRID = 10;
    constexpr int MARGIN = 4;
    constexpr int SPAN = REGION - 2 * MARGIN; // 312
    std::vector<std::vector<int>> sectorIdx(GRID * GRID);
    for (int i = 0; i < static_cast<int>(land.size()); ++i) {
        int gx = std::max(0, std::min(GRID - 1, (land[i].x + HALF - MARGIN) * GRID / SPAN));
        int gy = std::max(0, std::min(GRID - 1, (land[i].y + HALF - MARGIN) * GRID / SPAN));
        sectorIdx[gy * GRID + gx].push_back(i);
    }
    auto minSiteDist2 = [&](int lx, int ly) -> int {
        int best2 = 1 << 28;
        for (const auto& p : out) {
            int dx = p.x - lx, dy = p.y - ly;
            int d2 = dx * dx + dy * dy;
            if (d2 < best2) best2 = d2;
        }
        return best2;
    };
    const std::uint32_t regionSalt = owHash2(R.rx, R.ry, R.seed ^ 0x7011u);
    static const OwSiteType kDunPool[5] = {OWS_CAVE, OWS_TOWER, OWS_RUINS, OWS_TEMPLE, OWS_CASTLE};
    int placedSet = 0, placedDun = 0;
    bool haveCity = false;
    for (const auto& p : out) if (p.type == OWS_CITY) haveCity = true;

    auto emitSite = [&](int x, int y, bool isSettlement) {
        SitePlan p;
        p.climate = climateAtWorld(R.seed,
                                   static_cast<float>(x + R.rx * REGION),
                                   static_cast<float>(y + R.ry * REGION));
        p.x = x;
        p.y = y;
        if (isSettlement) {
            int tierRoll = rng.range(100);
            if (!haveCity && placedSet >= 1) { p.type = OWS_CITY; haveCity = true; }
            else if (tierRoll < 10)          { p.type = OWS_CITY; haveCity = true; }
            else if (tierRoll < 48)          p.type = OWS_HAMLET;
            else                             p.type = OWS_TOWN;
            p.seed = owHash2(x + R.rx * REGION, y + R.ry * REGION, regionSalt ^ 0x5E77u);
            ++placedSet;
        } else {
            p.type = kDunPool[rng.range(5)];
            p.seed = owHash2(x + R.rx * REGION, y + R.ry * REGION, regionSalt ^ 0xD0A6u);
            ++placedDun;
        }
        addSite(R, out, p);
    };

    // Pass 1: Shuffle all 100 sectors and place a settlement or dungeon/ruin in
    // EVERY sector that has walkable land so every ~31x31 area has content.
    std::vector<int> order(GRID * GRID);
    for (int i = 0; i < GRID * GRID; ++i) order[i] = i;
    for (int i = GRID * GRID - 1; i > 0; --i) {
        int j = rng.range(i + 1);
        std::swap(order[i], order[j]);
    }
    for (int sid : order) {
        const auto& bucket = sectorIdx[sid];
        if (bucket.empty()) continue;
        bool wantTown = (placedSet <= placedDun);
        int tries = std::min(static_cast<int>(bucket.size()), 90);
        Candidate best{-9999, -9999, -1e9f};
        for (int t = 0; t < tries; ++t) {
            const Candidate& c = land[bucket[rng.range(static_cast<int>(bucket.size()))]];
            int d2 = minSiteDist2(c.x, c.y);
            if (d2 < 10 * 10) continue;
            float score = rng.f() * 2.5f + std::min(5.0f, std::sqrt(static_cast<float>(d2)) * 0.08f);
            if (wantTown) {
                if (nearWater(c.x, c.y, 3)) score += 1.8f;
                if (nearCrag(c.x, c.y, 2)) score -= 1.0f;
            } else {
                if (nearCrag(c.x, c.y, 2)) score += 2.2f;
                if (nearWater(c.x, c.y, 1)) score += 0.4f;
            }
            if (score > best.score) best = {c.x, c.y, score};
        }
        if (best.score > -1000.0f) emitSite(best.x, best.y, wantTown);
    }

    // Pass 2: Farthest-point fill up to rich target counts proportional to
    // landmass size so compact islands, mid-size landmasses, and full
    // continents are all densely populated with towns, caves, ruins, and towers.
    float landPct = static_cast<float>(land.size()) * 100.0f / static_cast<float>(N);
    int targetSet = std::max(3, static_cast<int>((10.0f + landPct * 0.72f + static_cast<float>(rng.range(7))) * scale));
    int targetDun = std::max(3, static_cast<int>((10.0f + landPct * 0.72f + static_cast<float>(rng.range(7))) * scale));
    int totalExtra = std::max(0, (targetSet - placedSet) + (targetDun - placedDun));
    for (int e = 0; e < totalExtra; ++e) {
        bool wantTown = (placedSet < targetSet) &&
                        (placedDun >= targetDun || (placedSet - targetSet) <= (placedDun - targetDun));
        int minSep = wantTown ? 9 : 8;
        Candidate best{-9999, -9999, -1e9f};
        for (int trial = 0; trial < 220; ++trial) {
            const Candidate& c = land[rng.range(static_cast<int>(land.size()))];
            int d2 = minSiteDist2(c.x, c.y);
            if (d2 < minSep * minSep) continue;
            // Farthest-point distance dominates so extra sites fill the widest open gaps!
            float score = std::sqrt(static_cast<float>(d2)) * 0.28f + rng.f() * 1.5f;
            if (wantTown && nearWater(c.x, c.y, 3)) score += 1.0f;
            if (!wantTown && nearCrag(c.x, c.y, 2)) score += 1.2f;
            if (score > best.score) best = {c.x, c.y, score};
        }
        if (best.score < -1000.0f) break;
        emitSite(best.x, best.y, wantTown);
    }
    (void)climate;
    (void)farFromSites;
}

void planStartSites(Region& R, std::uint32_t seed, Rng& rng,
                    const std::vector<std::uint8_t>& mainLand, std::vector<SitePlan>& out) {

    auto nearSea = [&](int x, int y, int r) {
        for (int dy = -r; dy <= r; ++dy)
            for (int dx = -r; dx <= r; ++dx) {
                int nx = x + dx, ny = y + dy;
                if (!inRegion(nx, ny)) continue;
                if (isWaterKind(static_cast<OwTileKind>(R.kind[ridx(nx, ny)]))) return true;
            }
        return false;
    };
    auto fits = [&](int x, int y, int spacing) {
        for (const SitePlan& p : out)
            if (std::max(std::abs(p.x - x), std::abs(p.y - y)) < spacing) return false;
        return true;
    };

    const int townX = 0, townY = 0;
    // The one fixed point in the world: the party's home gate. If a river or
    // lake wandered over it, make an island of dry ground and reconnect it.
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx) {
            int id = ridx(townX + dx, townY + dy);
            if (owIsWater(static_cast<OwTileKind>(R.kind[id]))) {
                R.kind[id] = static_cast<std::uint8_t>(OWT_GRASS);
                R.river[id] = 0;
            }
        }

    auto place = [&](OwSiteType type, const char* name, int minR, int maxR,
                     float a0, float a1, int spacing, bool wantCrag, bool wantSea,
                     int boxX0, int boxY0, int boxX1, int boxY1) -> bool {

        for (int strict = 0; strict < 3; ++strict) {
            for (int attempt = 0; attempt < 420; ++attempt) {
                float ang = rng.frange(a0, a1);
                float dist = rng.frange(static_cast<float>(minR), static_cast<float>(maxR));
                int x = static_cast<int>(std::round(std::cos(ang) * dist));
                int y = static_cast<int>(std::round(std::sin(ang) * dist));
                if (!inRegion(x, y) || !inRegion(x + 2, y + 2)) continue;
                if (x < boxX0 || x > boxX1 || y < boxY0 || y > boxY1) continue;
                if (!isLandKind(static_cast<OwTileKind>(R.kind[ridx(x, y)]))) continue;
                if (!mainLand[ridx(x, y)]) continue;   // a story site is on the mainland
                if (strict == 0 && wantCrag && !sitePredicateOk(R, x, y, type)) continue;
                if (strict <= 1 && wantSea && !nearSea(x, y, 6)) continue;
                if (!fits(x, y, spacing)) continue;
                SitePlan p;
                p.type = type;
                p.climate = OWC_TEMPERATE;
                p.x = x;
                p.y = y;
                p.seed = owHash2(x, y, seed ^ 0xE135u);
                p.story = true;
                p.fixedName = name;
                out.push_back(p);
                return true;
            }
        }
        // Absolute fallback: any dry tile in the allowed box.
        for (int r = 0; r <= 90; ++r) {
            for (int dy = -r; dy <= r; ++dy)
                for (int dx = -r; dx <= r; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
                    int x = townX + dx, y = townY + dy;
                    if (x < boxX0 || x > boxX1 || y < boxY0 || y > boxY1) continue;
                    if (!isLandKind(static_cast<OwTileKind>(R.kind[ridx(x, y)]))) continue;
                    if (!mainLand[ridx(x, y)]) continue;
                    if (!fits(x, y, spacing)) continue;
                    SitePlan p;
                    p.type = type;
                    p.climate = OWC_TEMPERATE;
                    p.x = x;
                    p.y = y;
                    p.seed = owHash2(x, y, seed ^ 0xE135u);
                    p.story = true;
                    p.fixedName = name;
                    out.push_back(p);
                    return true;
                }
        }
        return false;
    };

    // Elmswick: the royal castle-city origin anchor (the runtime starts here), on the vale floor.
    {
        SitePlan p;
        p.type = OWS_CITY;
        p.climate = OWC_TEMPERATE;
        p.x = townX;
        p.y = townY;
        p.seed = owHash2(townX, townY, seed ^ 0xE135u);
        p.story = true;
        p.fixedName = "Elmswick";
        out.push_back(p);
    }


    place(OWS_CASTLE, "Elm Works Garage", 26, 56, -2.55f, -0.60f, 10, true, false,
          -66, -66, 66, -16);
    place(OWS_TOWER, "Ridge Overlook", 16, 42, -2.60f, -1.20f, 9, false, false,
          -58, -50, -6, -6);

    // West and south-west: the Last Corner hairpin on open mountain ground.
    place(OWS_RUINS, "Last Corner", 14, 40, 1.90f, 3.60f, 9, false, false,
          -58, -24, -6, 44);

    // The tunnel in the home hills, a brisk ride from pit exit.
    place(OWS_CAVE, "Hollow Tunnel", 10, 26, -3.14f, 3.14f, 8, true, false,
          -40, -40, 40, 40);

    // Inner ring of hamlets and sister towns — always a settlement within ~1-2 screens.
    struct HamletPin { const char* name; OwSiteType kind; };
    static const HamletPin kHamlets[] = {
        {"Oakford",   OWS_HAMLET},
        {"Brinemere", OWS_TOWN},
        {"Millbrook", OWS_HAMLET},
        {"Briarwick", OWS_TOWN},
        {"Thornbury", OWS_HAMLET},
        {"Fenwick",   OWS_HAMLET},
        {"Aldervale", OWS_TOWN},
        {"Redbrook",  OWS_HAMLET},
    };
    float phase = rng.frange(0.0f, 6.2831853f);
    for (int i = 0; i < 8; ++i) {
        float a0 = phase + 6.2831853f * static_cast<float>(i) / 8.0f - 0.42f;
        float a1 = a0 + 0.84f;
        place(kHamlets[i].kind, kHamlets[i].name, 11, 44, a0, a1, 9, false, false,
              -86, -86, 86, 86);
    }

    // Outlying story errands & nearby adventure dungeons scattered around the vale.
    place(OWS_TEMPLE, "Shrine of the Vale", 18, 46, 0.55f, 2.45f, 9, false, false,
          -52, 0, 62, 66);
    place(OWS_CAVE, "Gull Rock Cave", 22, 54, 0.85f, 2.60f, 9, false, true,
          -48, 12, 68, 76);
    place(OWS_TOWER, "Eastwatch Spire", 24, 54, -0.85f, 0.55f, 9, false, false,
          14, -44, 74, 28);
    place(OWS_CAVE, "Mossgate Cave", 12, 34, -0.75f, 0.85f, 8, false, false,
          8, -36, 48, 36);
    place(OWS_RUINS, "Old Mill Ruins", 14, 38, 0.70f, 2.20f, 8, false, false,
          -44, 6, 44, 48);
    place(OWS_TEMPLE, "Amber Hollow", 15, 40, -2.40f, -0.90f, 8, false, false,
          -48, -48, 40, -6);

    // ---- Canon shores: Erathor west, Alderich east/south-east --------------
    // Hand-placed named places (SitePlan.fixedName). canon.cpp (canonPlaceForName)
    // titles their delves, prices their beds and shops, and aims the combined
    // commissions at them; the ledger overlay in canon.cpp remains the fallback
    // for procedural sites beyond this continent. Angles: 0=east, +pi/2=south,
    // pi=west, -pi/2=north. Distances stay inside the start continent's dressed
    // landmass; the retry wrapper rejects place()'s near-town fallback ring.
    auto canonPlace = [&](OwSiteType type, const char* name, int minR, int maxR,
                          float a0, float a1, int spacing, bool wantCrag, bool wantSea,
                          OwClimate climate) {
        for (int attempt = 0; attempt < 3; ++attempt) {
            if (!place(type, name, minR, maxR, a0, a1, spacing, wantCrag, wantSea,
                       -145, -145, 145, 145)) return;
            int idx = -1;
            for (int i = (int)out.size() - 1; i >= 0; --i)
                if (out[i].fixedName && std::string(out[i].fixedName) == name) { idx = i; break; }
            if (idx < 0) return;
            out[idx].climate = climate;
            const double dist = std::sqrt((double)out[idx].x * out[idx].x +
                                          (double)out[idx].y * out[idx].y);
            if (dist >= minR * 0.65 || attempt == 2) return;
            out.erase(out.begin() + idx); // fell back to the home ring: redraw the road
        }
    };
    // Erathor — the Lantern Road shore (west)
    canonPlace(OWS_CITY, "Aurenhold", 45, 75, -3.30f, -2.35f, 10, false, false, OWC_TEMPERATE);
    canonPlace(OWS_HARBOR, "Gullhaven", 50, 85, 2.10f, 3.10f, 10, false, true, OWC_TEMPERATE);
    canonPlace(OWS_TOWN, "Stonebridge", 38, 62, -2.65f, -1.80f, 9, true, false, OWC_TEMPERATE);
    canonPlace(OWS_CITY, "Emberwatch", 55, 85, 1.75f, 2.75f, 11, true, false, OWC_SNOW);
    canonPlace(OWS_TOWN, "Duskmere", 38, 62, 1.45f, 2.35f, 9, false, false, OWC_TEMPERATE);
    canonPlace(OWS_HAMLET, "Thornrest", 45, 72, 2.75f, 3.55f, 9, false, false, OWC_TEMPERATE);
    canonPlace(OWS_TOWN, "Highspire", 45, 72, -2.85f, -1.95f, 10, true, false, OWC_TEMPERATE);
    canonPlace(OWS_RUINS, "Dragonspire Barrow", 60, 95, -2.75f, -1.85f, 11, true, false, OWC_TEMPERATE);
    canonPlace(OWS_TEMPLE, "Sunken Temple of Vael", 45, 72, 1.60f, 2.45f, 10, false, true, OWC_TEMPERATE);
    canonPlace(OWS_CAVE, "The Emberdeep Mines", 65, 100, -2.35f, -1.35f, 11, true, false, OWC_SNOW);
    canonPlace(OWS_RUINS, "Ruins of Kharum", 48, 74, -2.80f, -1.90f, 10, true, false, OWC_TEMPERATE);
    canonPlace(OWS_TOWER, "The Hollow Tower", 45, 70, -2.65f, -1.75f, 10, false, false, OWC_TEMPERATE);
    canonPlace(OWS_RUINS, "Barrow of the Lantern Knights", 32, 55, -2.45f, -1.55f, 9, false, false, OWC_TEMPERATE);
    // Alderich — the Stillmoon shore (east / south-east)
    canonPlace(OWS_CITY, "Alderhelm", 42, 68, -0.60f, 0.25f, 10, false, false, OWC_TEMPERATE);
    canonPlace(OWS_HARBOR, "Stormhaven", 55, 88, 0.00f, 0.80f, 10, false, true, OWC_TEMPERATE);
    canonPlace(OWS_CITY, "Ironhold", 48, 78, 0.45f, 1.25f, 11, true, false, OWC_SNOW);
    canonPlace(OWS_TOWN, "Thornwatch", 40, 66, 0.10f, 0.90f, 9, false, false, OWC_TEMPERATE);
    canonPlace(OWS_TOWN, "Ravensbridge", 32, 56, 0.25f, 1.05f, 9, false, false, OWC_TEMPERATE);
    canonPlace(OWS_TOWN, "Silverford", 34, 58, 0.65f, 1.45f, 9, false, true, OWC_TEMPERATE);
    canonPlace(OWS_HARBOR, "Saltmere", 45, 72, 0.30f, 1.10f, 10, false, true, OWC_TEMPERATE);
    canonPlace(OWS_TOWN, "Highcrag", 48, 78, 0.60f, 1.30f, 10, true, false, OWC_SNOW);
    canonPlace(OWS_HAMLET, "Mirrormere", 36, 60, 0.70f, 1.40f, 9, false, false, OWC_TEMPERATE);
    canonPlace(OWS_HAMLET, "The Lamp Shore", 34, 56, 0.80f, 1.45f, 9, false, false, OWC_TEMPERATE);
    canonPlace(OWS_HAMLET, "Thornhollow", 36, 60, 0.40f, 1.20f, 9, false, false, OWC_TEMPERATE);
    canonPlace(OWS_HARBOR, "Hollow Quay", 55, 88, 0.20f, 1.00f, 10, false, true, OWC_TEMPERATE);
    canonPlace(OWS_HAMLET, "Barrowgate", 36, 62, 0.85f, 1.45f, 7, false, false, OWC_TEMPERATE);
    canonPlace(OWS_RUINS, "Eastern Ford", 55, 85, 0.30f, 1.10f, 10, false, false, OWC_TEMPERATE);
    canonPlace(OWS_RUINS, "Velmora, the Mournstone Vault", 42, 68, 0.75f, 1.40f, 8, true, false, OWC_TEMPERATE);
    canonPlace(OWS_CAVE, "The Embervein Deep Seal", 42, 68, 0.50f, 1.25f, 8, true, false, OWC_SNOW);
    canonPlace(OWS_RUINS, "The Sunken Bell Depths", 32, 52, 0.40f, 1.15f, 10, false, true, OWC_TEMPERATE);
    canonPlace(OWS_RUINS, "The Last Gate & Barrow Road", 38, 60, 1.00f, 1.50f, 6, false, false, OWC_TEMPERATE);
    canonPlace(OWS_TOWER, "Third Drawer Vault", 36, 60, -0.45f, 0.45f, 9, false, false, OWC_TEMPERATE);
}

// Tidewell islands: three small, deliberately placed isles in the southern sea,
// each with a camp and a landing beach. They are the reason to buy a boat.
void carveTideIslands(Region& R, std::uint32_t seed, Rng& rng, std::vector<SitePlan>& out) {
    static const char* kNames[3] = {"Tidewell Cay", "Lantern Shoal", "Saltspire Isle"};
    (void)rng;

    // How far every tile is from the nearest land, so "offshore" is measured
    // instead of hoping a random roll lands in blue. Land can run across cell
    // borders now, and the southern sea is not always where it used to be.
    std::vector<int> distToLand(N, 1 << 20);
    std::vector<int> queue;
    queue.reserve(N / 4);
    for (int i = 0; i < N; ++i)
        if (isLandKind(static_cast<OwTileKind>(R.kind[i]))) {
            distToLand[i] = 0;
            queue.push_back(i);
        }
    for (std::size_t head = 0; head < queue.size(); ++head) {
        int cur = queue[head];
        int cy = cur / REGION - HALF;
        int cx = cur % REGION - HALF;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                int nx = cx + dx, ny = cy + dy;
                if (!inRegion(nx, ny)) continue;
                int ni = ridx(nx, ny);
                if (distToLand[ni] > distToLand[cur] + 1) {
                    distToLand[ni] = distToLand[cur] + 1;
                    queue.push_back(ni);
                }
            }
    }


    std::vector<std::uint8_t> openSea(N, 0);
    {
        std::vector<int> sea;
        for (int i = 0; i < N; ++i) {
            int y = i / REGION - HALF;
            int x = i % REGION - HALF;
            bool edge = (x <= -HALF + 1 || x >= HALF - 2 || y <= -HALF + 1 || y >= HALF - 2);
            if (edge && !isLandKind(static_cast<OwTileKind>(R.kind[i]))) {
                openSea[i] = 1;
                sea.push_back(i);
            }
        }
        for (std::size_t head = 0; head < sea.size(); ++head) {
            int cur = sea[head];
            int cy = cur / REGION - HALF;
            int cx = cur % REGION - HALF;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    int nx = cx + dx, ny = cy + dy;
                    if (!inRegion(nx, ny)) continue;
                    int ni = ridx(nx, ny);
                    if (openSea[ni]) continue;
                    if (isLandKind(static_cast<OwTileKind>(R.kind[ni]))) continue;
                    openSea[ni] = 1;
                    sea.push_back(ni);
                }
        }
    }

    auto stampOrganicTideIsle = [&](int cx, int cy, float clearRad) {
        std::uint32_t ih = owHash2(cx, cy, seed ^ 0x71DEu);
        int cr = static_cast<int>(std::ceil(clearRad + 2.0f));
        for (int dy = -cr; dy <= cr; ++dy)
            for (int dx = -cr; dx <= cr; ++dx) {
                int x = cx + dx, y = cy + dy;
                if (!inRegion(x, y)) continue;
                float d = std::sqrt(static_cast<float>(dx * dx + dy * dy));
                float j = (fbm((x + 11.0f) * 0.24f, (y - 7.0f) * 0.24f, seed ^ 0x5EA1u, 2) - 0.5f) * 2.4f;
                if (d > clearRad + j) continue;
                int id = ridx(x, y);
                if (isLandKind(static_cast<OwTileKind>(R.kind[id])))
                    R.kind[id] = static_cast<std::uint8_t>((d > clearRad + j - 1.2f) ? OWT_SEA : OWT_DEEP_SEA);
                R.river[id] = 0;
            }
        float rad = 2.9f + static_cast<float>(ih % 5u) * 0.20f;
        float ang = static_cast<float>((ih >> 8) & 255u) * (6.2831853f / 256.0f);
        float ca = std::cos(ang), sa = std::sin(ang);
        for (int dy = -5; dy <= 5; ++dy)
            for (int dx = -5; dx <= 5; ++dx) {
                int x = cx + dx, y = cy + dy;
                if (!inRegion(x, y)) continue;
                float rx = dx * ca + dy * sa;
                float ry = (dy * ca - dx * sa) * 1.18f;
                float d = std::sqrt(rx * rx + ry * ry);
                float j = (owHashF(x, y, seed ^ 0x71DEu) - 0.5f) * 0.75f;
                if (d <= rad + j)
                    R.kind[ridx(x, y)] = static_cast<std::uint8_t>(OWT_SAND);
                else if (d <= rad + 1.15f + j)
                    R.kind[ridx(x, y)] = static_cast<std::uint8_t>(OWT_SEA);
            }
        R.kind[ridx(cx, cy)] = static_cast<std::uint8_t>(OWT_SAND);
    };

    int made = 0;

    for (int need : {15, 12, 9, 7, 5}) {

        struct Spot { int x, y; };

        static const int kBuckets = 97;
        std::vector<std::vector<Spot>> south(kBuckets), north(kBuckets);
        for (int y = -HALF + 6; y < HALF - 6; ++y)
            for (int x = -HALF + 6; x < HALF - 6; ++x) {
                if (!inRegion(x, y)) continue;
                if (distToLand[ridx(x, y)] < need) continue;
                if (!openSea[ridx(x, y)]) continue;
                std::uint32_t h = owHash2(x, y, seed ^ 0x71DEu);
                (y >= 60 ? south : north)[h % kBuckets].push_back({x, y});
            }
        std::vector<Spot> order;
        for (int pass = 0; pass < 2; ++pass) {
            std::vector<std::vector<Spot>>& src = pass == 0 ? south : north;
            for (int b = 0; b < kBuckets; ++b)
                for (const Spot& sp : src[b]) order.push_back(sp);
        }

        const int gap = need >= 12 ? 34 : (need >= 9 ? 26 : (need >= 7 ? 20 : 14));
        for (const Spot& sp : order) {
            if (made >= 3) break;
            bool tooNear = false;
            for (const SitePlan& p : out)
                if (p.island && std::max(std::abs(p.x - sp.x), std::abs(p.y - sp.y)) < gap) {
                    tooNear = true;
                    break;
                }
            if (tooNear) continue;

            stampOrganicTideIsle(sp.x, sp.y, 7.6f);
            SitePlan p;
            p.type = OWS_CAMP;
            p.climate = OWC_TEMPERATE;
            p.x = sp.x;
            p.y = sp.y;
            p.seed = owHash2(sp.x, sp.y, seed ^ 0x71DEu);
            p.island = true;
            p.islandIdx = made;
            p.fixedName = kNames[made];
            out.push_back(p);
            ++made;
        }
        if (made >= 3) break;
    }


    for (int idx = made; idx < 3; ++idx) {
        int best = -1, bestD = -1;
        int bestX = 0, bestY = 0;
        for (int y = -HALF + 16; y < HALF - 16; ++y)
            for (int x = -HALF + 16; x < HALF - 16; ++x) {
                int id = ridx(x, y);
                if (!openSea[id]) continue;
                if (distToLand[id] <= bestD) continue;
                bool tooNear = false;
                for (const SitePlan& p : out)
                    if (p.island && std::max(std::abs(p.x - x), std::abs(p.y - y)) < 34) {
                        tooNear = true;
                        break;
                    }
                if (tooNear) continue;
                bestD = distToLand[id];
                best = id;
                bestX = x;
                bestY = y;
            }
        if (best < 0) break;
        stampOrganicTideIsle(bestX, bestY, 8.2f);
        SitePlan p;
        p.type = OWS_CAMP;
        p.climate = OWC_TEMPERATE;
        p.x = bestX;
        p.y = bestY;
        p.seed = owHash2(bestX, bestY, seed ^ 0x71DEu);
        p.island = true;
        p.islandIdx = idx;
        p.fixedName = kNames[idx];
        out.push_back(p);
    }

    // Rare fallback only if a homeland cell still lacks open sea.
    int islandCount = 0;
    for (const SitePlan& p : out) if (p.island) ++islandCount;
    if (islandCount < 3) {
        static const int kBaseX[3] = {-58, 6, 66};
        static const int kBaseY[3] = {96, 108, 88};
        for (int idx = islandCount; idx < 3; ++idx) {
            int spotX = kBaseX[idx], spotY = kBaseY[idx];
            for (int cand = 0; cand < 3; ++cand) {
                bool tooNear = false;
                for (const SitePlan& p : out)
                    if (p.island && std::max(std::abs(p.x - kBaseX[cand]),
                                             std::abs(p.y - kBaseY[cand])) < 20) {
                        tooNear = true;
                        break;
                    }
                if (!tooNear) { spotX = kBaseX[cand]; spotY = kBaseY[cand]; break; }
            }
            stampOrganicTideIsle(spotX, spotY, 9.5f);
            SitePlan p;
            p.type = OWS_CAMP;
            p.climate = OWC_TEMPERATE;
            p.x = spotX;
            p.y = spotY;
            p.seed = owHash2(spotX, spotY, seed ^ 0x71DEu);
            p.island = true;
            p.islandIdx = idx;
            p.fixedName = kNames[idx];
            out.push_back(p);
        }
    }
}

// ---------------------------------------------------------------- pads
void clearSitePad(Region& R, const OwSiteInfo& s) {
    const bool settlement = owIsSettlement(s.type);
    const int radius = settlement ? 2 : 1;
    for (int dy = -radius; dy <= radius; ++dy)
        for (int dx = -radius; dx <= radius; ++dx) {
            // Round the clearing: a square of mown grass in the middle of a
            // forest is the tell of a generator, not a place.
            if (std::abs(dx) == radius && std::abs(dy) == radius) continue;
            int x = s.tx + dx, y = s.ty + dy;
            if (!inRegion(x, y)) continue;
            int id = ridx(x, y);
            OwTileKind k = static_cast<OwTileKind>(R.kind[id]);
            if (!isLandKind(k)) {
                // A town may stand on its own harbour headland; a cave does not
                // get to fill the sea.
                if (!settlement) continue;
            }
            R.kind[id] = static_cast<std::uint8_t>(plainForClimate(
                climateAtWorld(R.seed, static_cast<float>(x + R.rx * REGION),
                               static_cast<float>(y + R.ry * REGION))));
            // Keep the road: a country road should run into a town gate, not
            // stop in the grass two tiles short of it. Rivers still yield.
            R.river[id] = 0;
        }
}

void ensurePadIsland(Region& R, int cx, int cy) {
    // Every site must be standable, including caves on a crag's shoulder.
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx) {
            int x = cx + dx, y = cy + dy;
            if (!inRegion(x, y)) continue;
            OwTileKind k = static_cast<OwTileKind>(R.kind[ridx(x, y)]);
            if (isMountainKind(k) || isWaterKind(k))
                R.kind[ridx(x, y)] = static_cast<std::uint8_t>(plainForClimate(
                    climateAtWorld(R.seed, static_cast<float>(x + R.rx * REGION),
                                   static_cast<float>(y + R.ry * REGION))));
        }
}

// ---------------------------------------------------------------- roads
struct RoadPath {
    std::vector<std::pair<int, int>> pts;
    bool ok = false;
};

int roadCost(const Region& R, int lx, int ly, bool allowSea) {
    int id = ridx(lx, ly);
    OwTileKind k = static_cast<OwTileKind>(R.kind[id]);
    if (R.road[id]) return 1;
    if (R.river[id]) return allowSea ? 40 : 55;
    switch (k) {
        case OWT_DEEP_SEA: return allowSea ? 400 : 1200;
        case OWT_SEA:      return allowSea ? 120 : 1200;
        case OWT_BRIDGE_H:
        case OWT_BRIDGE_V: return 1;
        case OWT_PASS_H:
        case OWT_PASS_V:   return 1;
        case OWT_MOUNTAIN:
        case OWT_MOUNTAIN_SNOW: return 150;
        case OWT_SWAMP:    return 14;
        case OWT_FOREST_LEAF:
        case OWT_FOREST_PINE:
        case OWT_FOREST_SNOW: return 6;
        case OWT_SAND:
        case OWT_SNOW:     return 3;
        default:
            // A little per-tile friction makes A* draw a winding country road
            // instead of a ruler line between towns.
            return 2 + static_cast<int>(owHash2(lx, ly, 0x5A17u) & 3u);
    }
}


struct RouteScratch {
    std::vector<int> dist;
    std::vector<int> prev;
    std::vector<std::uint32_t> stamp;
    std::uint32_t gen = 0;
    std::vector<std::pair<int, int>> heap;

    void reset(std::size_t states) {
        if (dist.size() != states) {
            dist.assign(states, INT_MAX);
            prev.assign(states, -1);
            stamp.assign(states, 0);
            gen = 1;
        } else {
            ++gen;
            if (gen == 0) {
                std::fill(stamp.begin(), stamp.end(), 0);
                gen = 1;
            }
        }
        heap.clear();
    }
};

RoadPath routeRoad(const Region& R, int ax, int ay, int bx, int by, bool allowSea,
                   int maxExpanded = 300000) {
    RoadPath path;
    if (!inRegion(ax, ay) || !inRegion(bx, by)) return path;
    if (ax == bx && ay == by) {
        path.ok = true;
        path.pts.push_back({ax, ay});
        return path;
    }
    if (roadCost(R, bx, by, allowSea) >= 1200) return path;

    static const int TURN_PENALTY = 2;
    static thread_local RouteScratch scratch;
    const std::size_t states = static_cast<std::size_t>(N) * 5;
    scratch.reset(states);
    const std::uint32_t gen = scratch.gen;
    auto& dist = scratch.dist;
    auto& prev = scratch.prev;
    auto& stamp = scratch.stamp;
    auto& heap = scratch.heap;
    using Item = std::pair<int, int>;
    auto cmp = std::greater<Item>{};
    auto heuristic = [&](int x, int y) { return (std::abs(x - bx) + std::abs(y - by)) * 2; };

    int startId = ridx(ax, ay);
    int goalId = ridx(bx, by);
    int startState = startId * 5 + 4;
    stamp[startState] = gen;
    dist[startState] = 0;
    prev[startState] = -1;
    heap.push_back({heuristic(ax, ay), startState});

    static const int dx4[4] = {1, -1, 0, 0};
    static const int dy4[4] = {0, 0, 1, -1};
    int expanded = 0;
    while (!heap.empty() && expanded < maxExpanded) {
        std::pop_heap(heap.begin(), heap.end(), cmp);
        auto [f, sid] = heap.back();
        heap.pop_back();
        int id = sid / 5;
        int dir0 = sid % 5;
        int d0 = (stamp[sid] == gen) ? dist[sid] : INT_MAX;
        if (d0 == INT_MAX) continue;
        int y = id / REGION - HALF;
        int x = id % REGION - HALF;
        if (f > d0 + heuristic(x, y)) continue;
        if (id == goalId) break;
        ++expanded;
        for (int dir = 0; dir < 4; ++dir) {
            int nx = x + dx4[dir], ny = y + dy4[dir];
            if (!inRegion(nx, ny)) continue;
            int ni = ridx(nx, ny);
            int step = roadCost(R, nx, ny, allowSea);
            if (step >= 1200) continue;
            int nd = d0 + step;
            if (dir0 != 4 && dir0 != dir) nd += TURN_PENALTY;
            int nsi = ni * 5 + dir;
            int cur = (stamp[nsi] == gen) ? dist[nsi] : INT_MAX;
            if (nd >= cur) continue;
            stamp[nsi] = gen;
            dist[nsi] = nd;
            prev[nsi] = sid;
            heap.push_back({nd + heuristic(nx, ny), nsi});
            std::push_heap(heap.begin(), heap.end(), cmp);
        }
    }

    int goalState = -1, best = INT_MAX;
    for (int dir = 0; dir < 5; ++dir) {
        int gid = goalId * 5 + dir;
        if (stamp[gid] == gen && dist[gid] < best) { best = dist[gid]; goalState = gid; }
    }
    if (goalState < 0) return path;

    for (int sid = goalState; sid != -1; sid = prev[sid]) {
        int id = sid / 5;
        int y = id / REGION - HALF;
        int x = id % REGION - HALF;
        path.pts.push_back({x, y});
        if (sid == startState) break;
    }
    std::reverse(path.pts.begin(), path.pts.end());
    path.ok = true;
    return path;
}


RoadPath routeMeander(const Region& R, int ax, int ay, int bx, int by, std::uint32_t salt,
                      const std::vector<std::uint8_t>* compMask = nullptr) {
    RoadPath direct = routeRoad(R, ax, ay, bx, by, false);
    if (!direct.ok) return direct;

    float dx = static_cast<float>(bx - ax), dy = static_cast<float>(by - ay);
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 22.0f) return direct;

    std::uint32_t h = owHash2(ax * 7 + bx, ay * 11 + by, salt ^ 0x51DEu);
    float spread = std::min(15.0f, len * 0.22f);
    float o1 = (static_cast<float>((h & 31u)) / 31.0f * 2.0f - 1.0f) * spread;
    float o2 = (static_cast<float>(((h >> 8) & 31u)) / 31.0f * 2.0f - 1.0f) * spread;
    float px = -dy / len, py = dx / len;

    int w1x = static_cast<int>(std::round(ax + dx * 0.34f + px * o1));
    int w1y = static_cast<int>(std::round(ay + dy * 0.34f + py * o1));
    int w2x = static_cast<int>(std::round(ax + dx * 0.68f + px * o2));
    int w2y = static_cast<int>(std::round(ay + dy * 0.68f + py * o2));
    if (!inRegion(w1x, w1y) || !inRegion(w2x, w2y) ||
        roadCost(R, w1x, w1y, false) >= 1200 || roadCost(R, w2x, w2y, false) >= 1200)
        return direct;
    if (compMask && (!(*compMask)[ridx(w1x, w1y)] || !(*compMask)[ridx(w2x, w2y)]))
        return direct;

    int xs[4] = {ax, w1x, w2x, bx};
    int ys[4] = {ay, w1y, w2y, by};
    RoadPath out;
    for (int leg = 0; leg < 3; ++leg) {
        RoadPath part = routeRoad(R, xs[leg], ys[leg], xs[leg + 1], ys[leg + 1], false, 35000);
        if (!part.ok) return direct;
        std::size_t first = out.pts.empty() ? 0 : 1;
        out.pts.insert(out.pts.end(), part.pts.begin() + static_cast<long>(first), part.pts.end());
    }
    out.ok = true;
    return out;
}

void stampRoad(Region& R, const RoadPath& path, OwClimate climate) {
    if (!path.ok) return;
    for (std::size_t i = 0; i < path.pts.size(); ++i) {
        int x = path.pts[i].first, y = path.pts[i].second;
        if (!inRegion(x, y)) continue;
        int id = ridx(x, y);
        OwTileKind k = static_cast<OwTileKind>(R.kind[id]);

        bool horizontal = true;
        if (i + 1 < path.pts.size()) horizontal = (path.pts[i + 1].second == y);
        else if (i > 0) horizontal = (path.pts[i - 1].second == y);

        if (isWaterKind(k)) {
            R.kind[id] = static_cast<std::uint8_t>(horizontal ? OWT_BRIDGE_H : OWT_BRIDGE_V);
            R.river[id] = 0;
        } else if (isMountainKind(k)) {
            R.kind[id] = static_cast<std::uint8_t>(horizontal ? OWT_PASS_H : OWT_PASS_V);
        } else {
            if (k == OWT_FOREST_SNOW) {
                R.kind[id] = static_cast<std::uint8_t>(OWT_SNOW);
            } else if (k == OWT_FOREST_LEAF || k == OWT_FOREST_PINE) {
                R.kind[id] = static_cast<std::uint8_t>(OWT_GRASS);
            } else if (k == OWT_SWAMP) {
                OwClimate tc = climateAtWorld(R.seed,
                                              static_cast<float>(x + R.rx * REGION),
                                              static_cast<float>(y + R.ry * REGION));
                R.kind[id] = static_cast<std::uint8_t>(plainForClimate(tc));
            }
        }
        (void)climate;
        R.road[id] = 1;
    }
}

// Walkability for the post-road reachability audit: water and bare mountains
// and bridges count as walkable (a bridge is a road; a pass is a road).
bool footPassable(const Region& R, int lx, int ly) {
    if (!inRegion(lx, ly)) return false;
    int id = ridx(lx, ly);
    if (R.road[id]) return true;
    OwTileKind k = static_cast<OwTileKind>(R.kind[id]);
    return isLandKind(k) && !isMountainKind(k);
}

bool regionBfsReachable(const Region& R, int sx, int sy, int gx, int gy,
                        std::vector<std::uint8_t>* outVisited = nullptr) {
    if (!inRegion(sx, sy) || !inRegion(gx, gy)) return false;
    std::vector<std::uint8_t> vis(N, 0);
    std::queue<int> q;
    int s = ridx(sx, sy);
    vis[s] = 1;
    q.push(s);
    static const int dx4[4] = {1, -1, 0, 0};
    static const int dy4[4] = {0, 0, 1, -1};
    while (!q.empty()) {
        int id = q.front();
        q.pop();
        int y = id / REGION - HALF;
        int x = id % REGION - HALF;
        if (x == gx && y == gy) {
            if (outVisited) *outVisited = std::move(vis);
            return true;
        }
        for (int d = 0; d < 4; ++d) {
            int nx = x + dx4[d], ny = y + dy4[d];
            if (!footPassable(R, nx, ny)) continue;
            int ni = ridx(nx, ny);
            if (vis[ni]) continue;
            vis[ni] = 1;
            q.push(ni);
        }
    }
    if (outVisited) *outVisited = std::move(vis);
    return false;
}

// Minimum spanning tree over settlements (Prim, Manhattan metric), plus a spur
// from every dungeon to its nearest settlement and a spine from Elmswick to the
// story sites. Far nicer than the old every-cell-to-its-neighbour lattice.
struct Link {
    int a, b;
};

std::vector<Link> planLinks(const std::vector<OwSiteInfo>& sites, bool start) {
    std::vector<int> settlements;
    std::vector<int> dungeons;
    for (int i = 0; i < static_cast<int>(sites.size()); ++i) {
        if (owIsSettlement(sites[i].type)) settlements.push_back(i);
        else dungeons.push_back(i);
    }
    std::vector<Link> links;
    if (settlements.empty()) return links;

    auto dist2 = [&](int i, int j) {
        int dx = sites[i].tx - sites[j].tx;
        int dy = sites[i].ty - sites[j].ty;
        return dx * dx + dy * dy;
    };

    // Prim over the settlements.
    std::vector<std::uint8_t> inTree(sites.size(), 0);
    inTree[settlements[0]] = 1;
    int remaining = static_cast<int>(settlements.size()) - 1;
    while (remaining > 0) {
        int bestA = -1, bestB = -1;
        int bestD = INT_MAX;
        for (int a : settlements) {
            if (!inTree[a]) continue;
            for (int b : settlements) {
                if (inTree[b]) continue;
                int d = dist2(a, b);
                if (d < bestD) {
                    bestD = d;
                    bestA = a;
                    bestB = b;
                }
            }
        }
        if (bestA < 0) break;
        inTree[bestB] = 1;
        links.push_back({bestA, bestB});
        --remaining;
    }

    // Dungeons hang off the nearest settlement (or, for a lonely story site,
    // off the nearest other site).
    for (int d : dungeons) {
        int best = -1, bestD = INT_MAX;
        for (int s : settlements) {
            int dd = dist2(s, d);
            if (dd < bestD) {
                bestD = dd;
                best = s;
            }
        }
        if (best >= 0) links.push_back({best, d});
    }

    (void)start;
    return links;
}

// ---------------------------------------------------------------- naming
std::string continentNameFor(std::uint32_t seed, int rx, int ry) {
    static const char* kNames[] = {
        "The Elmlands", "Alderreach", "The Crownlands", "Silvervale",
        "Briarwold", "Ashfen", "Highmeadow", "The Amber Waste",
        "Frostmarch", "The Golden Flats", "Westweald", "The Sunken Coast",
        "Copper Reach", "The White Barrens", "Mossgate", "Dunmoor",
    };
    if (rx == 0 && ry == 0) return kNames[0];
    std::uint32_t h = owHash2(rx, ry, seed ^ 0x2E610Bu);
    return kNames[h % (sizeof(kNames) / sizeof(kNames[0]))];
}

std::string provinceNameFor(std::uint32_t seed, int rx, int ry, int index, OwClimate climate) {
    static const char* kTemp[] = {
        "Millbrook Vale", "Greenmarch", "Alderwood", "Highmeadow",
        "Silvervale", "Westweald", "The Briars", "Fernhollow",
    };
    static const char* kSand[] = {
        "Sunscorch Flats", "Amber Wastes", "Dune Reach", "The Golden Flats",
        "Cactus Hollow", "Mirage Basin",
    };
    static const char* kSnow[] = {
        "Frostmarch", "Whitepeak", "Rimehold", "The Northern Tundra",
        "Glacier Vale", "Coldwater",
    };
    std::uint32_t h = owHash2(rx * 13 + index, ry * 7 - index, seed ^ 0x9117u);
    if (climate == OWC_SAND) return kSand[h % 6u];
    if (climate == OWC_SNOW) return kSnow[h % 6u];
    return kTemp[h % 8u];
}

} // namespace

// ================================================================ region cache
namespace {

struct RegionCache {
    std::uint32_t seed = 0xFFFFFFFFu;
    std::unordered_map<std::uint64_t, std::shared_ptr<Region>> regions;
    std::vector<std::uint64_t> order;      // LRU, oldest first
    std::mutex mutex;
};

std::uint64_t packRegion(int rx, int ry) {
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(rx)) << 32) |
           static_cast<std::uint32_t>(ry);
}

// Namespace-scope (not function-local) so destruction order is declaration
// order: gPrefetchShutdown (declared after the worker machinery below)
// joins the worker before this cache is destroyed.
RegionCache gRegionCache;
// Defined next to PrefetchQueue below; a new seed must empty the queue too.
static void resetPrefetchForSeed(std::uint32_t seed);
RegionCache& cacheFor(std::uint32_t seed) {
    RegionCache& cache = gRegionCache;
    std::lock_guard<std::mutex> lock(cache.mutex);
    if (cache.seed != seed) {
        cache.seed = seed;
        cache.regions.clear();
        cache.order.clear();
        resetPrefetchForSeed(seed);
    }
    return cache;
}

void buildRegion(Region& R, std::uint32_t seed, int rx, int ry);

// Insert a freshly built continent. Returns the resident copy: if another
// thread (or a synchronous fallback) already inserted the same key, that
// copy wins and the duplicate is discarded. Building is deterministic, so
// either copy describes the same world. Caller must not hold cache.mutex.
std::shared_ptr<const Region> insertRegion(std::uint32_t seed,
                                           std::shared_ptr<Region> region) {
    RegionCache& c = cacheFor(seed);
    const std::uint64_t key = packRegion(region->rx, region->ry);
    std::lock_guard<std::mutex> lock(c.mutex);
    if (c.seed != seed) return region;  // seed moved on; do not pollute the new cache
    auto it = c.regions.find(key);
    if (it != c.regions.end()) return it->second;
    // Keep the 16 most recently used continents (enough for a full 3x3
    // neighborhood plus headroom without thrashing). Rebuilding is
    // deterministic, so eviction never changes the world.
    if (c.order.size() >= 16) {
        std::uint64_t old = c.order.front();
        c.order.erase(c.order.begin());
        c.regions.erase(old);
    }
    c.regions[key] = region;
    c.order.push_back(key);
    return region;
}

// Resident copy without generating, or nullptr. Marks the key most-recently
// used. The shared_ptr keeps the continent alive even if a later insert
// evicts it, so callers can hold the result across further cache traffic.
std::shared_ptr<const Region> findRegion(std::uint32_t seed, int rx, int ry) {
    RegionCache& c = cacheFor(seed);
    const std::uint64_t key = packRegion(rx, ry);
    std::lock_guard<std::mutex> lock(c.mutex);
    if (c.seed != seed) return nullptr;
    auto it = c.regions.find(key);
    if (it == c.regions.end()) return nullptr;
    if (!c.order.empty() && c.order.back() != key) {
        auto oit = std::find(c.order.begin(), c.order.end(), key);
        if (oit != c.order.end()) {
            c.order.erase(oit);
            c.order.push_back(key);
        }
    }
    return it->second;
}

std::shared_ptr<const Region> getRegion(std::uint32_t seed, int rx, int ry) {
    if (auto hit = findRegion(seed, rx, ry)) return hit;
    // Cold miss: build outside the lock (a continent costs 100+ ms; holding
    // the mutex across it would stall every other query and the worker).
    auto region = std::make_shared<Region>();
    buildRegion(*region, seed, rx, ry);
    return insertRegion(seed, std::move(region));
}

// ------------------------------------------------------------ prefetch worker
// Continents are built on a worker thread while the player walks, so the
// frame that first needs a continent finds it resident. The worker only
// ever inserts through insertRegion; synchronous queries remain the
// correctness fallback for teleports and loads.
struct PrefetchQueue {
    std::mutex mutex;
#if !defined(PLATFORM_WEB)
    std::condition_variable wake;
    std::thread worker;
#endif
    std::deque<std::uint64_t> keys;          // packRegion(rx, ry)
    std::unordered_set<std::uint64_t> queued;
    std::uint32_t seed = 0xFFFFFFFFu;
    // Seed the live keys were queued for. Distinct from `seed`, which the
    // worker and the web pump treat as "the world being asked about" so a
    // stale key is never built by a pump that outlived a seed change.
    std::uint32_t queuedSeed = 0xFFFFFFFFu;
    bool stop = false;
};

// Namespace-scope (not function-local) so destruction order is declaration
// order: gPrefetchShutdown below joins the worker before this is destroyed.
PrefetchQueue gPrefetchQueue;
PrefetchQueue& prefetchQueue() { return gPrefetchQueue; }

static void resetPrefetchForSeed(std::uint32_t seed) {
    PrefetchQueue& q = prefetchQueue();
    std::lock_guard<std::mutex> lock(q.mutex);
    q.seed = seed;
    q.queuedSeed = seed;
    q.keys.clear();
    q.queued.clear();
}

#if defined(PLATFORM_WEB)
// WebAssembly runs without threads here (no SharedArrayBuffer on a static
// host), so the queue is drained on the main thread instead. Owning the
// browser's whole heap makes this safe without a lock.
void pumpPrefetchQueue(int budgetMs) {
    PrefetchQueue& q = prefetchQueue();
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(budgetMs);
    for (;;) {
        // Stop starting new continents once the frame's share is gone. A
        // continent costs 100+ ms, so the budget is checked between builds.
        if (std::chrono::steady_clock::now() >= deadline) return;
        std::uint64_t key = 0;
        std::uint32_t seed = 0;
        {
            std::lock_guard<std::mutex> lock(q.mutex);
            if (q.keys.empty()) return;
            key = q.keys.front();
            q.keys.pop_front();
            q.queued.erase(key);
            seed = q.queuedSeed;
        }
        const int rx = static_cast<int>(static_cast<std::uint32_t>(key >> 32));
        const int ry = static_cast<int>(static_cast<std::uint32_t>(key & 0xFFFFFFFFu));
        if (findRegion(seed, rx, ry)) continue;
        auto region = std::make_shared<Region>();
        buildRegion(*region, seed, rx, ry);
        insertRegion(seed, std::move(region));
    }
}
#else
void prefetchWorkerMain() {
    for (;;) {
        std::uint64_t key = 0;
        std::uint32_t seed = 0;
        {
            PrefetchQueue& q = prefetchQueue();
            std::unique_lock<std::mutex> lock(q.mutex);
            q.wake.wait(lock, [&] { return q.stop || !q.keys.empty(); });
            if (q.stop && q.keys.empty()) return;
            key = q.keys.front();
            q.keys.pop_front();
            q.queued.erase(key);
            seed = q.queuedSeed;
        }
        const int rx = static_cast<int>(static_cast<std::uint32_t>(key >> 32));
        const int ry = static_cast<int>(static_cast<std::uint32_t>(key & 0xFFFFFFFFu));
        if (findRegion(seed, rx, ry)) continue;
        auto region = std::make_shared<Region>();
        buildRegion(*region, seed, rx, ry);
        insertRegion(seed, std::move(region));
    }
}
#endif

void ensurePrefetchWorker() {
#if defined(PLATFORM_WEB)
    return;  // nothing to start: pumpPrefetchQueue() runs from the game loop
#else
    PrefetchQueue& q = prefetchQueue();
    std::lock_guard<std::mutex> lock(q.mutex);
    if (!q.worker.joinable()) {
        q.stop = false;
        q.worker = std::thread(prefetchWorkerMain);
    }
#endif
}

struct PrefetchShutdown {
    ~PrefetchShutdown() {
#if !defined(PLATFORM_WEB)
        PrefetchQueue& q = prefetchQueue();
        {
            std::lock_guard<std::mutex> lock(q.mutex);
            q.stop = true;
        }
        q.wake.notify_all();
        if (q.worker.joinable()) q.worker.join();
#endif
    }
};
PrefetchShutdown gPrefetchShutdown;

} // namespace

bool owRegionCached(std::uint32_t seed, int rx, int ry) {
    return findRegion(seed, rx, ry) != nullptr;
}

void owPrefetchAround(std::uint32_t seed, int tx, int ty, int radiusTiles) {
    const int rx = floorDiv(tx + HALF, REGION);
    const int ry = floorDiv(ty + HALF, REGION);
    const int ring = std::max(0, radiusTiles / REGION);
    PrefetchQueue& q = prefetchQueue();
    {
        std::lock_guard<std::mutex> lock(q.mutex);
        if (q.seed != seed) {
            q.seed = seed;
            q.queuedSeed = seed;
            q.keys.clear();
            q.queued.clear();
        }
    }
    ensurePrefetchWorker();
    for (int dy = -ring; dy <= ring; ++dy) {
        for (int dx = -ring; dx <= ring; ++dx) {
            const int nrx = rx + dx, nry = ry + dy;
            if (findRegion(seed, nrx, nry)) continue;
            const std::uint64_t key = packRegion(nrx, nry);
            {
                std::lock_guard<std::mutex> lock(q.mutex);
                if (q.seed != seed) return;  // seed changed mid-scan; next frame re-queues
                if (q.queued.insert(key).second) q.keys.push_back(key);
            }
        }
    }
#if !defined(PLATFORM_WEB)
    q.wake.notify_all();
#endif
}

void owPumpPrefetch(int budgetMs) {
#if defined(PLATFORM_WEB)
    pumpPrefetchQueue(budgetMs);
#else
    (void)budgetMs;
#endif
}

namespace {

void buildRegion(Region& R, std::uint32_t seed, int rx, int ry) {
    R.rx = rx;
    R.ry = ry;
    R.seed = seed;
    R.name = continentNameFor(seed, rx, ry);
    R.road.assign(N, 0);
    R.river.assign(N, 0);
    R.lake.assign(N, 0);
    R.sites.clear();
    R.provinces.clear();

    const bool start = (rx == 0 && ry == 0);
    const OwClimate climate = continentClimate(seed, rx, ry);

    // Full 64-bit region key mix (previously cast to uint32_t, dropping rx so
    // east/west continents shared identical RNG streams!).
    const std::uint64_t rkey = packRegion(rx, ry);
    Rng rng(static_cast<std::uint64_t>(seed) * 0x9E3779B97F4A7C15ull ^
            (rkey * 0xBF58476D1CE4E5B9ull) ^
            ((rkey >> 27) * 0x94D049BB133111EBull) ^ 0xD15EA5EDull);

    auto t0 = std::chrono::steady_clock::now();
    buildLand(R, seed);
    auto t1 = std::chrono::steady_clock::now();
    // The land as the continents were built, before rivers are carved through
    // it: a river is a feature of the land, not a border between two islands.
    std::vector<std::uint8_t> landMask(N, 0);
    for (int i = 0; i < N; ++i)
        landMask[i] = isLandKind(static_cast<OwTileKind>(R.kind[i])) ? 1 : 0;


    auto mainLandMask = [&]() {
        if (start) {
            std::vector<std::uint8_t> m = landComponentAt(landMask, 0, 0);
            int n = 0;
            for (std::uint8_t v : m) n += v;
            if (n > 2000) return m;
        }
        return largestLandComponent(landMask);
    };
    std::vector<std::uint8_t> mainLand = mainLandMask();
    auto t2 = std::chrono::steady_clock::now();
    buildMountains(R, rng, start, climate == OWC_SNOW);
    buildRivers(R, rng, start, climate);
    auto t3 = std::chrono::steady_clock::now();
    paintBiomes(R);
    if (start) {
        // Keep a walkable meadow around the starting settlement while retaining
        // the lake and the woods beyond its irregular boundary.
        for (int y = -9; y <= 9; ++y) {
            for (int x = -13; x <= 13; ++x) {
                float edge = (x * x) / 144.0f + (y * y) / 49.0f;
                edge += (owHashF(x, y, seed ^ 0x4D454144u) - 0.5f) * 0.18f;
                if (edge > 1.0f || !inRegion(x, y)) continue;
                int id = ridx(x, y);
                OwTileKind k = static_cast<OwTileKind>(R.kind[id]);
                if (k == OWT_FOREST_LEAF || k == OWT_FOREST_PINE || k == OWT_SWAMP)
                    R.kind[id] = static_cast<std::uint8_t>(OWT_GRASS);
            }
        }
    }
    auto t4 = std::chrono::steady_clock::now();
    if (std::getenv("APFA_TIME"))
        std::fprintf(stderr, "[world] %dx%d land %lld comp %lld crag/river %lld biome %lld ms\n", rx, ry,
            (long long)std::chrono::duration_cast<std::chrono::milliseconds>(t1-t0).count(),
            (long long)std::chrono::duration_cast<std::chrono::milliseconds>(t2-t1).count(),
            (long long)std::chrono::duration_cast<std::chrono::milliseconds>(t3-t2).count(),
            (long long)std::chrono::duration_cast<std::chrono::milliseconds>(t4-t3).count());

    // Collect all major and mid-size land components (mainLand is comp 0; any
    // secondary island/continent >= 300 tiles gets its own towns, dungeons,
    // ruins, and road network so offshore islands are never left barren).
    constexpr int kMinSecondaryLand = 300;
    std::vector<std::vector<std::uint8_t>> landComps;
    landComps.push_back(mainLand);
    {
        std::vector<std::uint8_t> seen = mainLand;
        std::vector<int> q;
        q.reserve(4096);
        static const int dx4[4] = {1, -1, 0, 0};
        static const int dy4[4] = {0, 0, 1, -1};
        for (int i = 0; i < N; ++i) {
            if (!landMask[i] || seen[i]) continue;
            q.clear();
            q.push_back(i);
            seen[i] = 1;
            for (std::size_t h = 0; h < q.size(); ++h) {
                int cur = q[h];
                int cy = cur / REGION - HALF;
                int cx = cur % REGION - HALF;
                for (int d = 0; d < 4; ++d) {
                    int nx = cx + dx4[d], ny = cy + dy4[d];
                    if (!inRegion(nx, ny)) continue;
                    int ni = ridx(nx, ny);
                    if (seen[ni] || !landMask[ni]) continue;
                    seen[ni] = 1;
                    q.push_back(ni);
                }
            }
            if (static_cast<int>(q.size()) >= kMinSecondaryLand) {
                std::vector<std::uint8_t> cm(N, 0);
                for (int id : q) cm[id] = 1;
                landComps.push_back(std::move(cm));
            }
        }
    }

    // ---- sites
    std::vector<SitePlan> plans;
    if (start) {
        planStartSites(R, seed, rng, mainLand, plans);
        carveTideIslands(R, seed, rng, plans);
        // The isles cleared a hole in the sea behind them. The mask still
        // describes the continents, and planGenericSites also asks the tile
        // kind, so nothing can be planned onto what is now open water.
        planGenericSites(R, rng, OWC_TEMPERATE, mainLand, plans, 1.0f);
    } else {
        planGenericSites(R, rng, climate, mainLand, plans);
    }

    // Drop main-continent plans that landed outside mainLand (a dungeon chosen
    // on a tide islet would be unreachable and the quest compass would lie).
    std::vector<SitePlan> kept;
    std::vector<std::pair<int, int>> tidePts;
    for (SitePlan& p : plans) {
        if (p.island) {
            p.compId = -1;
            tidePts.push_back({p.x, p.y});
            kept.push_back(p);
            continue;
        }
        if (!inRegion(p.x, p.y)) continue;
        if (!mainLand[ridx(p.x, p.y)]) continue;
        p.compId = 0;
        kept.push_back(p);
    }
    plans.swap(kept);

    // Populate secondary large landmasses (>= 1800 tiles) with their own towns,
    // dungeons, and internal road networks.
    for (int ci = 1; ci < static_cast<int>(landComps.size()); ++ci) {
        std::vector<SitePlan> secPlans;
        planGenericSites(R, rng, climate, landComps[ci], secPlans);
        std::vector<SitePlan> validSec;
        for (SitePlan& p : secPlans) {
            if (!inRegion(p.x, p.y)) continue;
            if (!landComps[ci][ridx(p.x, p.y)]) continue;
            bool nearTide = false;
            for (const auto& tp : tidePts) {
                int dx = p.x - tp.first, dy = p.y - tp.second;
                if (dx * dx + dy * dy < 18 * 18) { nearTide = true; break; }
            }
            if (nearTide) continue;
            p.compId = ci;
            validSec.push_back(p);
        }
        if (validSec.size() >= 2) {
            for (const SitePlan& p : validSec) plans.push_back(p);
        }
    }

    // Add a seeded mansion on the starting continent without replacing a site.
    if (start) {
        for (int attempt = 0; attempt < 4096; ++attempt) {
            std::uint32_t h = owHash2(attempt, 0, seed ^ 0x4D414E4Fu);
            int x = (int)(h % (REGION - 8)) - HALF + 4;
            int y = (int)((h >> 16) % (REGION - 8)) - HALF + 4;
            if (!mainLand[ridx(x, y)]) continue;
            OwTileKind kind = static_cast<OwTileKind>(R.kind[ridx(x, y)]);
            if (isWaterKind(kind) || isMountainKind(kind) || kind == OWT_SWAMP) continue;
            bool clear = true;
            for (const auto& p : plans) {
                int dx = p.x - x, dy = p.y - y;
                if (dx * dx + dy * dy < 100) { clear = false; break; }
            }
            if (!clear) continue;
            SitePlan p{};
            p.type = OWS_MANSION; p.x = x; p.y = y;
            p.seed = owHash2(x, y, seed ^ 0x4D414E4Fu);
            p.fixedName = "Mansion";
            plans.push_back(p);
            break;
        }
    }

    // A separate seeded hot spring on the starting continent.
    if (start) {
        for (int attempt = 0; attempt < 4096; ++attempt) {
            std::uint32_t h = owHash2(attempt, 0, seed ^ 0x53505247u);
            int x = (int)(h % (REGION - 8)) - HALF + 4;
            int y = (int)((h >> 16) % (REGION - 8)) - HALF + 4;
            if (!mainLand[ridx(x, y)]) continue;
            OwTileKind kind = static_cast<OwTileKind>(R.kind[ridx(x, y)]);
            if (isWaterKind(kind) || isMountainKind(kind) || kind == OWT_SWAMP) continue;
            bool clear = true;
            for (const auto& p : plans) {
                int dx = p.x - x, dy = p.y - y;
                if (dx * dx + dy * dy < 100) { clear = false; break; }
            }
            if (!clear) continue;
            SitePlan p{};
            p.type = OWS_HOT_SPRING; p.x = x; p.y = y;
            p.seed = owHash2(x, y, seed ^ 0x53505247u);
            p.fixedName = "Hot Spring";
            plans.push_back(p);
            break;
        }
    }

    // Keep the original locations, and add discoverable sites throughout each
    // continent. A pair near Elmswick is visible on its overview map.
    for (int kind = 0; kind < 3; ++kind) {
        const std::uint32_t salt = kind == 0 ? 0x4D414E32u : (kind == 1 ? 0x53505232u : 0x48415242u);
        const std::uint32_t regionSeed = owHash2(rx, ry, seed ^ salt);
        for (int area = start ? (kind == 2 ? -2 : 0) : 1; area <= 4; ++area) {
            const bool nearStart = area <= 0;
            const int quadrant = area - 1;
            for (int attempt = 0; attempt < 4096; ++attempt) {
                std::uint32_t h = owHash2(attempt, area, regionSeed);
                int x = nearStart ? (int)(h % 89u) - 44
                                  : (quadrant % 2 ? 0 : -HALF + 4) + (int)(h % (HALF - 4));
                int y = nearStart ? (int)((h >> 16) % 51u) - 25
                                  : (quadrant / 2 ? 0 : -HALF + 4) + (int)((h >> 16) % (HALF - 4));
                if (!mainLand[ridx(x, y)]) continue;
                OwTileKind tile = static_cast<OwTileKind>(R.kind[ridx(x, y)]);
                if (isWaterKind(tile) || isMountainKind(tile) || tile == OWT_SWAMP) continue;
                if (kind == 2) {   // a harbor stands on the shore: open sea within 3 tiles
                    bool coast = false;
                    for (int cy = -3; cy <= 3 && !coast; ++cy)
                        for (int cx = -3; cx <= 3 && !coast; ++cx)
                            coast = inRegion(x + cx, y + cy) &&
                                    isWaterKind(static_cast<OwTileKind>(R.kind[ridx(x + cx, y + cy)]));
                    if (!coast) continue;
                }
                bool clear = true;
                for (const auto& p : plans) {
                    int dx = p.x - x, dy = p.y - y;
                    if (dx * dx + dy * dy < 64) { clear = false; break; }
                }
                if (!clear) continue;
                SitePlan p{};
                p.type = kind == 0 ? OWS_MANSION : (kind == 1 ? OWS_HOT_SPRING : OWS_HARBOR);
                p.x = x; p.y = y;
                p.seed = owHash2(x + rx * REGION, y + ry * REGION, seed ^ salt);
                p.fixedName = kind == 0 ? "Mansion" : (kind == 1 ? "Hot Spring" : "Harbor");
                plans.push_back(p);
                break;
            }
        }
    }

    // ---- pack into OwSiteInfo, clear pads
    std::vector<int> siteComp;
    siteComp.reserve(plans.size());
    int salt = 0;
    for (const SitePlan& p : plans) {
        if (!inRegion(p.x, p.y)) continue;
        ensurePadIsland(R, p.x, p.y);

        OwSiteInfo s;
        s.type = p.type;
        s.climate = p.island ? OWC_TEMPERATE
                             : climateAtWorld(seed,
                                              static_cast<float>(p.x + rx * REGION),
                                              static_cast<float>(p.y + ry * REGION));
        s.tx = p.x;
        s.ty = p.y;
        s.cellX = floorDiv(p.x, OW_CELL_SIZE);
        s.cellY = floorDiv(p.y, OW_CELL_SIZE);
        s.seed = p.seed;
        s.gateMask = owIsSettlement(p.type) ? 0x0F : 0;
        s.tideIslandIdx = p.islandIdx;
        s.name = p.fixedName ? p.fixedName
                             : uniqueSettlementName(seed, p.x + rx * REGION, p.y + ry * REGION,
                                                    p.type, s.climate, salt);
        if (p.type == OWS_CAVE && s.name.empty()) s.name = "Cavern";
        if (start) {
            if (p.fixedName && std::string(p.fixedName) == "Elmswick") s.isStartTown = true;
            if (p.fixedName && std::string(p.fixedName) == "Hollow Tunnel") s.isStartCavern = true;
            if (p.fixedName && std::string(p.fixedName) == "Elm Works Garage") s.isBossCastle = true;
            if (p.fixedName && std::string(p.fixedName) == "Last Corner") s.isLocketSite = true;
            if (p.fixedName && std::string(p.fixedName) == "Ridge Overlook") s.isTowerSite = true;
        }
        clearSitePad(R, s);
        R.sites.push_back(s);
        siteComp.push_back(p.compId);
        ++salt;
    }

    // ---- roads (planned and repaired per land component so disconnected
    // islands never spawn absurd trans-oceanic bridges)
    auto tRoads0 = std::chrono::steady_clock::now();
    std::size_t totalLinks = 0;
    int linkIndex = 0;
    for (int ci = 0; ci < static_cast<int>(landComps.size()); ++ci) {
        std::vector<int> members;
        std::vector<OwSiteInfo> subSites;
        for (int i = 0; i < static_cast<int>(R.sites.size()); ++i) {
            if (siteComp[i] == ci && R.sites[i].tideIslandIdx < 0) {
                members.push_back(i);
                subSites.push_back(R.sites[i]);
            }
        }
        if (members.size() < 2) continue;
        std::vector<Link> subLinks = planLinks(subSites, start && ci == 0);
        if (subLinks.empty()) {
            // Secondary island with dungeons only: spur them from its first site
            for (int k = 1; k < static_cast<int>(subSites.size()); ++k)
                subLinks.push_back({0, k});
        }
        totalLinks += subLinks.size();
        for (const Link& link : subLinks) {
            const OwSiteInfo& a = R.sites[members[link.a]];
            const OwSiteInfo& b = R.sites[members[link.b]];
            ++linkIndex;
            RoadPath path = routeMeander(R, a.tx, a.ty, b.tx, b.ty,
                                         static_cast<std::uint32_t>(linkIndex) * 0x9E3779B9u,
                                         &landComps[ci]);
            if (path.ok) stampRoad(R, path, climate);
        }
    }

    if (std::getenv("APFA_TIME")) {
        int riv = 0, br = 0, ps = 0, mt = 0, rd = 0;
        for (int i = 0; i < N; ++i) {
            if (R.river[i]) ++riv;
            if (R.road[i]) ++rd;
            OwTileKind k = static_cast<OwTileKind>(R.kind[i]);
            if (k == OWT_BRIDGE_H || k == OWT_BRIDGE_V) ++br;
            if (k == OWT_PASS_H || k == OWT_PASS_V) ++ps;
            if (isMountainKind(k)) ++mt;
        }
        std::fprintf(stderr, "[world] %dx%d river=%d bridge=%d pass=%d mtn=%d road=%d\n",
                     rx, ry, riv, br, ps, mt, rd);
    }
    if (std::getenv("APFA_TIME"))
        std::fprintf(stderr, "[world] roads %dx%d: %lld ms (%zu sites, %zu links)\n", rx, ry,
                     (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                         std::chrono::steady_clock::now() - tRoads0).count(),
                     R.sites.size(), totalLinks);
    // ---- repair: guarantee every site in a land component can be walked to
    // from that component's hub. A river with no bridge is a bug, not a feature.
    for (int ci = 0; ci < static_cast<int>(landComps.size()); ++ci) {
        int hub = -1;
        for (int i = 0; i < static_cast<int>(R.sites.size()); ++i) {
            if (siteComp[i] != ci || R.sites[i].tideIslandIdx >= 0) continue;
            if (owIsSettlement(R.sites[i].type)) { hub = i; break; }
            if (hub < 0) hub = i;
        }
        if (hub < 0) continue;
        for (int i = 0; i < static_cast<int>(R.sites.size()); ++i) {
            const OwSiteInfo& s = R.sites[i];
            if (i == hub || siteComp[i] != ci || s.tideIslandIdx >= 0) continue;
            if (regionBfsReachable(R, R.sites[hub].tx, R.sites[hub].ty, s.tx, s.ty)) continue;
            RoadPath path = routeRoad(R, R.sites[hub].tx, R.sites[hub].ty, s.tx, s.ty, true);
            stampRoad(R, path, climate);
        }
    }

    // ---- site centers clean again (a repair road may have run over one)
    for (const OwSiteInfo& s : R.sites) clearSitePad(R, s);

    // Everything above is region-local (pads, roads and BFS all want a 320×320
    // grid); only now do the sites become world coordinates.
    for (OwSiteInfo& s : R.sites) {
        s.tx += rx * REGION;
        s.ty += ry * REGION;
        s.cellX = floorDiv(s.tx, OW_CELL_SIZE);
        s.cellY = floorDiv(s.ty, OW_CELL_SIZE);
    }

    // ---- shoreline sand pass (post site/road placement so all seeds stay compatible):
    // Wrap inland lakes and diagonal sea corners in natural OWT_SAND beaches on grass tiles.
    {
        static const int dx8[8] = {1, -1, 0, 0, 1, 1, -1, -1};
        static const int dy8[8] = {0, 0, 1, -1, 1, -1, 1, -1};
        const int baseX = rx * REGION;
        const int baseY = ry * REGION;
        for (int ly = -HALF; ly < HALF; ++ly) {
            for (int lx = -HALF; lx < HALF; ++lx) {
                int id = ridx(lx, ly);
                if (static_cast<OwTileKind>(R.kind[id]) != OWT_GRASS) continue;
                bool nearShore = false;
                for (int d = 0; d < 8; ++d) {
                    int nx = lx + dx8[d], ny = ly + dy8[d];
                    if (!inRegion(nx, ny)) continue;
                    int nid = ridx(nx, ny);
                    OwTileKind nk = static_cast<OwTileKind>(R.kind[nid]);
                    if ((nk == OWT_SEA || nk == OWT_DEEP_SEA) && !R.river[nid]) {
                        nearShore = true;
                        break;
                    }
                }
                if (!nearShore) continue;
                OwClimate bc = climateAtWorld(seed, static_cast<float>(lx + baseX),
                                              static_cast<float>(ly + baseY));
                if (bc != OWC_SNOW)
                    R.kind[id] = static_cast<std::uint8_t>(OWT_SAND);
            }
        }
    }

    // ---- provinces (named countries inside the continent)
    const int provinceCount = start ? 4 : 3;
    for (int i = 0; i < provinceCount; ++i) {
        Province p;
        p.x = static_cast<int>(std::round(rng.frange(-70.0f, 70.0f)));
        p.y = static_cast<int>(std::round(rng.frange(-70.0f, 70.0f)));
        OwClimate pc = climateAtWorld(seed,
                                      static_cast<float>(p.x + rx * REGION),
                                      static_cast<float>(p.y + ry * REGION));
        p.name = provinceNameFor(seed, rx, ry, i, pc);
        R.provinces.push_back(p);
    }
    if (start) {
        // The vale is the one place whose name the player must recognise.
        if (!R.provinces.empty()) {
            R.provinces[0].x = 0;
            R.provinces[0].y = 0;
            R.provinces[0].name = "Elmswick Vale";
        }
    }
}

} // namespace

// ================================================================ Public API
std::uint32_t owHash2(int x, int y, std::uint32_t seed) {
    std::uint32_t h = seed
        ^ static_cast<std::uint32_t>(x) * 2654435761u
        ^ static_cast<std::uint32_t>(y) * 2246822519u
        ^ (static_cast<std::uint32_t>(x) * 374761393u +
           static_cast<std::uint32_t>(y) * 668265263u) * 3266489917u;
    return mix32(h);
}

float owHashF(int x, int y, std::uint32_t seed) {
    return static_cast<float>(owHash2(x, y, seed)) / 4294967295.0f;
}

float owSmoothNoise(float x, float y, std::uint32_t seed) {
    return smoothNoise(x, y, seed);
}

float owFbm(float x, float y, std::uint32_t seed, int octaves) {
    return fbm(x, y, seed, octaves);
}

bool owIsWater(OwTileKind k) {
    return k == OWT_SEA || k == OWT_DEEP_SEA;
}

bool owIsLand(OwTileKind k) {
    return !owIsWater(k);
}

bool owIsMountain(OwTileKind k) {
    return k == OWT_MOUNTAIN || k == OWT_MOUNTAIN_SNOW;
}

bool owIsWalkableOnFoot(OwTileKind k) {
    return !owIsWater(k) && !owIsMountain(k);
}

bool owIsSailable(OwTileKind k) {
    return k == OWT_SEA || k == OWT_DEEP_SEA || k == OWT_BRIDGE_H || k == OWT_BRIDGE_V;
}

bool owIsSettlement(OwSiteType t) {
    return t == OWS_HAMLET || t == OWS_TOWN || t == OWS_CITY;
}

bool owIsDungeonSite(OwSiteType t) {
    return t == OWS_CAVE || t == OWS_TOWER || t == OWS_TEMPLE ||
           t == OWS_RUINS || t == OWS_CASTLE || t == OWS_MANSION;
}

OwCellTile owSampleTile(std::uint32_t seed, int tx, int ty) {
    int rx = floorDiv(tx + HALF, REGION);
    int ry = floorDiv(ty + HALF, REGION);
    int lx = tx - rx * REGION;
    int ly = ty - ry * REGION;
    auto R = getRegion(seed, rx, ry);

    OwCellTile t;
    int id = ridx(lx, ly);
    t.kind = static_cast<OwTileKind>(R->kind[id]);
    t.hasRoad = R->road[id] != 0;
    t.variant = static_cast<std::uint8_t>(owHash2(tx, ty, seed ^ 0x9933u) & 7u);
    return t;
}

void owSitesInCell(std::uint32_t seed, int cellX, int cellY, std::vector<OwSiteInfo>& out) {
    int x0 = cellX * OW_CELL_SIZE;
    int y0 = cellY * OW_CELL_SIZE;
    std::vector<OwSiteInfo> tmp;
    owSitesInRect(seed, x0, y0, x0 + OW_CELL_SIZE - 1, y0 + OW_CELL_SIZE - 1, tmp);
    for (const auto& s : tmp)
        if (s.tx >= x0 && s.tx < x0 + OW_CELL_SIZE && s.ty >= y0 && s.ty < y0 + OW_CELL_SIZE)
            out.push_back(s);
}

void owSitesInRect(std::uint32_t seed, int x0, int y0, int x1, int y1, std::vector<OwSiteInfo>& out) {
    out.clear();
    if (x0 > x1) std::swap(x0, x1);
    if (y0 > y1) std::swap(y0, y1);
    const int pad = 3;

    int rx0 = floorDiv(x0 - pad + HALF, REGION);
    int rx1 = floorDiv(x1 + pad + HALF, REGION);
    int ry0 = floorDiv(y0 - pad + HALF, REGION);
    int ry1 = floorDiv(y1 + pad + HALF, REGION);

    for (int ry = ry0; ry <= ry1; ++ry) {
        for (int rx = rx0; rx <= rx1; ++rx) {
            auto R = getRegion(seed, rx, ry);
            for (const auto& s : R->sites) {
                if (s.tx >= x0 - pad && s.tx <= x1 + pad &&
                    s.ty >= y0 - pad && s.ty <= y1 + pad)
                    out.push_back(s);
            }
        }
    }
}

bool owSitesInRectCached(std::uint32_t seed, int x0, int y0, int x1, int y1,
                         std::vector<OwSiteInfo>& out, bool* complete) {
    out.clear();
    if (complete) *complete = true;
    if (x0 > x1) std::swap(x0, x1);
    if (y0 > y1) std::swap(y0, y1);
    const int pad = 3;

    int rx0 = floorDiv(x0 - pad + HALF, REGION);
    int rx1 = floorDiv(x1 + pad + HALF, REGION);
    int ry0 = floorDiv(y0 - pad + HALF, REGION);
    int ry1 = floorDiv(y1 + pad + HALF, REGION);

    for (int ry = ry0; ry <= ry1; ++ry) {
        for (int rx = rx0; rx <= rx1; ++rx) {
            auto R = findRegion(seed, rx, ry);
            if (!R) {
                if (complete) *complete = false;
                continue;
            }
            for (const auto& s : R->sites) {
                if (s.tx >= x0 - pad && s.tx <= x1 + pad &&
                    s.ty >= y0 - pad && s.ty <= y1 + pad)
                    out.push_back(s);
            }
        }
    }
    return complete ? *complete : true;
}

bool owSiteAtTile(std::uint32_t seed, int tx, int ty, OwSiteInfo& out) {
    int rx = floorDiv(tx + HALF, REGION);
    int ry = floorDiv(ty + HALF, REGION);
    auto R = getRegion(seed, rx, ry);
    for (const auto& s : R->sites) {
        if (s.tx == tx && s.ty == ty) {
            out = s;
            return true;
        }
    }
    return false;
}

bool owSiteAtTileCached(std::uint32_t seed, int tx, int ty, OwSiteInfo& out, bool* complete) {
    if (complete) *complete = true;
    int rx = floorDiv(tx + HALF, REGION);
    int ry = floorDiv(ty + HALF, REGION);
    auto R = findRegion(seed, rx, ry);
    if (!R) {
        if (complete) *complete = false;
        return false;
    }
    for (const auto& s : R->sites) {
        if (s.tx == tx && s.ty == ty) {
            out = s;
            return true;
        }
    }
    return false;
}

bool owNearestSite(std::uint32_t seed, int tx, int ty, int maxDist, OwSiteInfo& out,
                   bool settlementsOnly, bool dungeonsOnly) {
    std::vector<OwSiteInfo> list;
    owSitesInRect(seed, tx - maxDist, ty - maxDist, tx + maxDist, ty + maxDist, list);
    int bestD2 = maxDist * maxDist + 1;
    bool found = false;
    for (const auto& s : list) {
        if (settlementsOnly && !owIsSettlement(s.type)) continue;
        if (dungeonsOnly && !owIsDungeonSite(s.type)) continue;
        int dx = s.tx - tx, dy = s.ty - ty;
        int d2 = dx * dx + dy * dy;
        if (d2 < bestD2) {
            bestD2 = d2;
            out = s;
            found = true;
        }
    }
    return found;
}

bool owNearestSiteCached(std::uint32_t seed, int tx, int ty, int maxDist, OwSiteInfo& out,
                         bool settlementsOnly, bool dungeonsOnly, bool* complete) {
    std::vector<OwSiteInfo> list;
    bool all = true;
    owSitesInRectCached(seed, tx - maxDist, ty - maxDist, tx + maxDist, ty + maxDist,
                        list, &all);
    if (complete) *complete = all;
    int bestD2 = maxDist * maxDist + 1;
    bool found = false;
    for (const auto& s : list) {
        if (settlementsOnly && !owIsSettlement(s.type)) continue;
        if (dungeonsOnly && !owIsDungeonSite(s.type)) continue;
        int dx = s.tx - tx, dy = s.ty - ty;
        int d2 = dx * dx + dy * dy;
        if (d2 < bestD2) {
            bestD2 = d2;
            out = s;
            found = true;
        }
    }
    return found;
}

std::string owSettlementName(std::uint32_t seed, int tx, int ty, OwSiteType type, OwClimate climate) {
    std::uint32_t h = owHash2(tx, ty, seed ^ 0x4A3E01u);

    if (owIsSettlement(type)) {
        static const char* kPreTemp[] = {
            "Oak", "Mill", "Red", "Alder", "Briar", "Green", "Elm", "High",
            "West", "Gold", "Fern", "Ash", "River", "Brook", "Willow", "Thorn",
            "Moss", "Stone", "Wind", "Hazel", "Crow", "Dun", "Marrow", "Ember"
        };
        static const char* kPreSand[] = {
            "Sun", "Dune", "Amber", "Gold", "Red", "Cinder", "Mirage", "Oasis",
            "Copper", "Saffron", "Salt", "Sand", "Pale", "Dust",
        };
        static const char* kPreSnow[] = {
            "Frost", "Snow", "Ice", "Pine", "Winter", "White", "North", "Silver",
            "Rime", "Glacier", "Storm", "Cold", "Hollow", "Grey",
        };
        static const char* kSufHamlet[] = {"ford", "wick", "brook", "glen", "stead", "well", "mere", "croft"};
        static const char* kSufTown[]   = {"haven", "bridge", "field", "wood", "port", "ridge", "vale", "holm"};
        static const char* kSufCity[]   = {"hold", "spire", "keep", "crown", "gate", "guard", "crest", "bastion"};

        const char* pre = kPreTemp[h % 24u];
        if (climate == OWC_SAND) pre = kPreSand[h % 14u];
        else if (climate == OWC_SNOW) pre = kPreSnow[h % 14u];

        const char* suf = (type == OWS_CITY) ? kSufCity[(h >> 8) % 8u]
                        : (type == OWS_TOWN) ? kSufTown[(h >> 8) % 8u]
                                             : kSufHamlet[(h >> 8) % 8u];
        return std::string(pre) + suf;
    }

    static const char* kAdj[] = {
        "Gloam", "Whispering", "Sunken", "Silent", "Iron", "Ashen",
        "Verdant", "Ancient", "Frost", "Shattered", "Dusk", "Starlit",
        "Weeping", "Hollow", "Bleak", "Gilded"
    };
    const char* adj = kAdj[h % 16u];
    switch (type) {
        case OWS_CAVE:   return std::string(adj) + " Cavern";
        case OWS_TOWER:  return std::string(adj) + " Tower";
        case OWS_TEMPLE: return std::string(adj) + " Shrine";
        case OWS_RUINS:  return std::string(adj) + " Ruins";
        case OWS_CASTLE: return std::string(adj) + " Keep";
        case OWS_CAMP:   return std::string(adj) + " Camp";
        default:         return "Outpost";
    }
}

namespace {
// The province underfoot, or the continent name when it has none. Shared by
// the blocking and cached owRegionTitle variants so they can never drift.
std::string provinceTitleFor(const std::shared_ptr<const Region>& R,
                             int tx, int ty, int rx, int ry) {
    if (R->provinces.empty()) return R->name;
    int lx = tx - rx * REGION, ly = ty - ry * REGION;
    int best = 0;
    int bestD = INT_MAX;
    for (int i = 0; i < static_cast<int>(R->provinces.size()); ++i) {
        int dx = R->provinces[i].x - lx, dy = R->provinces[i].y - ly;
        int d = dx * dx + dy * dy;
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    return R->provinces[best].name;
}
} // namespace

std::string owRegionTitle(std::uint32_t seed, int tx, int ty) {
    if (std::abs(tx) <= 18 && std::abs(ty) <= 16) return "Elmswick Vale";
    int rx = floorDiv(tx + HALF, REGION);
    int ry = floorDiv(ty + HALF, REGION);
    return provinceTitleFor(getRegion(seed, rx, ry), tx, ty, rx, ry);
}

bool owRegionTitleCached(std::uint32_t seed, int tx, int ty, std::string& out) {
    if (std::abs(tx) <= 18 && std::abs(ty) <= 16) { out = "Elmswick Vale"; return true; }
    int rx = floorDiv(tx + HALF, REGION);
    int ry = floorDiv(ty + HALF, REGION);
    auto R = findRegion(seed, rx, ry);
    if (!R) return false;
    out = provinceTitleFor(R, tx, ty, rx, ry);
    return true;
}

std::string owContinentName(std::uint32_t seed, int tx, int ty) {
    int rx = floorDiv(tx + HALF, REGION);
    int ry = floorDiv(ty + HALF, REGION);
    return getRegion(seed, rx, ry)->name;
}

bool owContinentNameCached(std::uint32_t seed, int tx, int ty, std::string& out) {
    int rx = floorDiv(tx + HALF, REGION);
    int ry = floorDiv(ty + HALF, REGION);
    auto R = findRegion(seed, rx, ry);
    if (!R) return false;
    out = R->name;
    return true;
}

int owDangerTier(int tx, int ty) {
    // A smooth swell away from Elmswick, not a jump at each atlas border: the
    // party can walk or sail from one cell to the next, so the difficulty
    // curve must not step there.
    float d = std::sqrt(static_cast<float>(tx) * static_cast<float>(tx) +
                        static_cast<float>(ty) * static_cast<float>(ty));
    int tier = 1 + static_cast<int>(d / 105.0f);
    if (tier < 1) tier = 1;
    if (tier > 8) tier = 8;
    return tier;
}

OwSiteInfo owStartTown(std::uint32_t seed) {
    OwSiteInfo s;
    s.type = OWS_CITY;
    s.climate = OWC_TEMPERATE;
    s.tx = 0;
    s.ty = 0;
    s.cellX = 0;
    s.cellY = 0;
    s.seed = seed ^ 0xE13571Cu;
    s.gateMask = 0x0F;
    s.isStartTown = true;
    s.name = "Elmswick";
    return s;
}

OwSiteInfo owStartCavern(std::uint32_t seed) {
    // The actual instance lives in the generated continent; these accessors
    // exist so quest text, the compass and the verifier agree with it.
    std::vector<OwSiteInfo> list;
    owSitesInRect(seed, -64, -64, 64, 64, list);
    for (const auto& s : list)
        if (s.isStartCavern) return s;
    for (const auto& s : list)
        if (s.type == OWS_CAVE) return s;
    OwSiteInfo s;
    s.type = OWS_CAVE;
    s.tx = -18;
    s.ty = -16;
    s.seed = owHash2(-18, -16, seed ^ 0xCA7E01u);
    s.isStartCavern = true;
    s.name = "Hollow Tunnel";
    s.cellX = floorDiv(s.tx, OW_CELL_SIZE);
    s.cellY = floorDiv(s.ty, OW_CELL_SIZE);
    return s;
}

OwSiteInfo owBossCastle(std::uint32_t seed) {
    std::vector<OwSiteInfo> list;
    owSitesInRect(seed, -80, -80, 80, 80, list);
    for (const auto& s : list)
        if (s.isBossCastle) return s;
    OwSiteInfo s;
    s.type = OWS_CASTLE;
    s.tx = 18;
    s.ty = -54;
    s.seed = owHash2(18, -54, seed ^ 0xCA571Eu);
    s.isBossCastle = true;
    s.name = "Elm Works Garage";
    s.cellX = floorDiv(s.tx, OW_CELL_SIZE);
    s.cellY = floorDiv(s.ty, OW_CELL_SIZE);
    return s;
}

OwSiteInfo owLocketSite(std::uint32_t seed) {
    std::vector<OwSiteInfo> list;
    owSitesInRect(seed, -80, -30, 0, 60, list);
    for (const auto& s : list)
        if (s.isLocketSite) return s;
    OwSiteInfo s;
    s.type = OWS_RUINS;
    s.tx = -44;
    s.ty = 16;
    s.seed = owHash2(-44, 16, seed ^ 0x10C4E7u);
    s.isLocketSite = true;
    s.name = "Last Corner";
    s.cellX = floorDiv(s.tx, OW_CELL_SIZE);
    s.cellY = floorDiv(s.ty, OW_CELL_SIZE);
    return s;
}

OwSiteInfo owTowerSite(std::uint32_t seed) {
    std::vector<OwSiteInfo> list;
    owSitesInRect(seed, -80, -60, 0, 0, list);
    for (const auto& s : list)
        if (s.isTowerSite) return s;
    OwSiteInfo s;
    s.type = OWS_TOWER;
    s.tx = -36;
    s.ty = -30;
    s.seed = owHash2(-36, -30, seed ^ 0x70AE21u);
    s.isTowerSite = true;
    s.name = "Ridge Overlook";
    s.cellX = floorDiv(s.tx, OW_CELL_SIZE);
    s.cellY = floorDiv(s.ty, OW_CELL_SIZE);
    return s;
}

OwSiteInfo owFrontierCavern(std::uint32_t seed) {
    OwSiteInfo bc = owBossCastle(seed);
    std::vector<OwSiteInfo> list;
    // Search homeland north of Elm Works Garage plus the adjacent northern region
    // so every seed gets a real, enterable procedural frontier dungeon.
    owSitesInRect(seed, -155, -280, 155, bc.ty - 16, list);
    const OwSiteInfo* best = nullptr;
    int bestD2 = INT_MAX;
    for (const auto& s : list) {
        if (!owIsDungeonSite(s.type) || s.type == OWS_MANSION || s.isStartCavern || s.isBossCastle || s.isLocketSite)
            continue;
        int dx = s.tx - bc.tx;
        int dy = s.ty - (bc.ty - 75);
        int d2 = dx * dx + dy * dy;
        if (d2 < bestD2) { bestD2 = d2; best = &s; }
    }
    if (best) return *best;
    // Fallback: farthest non-story dungeon in the northern hemisphere of homeland
    list.clear();
    owSitesInRect(seed, -155, -155, 155, 155, list);
    int maxD2 = -1;
    for (const auto& s : list) {
        if (!owIsDungeonSite(s.type) || s.type == OWS_MANSION || s.isStartCavern || s.isBossCastle || s.isLocketSite)
            continue;
        int d2 = s.tx * s.tx + s.ty * s.ty;
        if (d2 > maxD2) { maxD2 = d2; best = &s; }
    }
    return best ? *best : owTowerSite(seed);
}

OwSiteInfo owTideIsland(std::uint32_t seed, int idx) {
    int i = std::max(0, std::min(2, idx));
    std::vector<OwSiteInfo> list;
    owSitesInRect(seed, -160, -160, 159, 159, list);
    for (const auto& s : list)
        if (s.tideIslandIdx == i) return s;

    static const char* kNames[3] = {"Tidewell Cay", "Lantern Shoal", "Saltspire Isle"};
    static const int kBaseX[3] = {-58, 6, 66};
    static const int kBaseY[3] = {96, 108, 88};
    OwSiteInfo s;
    s.type = OWS_CAMP;
    s.climate = OWC_TEMPERATE;
    s.tx = kBaseX[i];
    s.ty = kBaseY[i];
    s.seed = owHash2(s.tx, s.ty, seed ^ 0x71DE00u);
    s.tideIslandIdx = i;
    s.name = kNames[i];
    s.cellX = floorDiv(s.tx, OW_CELL_SIZE);
    s.cellY = floorDiv(s.ty, OW_CELL_SIZE);
    return s;
}

} // namespace apfa
