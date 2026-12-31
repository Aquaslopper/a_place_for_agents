// world.cpp — unified unbounded Lufia II-style overworld runtime, site transitions,
// SNES autotiled overworld renderer, and [M] parchment world map overview.
#include "world.hpp"
#include "dungeon_combat.hpp"
#include "overworld_gen.hpp"
#include "town.hpp"
#include "battle.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_map>
#include <vector>

namespace {

static std::string sPromptBuf;
static OwRegion sCompatRegion;
static OwPlate  sCompatPlate;

static void drawAtlasCell(int col, int row, float dx, float dy) {
    if (g.assets.owAtlas.id == 0) return;
    Rectangle src{ (float)(col * 16), (float)(row * 16), 16.0f, 16.0f };
    Rectangle dst{ dx, dy, 16.0f, 16.0f };
    DrawTexturePro(g.assets.owAtlas, src, dst, { 0, 0 }, 0.0f, WHITE);
}

static Texture2D* siteIconTexture(const apfa::OwSiteInfo& s) {
    switch (s.type) {
        case apfa::OWS_HAMLET:
            if (s.climate == apfa::OWC_SNOW && g.assets.owTownSnow.id) return &g.assets.owTownSnow;
            return g.assets.owHamlet.id ? &g.assets.owHamlet : &g.assets.owTownRed;
        case apfa::OWS_TOWN:
            if (s.climate == apfa::OWC_SNOW && g.assets.owTownSnow.id) return &g.assets.owTownSnow;
            return g.assets.owTownRed.id ? &g.assets.owTownRed : &g.assets.owHamlet;
        case apfa::OWS_CITY:
            return g.assets.owCastleBlue.id ? &g.assets.owCastleBlue : &g.assets.owTown;
        case apfa::OWS_MANSION:
        case apfa::OWS_HARBOR: return &g.assets.owHamlet;
        case apfa::OWS_CASTLE:
            return g.assets.owCastleGrey.id ? &g.assets.owCastleGrey : &g.assets.owCastleBlue;
        case apfa::OWS_CAVE:
            if (s.climate == apfa::OWC_SAND && g.assets.owCaveSand.id) return &g.assets.owCaveSand;
            if (s.climate == apfa::OWC_SNOW && g.assets.owCaveSnow.id) return &g.assets.owCaveSnow;
            return &g.assets.owCaveGrass;
        case apfa::OWS_TOWER:  return &g.assets.owTower;
        case apfa::OWS_TEMPLE: return &g.assets.owTemple;
        case apfa::OWS_RUINS:  return &g.assets.owRuins;
        case apfa::OWS_CAMP:   return &g.assets.owCamp;
        default: return nullptr;
    }
}

static int themeForDungeonSite(const apfa::OwSiteInfo& s) {
    if (s.isStartCavern) return TH_MOSSY;
    if (s.isBossCastle)  return TH_CRYPT;
    if (s.climate == apfa::OWC_SNOW) {
        if (s.type == apfa::OWS_TEMPLE) return TH_SANCTUM;
        return (s.seed % 3u == 0u) ? TH_CRYSTAL : TH_FROST;
    }
    if (s.climate == apfa::OWC_SAND) {
        if (s.type == apfa::OWS_TEMPLE) return TH_SANCTUM;
        return (s.seed % 3u == 0u) ? TH_VOLCANO : TH_SUNSCORCH;
    }
    switch (s.type) {
        case apfa::OWS_CASTLE: return (s.seed & 1u) ? TH_CRYPT : TH_SANCTUM;
        case apfa::OWS_TEMPLE: return (s.seed % 4u == 0u) ? TH_CRYSTAL : TH_SANCTUM;
        case apfa::OWS_TOWER:  return (s.seed & 1u) ? TH_CRYSTAL : TH_CRYPT;
        case apfa::OWS_RUINS: {
            static const int kRuins[4] = { TH_AMBER, TH_HEATH, TH_SANCTUM, TH_MIRE };
            return kRuins[s.seed % 4u];
        }
        default: {
            static const int kCaves[6] = { TH_MOSSY, TH_ROOTED, TH_MIRE, TH_MINE, TH_CRYSTAL, TH_VOLCANO };
            return kCaves[s.seed % 6u];
        }
    }
}

static OwSiteKind toLegacySiteKind(apfa::OwSiteType t) {
    switch (t) {
        case apfa::OWS_HAMLET:
        case apfa::OWS_TOWN:
        case apfa::OWS_CITY:
        case apfa::OWS_HARBOR: return OW_SITE_TOWN;
        case apfa::OWS_CASTLE: return OW_SITE_CASTLE;
        case apfa::OWS_CAVE:
        case apfa::OWS_MANSION:
        case apfa::OWS_HOT_SPRING: return OW_SITE_DUNGEON;
        case apfa::OWS_TOWER:  return OW_SITE_TOWER;
        case apfa::OWS_TEMPLE: return OW_SITE_TEMPLE;
        case apfa::OWS_RUINS:  return OW_SITE_RUINS;
        case apfa::OWS_CAMP:   return OW_SITE_CAMP;
        default: return OW_SITE_NONE;
    }
}

static OwTerrain toLegacyTerrain(apfa::OwTileKind k) {
    switch (k) {
        case apfa::OWT_DEEP_SEA:
        case apfa::OWT_SEA:           return OW_WATER;
        case apfa::OWT_FOREST_LEAF:
        case apfa::OWT_FOREST_PINE:
        case apfa::OWT_FOREST_SNOW:   return OW_FOREST;
        case apfa::OWT_SAND:          return OW_SAND;
        case apfa::OWT_SNOW:          return OW_SNOW;
        case apfa::OWT_MOUNTAIN:
        case apfa::OWT_MOUNTAIN_SNOW: return OW_MOUNTAIN;
        case apfa::OWT_BRIDGE_H:
        case apfa::OWT_BRIDGE_V:
        case apfa::OWT_PASS_H:
        case apfa::OWT_PASS_V:        return OW_DIRT;
        default:                      return OW_GRASS;
    }
}

static uint32_t activeSeed() {
    return g.worldSeed;
}

} // namespace

// ================================================================ Lifecycle
void worldInit(uint32_t seed) {
    g.worldSeed = seed;
}

void worldReset(uint32_t seed) {
    worldInit(seed);
}

