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
    std::vector<Rectangle> obstacles;

    void addObstacle(float x, float y, float w, float h) {
        obstacles.push_back({ x, y, w, h });
    }

    static bool overlaps(const Rectangle& a, const Rectangle& b, float padX, float padY) {
        return a.x < b.x + b.width + padX && a.x + a.width + padX > b.x &&
               a.y < b.y + b.height + padY && a.y + a.height + padY > b.y;
    }

    bool canPlace(const Rectangle& r, float panelX, float panelY,
                  float panelW, float panelH, float pinPad) const {
        if (r.x < panelX || r.y < panelY ||
            r.x + r.width > panelX + panelW || r.y + r.height > panelY + panelH) return false;
        for (const Rectangle& o : obstacles) {
            if (overlaps(r, o, pinPad, pinPad)) return false;
        }
        for (const Rectangle& b : boxes) {
            if (overlaps(r, b, 3.0f, 2.0f)) return false;
        }
        return true;
    }

    bool tryPlaceAround(const char* text, float sx, float sy,
                        float panelX, float panelY, float panelW, float panelH,
                        Color c, bool allowTightPin) {
        if (!text || !text[0]) return false;
        Vector2 size = measureText(text, 8);
        // Account for 1px drop shadow in collision box.
        const float bw = size.x + 1.0f;
        const float bh = size.y + 1.0f;
        const float cx = std::max(panelX, std::min(panelX + panelW - bw, floorf(sx - size.x * 0.5f)));
        const float candidates[8][2] = {
            { floorf(sx + 4.0f),              floorf(sy - 4.0f)  }, // right
            { floorf(sx - 4.0f - size.x),     floorf(sy - 4.0f)  }, // left
            { cx,                             floorf(sy - 12.0f) }, // above centered
            { cx,                             floorf(sy + 4.0f)  }, // below centered
            { floorf(sx + 3.0f),              floorf(sy - 12.0f) }, // above-right
            { floorf(sx - 3.0f - size.x),     floorf(sy - 12.0f) }, // above-left
            { floorf(sx + 3.0f),              floorf(sy + 4.0f)  }, // below-right
            { floorf(sx - 3.0f - size.x),     floorf(sy + 4.0f)  }, // below-left
        };
        const int passes = allowTightPin ? 2 : 1;
        for (int pass = 0; pass < passes; ++pass) {
            float pinPad = (pass == 0) ? 1.0f : 0.0f;
            for (int i = 0; i < 8; ++i) {
                float tx = candidates[i][0];
                float ty = candidates[i][1];
                Rectangle r{ tx, ty, bw, bh };
                if (canPlace(r, panelX, panelY, panelW, panelH, pinPad)) {
                    boxes.push_back(r);
                    drawText(text, tx, ty, c, 8);
                    return true;
                }
            }
        }
        return false;
    }
};

} // namespace

void atlasResetRegion() {
    g.regionName.clear();
    g.regionBannerT = 0.0f;
}

void atlasJournalDraw(float ox, float oy) {
    // Exact multiples of BLOCK=3 (56x53 cells = 168x159 px) centered inside bodyWin
    // with 4px clean espresso margin from the gilded braided frame on left & right.
    const float px = ox + 76.0f, py = oy + 40.0f;
    const float pw = 168.0f, ph = 159.0f;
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
    const uint32_t seed = g.worldSeed;

    // Quiet 1px recessed seam so the map sits flush inside the gilded outer window.
    DrawRectangleLines(static_cast<int>(px) - 1, static_cast<int>(py) - 1,
                       static_cast<int>(pw) + 2, static_cast<int>(ph) + 2, UiCol::GUTTER);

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

    struct VisibleSite {
        const apfa::OwSiteInfo* site;
        int dist;
        bool story;
        bool settlement;
        float sx, sy;
    };
    const std::vector<apfa::OwSiteInfo>& sites = scache.sites;
    std::vector<VisibleSite> visible;
    visible.reserve(sites.size());

    LabelBoxes labels;
    float hx, hy;
    toScreen(partyX, partyY, hx, hy);
    labels.addObstacle(floorf(hx) - 2.0f, floorf(hy) - 2.0f, 5.0f, 5.0f);

    // Pass 1: draw all visible site markers and reserve their footprints so no label crosses a pin.
    for (const auto& s : sites) {
        float sx, sy;
        toScreen(static_cast<float>(s.tx), static_cast<float>(s.ty), sx, sy);
        if (sx < px + 3 || sx > px + pw - 3 || sy < py + 3 || sy > py + ph - 3) continue;
        bool story = s.isStartTown || s.isBossCastle || s.isStartCavern ||
                     s.isLocketSite || s.isTowerSite || s.tideIslandIdx >= 0 ||
                     s.name == "Alderhelm" || s.name == "Aurenhold";
        bool settlement = apfa::owIsSettlement(s.type);
        if (settlement) {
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
        labels.addObstacle(floorf(sx) - 2.0f, floorf(sy) - 2.0f, 5.0f, 5.0f);
        int d = std::max(std::abs(s.tx - static_cast<int>(partyX)),
                         std::abs(s.ty - static_cast<int>(partyY)));
        visible.push_back({ &s, d, story, settlement, sx, sy });
    }

    // Pass 2: prioritize story locations and nearest settlements, trying 8 positions around each pin
    // without touching any pin or other label.
    std::stable_sort(visible.begin(), visible.end(),
                     [](const VisibleSite& a, const VisibleSite& b) {
        if (a.story != b.story) return a.story > b.story;
        if (a.settlement != b.settlement) return a.settlement > b.settlement;
        return a.dist < b.dist;
    });

    int named = 0;
    for (const auto& vs : visible) {
        if (named >= 6) break;
        if (!vs.story && vs.dist >= 90) continue;
        if (vs.site->name.empty()) continue;
        Color col = vs.story ? Color{ 255, 244, 210, 255 } : Color{ 236, 222, 186, 255 };
        if (labels.tryPlaceAround(vs.site->name.c_str(), vs.sx, vs.sy,
                                  px + 2.0f, py + 2.0f, pw - 4.0f, ph - 4.0f,
                                  col, vs.story)) {
            ++named;
        }
    }

    // Party marker (drawn last so it always reads clearly)
    DrawRectangle(static_cast<int>(hx) - 2, static_cast<int>(hy) - 2, 5, 5, BLACK);
    DrawRectangle(static_cast<int>(hx) - 1, static_cast<int>(hy) - 1, 3, 3,
                  Color{ 255, 228, 132, 255 });

    if (scache.contNamed) {
        std::string cont = fitText(scache.cont, pw);
        Vector2 cw = measureText(cont.c_str(), 8);
        drawText(cont.c_str(), px + pw - cw.x, py - 11.0f,
                 UiCol::GILD_LT, 8);
    }
    if (scache.provNamed) {
        std::string prov = fitText(scache.prov, pw);
        drawText(prov.c_str(), px, py + ph + 5.0f,
                 UiCol::CREAM, 8);
    }
}
