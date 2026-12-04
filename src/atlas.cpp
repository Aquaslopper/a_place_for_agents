// atlas.cpp — Survey journal map drawn inside the Quests menu.
#include "atlas.hpp"
#include "overworld_gen.hpp"
#include "town.hpp"
#include "world.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace {

struct LabelBoxes {
    std::vector<Rectangle> boxes;
    bool tryPlace(const char* text, float x, float y, float panelX, float panelY,
                  float panelW, float panelH, Color c) {
        if (!text || !text[0]) return false;
        Vector2 size = measureText(text, 8);
        Rectangle r{ x, y - 1.0f, size.x + 2.0f, size.y + 2.0f };
        if (r.x < panelX + 1 || r.y < panelY + 1 ||
            r.x + r.width > panelX + panelW - 1 || r.y + r.height > panelY + panelH - 1) return false;
        for (const Rectangle& b : boxes) {
            if (r.x < b.x + b.width + 1 && r.x + r.width + 1 > b.x &&
                r.y < b.y + b.height + 1 && r.y + r.height + 1 > b.y) return false;
        }
        boxes.push_back(r);
        drawText(text, x, y, c, 8);
        return true;
    }
};

} // namespace

void atlasResetRegion() {
    g.regionName.clear();
    g.regionBannerT = 0.0f;
}