const OwRegion& worldGetRegion(int rx, int ry) {
    sCompatRegion.rx = rx;
    sCompatRegion.ry = ry;
    sCompatRegion.seed = activeSeed();
    if (sCompatRegion.plates.empty()) sCompatRegion.plates.resize(OW_REGION_COLS * OW_REGION_ROWS);
    return sCompatRegion;
}

const OwPlate& worldGetPlateAtTile(int tx, int ty) {
    auto t = apfa::owSampleTile(activeSeed(), tx, ty);
    sCompatPlate.terrain = toLegacyTerrain(t.kind);
    apfa::OwSiteInfo s;
    sCompatPlate.site = apfa::owSiteAtTile(activeSeed(), tx, ty, s)
                      ? toLegacySiteKind(s.type) : OW_SITE_NONE;
    sCompatPlate.isTransporter = (sCompatPlate.site != OW_SITE_NONE);
    return sCompatPlate;
}

OwTerrain worldTerrainAt(int tx, int ty) {
    return toLegacyTerrain(apfa::owSampleTile(activeSeed(), tx, ty).kind);
}

bool worldTileWalkable(int tx, int ty) {
    auto t = apfa::owSampleTile(activeSeed(), tx, ty);
    if (g.onShip) return apfa::owIsSailable(t.kind) || apfa::owIsWalkableOnFoot(t.kind);
    return apfa::owIsWalkableOnFoot(t.kind);
}

bool worldTileIsWater(int tx, int ty) {
    return apfa::owIsWater(apfa::owSampleTile(activeSeed(), tx, ty).kind);
}

OwSiteKind worldSiteAt(int tx, int ty) {
    apfa::OwSiteInfo s;
    if (apfa::owSiteAtTile(activeSeed(), tx, ty, s)) return toLegacySiteKind(s.type);
    return OW_SITE_NONE;
}

const char* worldSitePrompt(int tx, int ty) {
    apfa::OwSiteInfo s;
    if (!apfa::owSiteAtTile(activeSeed(), tx, ty, s)) return nullptr;
    const char* verb = "Enter";
    if (s.tideIslandIdx >= 0) verb = "Inspect";
    else if (s.isLocketSite && !g.locketFound) verb = "Search";
    sPromptBuf = std::string(verb) + " " + s.name;
    return sPromptBuf.c_str();
}

// ================================================================ Transitions
bool worldEnterSiteAt(int tx, int ty) {
    uint32_t seed = activeSeed();
    apfa::OwSiteInfo site;
    if (!apfa::owSiteAtTile(seed, tx, ty, site)) return false;

    // Save exact overworld coordinate before leaving MODE_OVERWORLD
    g.owReturnX = (float)site.tx + 0.5f;
    g.owReturnY = (float)site.ty + 0.5f;
    g.owLastSiteTx = site.tx;
    g.owLastSiteTy = site.ty;

    // 1. Settlements -> real bounded walled Lufia II Town!
    if (apfa::owIsSettlement(site.type) || site.type == apfa::OWS_HARBOR) {
        townEnter(site, 2);
        return true;
    }

    // 2. Tidewell Ocean Shrines (QUEST_TIDE)
    if (site.tideIslandIdx >= 0) {
        int bit = 1 << site.tideIslandIdx;
        if (!(g.tideMask & bit)) {
            g.tideMask |= bit;
            g.tideFound = std::min(3, g.tideFound + 1);
            if (g.quests[QUEST_TIDE].state <= QS_OFFERED) {
                questSetState(QUEST_TIDE, QS_ACTIVE);
                g.quests[QUEST_TIDE].goal = 3;
            }
            g.quests[QUEST_TIDE].progress = g.tideFound;
            playSoundIf(g.assets.chime);
            for (int i = 0; i < 3; ++i) {
                g.party[i].ko = false;
                g.party[i].poisoned = false;
                g.party[i].hp = g.party[i].maxHp;
                g.party[i].mp = g.party[i].maxMp;
            }
            char buf[240];
            if (g.tideFound >= 3) {
                std::snprintf(buf, sizeof(buf),
                    "You kindle the Tidewell on %s! All 3 Tidewells are lit — return to Skipper Bel in Elmswick for your harbour reward!",
                    site.name.c_str());
            } else {
                std::snprintf(buf, sizeof(buf),
                    "You kindle the Tidewell on %s! Party fully restored. (%d / 3 Tidewells lit)",
                    site.name.c_str(), g.tideFound);
            }
            g.dialogReturn = MODE_OVERWORLD;
            startDialog({ { -1, site.name, buf } }, DLG_NONE);
        } else {
            g.dialogReturn = MODE_OVERWORLD;
            startDialog({ { -1, site.name, "The Tidewell's lantern glows steadily above the waves." } }, DLG_NONE);
        }
        g.owSiteDebounce = 0.85f;
        return true;
    }

    // 3. Last Corner — Maren's split-time token discovery!
    if (site.isLocketSite && !g.locketFound) {
        g.locketFound = true;
        addItem(IT_LOCKET, 1, true);
        if (g.quests[QUEST_LOCKET].state == QS_ACTIVE)
            g.quests[QUEST_LOCKET].progress = 1;
        playSoundIf(g.assets.treasure);
        g.owSiteDebounce = 0.85f;
        g.dialogReturn = MODE_OVERWORLD;
        startDialog({
            { -1, "Last Corner",
              "Under the sodium lamp where the loop closes on itself gleams Tamsin's split-time token. Bring it back to Elmswick Paddock." }
        }, DLG_NONE);
        return true;
    }

    // 4. Elm Works Garage — Works Phantom showdown!
    if (site.isBossCastle && !g.bossDefeated) {
        g.owSiteDebounce = 1.0f;
        g.dialogReturn = MODE_OVERWORLD;
        startDialog({
            { FACE_SLIME, "Works Phantom",
              "Zero-to-redline at the Elm Works Garage! Nobody takes the Crown through this hairpin!" }
        }, DLG_BOSS_SLIME_KING);
        return true;
    }

    // 5. Ridge Overlook first-visit cache!
    if (site.isTowerSite && !g.towerChestOpened) {
        g.towerChestOpened = true;
        addItem(IT_SWORD_IRON, 1, true);
        addItem(IT_HIPOTION, 2, true);
        playSoundIf(g.assets.treasure);
        g.owSiteDebounce = 0.85f;
        g.dialogReturn = MODE_OVERWORLD;
        startDialog({
            { -1, "Ridge Overlook",
              "By the overlook telemetry box you recover a locked parts case: an Iron Sword and 2x Hi-Potion!" }
        }, DLG_NONE);
        return true;
    }

    if (site.type == apfa::OWS_HOT_SPRING) {
        enterDungeonNamed(site.tx, site.ty, false, site.name.c_str(), -1, false, true);
        return true;
    }

    // 6. All Caves, Towers, Temples, Ruins, Castles -> Multi-floor Procedural Dungeon!
    if (apfa::owIsDungeonSite(site.type)) {
        int theme = themeForDungeonSite(site);
        const apfa::CanonPlaceDef* place = apfa::canonPlaceForSite(site);
        if (place && place->hintTheme >= 0) theme = place->hintTheme;
        const int guardian = apfa::canonGuardianForSite(site);
        int before[apfa::CQ_COUNT] = {};
        for (int q = 0; q < apfa::CQ_COUNT; ++q) before[q] = apfa::canonQuestProgress(g.canon, q);
        apfa::canonRecordSiteVisit(g.canon, site, g.hasBoat, nullptr);
        // A grey flame leaning west may be sighted at a ruin while the
        // Assessor's Figures run (one per place; figures only).
        if (site.type == apfa::OWS_RUINS &&
            apfa::canonQuestStateOf(g.canon, apfa::CQ_ASSESSMENT) == apfa::CQS_ACTIVE &&
            (apfa::owHash2(site.tx, site.ty, g.worldSeed ^ 0x67E17u) & 1u)) {
            apfa::canonRecordGreyFlameAt(g.canon, site);
            const int now = apfa::canonQuestProgress(g.canon, apfa::CQ_ASSESSMENT);
            if (now > before[apfa::CQ_ASSESSMENT])
                pushToast("A grey flame leans west (" + std::to_string(now) + "/3) - figures only.");
        }
        for (int q = 0; q < apfa::CQ_COUNT; ++q) {
            if (q == apfa::CQ_ASSESSMENT) continue; // handled above
            const int now = apfa::canonQuestProgress(g.canon, q);
            if (now > before[q]) {
                const apfa::CanonQuestDef& qd = apfa::canonQuestDef(q);
                const int goal = (qd.tallyNeed > 0) ? qd.tallyNeed : now;
                pushToast(std::string(qd.title) + ": " + std::to_string(now) + "/" +
                          std::to_string(goal) + " counted - figures only.");
                break;
            }
        }
        // Story sites keep their Elmswick names; hand-placed canon ruins
        // carry their atlas names; other delves use the directional overlay.
        const std::string dungeonName =
            (site.isStartCavern || site.isBossCastle || site.isLocketSite || site.isTowerSite)
                ? site.name
                : apfa::canonDungeonNameForSite(site, g.worldSeed);
        enterDungeonNamed(site.tx, site.ty, site.isStartCavern, dungeonName.c_str(), theme,
                          site.type == apfa::OWS_MANSION, false, guardian);
        return true;
    }

    return false;
}

void worldReturnToOverworld() {
    g.mode = MODE_OVERWORLD;
    g.px = g.owReturnX;
    g.py = g.owReturnY;
    g.owSiteDebounce = 0.85f;
    g.fade = 0.85f;
    g.fadeDir = -1;
    overworldSnapCamera();
    // Warm the neighbourhood on the worker while the fade covers the cut, so
    // the first frame back on the world map does not build a continent.
    apfa::owPrefetchAround(activeSeed(), (int)floorf(g.px), (int)floorf(g.py));
}

// ================================================================ Lufia II Overworld Renderer
// The ground pass is shared with sailing: the sea must be the same atlas from
// the deck of a boat as it is from the shore, not the interior landscape tiles
// the old sail renderer used.
void worldDrawGroundTiles(int x0, int y0, int x1, int y1) {
    uint32_t seed = activeSeed();
    int waterFrame = ((int)(g.totalTime * 2.4f)) & 3;

    // Pass 1: Autotiled SNES Ocean, Rounded Coastlines, Biome Overlays, Forests, Mountains, Roads
    const float camXi = floorf(g.camX + 0.5f);
    const float camYi = floorf(g.camY + 0.5f);
    for (int ty = y0; ty <= y1; ++ty) {
        for (int tx = x0; tx <= x1; ++tx) {
            auto cell = apfa::owSampleTile(seed, tx, ty);
            float dx = (float)(tx * TILE) - camXi;
            float dy = (float)(ty * TILE) - camYi;

            // Animated sparkling ocean always laid underneath so rounded shorelines sit over live waves
            if (cell.kind == apfa::OWT_DEEP_SEA) {
                drawAtlasCell(4 + ((waterFrame + tx + ty) & 3), 0, dx, dy);
                continue;
            }
            drawAtlasCell((waterFrame + ((tx + ty) & 1)) & 3, 0, dx, dy);
            if (cell.kind == apfa::OWT_SEA) continue;

            // Land coastline cardinal mask (N=1, E=2, S=4, W=8)
            auto kN = apfa::owSampleTile(seed, tx, ty - 1).kind;
            auto kE = apfa::owSampleTile(seed, tx + 1, ty).kind;
            auto kS = apfa::owSampleTile(seed, tx, ty + 1).kind;
            auto kW = apfa::owSampleTile(seed, tx - 1, ty).kind;

            int lmask = 0;
            if (apfa::owIsLand(kN)) lmask |= 1;
            if (apfa::owIsLand(kE)) lmask |= 2;
            if (apfa::owIsLand(kS)) lmask |= 4;
            if (apfa::owIsLand(kW)) lmask |= 8;

            bool isSand = (cell.kind == apfa::OWT_SAND);
            bool isSnow = (cell.kind == apfa::OWT_SNOW || cell.kind == apfa::OWT_FOREST_SNOW ||
                           cell.kind == apfa::OWT_MOUNTAIN_SNOW);

            if (isSand && lmask != 15) {
                drawAtlasCell(lmask, 2, dx, dy);
                // Blend inland sides of coastal sand tiles smoothly into adjacent meadow grass
                int sm = 0;
                if (kN == apfa::OWT_SAND || apfa::owIsWater(kN)) sm |= 1;
                if (kE == apfa::OWT_SAND || apfa::owIsWater(kE)) sm |= 2;
                if (kS == apfa::OWT_SAND || apfa::owIsWater(kS)) sm |= 4;
                if (kW == apfa::OWT_SAND || apfa::owIsWater(kW)) sm |= 8;
                if (sm != 15) drawAtlasCell(sm, 14, dx, dy);
            } else if (isSnow && lmask != 15) {
                drawAtlasCell(lmask, 3, dx, dy);
            } else {
                // Interior grass (full land mask): pick one of eight textured
                // variants from atlas row 12 by the tile's own hash. One flat
                // tile for the whole vale is what made the opening screen read
                // as an empty lawn next to Lufia's dappled meadow.
                if (lmask == 15 && !isSand && !isSnow)
                    drawAtlasCell(cell.variant & 7, 12, dx, dy);
                else
                    drawAtlasCell(lmask, 1, dx, dy);
                if (isSand) {
                    int sm = 0;
                    if (kN == apfa::OWT_SAND || apfa::owIsWater(kN)) sm |= 1;
                    if (kE == apfa::OWT_SAND || apfa::owIsWater(kE)) sm |= 2;
                    if (kS == apfa::OWT_SAND || apfa::owIsWater(kS)) sm |= 4;
                    if (kW == apfa::OWT_SAND || apfa::owIsWater(kW)) sm |= 8;
                    drawAtlasCell(sm, 4, dx, dy);
                } else if (isSnow) {
                    auto snowish = [](apfa::OwTileKind k) {
                        return k == apfa::OWT_SNOW || k == apfa::OWT_FOREST_SNOW ||
                               k == apfa::OWT_MOUNTAIN_SNOW || apfa::owIsWater(k);
                    };
                    int sm = 0;
                    if (snowish(kN)) sm |= 1;
                    if (snowish(kE)) sm |= 2;
                    if (snowish(kS)) sm |= 4;
                    if (snowish(kW)) sm |= 8;
                    drawAtlasCell(sm, 5, dx, dy);
                }
            }

            // Midnight hillside terrain variation stays subtle so wet asphalt reads cleanly
            if (lmask == 15 && cell.kind == apfa::OWT_GRASS && !cell.hasRoad) {
                uint32_t vh = apfa::owHash2(tx, ty, seed ^ 0xD17A5u);
                if ((vh % 5u) == 0u) drawAtlasCell((int)(vh & 7u), 12, dx, dy);
            }

            // Forests, Swamp, Mountain Ranges
            if (cell.kind == apfa::OWT_FOREST_LEAF || cell.kind == apfa::OWT_FOREST_PINE ||
                cell.kind == apfa::OWT_FOREST_SNOW) {
                auto isF = [](apfa::OwTileKind k) {
                    return k == apfa::OWT_FOREST_LEAF || k == apfa::OWT_FOREST_PINE || k == apfa::OWT_FOREST_SNOW;
                };
                int fmask = 0;
                if (isF(kN)) fmask |= 1;
                if (isF(kE)) fmask |= 2;
                if (isF(kS)) fmask |= 4;
                if (isF(kW)) fmask |= 8;
                int row = (cell.kind == apfa::OWT_FOREST_LEAF) ? 6
                        : (cell.kind == apfa::OWT_FOREST_PINE ? 7 : 8);
                drawAtlasCell(fmask, row, dx, dy);
            } else if (cell.kind == apfa::OWT_SWAMP) {
                int sm = 0;
                if (kN == apfa::OWT_SWAMP) sm |= 1;
                if (kE == apfa::OWT_SWAMP) sm |= 2;
                if (kS == apfa::OWT_SWAMP) sm |= 4;
                if (kW == apfa::OWT_SWAMP) sm |= 8;
                drawAtlasCell(sm, 13, dx, dy);
            } else if (cell.kind == apfa::OWT_MOUNTAIN || cell.kind == apfa::OWT_MOUNTAIN_SNOW) {
                int mm = 0;
                if (apfa::owIsMountain(kN)) mm |= 1;
                if (apfa::owIsMountain(kE)) mm |= 2;
                if (apfa::owIsMountain(kS)) mm |= 4;
                if (apfa::owIsMountain(kW)) mm |= 8;
                drawAtlasCell(mm, (cell.kind == apfa::OWT_MOUNTAIN_SNOW) ? 10 : 9, dx, dy);
            } else if (cell.kind == apfa::OWT_SAND && !cell.hasRoad && lmask == 15) {
                uint32_t h = apfa::owHash2(tx, ty, seed ^ 0xCA07u);
                if ((h % 19u) == 0u) drawAtlasCell(13, 0, dx, dy);
                else if ((h % 29u) == 0u) drawAtlasCell(14, 0, dx, dy);
                else if ((h % 5u) == 0u) {
                    // Subtle wind-swept dune ripple & sandstone speck to break up tile repetition
                    int ox = 2 + (int)((h >> 4) % 6u);
                    int oy = 3 + (int)((h >> 8) % 9u);
                    int len = 5 + (int)((h >> 12) % 4u);
                    DrawRectangle((int)dx + ox, (int)dy + oy, len, 1, Color{ 238, 214, 152, 95 });
                    DrawRectangle((int)dx + ox + 1, (int)dy + oy + 1, len - 1, 1, Color{ 168, 134, 78, 75 });
                }
            } else if (cell.kind == apfa::OWT_SNOW && !cell.hasRoad && lmask == 15) {
                uint32_t h = apfa::owHash2(tx, ty, seed ^ 0x5A0Fu);
                if ((h % 5u) == 0u) {
                    // Subtle pale-blue snowdrift arc & frost glint so wide tundra never looks flat
                    int ox = 2 + (int)((h >> 4) % 6u);
                    int oy = 4 + (int)((h >> 8) % 8u);
                    int len = 4 + (int)((h >> 12) % 5u);
                    DrawRectangle((int)dx + ox, (int)dy + oy, len, 1, Color{ 168, 194, 224, 95 });
                    DrawRectangle((int)dx + ox + 1, (int)dy + oy - 1, len - 2, 1, Color{ 246, 252, 255, 110 });
                } else if ((h % 13u) == 0u) {
                    int ox = 3 + (int)((h >> 5) % 10u);
                    int oy = 3 + (int)((h >> 9) % 10u);
                    DrawRectangle((int)dx + ox, (int)dy + oy, 2, 1, Color{ 255, 255, 255, 130 });
                }
            }

            // Viaduct Bridges and Mountain Tunnels/Passes
            if (cell.kind == apfa::OWT_BRIDGE_H) {
                drawAtlasCell(8, 0, dx, dy);
            } else if (cell.kind == apfa::OWT_BRIDGE_V) {
                drawAtlasCell(9, 0, dx, dy);
            } else if (cell.kind == apfa::OWT_PASS_V) {
                drawAtlasCell(10, 0, dx, dy);
            } else if (cell.kind == apfa::OWT_PASS_H) {
                drawAtlasCell(11, 0, dx, dy);
            }

            // Highway roads: asphalt, apex kerbs, centerline dashes, and soft corner lamp glow
            if (cell.hasRoad && !apfa::owIsWater(cell.kind) &&
                cell.kind != apfa::OWT_BRIDGE_H && cell.kind != apfa::OWT_BRIDGE_V &&
                cell.kind != apfa::OWT_PASS_H && cell.kind != apfa::OWT_PASS_V) {
                int rmask = 0;
                if (apfa::owSampleTile(seed, tx, ty - 1).hasRoad) rmask |= 1;
                if (apfa::owSampleTile(seed, tx + 1, ty).hasRoad) rmask |= 2;
                if (apfa::owSampleTile(seed, tx, ty + 1).hasRoad) rmask |= 4;
                if (apfa::owSampleTile(seed, tx - 1, ty).hasRoad) rmask |= 8;
                drawAtlasCell(rmask, 15, dx, dy);

                // Red & cream FIA apex kerbs along non-road boundaries
                // Clean corner-only FIA apex kerbs on turns (hairpins pop like Ridge Racer
                // without zig-zagging red/white candy-cane around every straight tile!)
                bool isCorner = (rmask == 3 || rmask == 6 || rmask == 9 || rmask == 12);
                if (isCorner) {
                    const Color kRed  { 208, 46, 42, 225 };
                    const Color kWhite{ 238, 236, 228, 225 };
                    if (!(rmask & 1)) {
                        for (int s = 0; s < 16; s += 4)
                            DrawRectangle((int)dx + s, (int)dy, 4, 2, ((tx * 4 + s / 4) & 1) ? kRed : kWhite);
                    }
                    if (!(rmask & 4)) {
                        for (int s = 0; s < 16; s += 4)
                            DrawRectangle((int)dx + s, (int)dy + 14, 4, 2, ((tx * 4 + s / 4) & 1) ? kWhite : kRed);
                    }
                    if (!(rmask & 8)) {
                        for (int s = 0; s < 16; s += 4)
                            DrawRectangle((int)dx, (int)dy + s, 2, 4, ((ty * 4 + s / 4) & 1) ? kRed : kWhite);
                    }
                    if (!(rmask & 2)) {
                        for (int s = 0; s < 16; s += 4)
                            DrawRectangle((int)dx + 14, (int)dy + s, 2, 4, ((ty * 4 + s / 4) & 1) ? kWhite : kRed);
                    }
                }

                // Crisp dashed sodium-amber highway centerline
                if ((rmask & 5) == 5 && (ty & 1) == 0)
                    DrawRectangle((int)dx + 7, (int)dy + 3, 2, 8, Color{ 244, 198, 96, 190 });
                if ((rmask & 10) == 10 && (tx & 1) == 0)
                    DrawRectangle((int)dx + 3, (int)dy + 7, 8, 2, Color{ 244, 198, 96, 190 });

            }
        }
    }
}