void atlasJournalDraw(float ox, float oy) {
    const float px = ox + 72.0f, py = oy + 42.0f;
    const float pw = 174.0f, ph = 164.0f;
    const int BLOCK = 3;                 // screen pixels per drawn cell
    const int TILES_PER_BLOCK = 2;       // world tiles per drawn cell
    const int BW = static_cast<int>(pw / BLOCK);
    const int BH = static_cast<int>(ph / BLOCK);
    const float partyX = townActive() ? (float)g.currentTownOwTx + 0.5f
                       : (dungeonActive() ? g.owReturnX : g.px);
    const float partyY = townActive() ? (float)g.currentTownOwTy + 0.5f
                       : (dungeonActive() ? g.owReturnY : g.py);
    const int originX = static_cast<int>(floorf(partyX)) - (BW / 2) * TILES_PER_BLOCK;
    const int originY = static_cast<int>(floorf(partyY)) - (BH / 2) * TILES_PER_BLOCK;
    const int spanX = BW * TILES_PER_BLOCK;
    const int spanY = BH * TILES_PER_BLOCK;
    const uint32_t seed = g.worldSeed ? g.worldSeed : 1337u;

    drawPixelPanel({ px - 2, py - 2, pw + 4, ph + 4 }, Color{ 20, 26, 46, 255 },
                   Color{ 70, 88, 140, 220 });

    struct SurveyCache {
        uint32_t seed = 0;
        int originX = 0, originY = 0;
        std::vector<std::uint8_t> kind;
        std::vector<std::uint8_t> road;
        std::vector<apfa::OwSiteInfo> sites;
        std::string cont, prov;
        bool contNamed = false, provNamed = false;
        bool valid = false;
    };
    static SurveyCache scache;
    if (!scache.valid || scache.seed != seed ||
        scache.originX != originX || scache.originY != originY) {
        scache.valid = true;
        scache.seed = seed;
        scache.originX = originX;
        scache.originY = originY;
        scache.kind.resize((size_t)BW * BH);
        scache.road.resize((size_t)BW * BH);
        for (int by = 0; by < BH; ++by)
            for (int bx = 0; bx < BW; ++bx) {
                int tx = originX + bx * TILES_PER_BLOCK + TILES_PER_BLOCK / 2;
                int ty = originY + by * TILES_PER_BLOCK + TILES_PER_BLOCK / 2;
                auto cell = apfa::owSampleTile(seed, tx, ty);
                scache.kind[(size_t)by * BW + bx] = (std::uint8_t)cell.kind;
                scache.road[(size_t)by * BW + bx] = cell.hasRoad ? 1 : 0;
            }
        scache.sites.clear();
        apfa::owSitesInRectCached(seed, originX - 8, originY - 8,
                                  originX + spanX + 8, originY + spanY + 8, scache.sites);
        scache.contNamed = apfa::owContinentNameCached(seed, (int)partyX, (int)partyY, scache.cont);
        scache.provNamed = apfa::owRegionTitleCached(seed, (int)partyX, (int)partyY, scache.prov);
    }
    if (!scache.contNamed)
        scache.contNamed = apfa::owContinentNameCached(seed, (int)partyX, (int)partyY, scache.cont);
    if (!scache.provNamed)
        scache.provNamed = apfa::owRegionTitleCached(seed, (int)partyX, (int)partyY, scache.prov);

    auto water = [](apfa::OwTileKind k) { return k == apfa::OWT_SEA || k == apfa::OWT_DEEP_SEA; };
    for (int by = 0; by < BH; ++by)
        for (int bx = 0; bx < BW; ++bx) {
            auto kind = (apfa::OwTileKind)scache.kind[(size_t)by * BW + bx];
            Color c{ 88, 134, 84, 255 };
            switch (kind) {
                case apfa::OWT_DEEP_SEA:      c = Color{ 30, 58, 104, 255 }; break;
                case apfa::OWT_SEA:           c = Color{ 52, 100, 156, 255 }; break;
                case apfa::OWT_GRASS:         c = Color{ 88, 134, 84, 255 }; break;
                case apfa::OWT_FOREST_LEAF:   c = Color{ 48, 96, 62, 255 }; break;
                case apfa::OWT_FOREST_PINE:   c = Color{ 42, 86, 56, 255 }; break;
                case apfa::OWT_SAND:          c = Color{ 196, 168, 116, 255 }; break;
                case apfa::OWT_SNOW:          c = Color{ 208, 216, 226, 255 }; break;
                case apfa::OWT_FOREST_SNOW:   c = Color{ 168, 188, 194, 255 }; break;
                case apfa::OWT_SWAMP:         c = Color{ 78, 96, 74, 255 }; break;
                case apfa::OWT_MOUNTAIN:      c = Color{ 118, 112, 106, 255 }; break;
                case apfa::OWT_MOUNTAIN_SNOW: c = Color{ 186, 190, 200, 255 }; break;
                case apfa::OWT_BRIDGE_H:
                case apfa::OWT_BRIDGE_V:      c = Color{ 184, 158, 113, 255 }; break;
                case apfa::OWT_PASS_H:
                case apfa::OWT_PASS_V:        c = Color{ 156, 132, 96, 255 }; break;
                default: break;
            }
            if (scache.road[(size_t)by * BW + bx] && !water(kind))
                c = Color{ 214, 186, 138, 255 };
            DrawRectangle(static_cast<int>(px + bx * BLOCK), static_cast<int>(py + by * BLOCK),
                          BLOCK, BLOCK, c);
        }
    DrawRectangle(static_cast<int>(px), static_cast<int>(py), static_cast<int>(pw), static_cast<int>(ph),
                  Fade(Color{ 226, 206, 160, 255 }, 0.12f));

    auto toScreen = [&](float tx, float ty, float& sx, float& sy) {
        sx = px + (tx - static_cast<float>(originX)) / static_cast<float>(spanX) * pw;
        sy = py + (ty - static_cast<float>(originY)) / static_cast<float>(spanY) * ph;
    };

    const std::vector<apfa::OwSiteInfo>& sites = scache.sites;
    std::vector<std::pair<int, const apfa::OwSiteInfo*>> ordered;
    ordered.reserve(sites.size());
    for (const auto& s : sites) {
        int d = std::max(std::abs(s.tx - static_cast<int>(partyX)),
                         std::abs(s.ty - static_cast<int>(partyY)));
        ordered.push_back({ d, &s });
    }
    std::stable_sort(ordered.begin(), ordered.end(),
                     [](const std::pair<int, const apfa::OwSiteInfo*>& a,
                        const std::pair<int, const apfa::OwSiteInfo*>& b) {
        return a.first < b.first;
    });

    LabelBoxes labels;
    int named = 0;
    for (const auto& entry : ordered) {
        const apfa::OwSiteInfo& s = *entry.second;
        float sx, sy;
        toScreen(static_cast<float>(s.tx), static_cast<float>(s.ty), sx, sy);
        if (sx < px + 2 || sx > px + pw - 2 || sy < py + 2 || sy > py + ph - 2) continue;
        bool story = s.isStartTown || s.isBossCastle || s.isStartCavern ||
                     s.isLocketSite || s.isTowerSite || s.tideIslandIdx >= 0;
        if (apfa::owIsSettlement(s.type)) {
            DrawRectangle(static_cast<int>(sx) - 2, static_cast<int>(sy) - 2, 5, 5,
                          Color{ 240, 228, 186, 255 });
            DrawRectangleLines(static_cast<int>(sx) - 2, static_cast<int>(sy) - 2, 5, 5,
                               Color{ 92, 62, 40, 255 });
        } else if (apfa::owIsDungeonSite(s.type)) {
            DrawTriangle({ sx, sy - 3.0f }, { sx - 3.0f, sy + 2.0f }, { sx + 3.0f, sy + 2.0f },
                         Color{ 44, 40, 54, 255 });
        } else {
            DrawRectangle(static_cast<int>(sx) - 2, static_cast<int>(sy) - 2, 4, 4,
                          Color{ 255, 225, 145, 255 });
        }
        if (named < 8 && (story || entry.first < 90)) {
            std::string name = s.name;
            Color col = story ? Color{ 255, 244, 210, 255 } : Color{ 236, 222, 186, 255 };
            if (labels.tryPlace(name.c_str(), sx + 4.0f, sy - 4.0f,
                                px + 2, py + 2, pw - 4, ph - 4, col)) ++named;
        }
    }

    // Party marker
    float hx, hy;
    toScreen(partyX, partyY, hx, hy);
    DrawRectangle(static_cast<int>(hx) - 2, static_cast<int>(hy) - 2, 5, 5, BLACK);
    DrawRectangle(static_cast<int>(hx) - 1, static_cast<int>(hy) - 1, 3, 3,
                  Color{ 255, 228, 132, 255 });

    if (scache.contNamed) {
        Vector2 cw = measureText(scache.cont.c_str(), 8);
        drawText(scache.cont.c_str(), px + pw - cw.x, py - 12.0f,
                 Color{ 186, 214, 255, 255 }, 8);
    }
    if (scache.provNamed)
        drawText(scache.prov.c_str(), px + 4.0f, py + ph + 3.0f,
                 Color{ 226, 212, 178, 255 }, 8);
}