void worldDrawOverworld() {
    ClearBackground(Color{ 4, 6, 14, 255 });

    int x0 = (int)floorf(g.camX / TILE) - 2;
    int y0 = (int)floorf(g.camY / TILE) - 2;
    int x1 = (int)ceilf((g.camX + (float)g.vw) / TILE) + 2;
    int y1 = (int)ceilf((g.camY + (float)g.vh) / TILE) + 2;
    worldDrawGroundTiles(x0, y0, x1, y1);

    // Pass 2: Y-Sorted Miniature Site Icons + The Machine / Ferry
    // Cached variant: never builds a continent mid-frame; an icon that misses
    // a not-yet-resident continent appears the frame the prefetch lands.
    std::vector<apfa::OwSiteInfo> sites;
    apfa::owSitesInRectCached(activeSeed(), x0 - 2, y0 - 2, x1 + 2, y1 + 2, sites);

    struct OwDraw { float sortY; int kind; int idx; };
    std::vector<OwDraw> list;
    list.reserve(sites.size() + 4);
    for (int i = 0; i < (int)sites.size(); ++i)
        list.push_back({ (float)(sites[i].ty + 1) * TILE, 0, i });
    const bool combatLive = duncombatSession();
    if (combatLive) {
        for (int slot = 0; slot < 3; ++slot) {
            if (!heroJoined(slot)) continue;
            list.push_back({ duncombatHeroSortY(slot), 2, slot });
        }
        for (int i = 0; i < duncombatFoeCount(); ++i)
            list.push_back({ duncombatFoeSortY(i), 3, i });
    } else {
        list.push_back({ (g.py + 0.35f) * TILE, 1, 0 });
    }

    std::stable_sort(list.begin(), list.end(),
                     [](const OwDraw& a, const OwDraw& b) { return a.sortY < b.sortY; });

    // Use the exact same pixel-snapped camera as worldDrawGroundTiles so site icons
    // never drift or float ±1px relative to ground tiles while moving.
    const float camXi = floorf(g.camX + 0.5f);
    const float camYi = floorf(g.camY + 0.5f);

    for (const auto& it : list) {
        if (it.kind == 0) {
            const auto& s = sites[it.idx];
            float cx = ((float)s.tx + 0.5f) * TILE - camXi;
            float fy = (float)((s.ty + 1) * TILE) - camYi;
            if (s.type == apfa::OWS_MANSION) {
                int x = (int)cx, y = (int)fy;
                DrawEllipse(x, y - 1, 9, 2, Fade(BLACK, 0.34f));
                DrawRectangle(x - 7, y - 10, 14, 9, Color{ 147, 142, 139, 255 });
                DrawTriangle({(float)x - 9, (float)y - 10}, {(float)x + 9, (float)y - 10},
                             {(float)x, (float)y - 18}, Color{ 62, 72, 88, 255 });
                DrawRectangle(x - 5, y - 8, 3, 3, Color{ 224, 205, 145, 255 });
                DrawRectangle(x + 2, y - 8, 3, 3, Color{ 224, 205, 145, 255 });
                DrawRectangle(x - 1, y - 5, 3, 4, Color{ 65, 53, 55, 255 });
                float dx = g.px - (s.tx + 0.5f), dy = g.py - (s.ty + 0.5f);
                if (dx * dx + dy * dy < 5.5f * 5.5f)
                    drawWorldLabel(s.name.c_str(), cx, fy - 32.0f, Color{ 255, 195, 165, 255 }, 8);
                continue;
            }
            if (s.type == apfa::OWS_HOT_SPRING) {
                DrawEllipse((int)cx, (int)fy - 5, 8, 5, Color{ 110, 104, 84, 255 });
                DrawEllipse((int)cx, (int)fy - 6, 6, 3, Color{ 88, 182, 207, 255 });
                DrawRectangle((int)cx - 2, (int)fy - 13, 1, 3, Color{ 228, 240, 234, 255 });
                DrawRectangle((int)cx + 2, (int)fy - 15, 1, 4, Color{ 228, 240, 234, 255 });
                float dx = g.px - (s.tx + 0.5f), dy = g.py - (s.ty + 0.5f);
                if (dx * dx + dy * dy < 5.5f * 5.5f)
                    drawWorldLabel(s.name.c_str(), cx, fy - 29.0f, Color{ 195, 235, 245, 255 }, 8);
                continue;
            }
            Texture2D* tex = siteIconTexture(s);
            if (!tex || tex->id == 0) continue;
            // Warm sodium flood pool under paddock/checkpoint sites at night
            DrawEllipse((int)cx, (int)fy - 1, (float)tex->width * 0.42f, 2.5f, Fade(BLACK, 0.34f));
            DrawTexturePro(*tex, { 0, 0, (float)tex->width, (float)tex->height },
                           { floorf(cx - (float)tex->width * 0.5f), floorf(fy - (float)tex->height),
                             (float)tex->width, (float)tex->height },
                           { 0, 0 }, 0.0f, Color{ 238, 242, 250, 255 });

            float pdx = g.px - ((float)s.tx + 0.5f);
            float pdy = g.py - ((float)s.ty + 0.5f);
            if (pdx * pdx + pdy * pdy < 5.5f * 5.5f) {
                // Leave a clean 4px breathing gap above the roof top (label box spans [y-2, y+10]).
                drawWorldLabel(s.name.c_str(), cx, fy - (float)tex->height - 14.0f,
                               apfa::owIsSettlement(s.type) ? Color{ 255, 240, 175, 255 }
                                                            : Color{ 255, 195, 165, 255 }, 8);
            }
        } else if (it.kind == 2) {
            duncombatDrawHero(it.idx, camXi, camYi);
        } else if (it.kind == 3) {
            duncombatDrawFoe(it.idx, camXi, camYi);
        } else {
            float cx = floorf(g.px * TILE) - camXi;
            float fy = floorf((g.py + 0.35f) * TILE) - camYi;
            if (g.onShip && g.assets.boat.id != 0) {
                float bob = sinf(g.totalTime * 3.4f) * 1.4f;
                DrawEllipse((int)cx, (int)(fy + 1), 9.0f, 3.5f, Fade(Color{ 180, 225, 255, 255 }, 0.40f));
                // boat.png is a 3-row (72x96) sheet: row 0 = South, row 1 = North, row 2 = East (flip X for West).
                int maxCols = std::max(1, g.assets.boat.width / 24);
                int maxRows = std::max(1, g.assets.boat.height / 32);
                int row = (g.facing == 0) ? 0 : (g.facing == 1 ? 1 : 2);
                row = std::max(0, std::min(maxRows - 1, row));
                int frame = g.moving ? (((int)(g.walkAnimT * 5.0f)) % maxCols) : std::min(1, maxCols - 1);
                Rectangle src{ (float)(frame * 24), (float)(row * 32), 24.0f, 32.0f };
                if (g.facing == 2 && g.sideFlip) src.width = -24.0f;
                Rectangle dst{ floorf(cx - 11.0f), floorf(fy - 25.0f + bob), 22.0f, 28.0f };
                DrawTexturePro(g.assets.boat, src, dst, { 0, 0 }, 0.0f, Color{ 214, 224, 242, 255 });
            } else {
                // On highway roads/bridges/passes, drive the car with headlights & taillights;
                // off-road, walk on foot.
                auto here = apfa::owSampleTile(activeSeed(), (int)floorf(g.px), (int)floorf(g.py));
                bool onHighway = here.hasRoad ||
                                 here.kind == apfa::OWT_BRIDGE_H || here.kind == apfa::OWT_BRIDGE_V ||
                                 here.kind == apfa::OWT_PASS_H || here.kind == apfa::OWT_PASS_V;
                static const int kCarForKlass[KLASS_COUNT] = { 3, 1, 2, 0, 4, 5 };
                int klass = std::max(0, std::min((int)KLASS_COUNT - 1, g.party[0].klass));
                int carIdx = kCarForKlass[klass];
                Texture2D& carTex = g.assets.car[carIdx];
                if (onHighway && carTex.id != 0) {
                    float angle = (g.facing == 1) ? 0.0f
                                : (g.facing == 0) ? 180.0f
                                : (g.sideFlip ? 270.0f : 90.0f);
                    float carY = floorf(fy - 5.0f);
                    // Soft layered radial headlight pools cutting ahead (no flat giant triangle!)
                    // Crisp crimson taillight glow behind

                    float dw = 14.0f, dh = 24.0f;
                    DrawEllipse((int)cx, (int)carY + 2, 7.5f, 3.5f, Fade(BLACK, 0.48f));
                    DrawTexturePro(carTex, { 0, 0, (float)carTex.width, (float)carTex.height },
                                   { floorf(cx), carY, dw, dh },
                                   { dw * 0.5f, dh * 0.5f }, angle, WHITE);
                } else {
                    int frame = g.moving ? (1 + ((int)(g.walkAnimT * 7.0f) & 1)) : 0;
                    DrawEllipse((int)cx, (int)fy - 1, 5.2f, 2.4f, Fade(BLACK, 0.36f));
                    float dw = 19.0f, dh = 25.0f;
                    drawHeroWalkSprite(g.party[0], g.facing, frame,
                                       { floorf(cx - dw * 0.5f), floorf(fy - dh), dw, dh },
                                       g.facing == 2 && g.sideFlip,
                                       Color{ 238, 242, 252, 255 });
                }
            }
        }
    }

    drawClickFlash();
    drawBlockedPulse();

    if (duncombatSession()) duncombatDrawOverlay(camXi, camYi);
    duncombatDrawHud();

    // Pass 3: [M] Night Highway Navigation Map Overlay when toggled
    if (g.travelMap) {
        worldDrawOverviewMap();
    }
}

void worldDrawOverviewMap() {
    uint32_t seed = activeSeed();
    const int mapCols = 112;
    const int mapRows = 64;
    const int cellPx = 2;
    const int mapW = mapCols * cellPx; // 224
    const int mapH = mapRows * cellPx; // 128
    const float panelW = (float)mapW + 24.0f;
    const float panelH = (float)mapH + 54.0f;
    const float px0 = floorf(((float)g.vw - panelW) * 0.5f);
    const float py0 = floorf(((float)g.vh - panelH) * 0.5f);

    DrawRectangle(0, 0, g.vw, g.vh, Fade(UiCol::GUTTER, 0.65f));
    drawWindow({ px0, py0, panelW, panelH }, true);
    drawTextCentered(g.onShip ? "SEA CHART" : "WORLD MAP",
                     px0 + panelW * 0.5f, py0 + 8.0f, Color{ 255, 232, 150, 255 }, 8);

    const float ox = px0 + 12.0f;
    const float oy = py0 + 21.0f;
    const float wxPos = g.px;
    const float wyPos = g.py;
    const int centerTx = (int)floorf(wxPos);
    const int centerTy = (int)floorf(wyPos);
    const int startTx = centerTx - mapCols / 2;
    const int startTy = centerTy - mapRows / 2;

    // The window cannot move while the map is open (input only closes it), so
    // the 7k-tile raster, the site list and the region label are built once
    // per open instead of every frame.
    struct OverviewCache {
        uint32_t seed = 0;
        int startTx = 0, startTy = 0;
        std::vector<std::uint8_t> kind;   // OwTileKind per cell
        std::vector<std::uint8_t> road;
        std::vector<apfa::OwSiteInfo> sites;
        std::string region;
        bool regionNamed = false;
        bool valid = false;
    };
    static OverviewCache cache;
    if (!cache.valid || cache.seed != seed ||
        cache.startTx != startTx || cache.startTy != startTy) {
        cache.valid = true;
        cache.seed = seed;
        cache.startTx = startTx;
        cache.startTy = startTy;
        cache.kind.resize((size_t)mapCols * mapRows);
        cache.road.resize((size_t)mapCols * mapRows);
        for (int r = 0; r < mapRows; ++r) {
            for (int c = 0; c < mapCols; ++c) {
                auto cell = apfa::owSampleTile(seed, startTx + c, startTy + r);
                cache.kind[(size_t)r * mapCols + c] = (std::uint8_t)cell.kind;
                cache.road[(size_t)r * mapCols + c] = cell.hasRoad ? 1 : 0;
            }
        }
        cache.sites.clear();
        apfa::owSitesInRectCached(seed, startTx, startTy,
                                  startTx + mapCols - 1, startTy + mapRows - 1, cache.sites);
        cache.regionNamed = apfa::owRegionTitleCached(seed, centerTx, centerTy, cache.region);
    }
    if (!cache.regionNamed)
        cache.regionNamed = apfa::owRegionTitleCached(seed, centerTx, centerTy, cache.region);

    DrawRectangleLines((int)ox - 2, (int)oy - 2, mapW + 4, mapH + 4, UiCol::GUTTER);
    DrawRectangleLines((int)ox - 1, (int)oy - 1, mapW + 2, mapH + 2, UiCol::BRONZE);
    for (int r = 0; r < mapRows; ++r) {
        for (int c = 0; c < mapCols; ++c) {
            auto kind = (apfa::OwTileKind)cache.kind[(size_t)r * mapCols + c];
            Color col{ 18, 28, 22, 255 };
            switch (kind) {
                case apfa::OWT_DEEP_SEA:      col = Color{ 16, 40, 112, 255 }; break;
                case apfa::OWT_SEA:           col = Color{ 32, 76, 168, 255 }; break;
                case apfa::OWT_GRASS:         col = Color{ 54, 128, 62, 255 }; break;
                case apfa::OWT_FOREST_LEAF:
                case apfa::OWT_FOREST_PINE:   col = Color{ 28, 86, 42, 255 }; break;
                case apfa::OWT_SAND:          col = Color{ 196, 168, 104, 255 }; break;
                case apfa::OWT_SNOW:          col = Color{ 204, 218, 238, 255 }; break;
                case apfa::OWT_FOREST_SNOW:   col = Color{ 126, 162, 192, 255 }; break;
                case apfa::OWT_SWAMP:         col = Color{ 44, 84, 72, 255 }; break;
                case apfa::OWT_MOUNTAIN:      col = Color{ 128, 102, 78, 255 }; break;
                case apfa::OWT_MOUNTAIN_SNOW: col = Color{ 176, 186, 206, 255 }; break;
                case apfa::OWT_BRIDGE_H:
                case apfa::OWT_BRIDGE_V:      col = Color{ 180, 164, 132, 255 }; break;
                case apfa::OWT_PASS_H:
                case apfa::OWT_PASS_V:        col = Color{ 176, 154, 124, 255 }; break;
                default: break;
            }
            if (cache.road[(size_t)r * mapCols + c] && !apfa::owIsWater(kind))
                col = Color{ 222, 198, 138, 255 };
            DrawRectangle((int)(ox + c * cellPx), (int)(oy + r * cellPx), cellPx, cellPx, col);
        }
    }

    // Draw sites on the overview map
    const std::vector<apfa::OwSiteInfo>& sites = cache.sites;
    for (const auto& s : sites) {
        if (s.tx < startTx || s.tx >= startTx + mapCols || s.ty < startTy || s.ty >= startTy + mapRows) continue;
        int sx = (int)(ox + (s.tx - startTx) * cellPx + 1);
        int sy = (int)(oy + (s.ty - startTy) * cellPx + 1);
        if (s.type == apfa::OWS_MANSION || s.type == apfa::OWS_HOT_SPRING || s.type == apfa::OWS_HARBOR) continue;
        if (apfa::owIsSettlement(s.type)) {
            Color c = (s.type == apfa::OWS_CITY || s.isStartTown)
                    ? Color{ 255, 224, 96, 255 } : Color{ 255, 194, 112, 255 };
            DrawRectangle(sx - 2, sy - 2, 5, 5, Color{ 20, 16, 12, 255 });
            DrawRectangle(sx - 1, sy - 1, 3, 3, c);
        } else {
            DrawRectangle(sx - 1, sy - 1, 4, 4, Color{ 22, 12, 14, 255 });
            DrawRectangle(sx, sy, 2, 2, Color{ 235, 92, 92, 255 });
        }
    }

    // Draw these last so their distinctive markers remain visible among sites.
    for (const auto& s : sites) {
        if (s.type != apfa::OWS_MANSION && s.type != apfa::OWS_HOT_SPRING && s.type != apfa::OWS_HARBOR) continue;
        if (s.tx < startTx || s.tx >= startTx + mapCols || s.ty < startTy || s.ty >= startTy + mapRows) continue;
        int sx = (int)(ox + (s.tx - startTx) * cellPx + 1);
        int sy = (int)(oy + (s.ty - startTy) * cellPx + 1);
        Color c = s.type == apfa::OWS_MANSION ? Color{ 218, 145, 245, 255 }
                : s.type == apfa::OWS_HARBOR  ? Color{ 90, 150, 255, 255 }
                                              : Color{ 100, 235, 245, 255 };
        DrawRectangle(sx - 3, sy - 3, 7, 7, Color{ 20, 16, 24, 255 });
        DrawRectangle(sx - 2, sy - 2, 5, 5, c);
    }

    // Blinking player marker at center
    int hx = (int)(ox + (centerTx - startTx) * cellPx + 1);
    int hy = (int)(oy + (centerTy - startTy) * cellPx + 1);
    bool blink = ((int)(g.totalTime * 4.5f) & 1) == 0;
    DrawRectangle(hx - 2, hy - 2, 5, 5, BLACK);
    DrawRectangle(hx - 1, hy - 1, 3, 3, blink ? WHITE : Color{ 120, 230, 255, 255 });

    // Legend bar — swatches laid out from measured text widths so labels never
    // collide; the region name gets its own row beneath (it can be long).
    float ly = oy + (float)mapH + 6.0f;
    float lx = ox + 4.0f;
    auto legendItem = [&](Color swatch, const char* label) {
        DrawRectangle((int)lx, (int)ly + 2, 5, 5, swatch);
        drawText(label, lx + 9.0f, ly, Color{ 235, 232, 215, 255 }, 8);
        lx += 9.0f + measureText(label, 8).x + 16.0f;
    };
    legendItem(Color{ 255, 224, 96, 255 }, "Town");
    legendItem(Color{ 235, 92, 92, 255 }, "Dungeon");
    legendItem(WHITE, "You");
    ly += 13.0f;
    lx = ox + 4.0f;
    legendItem(Color{ 218, 145, 245, 255 }, "Mansion");
    legendItem(Color{ 100, 235, 245, 255 }, "Spring");
    legendItem(Color{ 90, 150, 255, 255 }, "Harbor");

    if (cache.regionNamed) {
        float regionX = ox + (float)mapW - measureText(cache.region.c_str(), 8).x - 2;
        if (regionX >= lx - 12.0f)
            drawText(cache.region.c_str(), regionX, ly, Color{ 180, 220, 255, 255 }, 8);
    }
}

// ================================================================ Legacy compat helpers
SurveyTerrain worldSurveyTerrain(int tx, int ty) {
    SurveyTerrain st;
    uint32_t seed = activeSeed();
    auto t = apfa::owSampleTile(seed, tx, ty);
    st.terrain = toLegacyTerrain(t.kind);
    st.water = apfa::owIsWater(t.kind);
    st.deep = (t.kind == apfa::OWT_DEEP_SEA);
    st.crag = apfa::owIsMountain(t.kind);
    st.forest = (t.kind == apfa::OWT_FOREST_LEAF || t.kind == apfa::OWT_FOREST_PINE || t.kind == apfa::OWT_FOREST_SNOW);
    st.sand = (t.kind == apfa::OWT_SAND);
    st.swamp = (t.kind == apfa::OWT_SWAMP);
    st.road = t.hasRoad;
    if (t.kind == apfa::OWT_SAND) st.biome = BI_DUNES;
    else if (t.kind == apfa::OWT_SNOW || t.kind == apfa::OWT_FOREST_SNOW || t.kind == apfa::OWT_MOUNTAIN_SNOW) st.biome = BI_FROST;
    else if (t.kind == apfa::OWT_SWAMP) st.biome = BI_FEN;
    else if (t.kind == apfa::OWT_PASS_H || t.kind == apfa::OWT_PASS_V || st.crag) st.biome = BI_HEATH;
    else if (t.kind == apfa::OWT_FOREST_LEAF &&
             apfa::owFbm((float)tx * 0.032f + 11.0f, (float)ty * 0.032f - 7.0f, seed ^ 0xA4BE5u, 3) > 0.56f)
        st.biome = BI_AMBER;
    else if (st.forest) st.biome = BI_FOREST;
    else {
        bool nearMtn = false;
        for (int dy = -2; dy <= 2 && !nearMtn; ++dy)
            for (int dx = -2; dx <= 2; ++dx)
                if (apfa::owIsMountain(apfa::owSampleTile(seed, tx + dx, ty + dy).kind)) { nearMtn = true; break; }
        st.biome = nearMtn ? BI_HEATH : BI_MEADOW;
    }
    st.elevation = st.water ? -0.3f : (st.crag ? 0.9f : 0.4f);
    return st;
}

bool worldNearSpecialSite(int tx, int ty) {
    apfa::OwSiteInfo s;
    return apfa::owNearestSite(activeSeed(), tx, ty, 3, s);
}

int worldTrailAt(int tx, int ty) {
    return apfa::owSampleTile(activeSeed(), tx, ty).hasRoad ? 1 : 0;
}

std::string compassHint(float fromX, float fromY, float toX, float toY) {
    float dx = toX - fromX, dy = toY - fromY;
    float d = std::sqrt(dx * dx + dy * dy);
    if (d < 2.0f) return "right here";
    std::string dir;
    if (dy < -2.0f) dir += "north";
    else if (dy > 2.0f) dir += "south";
    if (dx < -2.0f) dir += (dir.empty() ? "west" : "-west");
    else if (dx > 2.0f) dir += (dir.empty() ? "east" : "-east");
    if (dir.empty()) dir = "nearby";
    return dir;
}

int buildingDoorTx(const Building& b) { return b.tx; }
int buildingDoorTy(const Building& b) { return b.ty + 1; }

int tileAt(int tx, int ty) {
    return static_cast<int>(apfa::owSampleTile(activeSeed(), tx, ty).kind);
}

bool isTileSolid(int tx, int ty) {
    return !worldTileWalkable(tx, ty);
}

void ensureChunksAround(int tx, int ty) {
    (void)apfa::owSampleTile(activeSeed(), tx, ty);
}

void updateWorldStreaming(float dt) {
    (void)dt;
}
