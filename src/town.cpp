// town.cpp — real bounded, walled Lufia II-style procedural towns (MODE_TOWN).
//
// Stepping onto any town/hamlet/city icon on the overworld enters MODE_TOWN,
// generating the town deterministically from (g.worldSeed, owTx, owTy).
// Walking through any building doorway enters MODE_ROOM (and returns to the
// exact town doorstep). Walking out any open town gate returns to MODE_OVERWORLD.
#include "town.hpp"
#include "dungeon_combat.hpp"
#include "game.hpp"
#include "overworld_gen.hpp"
#include "town_gen.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

struct LiveTownNpc {
    apfa::TownNpcSpec spec;
    float x = 0.0f, y = 0.0f;       // tile units (tile center)
    float homeX = 0.0f, homeY = 0.0f;
    float vx = 0.0f, vy = 0.0f;
    float thinkT = 1.0f;
    float animT = 0.0f;
    int facing = 0;                 // 0=down, 1=up, 2=side
    bool sideFlip = false;
    bool moving = false;
    int npcSprite = NS_VILLAGER0;
    int faceId = FACE_VILLAGER0;
    int heroKlassSprite = -1;       // >= 0 draws g.assets.heroWalk[heroKlassSprite] (legacy solo save)
    bool isTutorialGuide = false;   // Guide Mara in Elmswick south square (3-hero custom party tutorial)
};

struct TownState {
    bool active = false;
    apfa::TownDef def;
    std::vector<LiveTownNpc> npcs;
    float gateDebounce = 0.0f;
    float doorDebounce = 0.0f;
    float npcPushT = 0.0f;
    std::string promptBuf;
};

static TownState sTown;

static void texFootT(Texture2D t, float cx, float footY, Color tint = WHITE, float scale = 1.0f) {
    if (t.id == 0) return;
    DrawTexturePro(t, { 0, 0, (float)t.width, (float)t.height },
                   { floorf(cx - t.width * scale * 0.5f), floorf(footY - t.height * scale),
                     (float)t.width * scale, (float)t.height * scale },
                   { 0, 0 }, 0.0f, tint);
}

static void drawCharT(Texture2D& sheet, int row, int frame, float cx, float footY, bool flip, Color tint = WHITE) {
    if (sheet.id == 0) return;
    int cols = sheet.width / 24;
    int rows = sheet.height / 32;
    if (cols < 3 || rows < 1) return;
    row = std::max(0, std::min(rows - 1, row));
    frame = std::max(0, std::min(2, frame));
    Rectangle src{ (float)(frame * 24), (float)(row * 32), 24, 32 };
    if (flip) src.width = -24;
    Rectangle dst{ floorf(cx - 12.0f), floorf(footY - 32.0f), 24, 32 };
    DrawTexturePro(sheet, src, dst, { 0, 0 }, 0.0f, tint);
}

static void mapNpcVisuals(const apfa::TownNpcSpec& sp, int& outSprite, int& outFace) {
    switch (sp.archetype) {
        case apfa::TNPC_GUARD:    outSprite = NS_GUARD;    outFace = FACE_GUARD; break;
        case apfa::TNPC_ELDER:    outSprite = NS_ELDER;    outFace = FACE_ELDER; break;
        case apfa::TNPC_FARMER:   outSprite = NS_FARMER;   outFace = FACE_VILLAGER1; break;
        case apfa::TNPC_CHILD:    outSprite = NS_CHILD;    outFace = FACE_CHILD; break;
        case apfa::TNPC_MERCHANT: outSprite = NS_MERCHANT; outFace = FACE_SHOPKEEPER; break;
        case apfa::TNPC_FERRYMAN: outSprite = NS_FERRYMAN; outFace = FACE_RANGER; break;
        case apfa::TNPC_ANIMAL:
            outSprite = (sp.spriteVariant % 3 == 0) ? NS_DOG
                      : (sp.spriteVariant % 3 == 1 ? NS_CAT : NS_CHICKEN);
            outFace = FACE_DOG;
            break;
        default: {
            int v = sp.spriteVariant & 3;
            outSprite = NS_VILLAGER0 + v;
            outFace = FACE_VILLAGER0 + v;
            break;
        }
    }
}

// Mirror TownDef's buildings into g.village so room.cpp's enterBuilding() works
// transparently for EVERY building in EVERY generated town across the world.
static void syncLegacyVillageFromTown(const apfa::TownDef& t) {
    g.village = Village{};
    g.village.valid = true;
    g.village.seed = t.townSeed;
    g.village.name = t.name;
    g.village.cx = t.w / 2;
    g.village.cy = t.h / 2;
    g.village.startVillage = t.isStartTown;
    g.village.buildings.clear();
    for (const auto& tb : t.buildings) {
        Building b;
        b.kind = static_cast<int>(tb.kind);
        b.tx = tb.tx;
        b.ty = tb.ty;
        b.w = tb.w;
        b.h = tb.h;
        b.sprite = static_cast<int>(tb.kind);
        g.village.buildings.push_back(b);
    }
    g.villageLoaded = true;
}

static void populateTownNpcs(const apfa::TownDef& t) {
    sTown.npcs.clear();
    for (const auto& sp : t.npcs) {
        LiveTownNpc ln;
        ln.spec = sp;
        ln.x = sp.tx + 0.5f;
        ln.y = sp.ty + 0.5f;
        ln.homeX = ln.x;
        ln.homeY = ln.y;
        ln.thinkT = 1.2f + (float)(apfa::owHash2(sp.tx, sp.ty, t.townSeed) % 30u) * 0.12f;
        mapNpcVisuals(sp, ln.npcSprite, ln.faceId);
        sTown.npcs.push_back(ln);
    }

    // Act 1 welcome NPC right near Elmswick's south approach square
    // (guaranteed walkable, non-chokepoint, never blocking gates).
    // - Full 3-hero custom party (partyMask == 0x7): Guide Mara gives build-aware tips,
    //   a starter supply kit, and an optional safe paddock warm-up spar.
    // - Legacy solo saves (!heroJoined(2)): Pip waits to be recruited as before.
    if (t.isStartTown && (!heroJoined(2) || (heroJoined(1) && heroJoined(2)))) {
        int anchorX = t.spawnTx, anchorY = t.spawnTy;
        for (const auto& gt : t.gates) {
            if (gt.dir == 2) { anchorX = gt.spawnTx + 2; anchorY = gt.spawnTy - 4; break; }
        }
        int bestX = -1, bestY = -1;
        auto tileFree = [&](int tx, int ty) {
            if (!apfa::townInBounds(t, tx, ty) || !apfa::townCellWalkable(t, tx, ty)) return false;
            int openN = 0;
            static const int kdx[4] = { 1, -1, 0, 0 }, kdy[4] = { 0, 0, 1, -1 };
            for (int d = 0; d < 4; ++d)
                if (apfa::townInBounds(t, tx + kdx[d], ty + kdy[d]) &&
                    apfa::townCellWalkable(t, tx + kdx[d], ty + kdy[d])) ++openN;
            if (openN < 4) return false;
            for (const auto& b : t.buildings)
                if (abs(tx - b.doorTx) <= 1 && abs(ty - b.doorTy) <= 1) return false;
            for (const auto& e : sTown.npcs)
                if (abs(tx - e.spec.tx) <= 1 && abs(ty - e.spec.ty) <= 1) return false;
            return true;
        };
        for (int rad = 0; rad <= 10 && bestX < 0; ++rad) {
            for (int dy = -rad; dy <= rad && bestX < 0; ++dy) {
                for (int dx = -rad; dx <= rad && bestX < 0; ++dx) {
                    if (abs(dx) != rad && abs(dy) != rad) continue;
                    int tx = anchorX + dx, ty = anchorY + dy;
                    if (tileFree(tx, ty)) { bestX = tx; bestY = ty; }
                }
            }
        }
        if (bestX >= 0) {
            LiveTownNpc guide;
            guide.spec.archetype = apfa::TNPC_VILLAGER;
            guide.spec.tx = bestX;
            guide.spec.ty = bestY;
            guide.spec.questId = -1;
            guide.x = (float)bestX + 0.5f;
            guide.y = (float)bestY + 0.5f;
            guide.homeX = guide.x;
            guide.homeY = guide.y;
            guide.facing = 0;
            if (!heroJoined(2)) {
                guide.spec.id = 0x76500002ull;
                guide.spec.name = heroDisplayName(g.party[2]);
                guide.faceId = FACE_HERO_BASE + 2;
                guide.heroKlassSprite = KLASS_CLERIC;
            } else {
                guide.spec.id = 0x76500003ull;
                guide.spec.name = "Guide Mara";
                guide.npcSprite = NS_RANGER;
                guide.faceId = FACE_RANGER;
                guide.isTutorialGuide = true;
            }
            sTown.npcs.push_back(guide);
        }
    }
}

static void snapTownCamera() {
    if (!sTown.active) return;
    float mapW = (float)(sTown.def.w * TILE);
    float mapH = (float)(sTown.def.h * TILE);
    float targetX = g.px * TILE - (float)g.vw * 0.5f;
    float targetY = g.py * TILE - (float)g.vh * 0.5f;
    if (mapW <= (float)g.vw) g.camX = floorf((mapW - (float)g.vw) * 0.5f);
    else g.camX = std::max(0.0f, std::min(mapW - (float)g.vw, targetX));
    if (mapH <= (float)g.vh) g.camY = floorf((mapH - (float)g.vh) * 0.5f);
    else g.camY = std::max(0.0f, std::min(mapH - (float)g.vh, targetY));
}

static float townBuildingHalfWidthTiles(apfa::TownBuildingKind k) {
    switch (k) {
        case apfa::TB_SHOP:
        case apfa::TB_SMITHY: return 2.75f; // 88px = 5.5 tiles
        case apfa::TB_INN:
        case apfa::TB_MANOR:
        case apfa::TB_TEMPLE: return 3.00f; // 96px = 6.0 tiles
        case apfa::TB_CASTLE: return 3.50f; // 112px = 7.0 tiles
        default:              return 2.50f; // house_0..4: 80px = 5.0 tiles
    }
}

static bool townPosWalkable(float x, float y, float r = 0.28f, bool checkNpcs = true) {
    if (!sTown.active) return false;
    float pts[4][2] = {
        { x - r, y - r * 0.5f },
        { x + r, y - r * 0.5f },
        { x - r, y + r * 0.6f },
        { x + r, y + r * 0.6f }
    };
    for (int i = 0; i < 4; ++i) {
        int tx = (int)floorf(pts[i][0]);
        int ty = (int)floorf(pts[i][1]);
        if (!apfa::townCellWalkable(sTown.def, tx, ty)) return false;
    }
    // Enforce exact visual ground-floor wall width (closes half-tile overhangs on
    // 5.5-tile shop/smithy and 6.0-tile inn/manor/temple sprites drawn centered on b.tx+0.5).
    for (const auto& b : sTown.def.buildings) {
        float halfW = townBuildingHalfWidthTiles(b.kind);
        float minX = (b.tx + 0.5f) - halfW;
        float maxX = (b.tx + 0.5f) + halfW;
        float minY = (float)(b.ty - b.h + 1);
        float maxY = (float)(b.ty + 1);
        if (x + r > minX && x - r < maxX && y + r * 0.6f > minY && y - r * 0.5f < maxY)
            return false;
    }
    if (checkNpcs) {
        for (const auto& n : sTown.npcs) {
            float dx = x - n.x, dy = y - n.y;
            if (dx * dx + dy * dy < 0.42f * 0.42f) return false;
        }
    }
    return true;
}

static std::string compassDir(int dx, int dy) {
    if (dx == 0 && dy == 0) return "here";
    std::string s;
    if (dy < -2) s += "north";
    else if (dy > 2) s += "south";
    if (dx < -2) s += (s.empty() ? "west" : "-west");
    else if (dx > 2) s += (s.empty() ? "east" : "-east");
    if (s.empty()) s = (std::abs(dx) >= std::abs(dy)) ? (dx > 0 ? "east" : "west") : (dy > 0 ? "south" : "north");
    return s;
}

// Pier fishing (not saved): 0 idle, 1 line cast and waiting, 2 rod swinging (click now).
static int sFishPhase = 0;
static float sFishT = 0.0f, sFishWait = 0.0f;
static int sFishTx = 0, sFishTy = 0;

static void talkToTownNpc(LiveTownNpc& n) {
    // Turn NPC to face the hero
    float dx = g.px - n.x, dy = g.py - n.y;
    if (fabsf(dx) > fabsf(dy)) {
        n.facing = 2;
        n.sideFlip = (dx < 0);
    } else {
        n.facing = (dy < 0) ? 1 : 0;
    }
    n.moving = false;
    n.vx = n.vy = 0;

    std::vector<DialogLine> lines;
    DialogAction act = DLG_NONE;
    const auto& t = sTown.def;

    if (n.spec.archetype == apfa::TNPC_ANIMAL) {
        const char* sound = (n.npcSprite == NS_DOG) ? "Woof! *wags tail happily*"
                          : (n.npcSprite == NS_CAT ? "Mrrrow... *blinks slowly in the sun*"
                                                   : "Cluck-cluck!");
        lines.push_back({ n.faceId, n.spec.name, sound });
        g.dialogReturn = MODE_TOWN;
        startDialog(lines, DLG_NONE);
        return;
    }

    // ---- Canon commission givers (questId 100+CQ_*) --------------------------
    // Mother Sella, Ansel, Kerrin, Captain Dreya, Maren, Petra Vale and
    // Tola Renwick are placed by town_gen.cpp in their named
    // towns; this branch is their shared staged dialogue: offer -> active
    // progress -> ready turn-in -> done, paid here in gil and standing.
    if (n.spec.questId >= 100 && n.spec.questId < 100 + apfa::CQ_COUNT) {
        const int qid = n.spec.questId - 100;
        const apfa::CanonQuestDef& def = apfa::canonQuestDef(qid);
        auto& cs = g.canon;
        const apfa::CanonQuestState st = apfa::canonQuestStateOf(cs, qid);
        auto targetHint = [&]() -> std::string {
            static int cQuest = -1;
            static uint32_t cSeed = 0;
            static int cFx = 0, cFy = 0, cTx = 0, cTy = 0;
            static std::string cName;
            static bool cFound = false;
            if (qid != cQuest || g.worldSeed != cSeed || t.owTx != cFx || t.owTy != cFy) {
                cQuest = qid; cSeed = g.worldSeed; cFx = t.owTx; cFy = t.owTy;
                cFound = apfa::canonFindTargetSite(g.worldSeed, t.owTx, t.owTy, qid, cTx, cTy, cName);
            }
            if (cFound) return cName + " lies " + compassDir(cTx - t.owTx, cTy - t.owTy) + ".";
            return "The road is unsurveyed - walk the shore roads to wake it.";
        };
        // The words are written in canon.cpp (canonGiverDialog); this branch
        // only supplies the compass hint and pays out a ready turn-in.
        const bool needHint = (st == apfa::CQS_ACTIVE || st == apfa::CQS_OFFERED) ||
                              (st == apfa::CQS_LOCKED && apfa::canonQuestAcceptable(cs, qid));
        const std::string hint = needHint ? targetHint() : std::string();
        int rewardGil = 0;
        bool sealedWard = false, completed = false, accepted = false;
        const auto clines = apfa::canonGiverDialog(cs, qid, n.faceId, n.spec.name, hint,
                                                   rewardGil, sealedWard, completed, accepted);
        for (const auto& cl : clines)
            lines.push_back({ cl.face, cl.speaker, cl.text });
        if (completed) {
            g.gil += rewardGil;
            g.eventLog.push_back(std::string("Commission complete: ") + def.title);
            g.eventLog.push_back(apfa::canonStoryProgressLine(cs));
            playSoundIf(g.assets.chime);
        } else if (accepted) {
            g.eventLog.push_back(std::string("Commission taken: ") + def.title);
        }
        g.dialogReturn = MODE_TOWN;
        startDialog(lines, DLG_NONE);
        return;
    }

    // ---- Harbor pier seller: fishing rod, then the same launch Skipper Bel charters ----
    if (n.spec.archetype == apfa::TNPC_FERRYMAN && t.layoutStyle == 13) {
        if (itemCount(IT_FISHING_ROD) <= 0) {
            if (g.gil >= 30) {
                lines.push_back({ n.faceId, n.spec.name,
                    "A fishing rod is 30 Gil. Walk out on the pier, click the water, then click again when the rod swings. Sushi, if the sea is kind!" });
                act = DLG_BUY_ROD;
            } else {
                lines.push_back({ n.faceId, n.spec.name,
                    "A fishing rod is 30 Gil. Come back with the coin and fish off my pier." });
            }
        } else if (!g.hasBoat) {
            if (g.gil >= 40) {
                lines.push_back({ n.faceId, n.spec.name,
                    "Need a boat? For 40 Gil the launch is yours. Step onto any coast to set sail!" });
                act = DLG_BUY_BOAT;
            } else {
                lines.push_back({ n.faceId, n.spec.name, "A launch costs 40 Gil. Bring the coin and she's yours." });
            }
        } else {
            lines.push_back({ n.faceId, n.spec.name,
                "Fair winds! Click the water from the pier to fish, and click again when the rod swings." });
        }
        g.dialogReturn = MODE_TOWN;
        startDialog(lines, act);
        return;
    }

    // ---- Elmswick Paddock crew & story NPCs ----------------------------------
    if (t.isStartTown) {
        if (n.isTutorialGuide) {
            auto cave = apfa::owStartCavern(g.worldSeed);
            auto castle = apfa::owBossCastle(g.worldSeed);
            std::string caveDir = compassDir(cave.tx, cave.ty);
            std::string castleDir = compassDir(castle.tx, castle.ty);

            // Inspect the player's actual custom 3-hero build!
            int healerCnt = 0;
            for (int i = 0; i < 3; ++i) {
                int k = g.party[i].klass;
                if (k == KLASS_CLERIC || k == KLASS_PALADIN || k == KLASS_RANGER) ++healerCnt;
            }

            if (!(g.tutorialMask & TUT_MENTOR)) {
                char greet[220];
                std::snprintf(greet, sizeof(greet),
                    "Welcome to Elmswick, %s! Let me inspect your roster: %s, %s, and %s -- nice setup!",
                    heroDisplayName(g.party[0]),
                    klassName(g.party[0].klass),
                    klassName(g.party[1].klass),
                    klassName(g.party[2].klass));
                lines.push_back({ FACE_RANGER, "Guide Mara", greet });

                if (healerCnt == 0) {
                    lines.push_back({ FACE_RANGER, "Guide Mara",
                        "Gutsy build with no healer class! Keep Potions stocked at Mira's shop -- I'll pack 2 bonus Potions for you right now." });
                } else {
                    lines.push_back({ FACE_RANGER, "Guide Mara",
                        "A healer is handy! Use Menu -> Equip to check gear, and click a hero to choose their skills." });
                }
                lines.push_back({ FACE_RANGER, "Guide Mara",
                    "Your crew follows in three slots. Click a hero and choose ROTATE to change who leads." });
                lines.push_back({ FACE_RANGER, "Guide Mara",
                    "Bump an enemy for a basic attack. Each tile you cross or action you take gives enemies a turn." });

                char guide[220];
                std::snprintf(guide, sizeof(guide),
                    "Take this paddock supply kit! Save anytime in Menu -> Options. Talk to Chief Rowan next, or practice %s at Hollow Tunnel.",
                    caveDir.c_str());
                lines.push_back({ FACE_RANGER, "Guide Mara", guide });

                if (!(g.tutorialMask & TUT_SPAR)) {
                    lines.push_back({ FACE_RANGER, "Guide Mara",
                        "Want to test your builds first? Talk to me once more for a safe Lv.1 warm-up spar right here -- free heal after!" });
                }
                g.dialogReturn = MODE_TOWN;
                startDialog(lines, DLG_TUTORIAL_KIT);
                return;
            }

            if (!(g.tutorialMask & TUT_SPAR)) {
                char sparLine[220];
                SpellList sl0 = spellsFor(g.party[0].klass, g.party[0].level);
                const char* sk0 = (sl0.count > 0 && sl0.spells) ? sl0.spells[0].name : "Attack";
                std::snprintf(sparLine, sizeof(sparLine),
                    "Ready to test %s's %s and the crew? Click a hero for SKILL, then pick a target on the map!",
                    heroDisplayName(g.party[0]), sk0);
                lines.push_back({ FACE_RANGER, "Guide Mara", sparLine });
                lines.push_back({ FACE_RANGER, "Guide Mara",
                    "Slime (weak to Fire) and Imp (weak to Holy) entering the paddock ring -- I'll patch everyone up right after!" });
                g.dialogReturn = MODE_TOWN;
                startDialog(lines, DLG_TUTORIAL_SPAR);
                return;
            }

            // Always-available concise refresher once kit & spar are done
            lines.push_back({ FACE_RANGER, "Guide Mara",
                "Move with WASD, arrows or a click. Bump a foe to attack, or click a hero for Attack, Skill, Item and Rotate." });
            lines.push_back({ FACE_RANGER, "Guide Mara",
                "Each tile or action gives enemies a turn. Target highlights show reach; walls can block spells and bows." });
            lines.push_back({ FACE_RANGER, "Guide Mara",
                "Try elemental skills on WEAK! foes. A Hunter Bow reaches 3 tiles; an Elven Bow reaches 4." });
            char nav[220];
            std::snprintf(nav, sizeof(nav),
                "Outside the gates, press [M] for the Travel Map. Hollow Tunnel lies %s; Elm Works Garage waits %s.",
                caveDir.c_str(), castleDir.c_str());
            lines.push_back({ FACE_RANGER, "Guide Mara", nav });
            g.dialogReturn = MODE_TOWN;
            startDialog(lines, DLG_NONE);
            return;
        }
        if (n.heroKlassSprite == KLASS_CLERIC && !heroJoined(2)) {
            auto cave = apfa::owStartCavern(g.worldSeed);
            lines.push_back({ FACE_CLERIC, "Pip",
                "Aldric! Over here! I was blessing the spare tires and icing down the healing tonics." });
            lines.push_back({ FACE_CLERIC, "Pip",
                "Heard someone swiped the Crown of the Works! No way am I letting you solo Route 765 without a pit medic." });
            lines.push_back({ FACE_CLERIC, "Pip",
                "Click me for Heal when fights get spicy, and I'll keep us patched up!" });
            if (!heroJoined(1)) {
                char buf[220];
                std::snprintf(buf, sizeof(buf),
                    "Oh -- Iris already floored it %s toward Hollow Tunnel chasing a transponder ping. Let's catch her before she cooks her radiator!",
                    compassDir(cave.tx, cave.ty).c_str());
                lines.push_back({ FACE_CLERIC, "Pip", buf });
            } else {
                lines.push_back({ FACE_CLERIC, "Pip",
                    "Wait, you ALREADY grabbed Iris from Hollow Tunnel?! Okay, full crew reunited -- slide over, I call shotgun!" });
            }
            g.dialogReturn = MODE_TOWN;
            startDialog(lines, DLG_RECRUIT_PIP);
            return;
        }
        if (n.spec.archetype == apfa::TNPC_ELDER) {
            if (g.quests[QUEST_CROWN].state == QS_DONE) {
                lines.push_back({ FACE_ELDER, "Chief Rowan",
                    "The midnight mountain pass is wide open again. Keep the boost singing through the Last Corner!" });
            } else if (g.bossDefeated || itemCount(IT_CROWN) > 0) {
                lines.push_back({ FACE_ELDER, "Chief Rowan",
                    "You outdrifted the Works Phantom at Elm Works Garage! Elmswick Paddock owes your crew the season!" });
                act = DLG_CROWN_REWARD;
            } else if (g.quests[QUEST_CROWN].state <= QS_OFFERED) {
                char rowanHi[220];
                std::snprintf(rowanHi, sizeof(rowanHi),
                    "Welcome to Elmswick Paddock, %s! The Works Phantom made off with the Crown of the Works up at Elm Works Garage.",
                    heroDisplayName(g.party[0]));
                lines.push_back({ FACE_ELDER, "Chief Rowan", rowanHi });
                if (!heroJoined(2)) {
                    lines.push_back({ FACE_ELDER, "Chief Rowan",
                        "Don't roll out solo! Pick up Pip down by the south square first, then head to Hollow Tunnel where Iris went scouting." });
                } else if (!heroJoined(1)) {
                    auto cave = apfa::owStartCavern(g.worldSeed);
                    char buf[220];
                    std::snprintf(buf, sizeof(buf),
                        "Glad Pip's got your back! Iris blasted off %s to Hollow Tunnel -- team up with her and snag the pass transponder inside.",
                        compassDir(cave.tx, cave.ty).c_str());
                    lines.push_back({ FACE_ELDER, "Chief Rowan", buf });
                } else {
                    lines.push_back({ FACE_ELDER, "Chief Rowan",
                        "Whole three-seat crew back together! Tune up at Mira's Pit Parts and Bram's Works Garage, then take Elm Works Garage flat!" });
                }
                act = DLG_START_QUEST_CROWN;
            } else {
                auto castle = apfa::owBossCastle(g.worldSeed);
                auto cave = apfa::owStartCavern(g.worldSeed);
                char buf[220];
                if (!heroJoined(2)) {
                    std::snprintf(buf, sizeof(buf),
                        "Pip is waiting near the south square with his healer kit. Grab him before rolling %s to Hollow Tunnel!",
                        compassDir(cave.tx, cave.ty).c_str());
                } else if (!heroJoined(1)) {
                    std::snprintf(buf, sizeof(buf),
                        "Iris is still scouting inside Hollow Tunnel to the %s. Meet her there, then Elm Works Garage waits %s.",
                        compassDir(cave.tx, cave.ty).c_str(), compassDir(castle.tx, castle.ty).c_str());
                } else {
                    std::snprintf(buf, sizeof(buf),
                        "Elm Works Garage waits to the %s on the night highway. Hollow Tunnel sits %s if you need track practice first.",
                        compassDir(castle.tx, castle.ty).c_str(), compassDir(cave.tx, cave.ty).c_str());
                }
                lines.push_back({ FACE_ELDER, "Chief Rowan", buf });
            }
            g.dialogReturn = MODE_TOWN;
            startDialog(lines, act);
            return;
        }
        if (n.spec.archetype == apfa::TNPC_FARMER) {
            auto& q = g.quests[QUEST_SLIMES];
            if (q.state == QS_DONE) {
                lines.push_back({ FACE_VILLAGER1, "Tech Hale",
                    "The paddock shoulder is spotless and the tarmac's grippy! Roll east or south down the mountain anytime." });
            } else if (q.state != QS_DONE && (q.progress >= 6 || g.slimesSlain >= 6)) {
                lines.push_back({ FACE_VILLAGER1, "Tech Hale",
                    "You swept six hazards clean off the apron! Here's your track-marshal payout." });
                act = DLG_FINISH_QUEST_SLIMES;
            } else if (q.state <= QS_OFFERED) {
                lines.push_back({ FACE_VILLAGER1, "Tech Hale",
                    "Street hazards off the paddock shoulder have been shredding our soft-compound tires! Clear 6 out on the highway and I'll pay out." });
                act = DLG_START_QUEST_SLIMES;
            } else {
                char buf[160];
                std::snprintf(buf, sizeof(buf),
                    "Track hazards cleared: %d / 6. Head out the paddock gates and sweep the mountain shoulder.",
                    std::min(6, std::max(q.progress, g.slimesSlain)));
                lines.push_back({ FACE_VILLAGER1, "Tech Hale", buf });
            }
            g.dialogReturn = MODE_TOWN;
            startDialog(lines, act);
            return;
        }
        if (n.spec.archetype == apfa::TNPC_VILLAGER && n.spec.questId == QUEST_LOCKET) {
            auto& q = g.quests[QUEST_LOCKET];
            if (q.state == QS_DONE) {
                lines.push_back({ FACE_WOMAN, "Maren",
                    "Thanks again for pulling my split-time token out of the Last Corner!" });
            } else if (g.locketFound || itemCount(IT_LOCKET) > 0) {
                lines.push_back({ FACE_WOMAN, "Maren",
                    "You took the Last Corner flat and brought back Tamsin's split-time token — here's your crew bonus!" });
                act = DLG_FINISH_QUEST_LOCKET;
            } else if (q.state <= QS_OFFERED) {
                auto lk = apfa::owLocketSite(g.worldSeed);
                char buf[220];
                std::snprintf(buf, sizeof(buf),
                    "I dropped my sister Tamsin's split-time token out at the Last Corner, %s of Elmswick Paddock. Could you run out and recover it?",
                    compassDir(lk.tx, lk.ty).c_str());
                lines.push_back({ FACE_WOMAN, "Maren", buf });
                act = DLG_START_QUEST_LOCKET;
            } else {
                auto lk = apfa::owLocketSite(g.worldSeed);
                char buf[200];
                std::snprintf(buf, sizeof(buf),
                    "The Last Corner lies %s of Elmswick Paddock — head out the gates and check your map.",
                    compassDir(lk.tx, lk.ty).c_str());
                lines.push_back({ FACE_WOMAN, "Maren", buf });
            }
            g.dialogReturn = MODE_TOWN;
            startDialog(lines, act);
            return;
        }
        if (n.spec.archetype == apfa::TNPC_VILLAGER && n.spec.questId == QUEST_DEEP) {
            auto& q = g.quests[QUEST_DEEP];
            if (q.state == QS_DONE) {
                lines.push_back({ FACE_VILLAGER2, "Nell",
                    "That Star Metal forged clean! Bram's Works Garage has the deep-forged alloy tier unlocked on the counter now." });
            } else if (itemCount(IT_STAR_METAL) > 0) {
                lines.push_back({ FACE_VILLAGER2, "Nell",
                    "Real Star Metal straight from Hollow Tunnel's deep vault! Bram's forge is hot — take your cut and check our upgraded stock inside!" });
                act = DLG_FINISH_QUEST_DEEP;
            } else if (q.state <= QS_OFFERED) {
                auto cave = apfa::owStartCavern(g.worldSeed);
                char buf[220];
                std::snprintf(buf, sizeof(buf),
                    "Bram's Works Garage needs Star Metal from the deepest vault of Hollow Tunnel, %s of Elmswick Paddock. Bring an ingot and we'll open our custom alloy stock!",
                    compassDir(cave.tx, cave.ty).c_str());
                lines.push_back({ FACE_VILLAGER2, "Nell", buf });
                act = DLG_START_QUEST_DEEP;
            } else {
                auto cave = apfa::owStartCavern(g.worldSeed);
                char buf[200];
                std::snprintf(buf, sizeof(buf),
                    "Star Metal rests in the deepest vault of Hollow Tunnel, %s of Elmswick Paddock.",
                    compassDir(cave.tx, cave.ty).c_str());
                lines.push_back({ FACE_VILLAGER2, "Nell", buf });
            }
            g.dialogReturn = MODE_TOWN;
            startDialog(lines, act);
            return;
        }
        if (n.spec.archetype == apfa::TNPC_FERRYMAN) {
            uint32_t sd = g.worldSeed;
            int nextIsle = 0;
            for (int i = 0; i < TIDE_ISLANDS; ++i) {
                if (!(g.tideMask & (1 << i))) { nextIsle = i; break; }
            }
            auto ti = apfa::owTideIsland(sd, nextIsle);
            std::string tideDir = compassDir(ti.tx, ti.ty);
            if (g.quests[QUEST_TIDE].state != QS_DONE && g.tideFound >= TIDE_ISLANDS) {
                lines.push_back({ FACE_RANGER, "Skipper Bel",
                    "All three bay checkpoints are lit bright across the water! Take this harbour prize for running the full circuit." });
                act = DLG_SAIL_TIDE;
            } else if (g.hasBoat) {
                char buf[240];
                std::snprintf(buf, sizeof(buf),
                    "Harbor launch is fuelled and yours! Step off any coast to sail — next unlit Tidewell (%s) lies %s. Tagged: %d / 3.",
                    ti.name.c_str(), tideDir.c_str(), g.tideFound);
                lines.push_back({ FACE_RANGER, "Skipper Bel", buf });
            } else if (g.gil >= 40) {
                char buf[240];
                std::snprintf(buf, sizeof(buf),
                    "Need a fast crossing to the island Tidewells %s of Elmswick? For 40 Gil I'll charter my launch — step onto any coast to launch!",
                    tideDir.c_str());
                lines.push_back({ FACE_RANGER, "Skipper Bel", buf });
                act = DLG_BUY_BOAT;
            } else {
                char buf[220];
                std::snprintf(buf, sizeof(buf),
                    "Bring 40 Gil and I'll charter my harbor launch so you can sail %s to the three island Tidewells!",
                    tideDir.c_str());
                lines.push_back({ FACE_RANGER, "Skipper Bel", buf });
            }
            g.dialogReturn = MODE_TOWN;
            startDialog(lines, act);
            return;
        }
    }

    // ---- Canon places: their own people speak their own roads ---------------
    if (const apfa::CanonPlaceDef* place = apfa::canonPlaceForName(t.name)) {
        const std::string& tn = t.name;
        const char* line = nullptr;
        char buf[384];
        if (n.spec.archetype == apfa::TNPC_ELDER) {
            std::snprintf(buf, sizeof(buf), "\"%s This is %s. %s Check the board by the gate for the commissions.\"",
                          place->kindLine, tn.c_str(), "");
            line = buf;
        } else if (n.spec.archetype == apfa::TNPC_GUARD) {
            line = (tn == "Barrowgate") ? "\"Gate barred at dusk. Ash-fires beyond it, standing in ranks. Watch beds at the Last Gate Rest.\""
                 : (tn == "Ironhold") ? "\"Two Brothers dead below the Anvil Gate this winter. The seam sings under its seal.\""
                 : (tn == "Emberwatch") ? "\"Eight days by convoy from Stonebridge. Two months in store - count every sack twice.\""
                 : "\"Tier %d outside the gates. Keep a lamp lit and a name unspoken at its wick.\"";
            if (std::string(line).find("%d") != std::string::npos) {
                std::snprintf(buf, sizeof(buf), line, t.dangerTier);
                line = buf;
            }
        } else if (n.spec.archetype == apfa::TNPC_MERCHANT) {
            line = (tn == "Stonebridge") ? "\"Ironvein steel and mint coin. The Toll Loan is audited here - guilders and lanterns both.\""
                 : (tn == "Duskmere") ? "\"Fen lamp-oil, reeds and poultices. The Dimming burns money as well as light.\""
                 : (tn == "Highcrag") ? "\"Ore weighed at Highcrag, work weighed at Ironhold. Royalty in ironmarks.\""
                 : (tn == "Silverford") ? "\"Toll-bridge market. Our boatmen name every sandbar on the Silverflow.\""
                 : (tn == "Ravensbridge") ? "\"Weekly market and the Goldmoon Harvest Fair - the Treasury's richest week.\""
                 : (tn == "Saltmere") ? "\"Salt pans and fish. The Grey Market meets at ebb tide; no ledger names it.\""
                 : (tn == "Emberwatch") ? "\"Ash-steel, brimstone, ash-goat cheese. Everything else rides the eight-day convoy.\""
                 : (tn == "Aurenhold") ? "\"Guilds' Row: horses, steel, wards and blessings. The First Flame burns lower by the month.\""
                 : (tn == "Gullhaven") ? "\"West goods, re-exported - declared and otherwise. Pilots and honest-ish charts.\""
                 : "\"Clay Veil lamps, kiln-fired wicks, and names spoken over every flame.\"";
        } else if (n.spec.archetype == apfa::TNPC_CHILD) {
            line = (place->shore == 0)
                 ? "\"The lantern moths vanished street by street, toward the cut in the Flame's reach. I counted!\""
                 : "\"Forty-three lamps went adrift at the Veil. One burned grey and drifted south, against the current!\"";
        } else {
            std::snprintf(buf, sizeof(buf), "\"%s\"", place->kindLine);
            line = buf;
        }
        lines.push_back({ n.faceId, n.spec.name, line });
        g.dialogReturn = MODE_TOWN;
        startDialog(lines, DLG_NONE);
        return;
    }

    // ---- Procedural Pit Outpost NPCs (geography-aware crew dialogue) --------
    if (n.spec.archetype == apfa::TNPC_ELDER) {
        // Dialogue must never generate a continent inside the frame: a cold
        // 61x61 rect straddling four continents cost ~700 ms. Cached queries
        // answer from resident continents only; an incomplete answer falls
        // back to the generic line below, and the prefetch warms the next talk.
        apfa::OwSiteInfo nearDun, nearTown;
        bool hasD = apfa::owNearestSiteCached(g.worldSeed, t.owTx, t.owTy, 26, nearDun, false, true);
        bool hasT = false;
        std::vector<apfa::OwSiteInfo> nearby;
        apfa::owSitesInRectCached(g.worldSeed, t.owTx - 30, t.owTy - 30, t.owTx + 30, t.owTy + 30, nearby);
        apfa::owPrefetchAround(g.worldSeed, t.owTx, t.owTy);
        int bestD2 = 999999;
        for (const auto& s : nearby) {
            if (!apfa::owIsSettlement(s.type)) continue;
            if (s.tx == t.owTx && s.ty == t.owTy) continue;
            int d2 = (s.tx - t.owTx) * (s.tx - t.owTx) + (s.ty - t.owTy) * (s.ty - t.owTy);
            if (d2 < bestD2) { bestD2 = d2; nearTown = s; hasT = true; }
        }
        char buf[260];
        if (hasD && hasT) {
            std::snprintf(buf, sizeof(buf),
                "Welcome to %s Paddock! Watch the blind apex near %s to the %s. Route %s runs straight toward %s.",
                t.name.c_str(), nearDun.name.c_str(),
                compassDir(nearDun.tx - t.owTx, nearDun.ty - t.owTy).c_str(),
                compassDir(nearTown.tx - t.owTx, nearTown.ty - t.owTy).c_str(),
                nearTown.name.c_str());
        } else {
            std::snprintf(buf, sizeof(buf),
                "Welcome to %s Paddock! Catch your breath at the Lodge and check the Parts Counter before hitting the pass.",
                t.name.c_str());
        }
        lines.push_back({ n.faceId, n.spec.name, buf });
    } else if (n.spec.archetype == apfa::TNPC_GUARD) {
        char buf[200];
        std::snprintf(buf, sizeof(buf),
            "Pit exit gates at %s are green. Mountain sector threat outside the barriers: Tier %d.",
            t.name.c_str(), t.dangerTier);
        lines.push_back({ n.faceId, n.spec.name, buf });
    } else if (n.spec.archetype == apfa::TNPC_MERCHANT) {
        const char* climNote = (t.climate == apfa::OWC_SAND)
            ? "High-temp canyon compounds and desert brake pads move fast out here!"
            : (t.climate == apfa::OWC_SNOW
                ? "Studded cold-weather tires and heavy oil keep machines alive up on the frost ridge!"
                : "Fresh chassis parts off the midnight hauler — step inside the Parts Counter and Garage!");
        lines.push_back({ n.faceId, n.spec.name, climNote });
    } else if (n.spec.archetype == apfa::TNPC_CHILD) {
        lines.push_back({ n.faceId, n.spec.name,
            "I saw pit mechanics stash spare parts crates in the back corners of the paddock wall!" });
    } else {
        static const char* kChatter[4] = {
            "Nothing beats sodium floodlights over wet pit-lane tarmac at 2 AM.",
            "Hit [M] out on the highway to pull up the night route navigation map!",
            "Each garage further up the mountain stocks higher-spec cams and boost alloy than Elmswick.",
            "Splash cold water from the paddock well if your hands are shaking after a tight hairpin."
        };
        int idx = (int)(apfa::owHash2(n.spec.tx, n.spec.ty, t.townSeed) & 3u);
        lines.push_back({ n.faceId, n.spec.name, kChatter[idx] });
    }
    g.dialogReturn = MODE_TOWN;
    startDialog(lines, act);
}

static bool openTownChest(const apfa::TownChest& c) {
    if (g.openedChests.count(c.id)) return false;
    g.openedChests.insert(c.id);
    playSoundIf(g.assets.treasure);
    std::string msg;
    if (c.item >= 0 && c.item < IT_COUNT) {
        int loot = rollLootVariant(c.item);
        addItem(loot, c.amount, true);
        msg = std::string("Found ") + itemDef(loot).name + "!";
    } else {
        g.gil += c.gil;
        msg = "Found " + formatGil(c.gil) + "!";
    }
    pushToast(msg);
    g.dialogReturn = MODE_TOWN;
    startDialog({ { -1, "Parts Crate", msg } }, DLG_NONE);
    return true;
}

static bool townInteractiveProp(const apfa::TownProp& p) {
    return p.kind == apfa::TP_WELL || p.kind == apfa::TP_NOTICEBOARD;
}

static bool useTownProp(const apfa::TownProp& p) {
    if (p.kind == apfa::TP_WELL) {
        playSoundIf(g.assets.heal);
        for (int i = 0; i < 3; ++i) {
            if (!g.party[i].ko) {
                g.party[i].hp = std::min(g.party[i].maxHp, g.party[i].hp + g.party[i].maxHp / 4 + 5);
                g.party[i].mp = std::min(g.party[i].maxMp, g.party[i].mp + g.party[i].maxMp / 4 + 2);
                g.party[i].poisoned = false;
            }
        }
        g.dialogReturn = MODE_TOWN;
        const char* title = (p.variant == 1) ? "Town Fountain"
                          : (p.variant == 2) ? "Spring Basin"
                                             : "Village Well";
        const char* body  = (p.variant == 1)
            ? "Sparkling limestone fountain water washes away the dust of the road. Party refreshed!"
            : (p.variant == 2)
            ? "Clear, cool spring water restores the party's strength and clears away fatigue!"
            : "You draw a bucket of crisp mountain well water. Party HP, MP, and poison restored!";
        startDialog({ { -1, title, body } }, DLG_NONE);
        return true;
    }
    if (p.kind == apfa::TP_NOTICEBOARD) {
        apfa::OwSiteInfo nearDun;
        const apfa::CanonPlaceDef* place = apfa::canonPlaceForName(sTown.def.name);
        std::string title = place ? ("Commission Board - " + sTown.def.name) : "Timing Board";
        std::string body = std::string(place ? "Commission Board - " : "Race Control Board - ") + sTown.def.name + ": ";
        if (apfa::owNearestSiteCached(g.worldSeed, sTown.def.owTx, sTown.def.owTy, 26, nearDun, false, true)) {
            body += "Caution near " + nearDun.name + " to the " +
                    compassDir(nearDun.tx - sTown.def.owTx, nearDun.ty - sTown.def.owTy) + ". ";
        }
        body += "Exit any green-lit pit gate onto the midnight highway. [ESC] Menu/Save, [F5] Quicksave. ";
        {
            apfa::OwSiteInfo here;
            bool complete = false;
            if (apfa::owSiteAtTileCached(g.worldSeed, sTown.def.owTx, sTown.def.owTy, here, &complete)) {
                body += apfa::canonKindLineForSite(here);
                body += " Commissions posted here: ";
                bool any = false;
                for (int q = 0; q < apfa::CQ_COUNT; ++q) {
                    const apfa::CanonQuestState qst = apfa::canonQuestStateOf(g.canon, q);
                    if (qst == apfa::CQS_OFFERED || qst == apfa::CQS_ACTIVE || qst == apfa::CQS_READY) {
                        body += apfa::canonQuestDef(q).title;
                        body += " (";
                        body += (qst == apfa::CQS_READY) ? "ready to return" : "counting";
                        body += "), ";
                        any = true;
                    }
                }
                if (!any) body += "none open - ask the named keepers of this place. ";
                body += "Open letter read aloud at the Gull & Anchor: East shore - grey flames, figures only.";
            }
            apfa::canonSetFlag(g.canon, apfa::CF_OPEN_LETTER_READ);
        }
        g.dialogReturn = MODE_TOWN;
        startDialog({ { -1, title, body } }, DLG_NONE);
        return true;
    }
    return false;
}

static bool tryTownInteract() {
    if (!sTown.active) return false;
    sFishPhase = 0;
    const auto& t = sTown.def;

    // Look slightly ahead in the facing direction AND at player feet
    float fx = g.px + (g.facing == 2 ? (g.sideFlip ? -0.75f : 0.75f) : 0.0f);
    float fy = g.py + (g.facing == 0 ? 0.75f : (g.facing == 1 ? -0.75f : 0.0f));
    int ptx = (int)floorf(g.px), pty = (int)floorf(g.py);
    int ftx = (int)floorf(fx),   fty = (int)floorf(fy);

    // 1. Building doorway
    int bIdx = apfa::townDoorAt(t, ptx, pty);
    if (bIdx < 0) bIdx = apfa::townDoorAt(t, ftx, fty);
    if (bIdx >= 0 && bIdx < (int)t.buildings.size()) {
        g.interactT = 0.22f;
        playSoundIf(g.assets.door);
        enterBuilding(bIdx);
        return true;
    }

    // 2. Town Chest
    for (const auto& c : t.chests) {
        if (g.openedChests.count(c.id)) continue;
        float dx = g.px - (c.tx + 0.5f), dy = g.py - (c.ty + 0.5f);
        if (dx * dx + dy * dy < 1.55f * 1.55f) {
            g.interactT = 0.22f;
            return openTownChest(c);
        }
    }

    // 3. Nearest NPC
    int bestNpc = -1;
    float bestD2 = 1.65f * 1.65f;
    for (int i = 0; i < (int)sTown.npcs.size(); ++i) {
        float dx = g.px - sTown.npcs[i].x, dy = g.py - sTown.npcs[i].y;
        float d2 = dx * dx + dy * dy;
        if (d2 < bestD2) { bestD2 = d2; bestNpc = i; }
    }
    if (bestNpc >= 0) {
        g.interactT = 0.20f;
        talkToTownNpc(sTown.npcs[bestNpc]);
        return true;
    }

    // 4. Interactive Props (Well, Noticeboard)
    for (const auto& p : t.props) {
        float pcx = (p.kind == apfa::TP_WELL && p.variant == 1) ? (p.tx + 1.0f) : (p.tx + 0.5f);
        float dx = g.px - pcx, dy = g.py - (p.ty + 0.5f);
        float lim = (p.kind == apfa::TP_WELL && p.variant == 1) ? 2.15f : 1.75f;
        if (dx * dx + dy * dy > lim * lim) continue;
        if (townInteractiveProp(p)) {
            g.interactT = 0.20f;
            return useTownProp(p);
        }
    }

    return false;
}

// Left-click anything useful: walk there and use it on arrival. Clicking a
// building's body walks to its door; clicking a door, an NPC, an unopened
// chest or an interactive prop sets a pending target that fires within reach.
static void townClickMove() {
    if (g.hotButtons > 0) return;
    Vector2 m = getVirtualMouse();
    if (m.x < 0 || m.y < 0 || m.x >= (float)g.vw || m.y >= (float)g.vh) return;
    if (!IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) return;
    const auto& t = sTown.def;
    float wx = (m.x + g.camX) / TILE, wy = (m.y + g.camY) / TILE;
    int tx = (int)floorf(wx), ty = (int)floorf(wy);
    if (!apfa::townInBounds(t, tx, ty)) { pulseBlocked(); return; }

    // Harbor: click the water from the pier to cast a line
    if (t.layoutStyle == 13 && apfa::townTileAt(t, tx, ty) == apfa::TT_WATER) {
        int ptx = (int)floorf(g.px), pty = (int)floorf(g.py);
        if (apfa::townTileAt(t, ptx, pty) != apfa::TT_BRIDGE || abs(ptx - tx) > 3 || abs(pty - ty) > 3) {
            pushToast("Walk out onto the pier to fish.");
        } else if (itemCount(IT_FISHING_ROD) <= 0) {
            pushToast("You need a fishing rod. The pier seller has one.");
        } else {
            clearWalkTargets();
            sFishPhase = 1;
            sFishT = 0.0f;
            sFishWait = 1.0f + (float)GetRandomValue(0, 150) * 0.01f;
            sFishTx = tx;
            sFishTy = ty;
            g.facing = 1;
        }
        return;
    }

    int goalTx = tx, goalTy = ty;
    int talkN = -1, doorB = -1, propIdx = -1;
    uint64_t chestId = 0;

    // NPC under the cursor (a generous half-tile radius)
    float bestNpc = 0.85f * 0.85f;
    for (int i = 0; i < (int)sTown.npcs.size(); ++i) {
        float dx = wx - sTown.npcs[i].x, dy = wy - sTown.npcs[i].y;
        float d2 = dx * dx + dy * dy;
        if (d2 < bestNpc) { bestNpc = d2; talkN = i; }
    }
    if (talkN >= 0) {
        goalTx = (int)floorf(sTown.npcs[talkN].x);
        goalTy = (int)floorf(sTown.npcs[talkN].y);
    } else {
        doorB = apfa::townDoorAt(t, tx, ty);
        if (doorB < 0) {   // clicking anywhere on the building body/roof walks to its door
            for (int i = 0; i < (int)t.buildings.size(); ++i) {
                const auto& b = t.buildings[i];
                int leftX = b.tx - b.w / 2, rightX = leftX + b.w - 1;
                if (tx >= leftX && tx <= rightX && ty >= b.ty - std::max(b.h, 3) && ty <= b.ty) {
                    doorB = i; break;
                }
            }
        }
        if (doorB >= 0) {
            goalTx = t.buildings[doorB].doorTx;
            goalTy = t.buildings[doorB].doorTy;
        } else {
            for (const auto& c : t.chests) {
                if (g.openedChests.count(c.id)) continue;
                if (c.tx == tx && c.ty == ty) { chestId = c.id; goalTx = c.tx; goalTy = c.ty; break; }
            }
            if (chestId == 0) {
                for (int i = 0; i < (int)t.props.size(); ++i) {
                    const auto& p = t.props[i];
                    bool hitProp = (p.tx == tx && p.ty == ty) ||
                                   (p.kind == apfa::TP_WELL && p.variant == 1 && p.tx + 1 == tx && p.ty == ty);
                    if (hitProp && townInteractiveProp(p)) {
                        propIdx = i;
                        if (!apfa::townCellWalkable(t, goalTx, goalTy)) {
                            static const int dx4[4] = { 0, 0, -1, 1 };
                            static const int dy4[4] = { 1, -1, 0, 0 };
                            float bestD2 = 1e9f;
                            for (int d = 0; d < 4; ++d) {
                                int nx = p.tx + dx4[d], ny = p.ty + dy4[d];
                                if (!apfa::townCellWalkable(t, nx, ny)) continue;
                                float ddx = (nx + 0.5f) - g.px, ddy = (ny + 0.5f) - g.py;
                                float d2 = ddx * ddx + ddy * ddy;
                                if (d2 < bestD2) { bestD2 = d2; goalTx = nx; goalTy = ny; }
                            }
                        }
                        break;
                    }
                }
            }
        }
    }

    bool isInteractive = (talkN >= 0 || doorB >= 0 || chestId != 0 || propIdx >= 0);
    if (!isInteractive && !apfa::townCellWalkable(sTown.def, goalTx, goalTy)) {
        pulseBlocked();
        return;
    }

    std::vector<std::pair<int, int>> path;
    int sx = (int)floorf(g.px), sy = (int)floorf(g.py);
    bool ok = gridFindPath(sx, sy, goalTx, goalTy, 6000,
                           [](int x, int y) { return apfa::townCellWalkable(sTown.def, x, y); },
                           path);
    if (!ok) { pulseBlocked(); return; }
    clearInteractionTargets();
    g.walkQueue = std::move(path);
    g.hasMoveTarget = true;
    g.walkTargetNpc = talkN;
    g.walkDoorBuilding = doorB;
    g.walkTargetChest = chestId;
    g.walkTargetProp = propIdx;
    g.clickFlashT = 0.4f;
    g.clickFlashX = goalTx + 0.5f;
    g.clickFlashY = goalTy + 0.5f;
}

// Fire the pending action once the hero is close enough (no matter whether
// the path queue still has tiles left or the target wandered off).
static bool townResolveArrivals() {
    if (!g.hasMoveTarget) return false;
    const auto& t = sTown.def;

    if (g.walkTargetNpc >= 0) {
        if (g.walkTargetNpc < (int)sTown.npcs.size()) {
            LiveTownNpc& n = sTown.npcs[g.walkTargetNpc];
            float dx = g.px - n.x, dy = g.py - n.y;
            if (dx * dx + dy * dy < 1.65f * 1.65f) {
                clearWalkTargets();
                g.interactT = 0.20f;
                talkToTownNpc(n);
                return true;
            }
        } else {
            clearInteractionTargets();
        }
    }
    if (g.walkDoorBuilding >= 0) {
        if (g.walkDoorBuilding < (int)t.buildings.size()) {
            const int bIdx = g.walkDoorBuilding;
            const auto& b = t.buildings[bIdx];
            float dx = g.px - ((float)b.doorTx + 0.5f);
            float dy = g.py - ((float)b.doorTy + 0.5f);
            if (fabsf(dx) < 0.85f && fabsf(dy) < 0.95f) {
                clearWalkTargets();
                sTown.doorDebounce = 0.55f;
                g.interactT = 0.22f;
                playSoundIf(g.assets.door);
                enterBuilding(bIdx);
                return true;
            }
        } else {
            clearInteractionTargets();
        }
    }
    if (g.walkTargetChest != 0) {
        for (const auto& c : t.chests) {
            if (c.id != g.walkTargetChest) continue;
            float dx = g.px - (c.tx + 0.5f), dy = g.py - (c.ty + 0.5f);
            if (dx * dx + dy * dy < 1.5f * 1.5f) {
                clearWalkTargets();
                g.interactT = 0.22f;
                openTownChest(c);
                return true;
            }
            break;
        }
    }
    if (g.walkTargetProp >= 0) {
        if (g.walkTargetProp < (int)t.props.size()) {
            const auto& p = t.props[g.walkTargetProp];
            float dx = g.px - (p.tx + 0.5f), dy = g.py - (p.ty + 0.5f);
            if (dx * dx + dy * dy < 1.75f * 1.75f) {
                clearWalkTargets();
                g.interactT = 0.20f;
                useTownProp(p);
                return true;
            }
        } else {
            clearInteractionTargets();
        }
    }
    if (g.walkQueue.empty()) {   // step list done; stop cleanly
        g.hasMoveTarget = false;
        clearInteractionTargets();
    }
    return false;
}

} // namespace

// ================================================================ Public API
const apfa::TownDef* townCurrent() {
    return sTown.active ? &sTown.def : nullptr;
}

bool townActive() { return sTown.active; }

const char* townCurrentName() {
    return sTown.active ? sTown.def.name.c_str() : "Elmswick";
}

int townDangerTier() {
    return sTown.active ? sTown.def.dangerTier : 1;
}

int townClimate() {
    return sTown.active ? (int)sTown.def.climate : 0;
}

void townResetRuntime() {
    sTown.active = false;
    sTown.npcs.clear();
}

void townRebuildRuntime(int owTx, int owTy) {
    apfa::TownDef def = apfa::townGenerateFromCoords(g.worldSeed, owTx, owTy);
    sTown.def = std::move(def);
    sTown.active = true;
    sTown.gateDebounce = 0.6f;
    sTown.doorDebounce = 0.5f;
    g.currentTownOwTx = owTx;
    g.currentTownOwTy = owTy;
    syncLegacyVillageFromTown(sTown.def);
    populateTownNpcs(sTown.def);
    // Loaded-in-town restores: price the inn from the canon ledger for this
    // place (actual site when resident, otherwise the generated town tier).
    {
        apfa::OwSiteInfo here;
        bool complete = false;
        if (apfa::owSiteAtTileCached(g.worldSeed, owTx, owTy, here, &complete)) {
            g.innCost = apfa::canonInnCostForSite(here);
        } else {
            apfa::OwSiteInfo synth;
            synth.type = sTown.def.isStartTown ? apfa::OWS_CITY
                : (sTown.def.tier == apfa::TIER_CITY ? apfa::OWS_CITY
                   : (sTown.def.tier == apfa::TIER_TOWN ? apfa::OWS_TOWN : apfa::OWS_HAMLET));
            synth.climate = sTown.def.climate;
            synth.tx = owTx; synth.ty = owTy;
            synth.isStartTown = sTown.def.isStartTown;
            synth.name = sTown.def.name;
            g.innCost = apfa::canonInnCostForSite(synth);
        }
    }
    snapTownCamera();
}

void townEnter(const apfa::OwSiteInfo& site, int enterDir) {
    // Remember exact overworld icon coordinate so exiting returns cleanly!
    g.owReturnX = (float)site.tx + 0.5f;
    g.owReturnY = (float)site.ty + 0.5f;
    g.currentTownOwTx = site.tx;
    g.currentTownOwTy = site.ty;
    g.onShip = false;
    g.travelMap = false;

    // The overworld's always-on combat session must not follow the player
    // into town: townCombatUpdate() would otherwise own every frame and the
    // town's own movement/input would never run (stuck-in-buildings).
    duncombatLeave();

    apfa::owPrefetchAround(g.worldSeed, site.tx, site.ty);
    sTown.def = apfa::townGenerate(g.worldSeed, site);
    sTown.active = true;
    sFishPhase = 0;
    sTown.gateDebounce = 0.65f;
    sTown.doorDebounce = 0.55f;

    syncLegacyVillageFromTown(sTown.def);
    populateTownNpcs(sTown.def);

    // Spawn just inside the matching gate (default South gate = dir 2)
    int sx = sTown.def.spawnTx, sy = sTown.def.spawnTy;
    int face = 1; // face north into town when entering via south gate
    for (const auto& gt : sTown.def.gates) {
        if (gt.dir == enterDir) {
            sx = gt.spawnTx;
            sy = gt.spawnTy;
            if (enterDir == 0) face = 0;      // entered N gate -> face south
            else if (enterDir == 2) face = 1; // entered S gate -> face north
            else { face = 2; g.sideFlip = (enterDir == 1); }
            break;
        }
    }

    g.px = (float)sx + 0.5f;
    g.py = (float)sy + 0.5f;
    g.facing = face;
    g.moving = false;
    clearWalkTargets();
    g.mode = MODE_TOWN;
    g.regionName = sTown.def.name;
    g.regionBannerT = 2.6f;
    g.fade = 0.9f;
    g.fadeDir = -1;
    snapTownCamera();
    playSoundIf(g.assets.door);
    g.innCost = apfa::canonInnCostForSite(site);
    {
        int before[apfa::CQ_COUNT] = {};
        for (int q = 0; q < apfa::CQ_COUNT; ++q) before[q] = apfa::canonQuestProgress(g.canon, q);
        apfa::canonRecordSiteVisit(g.canon, site, g.hasBoat, nullptr);
        // Grey flames leaning west are sighted at harbours and ruins while
        // the Assessor's Figures run: one per place, figures only.
        const bool greySite = site.type == apfa::OWS_HARBOR || site.type == apfa::OWS_RUINS;
        if (greySite && apfa::canonQuestStateOf(g.canon, apfa::CQ_ASSESSMENT) == apfa::CQS_ACTIVE &&
            (apfa::owHash2(site.tx, site.ty, g.worldSeed ^ 0x67E17u) & 1u)) {
            apfa::canonRecordGreyFlameAt(g.canon, site);
        }
        for (int q = 0; q < apfa::CQ_COUNT; ++q) {
            const int now = apfa::canonQuestProgress(g.canon, q);
            if (q == apfa::CQ_ASSESSMENT && now > before[q]) {
                pushToast("A grey flame leans west (" + std::to_string(now) + "/3) - figures only.");
                playSoundIf(g.assets.chime);
                break;
            }
            if (now > before[q]) {
                const apfa::CanonQuestDef& qd = apfa::canonQuestDef(q);
                const int goal = (qd.tallyNeed > 0) ? qd.tallyNeed : now;
                pushToast(std::string(qd.title) + ": " + std::to_string(now) + "/" +
                          std::to_string(goal) + " counted - figures only.");
                playSoundIf(g.assets.chime);
                break;
            }
        }
    }

    // Lighthearted Act 1 opening beat on first arrival in Elmswick
    if (sTown.def.isStartTown && !g.prologueSeen) {
        g.prologueSeen = true;
        g.tutorialMask |= TUT_ARRIVAL;
        std::vector<DialogLine> intro;
        const char* lead = heroDisplayName(g.party[0]);
        if (heroJoined(1) && heroJoined(2)) {
            auto rollCallForKlass = [](const Hero& h) -> const char* {
                switch (h.klass) {
                    case KLASS_KNIGHT:  return "I'll hold the FRONT line with Power Slash -- swords, axes, and heavy plate are my specialty.";
                    case KLASS_MAGE:    return "My Fire spell can hit Slimes and other WEAK! foes from a distance.";
                    case KLASS_CLERIC:  return "Count on Heal whenever a fight gets rough!";
                    case KLASS_ROGUE:   return "I'll strike hard with Backstab when trouble finds us.";
                    case KLASS_PALADIN: return "I'll bring my shield and Shield Bash to the fight!";
                    case KLASS_RANGER:  return "I can help from a distance with Power Shot and a bow!";
                    default:            return "Ready for whatever waits past the paddock gates!";
                }
            };
            char line1[200];
            snprintf(line1, sizeof(line1),
                     "Elmswick Paddock! %s (%s) rolling in with %s and %s -- whole crew ready!",
                     lead, klassName(g.party[0].klass),
                     heroDisplayName(g.party[1]), heroDisplayName(g.party[2]));
            intro.push_back({ FACE_HERO_BASE + 0, lead, line1 });
            intro.push_back({ FACE_HERO_BASE + 1, heroDisplayName(g.party[1]),
                              rollCallForKlass(g.party[1]) });
            intro.push_back({ FACE_HERO_BASE + 2, heroDisplayName(g.party[2]),
                "WASD, arrows or a click moves; SPACE talks. Right-click or ESC opens the menu for gear and saves." });
            intro.push_back({ FACE_HERO_BASE + 0, lead,
                "Talk to Guide Mara (GUIDE!) right ahead for a build check, supply kit & optional warm-up spar -- then see Chief Rowan!" });
        } else {
            intro.push_back({ FACE_HERO_BASE + 0, lead,
                "Elmswick Paddock... made it in on half a tank and a single bronze blade!" });
            intro.push_back({ FACE_HERO_BASE + 0, lead,
                "First lap: find Pip just ahead in the square, then say hi to Chief Rowan before cruising Route 765." });
        }
        g.dialogReturn = MODE_TOWN;
        startDialog(intro, DLG_NONE);
    }
}

void townEnterAtCoords(int owTx, int owTy, int enterDir) {
    apfa::OwSiteInfo site;
    if (!apfa::owSiteAtTile(g.worldSeed, owTx, owTy, site) ||
        !(apfa::owIsSettlement(site.type) || site.type == apfa::OWS_HARBOR)) {
        site.type = (owTx == 0 && owTy == 0) ? apfa::OWS_CITY : apfa::OWS_HAMLET;
        site.tx = owTx;
        site.ty = owTy;
        site.gateMask = 0x0F;
        site.isStartTown = (owTx == 0 && owTy == 0);
        site.name = site.isStartTown ? "Elmswick"
            : apfa::owSettlementName(g.worldSeed, owTx, owTy, site.type, apfa::OWC_TEMPERATE);
    }
    townEnter(site, enterDir);
}

void townExitToOverworld(int exitDir) {
    int owTx = sTown.active ? sTown.def.owTx : g.currentTownOwTx;
    int owTy = sTown.active ? sTown.def.owTy : g.currentTownOwTy;
    sTown.active = false;
    g.villageLoaded = false;

    // Step 1 tile outside the town icon in the gate's exit direction if walkable,
    // otherwise stand on the town icon with generous re-entry debounce.
    static const int kDx[4] = { 0, 1, 0, -1 };
    static const int kDy[4] = { -1, 0, 1, 0 };
    int d = (exitDir >= 0 && exitDir < 4) ? exitDir : 2;
    int destTx = owTx + kDx[d];
    int destTy = owTy + kDy[d];
    auto destTile = apfa::owSampleTile(g.worldSeed, destTx, destTy);
    if (!apfa::owIsWalkableOnFoot(destTile.kind)) {
        destTx = owTx;
        destTy = owTy;
    }

    g.px = (float)destTx + 0.5f;
    g.py = (float)destTy + 0.5f;
    g.owReturnX = (float)owTx + 0.5f;
    g.owReturnY = (float)owTy + 0.5f;
    g.owSiteDebounce = 0.85f;
    g.owLastSiteTx = owTx;
    g.owLastSiteTy = owTy;
    g.facing = (d == 0) ? 1 : (d == 2 ? 0 : 2);
    if (d == 1) g.sideFlip = false;
    if (d == 3) g.sideFlip = true;
    g.moving = false;
    g.mode = MODE_OVERWORLD;
    g.regionName = apfa::owRegionTitle(g.worldSeed, destTx, destTy);
    g.regionBannerT = 2.4f;
    g.fade = 0.85f;
    g.fadeDir = -1;
    overworldSnapCamera();
    // Warm the neighbourhood on the worker while the fade covers the cut, so
    // the first walkable frames out of the gate never build a continent.
    apfa::owPrefetchAround(g.worldSeed, destTx, destTy);
    playSoundIf(g.assets.door);

    // One-time Route 765 world-map tip on first exit from Elmswick
    if (owTx == 0 && owTy == 0 && !(g.tutorialMask & TUT_OVERWORLD)) {
        g.tutorialMask |= TUT_OVERWORLD;
        auto cave = apfa::owStartCavern(g.worldSeed);
        std::string cdir = compassDir(cave.tx - destTx, cave.ty - destTy);
        std::vector<DialogLine> tip;
        tip.push_back({ FACE_HERO_BASE + 2, heroDisplayName(g.party[2]),
            "Open road! Stick to the highway to cruise in your machine, or turn off-road to explore on foot." });
        char nav[200];
        std::snprintf(nav, sizeof(nav),
            "Press [M] anytime for the Travel Map. Hollow Tunnel sits %s for our first cave run -- watch for roaming foes!",
            cdir.c_str());
        tip.push_back({ FACE_HERO_BASE + 0, heroDisplayName(g.party[0]), nav });
        g.dialogReturn = MODE_OVERWORLD;
        startDialog(tip, DLG_NONE);
    }
}

const char* townPrompt() {
    if (!sTown.active) return nullptr;
    const auto& t = sTown.def;
    int ptx = (int)floorf(g.px), pty = (int)floorf(g.py);
    float fx = g.px + (g.facing == 2 ? (g.sideFlip ? -0.75f : 0.75f) : 0.0f);
    float fy = g.py + (g.facing == 0 ? 0.75f : (g.facing == 1 ? -0.75f : 0.0f));
    int ftx = (int)floorf(fx), fty = (int)floorf(fy);

    int bIdx = apfa::townDoorAt(t, ptx, pty);
    if (bIdx < 0) bIdx = apfa::townDoorAt(t, ftx, fty);
    if (bIdx >= 0 && bIdx < (int)t.buildings.size()) {
        sTown.promptBuf = "Enter " + t.buildings[bIdx].label;
        return sTown.promptBuf.c_str();
    }
    for (const auto& c : t.chests) {
        if (g.openedChests.count(c.id)) continue;
        float dx = g.px - (c.tx + 0.5f), dy = g.py - (c.ty + 0.5f);
        if (dx * dx + dy * dy < 1.55f * 1.55f) return "Open Chest";
    }
    for (const auto& n : sTown.npcs) {
        float dx = g.px - n.x, dy = g.py - n.y;
        if (dx * dx + dy * dy < 1.65f * 1.65f) {
            sTown.promptBuf = "Talk to " + n.spec.name;
            return sTown.promptBuf.c_str();
        }
    }
    for (const auto& p : t.props) {
        float pcx = (p.kind == apfa::TP_WELL && p.variant == 1) ? (p.tx + 1.0f) : (p.tx + 0.5f);
        float dx = g.px - pcx, dy = g.py - (p.ty + 0.5f);
        float lim = (p.kind == apfa::TP_WELL && p.variant == 1) ? 2.15f : 1.75f;
        if (dx * dx + dy * dy > lim * lim) continue;
        if (p.kind == apfa::TP_WELL) {
            if (p.variant == 1) return "Refresh at Fountain";
            if (p.variant == 2) return "Drink from Spring";
            return "Drink from Well";
        }
        if (p.kind == apfa::TP_NOTICEBOARD) return "Read Noticeboard";
    }
    return nullptr;
}

// ================================================================ on-map combat
// Towns answer the combat grid from the generated town layout: any walkable
// town cell is standable, and buildings/gates are the only cover.
bool dunFieldTownCell(void* ctx, int tx, int ty) {
    (void)ctx;
    if (!sTown.active) return false;
    if (tx < 0 || ty < 0 || tx >= sTown.def.w || ty >= sTown.def.h) return false;
    return apfa::townCellWalkable(sTown.def, tx, ty);
}
DunFieldView townCombatField() {
    DunFieldView f;
    f.cellFn = dunFieldTownCell;
    f.minX = 1; f.minY = 1;
    f.maxX = std::max(1, sTown.def.w - 2);
    f.maxY = std::max(1, sTown.def.h - 2);
    return f;
}

// A town fight runs from townUpdate before anything else, so the practice
// spar and any future town encounter resolve without leaving MODE_TOWN.
static bool townCombatUpdate(float dt) {
    if (!duncombatSession()) return false;
    duncombatSetCam(g.camX, g.camY);
    duncombatUpdate(dt);
    if (!duncombatSession()) return false;   // fight resolved and handed the map back
    g.moving = false;
    g.px = (float)duncombatLeaderTx() + 0.5f;
    g.py = (float)duncombatLeaderTy() + 0.5f;
    // The town camera normally eases toward g.px/g.py inside townUpdate; while
    // a fight owns the frame we must keep it following the chain by hand.
    {
        float mapW = (float)(sTown.def.w * TILE);
        float mapH = (float)(sTown.def.h * TILE);
        float desiredX = (mapW <= (float)g.vw) ? floorf((mapW - (float)g.vw) * 0.5f)
                       : std::max(0.0f, std::min(mapW - (float)g.vw, g.px * TILE - (float)g.vw * 0.5f));
        float desiredY = (mapH <= (float)g.vh) ? floorf((mapH - (float)g.vh) * 0.5f)
                       : std::max(0.0f, std::min(mapH - (float)g.vh, g.py * TILE - (float)g.vh * 0.5f));
        float k = std::min(1.0f, dt * 11.0f);
        g.camX += (desiredX - g.camX) * k;
        g.camY += (desiredY - g.camY) * k;
        if (fabsf(desiredX - g.camX) < 0.05f) g.camX = desiredX;
        if (fabsf(desiredY - g.camY) < 0.05f) g.camY = desiredY;
        duncombatSetCam(g.camX, g.camY);
    }
    duncombatHandleInput(dt);
    if (!duncombatSession()) return false;   // the spar ended and handed town back
    return true;
}

void townUpdate(float dt) {
    if (!sTown.active) {
        townRebuildRuntime(g.currentTownOwTx, g.currentTownOwTy);
    }

    g.totalTime += dt;
    g.runTime += dt;
    if (townCombatUpdate(dt)) return;   // an on-map fight owns the town
    if (sTown.gateDebounce > 0.0f) sTown.gateDebounce -= dt;
    if (sTown.doorDebounce > 0.0f) sTown.doorDebounce -= dt;
    if (g.interactT > 0.0f) g.interactT -= dt;
    if (g.clickFlashT > 0.0f) g.clickFlashT = std::max(0.0f, g.clickFlashT - dt);

    // Pause menu (ESC / Tab / X / right-click) & Quicksave
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_TAB) || IsKeyPressed(KEY_X) ||
        IsMouseButtonPressed(MOUSE_RIGHT_BUTTON)) {
        openPauseMenu(MODE_TOWN);
        return;
    }
    if (IsKeyPressed(KEY_F5)) {
        if (saveGame()) { playSoundIf(g.assets.chime); pushToast("Saved in " + sTown.def.name + "."); }
        else pushToast("Save failed.");
    }

    // Interact button (Space / Enter)
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) {
        if (tryTownInteract()) return;
    }

    // Pier fishing: the line waits, then the rod swings for one second
    if (sFishPhase == 1 && (sFishT += dt) >= sFishWait) { sFishPhase = 2; sFishT = 0.0f; }
    else if (sFishPhase == 2 && (sFishT += dt) >= 1.0f) { sFishPhase = 0; pushToast("Too slow. It got away."); }

    // Left-click to walk / click-to-use: path there, then resolve on arrival
    if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
        if (sFishPhase == 0 || g.hotButtons > 0) townClickMove();
        else if (sFishPhase == 1) { sFishPhase = 0; pushToast("Reeled in too early. Wait for the rod to swing."); }
        else {
            sFishPhase = 0;
            if (GetRandomValue(0, 99) < 70) addItem(IT_SUSHI, 1);
            else pushToast("Nothing bit.");
        }
    }
    if (townResolveArrivals()) return;

    // Player movement — keyboard, or the queued click-to-move path
    float dx = 0.0f, dy = 0.0f;
    bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    float speed = shift ? 6.4f : 4.6f;

    bool kbInput = IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D) || IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A) ||
                   IsKeyDown(KEY_UP) || IsKeyDown(KEY_W) || IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S);
    if (kbInput) sFishPhase = 0;
    if (kbInput && !g.walkQueue.empty()) clearWalkTargets();   // keyboard takes back control

    if (!g.walkQueue.empty()) {
        const auto& wp = g.walkQueue.front();
        float cx = wp.first + 0.5f, cy = wp.second + 0.5f;
        float ddx = cx - g.px, ddy = cy - g.py;
        float dist = hypotf(ddx, ddy);
        float step = speed * dt;
        if (dist <= step + 0.03f) {
            g.px = cx; g.py = cy;
            g.walkQueue.erase(g.walkQueue.begin());
            if (g.walkQueue.empty()) {
                if (townResolveArrivals()) return;
                bool hasPending = (g.walkTargetNpc >= 0 || g.walkDoorBuilding >= 0 ||
                                   g.walkTargetChest != 0 || g.walkTargetProp >= 0);
                if (!hasPending) g.hasMoveTarget = false;
            }
        } else {
            dx = ddx / dist; dy = ddy / dist;
        }
    } else {
        if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) dx += 1.0f;
        if (IsKeyDown(KEY_LEFT)  || IsKeyDown(KEY_A)) dx -= 1.0f;
        if (IsKeyDown(KEY_DOWN)  || IsKeyDown(KEY_S)) dy += 1.0f;
        if (IsKeyDown(KEY_UP)    || IsKeyDown(KEY_W)) dy -= 1.0f;
    }

    if (dx != 0.0f || dy != 0.0f) {
        if (dx != 0.0f && dy != 0.0f) { dx *= 0.7071f; dy *= 0.7071f; }
        if (fabsf(dx) >= fabsf(dy)) {
            g.facing = 2;
            g.sideFlip = (dx < 0.0f);
        } else {
            g.facing = (dy > 0.0f) ? 0 : 1;
        }

        float nx = g.px + dx * speed * dt;
        float ny = g.py + dy * speed * dt;
        bool moved = false;
        if (townPosWalkable(nx, ny)) {
            g.px = nx; g.py = ny; moved = true;
            sTown.npcPushT = 0.0f;
        } else {
            if (dx != 0.0f && townPosWalkable(nx, g.py)) { g.px = nx; moved = true; }
            if (dy != 0.0f && townPosWalkable(g.px, ny)) { g.py = ny; moved = true; }
            if (moved) {
                sTown.npcPushT = 0.0f;
            } else if (townPosWalkable(nx, ny, 0.28f, false) ||
                       (dx != 0.0f && townPosWalkable(nx, g.py, 0.28f, false)) ||
                       (dy != 0.0f && townPosWalkable(g.px, ny, 0.28f, false))) {
                // Classic SNES anti-body-block: gently squeeze past an NPC if continuously pushing
                sTown.npcPushT += dt;
                if (sTown.npcPushT >= 0.22f) {
                    if (townPosWalkable(nx, ny, 0.28f, false)) { g.px = nx; g.py = ny; moved = true; }
                    else if (dx != 0.0f && townPosWalkable(nx, g.py, 0.28f, false)) { g.px = nx; moved = true; }
                    else if (dy != 0.0f && townPosWalkable(g.px, ny, 0.28f, false)) { g.py = ny; moved = true; }
                }
            } else {
                sTown.npcPushT = 0.0f;
            }
        }
        g.moving = moved;
        if (moved) g.walkAnimT += dt;

        // Stepping UP into a building door tile enters that interior smoothly!
        if (sTown.doorDebounce <= 0.0f && dy < -0.25f) {
            int ptx = (int)floorf(g.px);
            int pty = (int)floorf(g.py);
            int bIdx = apfa::townDoorAt(sTown.def, ptx, pty);
            if (bIdx >= 0) {
                const auto& b = sTown.def.buildings[bIdx];
                // Trigger when pushing against the top edge of the doorstep tile
                if (g.py < (float)b.doorTy + 0.38f && fabsf(g.px - ((float)b.doorTx + 0.5f)) < 0.55f) {
                    sTown.doorDebounce = 0.55f;
                    playSoundIf(g.assets.door);
                    enterBuilding(bIdx);
                    return;
                }
            }
        }
    } else {
        g.moving = false;
    }

    // Following a path but nothing moved (blocked tile): give up gracefully
    static float pathStuckT = 0.0f;
    if (!g.walkQueue.empty()) {
        if (g.moving) pathStuckT = 0.0f;
        else {
            pathStuckT += dt;
            if (pathStuckT > 0.7f) {
                pathStuckT = 0.0f;
                clearWalkTargets();
                pulseBlocked();
            }
        }
    } else {
        pathStuckT = 0.0f;
    }

    // Check stepping onto any open Town Gate -> exit cleanly to World Map!
    if (sTown.gateDebounce <= 0.0f) {
        int ptx = (int)floorf(g.px);
        int pty = (int)floorf(g.py);
        int gIdx = apfa::townGateAt(sTown.def, ptx, pty);
        if (gIdx >= 0) {
            townExitToOverworld(sTown.def.gates[gIdx].dir);
            return;
        }
    }

    // Remove Pip's waiting sprite from Elmswick as soon as he joins the party
    if (sTown.def.isStartTown && heroJoined(2)) {
        for (size_t i = 0; i < sTown.npcs.size(); ) {
            if (sTown.npcs[i].heroKlassSprite == KLASS_CLERIC)
                sTown.npcs.erase(sTown.npcs.begin() + (std::ptrdiff_t)i);
            else ++i;
        }
    }

    // Gentle living stroll AI for townsfolk (skip Guards, Ferryman, Guide & waiting crew)
    for (auto& n : sTown.npcs) {
        if (n.spec.archetype == apfa::TNPC_GUARD || n.spec.archetype == apfa::TNPC_FERRYMAN
            || n.heroKlassSprite >= 0 || n.isTutorialGuide) continue;
        n.thinkT -= dt;
        if (n.thinkT <= 0.0f) {
            uint32_t h = apfa::owHash2((int)(g.totalTime * 10.0f) + n.spec.tx, n.spec.ty, sTown.def.townSeed);
            if (n.moving) {
                n.moving = false;
                n.vx = n.vy = 0.0f;
                n.thinkT = 1.6f + (float)(h % 25u) * 0.1f;
            } else {
                int dir = (int)(h & 3u);
                static const float kVx[4] = { 0, 0, -1, 1 };
                static const float kVy[4] = { 1, -1, 0, 0 };
                n.vx = kVx[dir] * 1.15f;
                n.vy = kVy[dir] * 1.15f;
                n.facing = (dir == 0) ? 0 : (dir == 1 ? 1 : 2);
                n.sideFlip = (dir == 2);
                n.moving = true;
                n.thinkT = 0.7f + (float)((h >> 4) % 10u) * 0.1f;
            }
        }
        if (n.moving) {
            float nx = n.x + n.vx * dt;
            float ny = n.y + n.vy * dt;
            float distHome = (nx - n.homeX) * (nx - n.homeX) + (ny - n.homeY) * (ny - n.homeY);
            float distHero = (nx - g.px) * (nx - g.px) + (ny - g.py) * (ny - g.py);
            int tx = (int)floorf(nx), ty = (int)floorf(ny);
            apfa::TownTileKind nt = apfa::townTileAt(sTown.def, tx, ty);
            bool isChoke = (nt == apfa::TT_BRIDGE || nt == apfa::TT_STAIRS ||
                            nt == apfa::TT_CASTLE_ARCH || nt == apfa::TT_GATE_FLOOR);
            bool wL = apfa::townCellWalkable(sTown.def, tx - 1, ty);
            bool wR = apfa::townCellWalkable(sTown.def, tx + 1, ty);
            bool wU = apfa::townCellWalkable(sTown.def, tx, ty - 1);
            bool wD = apfa::townCellWalkable(sTown.def, tx, ty + 1);
            bool isPinch = (!wL && !wR) || (!wU && !wD);
            bool hitsOtherNpc = false;
            for (const auto& o : sTown.npcs) {
                if (&o == &n) continue;
                float odx = nx - o.x, ody = ny - o.y;
                if (odx * odx + ody * ody < 0.85f * 0.85f) { hitsOtherNpc = true; break; }
            }
            if (distHome < 4.5f && distHero > 0.75f && !isChoke && !isPinch && !hitsOtherNpc &&
                apfa::townCellWalkable(sTown.def, tx, ty) &&
                apfa::townDoorAt(sTown.def, tx, ty) < 0 &&
                apfa::townGateAt(sTown.def, tx, ty) < 0) {
                n.x = nx; n.y = ny;
                n.animT += dt;
            } else {
                n.moving = false;
                n.vx = n.vy = 0.0f;
                n.thinkT = 1.4f;
            }
        }
    }

    // Smooth clamped camera follow (snap cleanly when settled so float decay never hangs at 1e-7!)
    float mapW = (float)(sTown.def.w * TILE);
    float mapH = (float)(sTown.def.h * TILE);
    float desiredX = (mapW <= (float)g.vw) ? floorf((mapW - (float)g.vw) * 0.5f)
                   : std::max(0.0f, std::min(mapW - (float)g.vw, g.px * TILE - (float)g.vw * 0.5f));
    float desiredY = (mapH <= (float)g.vh) ? floorf((mapH - (float)g.vh) * 0.5f)
                   : std::max(0.0f, std::min(mapH - (float)g.vh, g.py * TILE - (float)g.vh * 0.5f));
    float k = std::min(1.0f, dt * 11.0f);
    g.camX += (desiredX - g.camX) * k;
    g.camY += (desiredY - g.camY) * k;
    if (fabsf(desiredX - g.camX) < 0.05f) g.camX = desiredX;
    if (fabsf(desiredY - g.camY) < 0.05f) g.camY = desiredY;
}

// 47-mask RPG Maker 2000 8x8 quadrant autotile renderer from a 48x64 (3x4) CC0 sheet.
static void drawRm2kAuto(const Texture2D& tex, float sx, float sy,
                         bool hN, bool hE, bool hS, bool hW,
                         bool hNW, bool hNE, bool hSW, bool hSE,
                         Color tint) {
    for (int qy = 0; qy < 2; ++qy) {
        for (int qx = 0; qx < 2; ++qx) {
            bool hs = (qx == 0) ? hW : hE;
            bool vs = (qy == 0) ? hN : hS;
            bool ds = (qx == 0) ? ((qy == 0) ? hNW : hSW) : ((qy == 0) ? hNE : hSE);
            float ux, uy;
            if (!hs && !vs) {
                ux = qx ? 40.0f : 0.0f;
                uy = qy ? 56.0f : 16.0f;
            } else if (!hs && vs) {
                ux = qx ? 40.0f : 0.0f;
                uy = 32.0f + qy * 8.0f;
            } else if (hs && !vs) {
                ux = 16.0f + qx * 8.0f;
                uy = qy ? 56.0f : 16.0f;
            } else if (!ds) {
                ux = 32.0f + qx * 8.0f;
                uy = qy * 8.0f;
            } else {
                ux = 16.0f + qx * 8.0f;
                uy = 32.0f + qy * 8.0f;
            }
            DrawTexturePro(tex, { ux, uy, 8.0f, 8.0f },
                           { sx + qx * 8.0f, sy + qy * 8.0f, 8.0f, 8.0f },
                           { 0, 0 }, 0.0f, tint);
        }
    }
}

void townDraw() {
    if (!sTown.active) return;
    const auto& t = sTown.def;

    ClearBackground(Color{ 22, 34, 28, 255 });

    // Snap camera ONCE per frame to integer virtual pixels so adjacent 16x16 tiles ALWAYS
    // share exact edges (prevents 1px background-color seams from IEEE-754 float decay!).
    const float camXi = floorf(g.camX + 0.5f);
    const float camYi = floorf(g.camY + 0.5f);

    int x0 = std::max(0, (int)floorf(camXi / TILE) - 1);
    int y0 = std::max(0, (int)floorf(camYi / TILE) - 1);
    int x1 = std::min(t.w - 1, (int)ceilf((camXi + (float)g.vw) / TILE) + 1);
    int y1 = std::min(t.h - 1, (int)ceilf((camYi + (float)g.vh) / TILE) + 1);

    // Clear 16-bit twilight SNES lighting: lush emerald grass, crisp beveled stone curbs,
    // warm gabled roofs, and golden doorway glow pools (no crushed blue mud!).
    const Color gndTint { 226, 232, 238, 255 };
    const Color edgeTint{ 204, 214, 212, 255 };
    const Color bldTint { 238, 240, 248, 255 };
    const Color propTint{ 234, 238, 244, 255 };
    const Color chrTint { 244, 246, 252, 255 };

    auto sampleAt = [&](int tx, int ty) -> apfa::TownTileKind {
        // Let open cardinal exit roads (TT_GATE_FLOOR) flow seamlessly off the map edge
        // without drawing an artificial dead-end autotile curb cap!
        if (tx < 0)     return (ty >= 0 && ty < t.h && apfa::townTileAt(t, 0, ty) == apfa::TT_GATE_FLOOR) ? apfa::TT_GATE_FLOOR : apfa::TT_GRASS;
        if (tx >= t.w)  return (ty >= 0 && ty < t.h && apfa::townTileAt(t, t.w - 1, ty) == apfa::TT_GATE_FLOOR) ? apfa::TT_GATE_FLOOR : apfa::TT_GRASS;
        if (ty < 0)     return (tx >= 0 && tx < t.w && apfa::townTileAt(t, tx, 0) == apfa::TT_GATE_FLOOR) ? apfa::TT_GATE_FLOOR : apfa::TT_GRASS;
        if (ty >= t.h)  return (tx >= 0 && tx < t.w && apfa::townTileAt(t, tx, t.h - 1) == apfa::TT_GATE_FLOOR) ? apfa::TT_GATE_FLOOR : apfa::TT_GRASS;
        return apfa::townTileAt(t, tx, ty);
    };
    auto isCobbleGroup = [](apfa::TownTileKind k) {
        return k == apfa::TT_COBBLE || k == apfa::TT_GATE_FLOOR;
    };
    auto isDirtGroup = [](apfa::TownTileKind k) {
        return k == apfa::TT_ROAD || k == apfa::TT_COBBLE || k == apfa::TT_COURT || k == apfa::TT_GATE_FLOOR || k == apfa::TT_CASTLE_ARCH;
    };
    auto isCourtGroup = [](apfa::TownTileKind k) {
        return k == apfa::TT_COURT || k == apfa::TT_CASTLE_ARCH;
    };
    auto isTallGrass = [](apfa::TownTileKind k) {
        return k == apfa::TT_GRASS_DARK;
    };

    // 1. Autotiled SNES Ground (47-mask rounded paths, beveled stone curbs, lush meadow)
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            apfa::TownTileKind tk = apfa::townTileAt(t, x, y);
            uint32_t th = apfa::owHash2(x, y, t.townSeed ^ 0x5EED16u);
            float sx = (float)(x * TILE) - camXi;
            float sy = (float)(y * TILE) - camYi;

            bool isGreenClimate = (t.climate != apfa::OWC_SAND && t.climate != apfa::OWC_SNOW);
            bool drewAuto = false;
            if (isGreenClimate) {
                if (tk == apfa::TT_GRASS_DARK && g.assets.autoTallgrass.id != 0) {
                    drawRm2kAuto(g.assets.autoTallgrass, sx, sy,
                        isTallGrass(sampleAt(x, y - 1)), isTallGrass(sampleAt(x + 1, y)),
                        isTallGrass(sampleAt(x, y + 1)), isTallGrass(sampleAt(x - 1, y)),
                        isTallGrass(sampleAt(x - 1, y - 1)), isTallGrass(sampleAt(x + 1, y - 1)),
                        isTallGrass(sampleAt(x - 1, y + 1)), isTallGrass(sampleAt(x + 1, y + 1)),
                        gndTint);
                    drewAuto = true;
                } else if (tk == apfa::TT_ROAD && g.assets.autoDirt.id != 0) {
                    drawRm2kAuto(g.assets.autoDirt, sx, sy,
                        isDirtGroup(sampleAt(x, y - 1)), isDirtGroup(sampleAt(x + 1, y)),
                        isDirtGroup(sampleAt(x, y + 1)), isDirtGroup(sampleAt(x - 1, y)),
                        isDirtGroup(sampleAt(x - 1, y - 1)), isDirtGroup(sampleAt(x + 1, y - 1)),
                        isDirtGroup(sampleAt(x - 1, y + 1)), isDirtGroup(sampleAt(x + 1, y + 1)),
                        gndTint);
                    drewAuto = true;
                } else if ((tk == apfa::TT_COBBLE || tk == apfa::TT_GATE_FLOOR) && g.assets.autoCobble.id != 0) {
                    drawRm2kAuto(g.assets.autoCobble, sx, sy,
                        isCobbleGroup(sampleAt(x, y - 1)), isCobbleGroup(sampleAt(x + 1, y)),
                        isCobbleGroup(sampleAt(x, y + 1)), isCobbleGroup(sampleAt(x - 1, y)),
                        isCobbleGroup(sampleAt(x - 1, y - 1)), isCobbleGroup(sampleAt(x + 1, y - 1)),
                        isCobbleGroup(sampleAt(x - 1, y + 1)), isCobbleGroup(sampleAt(x + 1, y + 1)),
                        gndTint);
                    drewAuto = true;
                } else if (tk == apfa::TT_COURT && g.assets.autoFlagstone.id != 0) {
                    drawRm2kAuto(g.assets.autoFlagstone, sx, sy,
                        isCourtGroup(sampleAt(x, y - 1)), isCourtGroup(sampleAt(x + 1, y)),
                        isCourtGroup(sampleAt(x, y + 1)), isCourtGroup(sampleAt(x - 1, y)),
                        isCourtGroup(sampleAt(x - 1, y - 1)), isCourtGroup(sampleAt(x + 1, y - 1)),
                        isCourtGroup(sampleAt(x - 1, y + 1)), isCourtGroup(sampleAt(x + 1, y + 1)),
                        gndTint);
                    drewAuto = true;
                }
            } else if ((tk == apfa::TT_COBBLE || tk == apfa::TT_GATE_FLOOR) && g.assets.autoCobble.id != 0) {
                drawRm2kAuto(g.assets.autoCobble, sx, sy,
                    isCobbleGroup(sampleAt(x, y - 1)), isCobbleGroup(sampleAt(x + 1, y)),
                    isCobbleGroup(sampleAt(x, y + 1)), isCobbleGroup(sampleAt(x - 1, y)),
                    isCobbleGroup(sampleAt(x - 1, y - 1)), isCobbleGroup(sampleAt(x + 1, y - 1)),
                    isCobbleGroup(sampleAt(x - 1, y + 1)), isCobbleGroup(sampleAt(x + 1, y + 1)),
                    t.climate == apfa::OWC_SNOW ? Color{ 226, 234, 248, 255 } : Color{ 238, 228, 206, 255 });
                drewAuto = true;
            } else if (tk == apfa::TT_COURT && g.assets.autoFlagstone.id != 0) {
                drawRm2kAuto(g.assets.autoFlagstone, sx, sy,
                    isCourtGroup(sampleAt(x, y - 1)), isCourtGroup(sampleAt(x + 1, y)),
                    isCourtGroup(sampleAt(x, y + 1)), isCourtGroup(sampleAt(x - 1, y)),
                    isCourtGroup(sampleAt(x - 1, y - 1)), isCourtGroup(sampleAt(x + 1, y - 1)),
                    isCourtGroup(sampleAt(x - 1, y + 1)), isCourtGroup(sampleAt(x + 1, y + 1)),
                    gndTint);
                drewAuto = true;
            }

            if (!drewAuto) {
                Texture2D* tex = &g.assets.grassTile[0];
                Rectangle src{ 0, 0, 16, 16 };
                Color tint = gndTint;
                switch (tk) {
                    case apfa::TT_GRASS:
                        if (t.climate == apfa::OWC_SAND) tex = &g.assets.sandFloor;
                        else if (t.climate == apfa::OWC_SNOW) tex = &g.assets.snowFloor;
                        else {
                            uint32_t r = th % 12u;
                            tex = (r == 0) ? &g.assets.grassTile[3]
                                : (r <= 2) ? &g.assets.grassTile[2]
                                : (r <= 4) ? &g.assets.grassTile[1]
                                           : &g.assets.grassTile[0];
                        }
                        break;
                    case apfa::TT_GRASS_DARK:
                        tex = (t.climate == apfa::OWC_SAND) ? &g.assets.sandFloor
                            : (t.climate == apfa::OWC_SNOW ? &g.assets.tundraFloor : &g.assets.grassDarkTile);
                        break;
                    case apfa::TT_ROAD:
                        tex = &g.assets.dirtFloor;
                        break;
                    case apfa::TT_COBBLE:
                    case apfa::TT_GATE_FLOOR:
                        tex = &g.assets.cobbleFloor;
                        break;
                    case apfa::TT_COURT:
                        tex = &g.assets.flagstoneFloor;
                        break;
                    case apfa::TT_SOIL:
                        tex = &g.assets.soilTile;
                        break;
                    case apfa::TT_WATER:
                        tex = &g.assets.waterTile;
                        tint = Color{ 210, 224, 248, 255 };
                        break;
                    case apfa::TT_BRIDGE:
                        tex = &g.assets.bridge;
                        tint = Color{ 230, 230, 236, 255 };
                        break;
                    case apfa::TT_WALL_TOP:
                    case apfa::TT_WALL_FACE:
                        // Seamless natural Lufia II biome border turf beneath organic treelines,
                        // trimmed flowering hedges, rustic timber fences & boulders.
                        // Inner bastion walls of TL_MOAT_BASTION (borderStyle==4) get crisp stone masonry below!
                        if (t.climate == apfa::OWC_SAND) {
                            tex = &g.assets.sandFloor;
                            tint = Color{ 218, 208, 184, 255 };
                        } else if (t.climate == apfa::OWC_SNOW) {
                            tex = (tk == apfa::TT_WALL_TOP) ? &g.assets.tundraFloor : &g.assets.snowFloor;
                            tint = Color{ 214, 226, 242, 255 };
                        } else {
                            tex = (t.borderStyle == 0 || t.borderStyle == 4 || tk == apfa::TT_WALL_TOP)
                                ? &g.assets.grassDarkTile
                                : &g.assets.grassTile[th & 1u];
                            tint = (tk == apfa::TT_WALL_TOP) ? Color{ 182, 198, 186, 255 } : edgeTint;
                        }
                        break;
                    case apfa::TT_LEDGE:
                    case apfa::TT_STAIRS:
                    case apfa::TT_CASTLE_WALL:
                    case apfa::TT_CASTLE_ROOF:
                    case apfa::TT_WATERFALL:
                    case apfa::TT_CASTLE_ARCH:
                        tex = &g.assets.cobbleFloor;
                        break;
                }
                if (tex && tex->id != 0)
                    DrawTexturePro(*tex, src, { sx, sy, 16, 16 }, { 0, 0 }, 0.0f, tint);
                else
                    DrawRectangle((int)sx, (int)sy, 16, 16, Color{ 52, 94, 48, 255 });
            }

            // Lufia II stepped stone bastion fortification walls (borderStyle == 4 inner island!)
            if (t.borderStyle == 4 && (tk == apfa::TT_WALL_TOP || tk == apfa::TT_WALL_FACE) &&
                x >= 2 && x <= t.w - 3 && y >= 2 && y <= t.h - 2) {
                int ix = (int)sx, iy = (int)sy;
                bool isCap = (tk == apfa::TT_WALL_TOP) || (sampleAt(x, y - 1) != apfa::TT_WALL_TOP && sampleAt(x, y - 1) != apfa::TT_WALL_FACE);
                Color capLt = (t.climate == apfa::OWC_SAND) ? Color{ 222, 200, 162, 255 }
                            : ((t.climate == apfa::OWC_SNOW) ? Color{ 188, 204, 222, 255 } : Color{ 196, 192, 180, 255 });
                Color faceMd = (t.climate == apfa::OWC_SAND) ? Color{ 166, 140, 104, 255 }
                             : ((t.climate == apfa::OWC_SNOW) ? Color{ 118, 134, 156, 255 } : Color{ 130, 128, 120, 255 });
                Color faceDk = (t.climate == apfa::OWC_SAND) ? Color{ 108, 88, 62, 255 }
                             : ((t.climate == apfa::OWC_SNOW) ? Color{ 72, 86, 108, 255 } : Color{ 78, 78, 76, 255 });
                Color mortar = Color{ 52, 54, 58, 220 };
                DrawRectangle(ix, iy, 16, 16, faceMd);
                if (isCap) {
                    // Crenellated sunlit parapet cap + merlon notches
                    DrawRectangle(ix, iy, 16, 5, capLt);
                    DrawRectangle(ix, iy, 16, 1, Color{ 232, 228, 214, 230 });
                    DrawRectangle(ix + 1, iy + 1, 5, 2, Color{ 158, 156, 148, 140 });
                    DrawRectangle(ix + 10, iy + 1, 5, 2, Color{ 158, 156, 148, 140 });
                    DrawRectangle(ix, iy + 5, 16, 1, mortar);
                }
                // Crisp 16-bit ashlar masonry courses
                DrawRectangle(ix, iy + 10, 16, 1, mortar);
                DrawRectangle(ix + 7, iy + 6, 1, 4, mortar);
                DrawRectangle(ix + 3, iy + 11, 1, 4, mortar);
                DrawRectangle(ix + 12, iy + 11, 1, 4, mortar);
                DrawRectangle(ix, iy + 14, 16, 2, faceDk);
                // Soft stone highlight inside alternating blocks
                DrawRectangle(ix + 1, iy + 6, 5, 1, Fade(capLt, 0.45f));
                DrawRectangle(ix + 8, iy + 6, 7, 1, Fade(capLt, 0.35f));
                DrawRectangle(ix + 4, iy + 11, 7, 1, Fade(capLt, 0.35f));
            }

            // Lufia II terraced stone retaining wall (TT_LEDGE) — warm beveled stone courses!
            if (tk == apfa::TT_LEDGE) {
                int ix = (int)sx, iy = (int)sy;
                Color capLt  = (t.climate == apfa::OWC_SAND) ? Color{ 226, 202, 160, 255 }
                             : ((t.climate == apfa::OWC_SNOW) ? Color{ 192, 208, 226, 255 } : Color{ 204, 188, 156, 255 });
                Color brickM = (t.climate == apfa::OWC_SAND) ? Color{ 176, 144, 100, 255 }
                             : ((t.climate == apfa::OWC_SNOW) ? Color{ 122, 138, 162, 255 } : Color{ 146, 128, 102, 255 });
                Color brickD = (t.climate == apfa::OWC_SAND) ? Color{ 118, 92, 60, 255 }
                             : ((t.climate == apfa::OWC_SNOW) ? Color{ 74, 88, 110, 255 } : Color{ 90, 78, 62, 255 });
                Color seam   = Color{ 56, 48, 40, 215 };
                // Top grass/stone lip connecting seamlessly to elevated upper tier
                DrawRectangle(ix, iy, 16, 4, capLt);
                DrawRectangle(ix, iy, 16, 1, Color{ 238, 226, 198, 225 });
                DrawRectangle(ix, iy + 4, 16, 1, seam);
                DrawRectangle(ix, iy + 5, 16, 9, brickM);
                DrawRectangle(ix, iy + 9, 16, 1, seam);
                DrawRectangle(ix + ((x & 1) ? 5 : 8), iy + 5, 1, 4, seam);
                DrawRectangle(ix + ((x & 1) ? 12 : 3), iy + 10, 1, 4, seam);
                DrawRectangle(ix + 1, iy + 5, 6, 1, Fade(capLt, 0.42f));
                DrawRectangle(ix + 1, iy + 10, 6, 1, Fade(capLt, 0.30f));
                // Base dark shadow + tiny moss tuft on green climates
                DrawRectangle(ix, iy + 14, 16, 2, brickD);
                if (isGreenClimate && ((th % 3u) == 0u)) {
                    DrawRectangle(ix + (int)(th & 7u) + 2, iy + 13, 4, 2, Color{ 62, 108, 52, 220 });
                }
            }
            // Crisp ground drop shadow directly south of any retaining wall (3/4 SNES elevation pop!)
            if (tk != apfa::TT_LEDGE && tk != apfa::TT_STAIRS && y > 0 && sampleAt(x, y - 1) == apfa::TT_LEDGE) {
                DrawRectangle((int)sx, (int)sy, 16, 3, Color{ 16, 24, 28, 72 });
            }

            // Lufia II chiseled stone terrace stair flight (TT_STAIRS)
            if (tk == apfa::TT_STAIRS) {
                int ix = (int)sx, iy = (int)sy;
                Color treadLt = (t.climate == apfa::OWC_SAND) ? Color{ 226, 206, 170, 255 }
                              : ((t.climate == apfa::OWC_SNOW) ? Color{ 196, 212, 228, 255 } : Color{ 208, 196, 174, 255 });
                Color riserDk = (t.climate == apfa::OWC_SAND) ? Color{ 138, 112, 78, 255 }
                              : ((t.climate == apfa::OWC_SNOW) ? Color{ 98, 114, 136, 255 } : Color{ 118, 106, 88, 255 });
                Color cheek   = Color{ 152, 140, 120, 255 };
                for (int step = 0; step < 4; ++step) {
                    int syStep = iy + step * 4;
                    DrawRectangle(ix, syStep, 16, 2, treadLt);
                    DrawRectangle(ix, syStep + 2, 16, 2, riserDk);
                }
                if (sampleAt(x - 1, y) != apfa::TT_STAIRS) {
                    DrawRectangle(ix, iy, 2, 16, cheek);
                    DrawRectangle(ix, iy, 1, 16, Color{ 74, 66, 56, 215 });
                }
                if (sampleAt(x + 1, y) != apfa::TT_STAIRS) {
                    DrawRectangle(ix + 14, iy, 2, 16, cheek);
                    DrawRectangle(ix + 15, iy, 1, 16, Color{ 74, 66, 56, 215 });
                }
            }

            // Parcelyte Castle crenellated ashlar fortress rampart (TT_CASTLE_WALL)
            // Warm terracotta-brick matching castle_royal.png (or cool slate on blue-roof cities!)
            if (tk == apfa::TT_CASTLE_WALL) {
                int ix = (int)sx, iy = (int)sy;
                bool warmStone = t.isStartTown || t.roofPalette == 0 || t.roofPalette == 4;
                Color ink    = Color{ 24, 15, 11, 255 };
                Color capHi  = warmStone ? Color{ 216, 176, 138, 255 } : Color{ 194, 208, 226, 255 };
                Color brickL = warmStone ? Color{ 176, 134, 102, 255 } : Color{ 144, 160, 182, 255 };
                Color brickM = warmStone ? Color{ 142, 102, 74, 255 }  : Color{ 110, 126, 148, 255 };
                Color brickD = warmStone ? Color{ 96, 66, 48, 255 }    : Color{ 74, 88, 108, 255 };
                Color mortar = warmStone ? Color{ 56, 36, 26, 255 }    : Color{ 44, 54, 68, 255 };
                apfa::TownTileKind northK = (y > 0) ? sampleAt(x, y - 1) : apfa::TT_GRASS;
                bool showMerlons = (northK != apfa::TT_CASTLE_WALL && northK != apfa::TT_CASTLE_ROOF);
                DrawRectangle(ix, iy, 16, 16, brickM);
                // Crisp staggered running-bond ashlar courses
                for (int r = 0; r < 3; ++r) {
                    int ry = iy + 4 + r * 4;
                    DrawRectangle(ix, ry, 16, 1, mortar);
                    int off = ((r + x) & 1) ? 4 : 8;
                    DrawRectangle(ix + off, ry + 1, 1, 3, mortar);
                    DrawRectangle(ix + ((off + 8) & 15), ry + 1, 1, 3, mortar);
                    DrawRectangle(ix + ((off + 1) & 15), ry + 1, 5, 1, brickL);
                }
                if (showMerlons) {
                    // Crenellated sunlit parapet walkway & twin merlons
                    DrawRectangle(ix, iy, 16, 4, mortar);
                    DrawRectangle(ix, iy, 6, 4, brickL);
                    DrawRectangle(ix + 1, iy, 4, 2, capHi);
                    DrawRectangle(ix + 9, iy, 6, 4, brickL);
                    DrawRectangle(ix + 10, iy, 4, 2, capHi);
                    DrawRectangle(ix, iy + 4, 16, 1, capHi);
                    DrawRectangle(ix, iy + 5, 16, 1, ink);
                } else {
                    DrawRectangle(ix, iy, 16, 1, capHi);
                }
                // Molded dark plinth shadow along base of south-facing walls
                apfa::TownTileKind southK = (y + 1 < t.h) ? sampleAt(x, y + 1) : apfa::TT_GRASS;
                if (southK != apfa::TT_CASTLE_WALL) {
                    DrawRectangle(ix, iy + 13, 16, 2, brickD);
                    DrawRectangle(ix, iy + 15, 16, 1, ink);
                    if (isGreenClimate && ((th % 4u) == 0u)) {
                        DrawRectangle(ix + 2 + (int)(th & 7u), iy + 12, 3, 3, Color{ 44, 114, 46, 255 });
                        DrawRectangle(ix + 3 + (int)(th & 7u), iy + 11, 2, 2, Color{ 82, 162, 66, 255 });
                    }
                }
            }
            // Crisp ground drop shadow immediately south of castle walls!
            if (tk != apfa::TT_CASTLE_WALL && tk != apfa::TT_WATERFALL && tk != apfa::TT_STAIRS &&
                y > 0 && sampleAt(x, y - 1) == apfa::TT_CASTLE_WALL) {
                DrawRectangle((int)sx, (int)sy, 16, 4, Color{ 14, 16, 24, 88 });
            }

            // Parcelyte crimson-shingled battlement parapet eave roof (TT_CASTLE_ROOF)
            if (tk == apfa::TT_CASTLE_ROOF) {
                int ix = (int)sx, iy = (int)sy;
                bool warmRoof = t.isStartTown || t.roofPalette == 0 || t.roofPalette == 4;
                Color ink = Color{ 26, 12, 10, 255 };
                Color rHi = warmRoof ? Color{ 216, 78, 52, 255 } : Color{ 104, 146, 206, 255 };
                Color rMd = warmRoof ? Color{ 168, 44, 30, 255 } : Color{ 68, 104, 164, 255 };
                Color rDk = warmRoof ? Color{ 106, 24, 18, 255 } : Color{ 40, 64, 112, 255 };
                Color lip = warmRoof ? Color{ 214, 174, 136, 255 } : Color{ 192, 206, 224, 255 };
                DrawRectangle(ix, iy, 16, 16, rMd);
                DrawRectangle(ix, iy, 16, 1, ink);
                DrawRectangle(ix, iy + 1, 16, 1, rHi);
                for (int r = 0; r < 3; ++r) {
                    int ry = iy + 2 + r * 4;
                    DrawRectangle(ix, ry + 3, 16, 1, rDk);
                    int off = ((r + x) & 1) ? 3 : 7;
                    for (int bx = 0; bx < 16; bx += 5) {
                        int sx0 = (bx + off) & 15;
                        DrawRectangle(ix + sx0, ry, 1, 3, rDk);
                        if (sx0 + 1 < 15) DrawRectangle(ix + sx0 + 1, ry + 1, 2, 1, rHi);
                    }
                }
                DrawRectangle(ix, iy + 14, 16, 1, lip);
                DrawRectangle(ix, iy + 15, 16, 1, ink);
            }

            // Animated sparkling Parcelyte twin castle waterfall (TT_WATERFALL)
            if (tk == apfa::TT_WATERFALL) {
                int ix = (int)sx, iy = (int)sy;
                int scroll = (int)(g.totalTime * 28.0f) & 15;
                Color rim  = Color{ 82, 62, 48, 255 };
                Color wDk  = Color{ 28, 86, 172, 255 };
                Color wMd  = Color{ 62, 146, 228, 255 };
                Color wLt  = Color{ 148, 218, 255, 255 };
                Color foam = Color{ 238, 250, 255, 255 };
                DrawRectangle(ix, iy, 16, 16, wDk);
                DrawRectangle(ix, iy, 2, 16, rim);
                DrawRectangle(ix + 14, iy, 2, 16, rim);
                DrawRectangle(ix + 2, iy, 12, 16, wMd);
                // Vertical scrolling sunlit cascade streams
                for (int py = 0; py < 16; py += 4) {
                    int fy = iy + ((py + scroll) & 15);
                    int fh = std::min(3, (iy + 16) - fy);
                    DrawRectangle(ix + 4, fy, 2, fh, wLt);
                    DrawRectangle(ix + 10, fy, 2, fh, wLt);
                    int fy2 = iy + ((py + scroll + 2) & 15);
                    int fh2 = std::min(2, (iy + 16) - fy2);
                    DrawRectangle(ix + 7, fy2, 2, fh2, foam);
                }
                // Top crest lip & bottom billowing white splash foam!
                if (y > 0 && sampleAt(x, y - 1) != apfa::TT_WATERFALL) {
                    DrawRectangle(ix + 2, iy, 12, 2, foam);
                    DrawRectangle(ix + 3, iy + 2, 10, 1, wLt);
                }
                if (y + 1 < t.h && sampleAt(x, y + 1) == apfa::TT_WATER) {
                    int pulse = ((int)(g.totalTime * 8.0f) + x) & 1;
                    DrawRectangle(ix + 1, iy + 13 - pulse, 14, 3 + pulse, foam);
                    DrawRectangle(ix + 2, iy + 12, 12, 1, wLt);
                }
            }

            // Walkable open Parcelyte stone castle gatehouse threshold + archway header (TT_CASTLE_ARCH)
            if (tk == apfa::TT_CASTLE_ARCH) {
                int ix = (int)sx, iy = (int)sy;
                bool warmStone = t.isStartTown || t.roofPalette == 0 || t.roofPalette == 4;
                Color capHi  = warmStone ? Color{ 216, 176, 138, 255 } : Color{ 194, 208, 226, 255 };
                Color brickM = warmStone ? Color{ 142, 102, 74, 255 }  : Color{ 110, 126, 148, 255 };
                Color ink    = Color{ 24, 15, 11, 255 };
                // Crisp recessed arch floor shadow + stone jamb pillars
                DrawRectangle(ix, iy, 16, 16, Color{ 18, 22, 34, 48 });
                bool isLeft = (sampleAt(x - 1, y) != apfa::TT_CASTLE_ARCH);
                bool isRight = (sampleAt(x + 1, y) != apfa::TT_CASTLE_ARCH);
                bool isTop = (sampleAt(x, y - 1) != apfa::TT_CASTLE_ARCH);
                if (isTop) {
                    // Crenellated overhead stone arch lintel & radial voussoir keystones!
                    DrawRectangle(ix, iy, 16, 4, brickM);
                    DrawRectangle(ix + 1, iy, 5, 2, capHi);
                    DrawRectangle(ix + 10, iy, 5, 2, capHi);
                    DrawRectangle(ix, iy + 4, 16, 1, capHi);
                    DrawRectangle(ix, iy + 5, 16, 1, ink);
                }
                if (isLeft)  DrawRectangle(ix, iy, 2, 16, brickM);
                if (isRight) DrawRectangle(ix + 14, iy, 2, 16, brickM);
            }

            // Arched stone/timber bridge balustrades along water-facing edges (Lufia II canal/moat feel!)
            if (tk == apfa::TT_BRIDGE) {
                int ix = (int)sx, iy = (int)sy;
                Color railLt{ 212, 194, 162, 240 };
                Color railDk{ 94, 78, 58, 235 };
                if (sampleAt(x, y - 1) == apfa::TT_WATER) {
                    DrawRectangle(ix, iy, 16, 2, railLt);
                    DrawRectangle(ix, iy + 2, 16, 1, railDk);
                }
                if (sampleAt(x, y + 1) == apfa::TT_WATER) {
                    DrawRectangle(ix, iy + 13, 16, 2, railLt);
                    DrawRectangle(ix, iy + 15, 16, 1, railDk);
                }
                if (sampleAt(x - 1, y) == apfa::TT_WATER) {
                    DrawRectangle(ix, iy, 2, 16, railLt);
                    DrawRectangle(ix + 2, iy, 1, 16, railDk);
                }
                if (sampleAt(x + 1, y) == apfa::TT_WATER) {
                    DrawRectangle(ix + 14, iy, 2, 16, railLt);
                    DrawRectangle(ix + 13, iy, 1, 16, railDk);
                }
            }

            // Scattered wildflowers & white daisies on quiet meadow grass (openrtp reference feel!)
            if (tk == apfa::TT_GRASS && isGreenClimate) {
                uint32_t fh = apfa::owHash2(x, y, t.townSeed ^ 0xF10FE7u);
                if ((fh % 11u) == 0u && g.assets.flowers[1].id != 0) {
                    DrawTexturePro(g.assets.flowers[1], { 0, 0, 16, 16 },
                                   { sx, sy, 16, 16 }, { 0, 0 }, 0.0f, gndTint);
                } else if ((fh % 17u) == 0u && g.assets.flowers[0].id != 0) {
                    DrawTexturePro(g.assets.flowers[0], { 0, 0, 16, 16 },
                                   { sx, sy, 16, 16 }, { 0, 0 }, 0.0f, gndTint);
                }
            }

            // Clean stone canal quay edge along northern bank of water tiles
            if (tk == apfa::TT_WATER) {
                if (y > 0 && sampleAt(x, y - 1) != apfa::TT_WATER && sampleAt(x, y - 1) != apfa::TT_BRIDGE) {
                    DrawRectangle((int)sx, (int)sy, 16, 3, Color{ 118, 110, 96, 215 });
                    DrawRectangle((int)sx, (int)sy + 3, 16, 2, Color{ 28, 56, 98, 130 });
                }
                float wave = sinf(g.totalTime * 2.4f + (float)x * 0.9f + (float)y * 1.3f);
                if (wave > 0.42f)
                    DrawRectangle((int)sx + 3, (int)sy + 7 + (x & 3), 6, 1, Fade(Color{ 210, 236, 255, 255 }, 0.52f));
            }
            if (tk == apfa::TT_SOIL && g.assets.turnips.id != 0) {
                DrawTexturePro(g.assets.turnips,
                    { 0, 0, (float)g.assets.turnips.width, (float)g.assets.turnips.height },
                    { sx, sy, 16, 16 }, { 0, 0 }, 0.0f, gndTint);
            }

            // Warm sandstone threshold border & inviting lantern-glow chevron at town exits
            if (tk == apfa::TT_GATE_FLOOR) {
                const Color kStoneLt{ 218, 206, 182, 205 };
                const Color kStoneDk{ 122, 108, 90, 205 };
                if (!isCobbleGroup(sampleAt(x - 1, y))) {
                    DrawRectangle((int)sx, (int)sy, 2, 16, kStoneDk);
                    DrawRectangle((int)sx + 1, (int)sy, 1, 16, kStoneLt);
                }
                if (!isCobbleGroup(sampleAt(x + 1, y))) {
                    DrawRectangle((int)sx + 14, (int)sy, 2, 16, kStoneDk);
                    DrawRectangle((int)sx + 14, (int)sy, 1, 16, kStoneLt);
                }
                if (y == 0 || y == t.h - 1 || x == 0 || x == t.w - 1) {
                    float pulse = 0.35f + 0.25f * sinf(g.totalTime * 2.6f);
                    DrawRectangle((int)sx + 3, (int)sy + 6, 10, 3,
                                  Fade(Color{ 255, 224, 146, 255 }, pulse * 0.50f));
                }
            }
        }
    }

    // Soft warm golden doorway welcome glow pools (subtle evening hearth warmth)
    // 2. Y-Sorted Buildings, Flora/Props, Chests, NPCs & Hero
    struct DrawItem {
        float sortY;
        int kind; // 0=building, 1=prop, 2=chest, 3=npc, 4=hero
        int idx;
    };
    std::vector<DrawItem> items;
    items.reserve(t.buildings.size() + t.props.size() + t.chests.size() + sTown.npcs.size() + 1);

    for (int i = 0; i < (int)t.buildings.size(); ++i)
        items.push_back({ (float)(t.buildings[i].ty + 1) * TILE, 0, i });
    for (int i = 0; i < (int)t.props.size(); ++i)
        items.push_back({ (float)(t.props[i].ty + 1) * TILE - (t.props[i].solid ? 0.0f : 4.0f), 1, i });
    for (int i = 0; i < (int)t.chests.size(); ++i)
        items.push_back({ (float)(t.chests[i].ty + 1) * TILE, 2, i });
    for (int i = 0; i < (int)sTown.npcs.size(); ++i)
        items.push_back({ (sTown.npcs[i].y + 0.35f) * TILE, 3, i });
    const bool combatLive = duncombatSession();
    if (combatLive) {
        for (int slot = 0; slot < 3; ++slot) {
            if (!heroJoined(slot)) continue;
            items.push_back({ duncombatHeroSortY(slot), 5, slot });
        }
        for (int i = 0; i < duncombatFoeCount(); ++i)
            items.push_back({ duncombatFoeSortY(i), 6, i });
    } else {
        items.push_back({ (g.py + 0.35f) * TILE, 4, 0 });
    }

    std::stable_sort(items.begin(), items.end(),
                     [](const DrawItem& a, const DrawItem& b) { return a.sortY < b.sortY; });

    for (const auto& it : items) {
        if (it.kind == 0) {
            const auto& b = t.buildings[it.idx];
            Texture2D* tex = nullptr;
            switch (b.kind) {
                case apfa::TB_SHOP:   tex = &g.assets.shop; break;
                case apfa::TB_INN:    tex = &g.assets.inn; break;
                case apfa::TB_TEMPLE: tex = &g.assets.temple; break;
                case apfa::TB_MANOR:  tex = &g.assets.manor; break;
                case apfa::TB_CASTLE: {
                    bool useRoyal = (g.assets.castleRoyal.id != 0) &&
                                    (t.isStartTown || t.roofPalette == 0 || t.roofPalette == 4);
                    tex = useRoyal ? &g.assets.castleRoyal : &g.assets.castle;
                    break;
                }
                case apfa::TB_SMITHY: tex = &g.assets.smithy; break;
                default: tex = &g.assets.house[std::max(0, std::min(4, (int)b.kind))]; break;
            }
            if (!tex || tex->id == 0) continue;
            float cx = floorf(((float)b.tx + 0.5f) * TILE) - camXi;
            float fy = (float)((b.ty + 1) * TILE) - camYi;
            // Authentic SNES ground ambient occlusion & east-side diagonal cast drop shadow!
            float halfW = (float)tex->width * 0.5f;
            DrawRectangle((int)(cx - halfW + 3.0f), (int)(fy - 2.0f),
                          tex->width, 5, Fade(Color{ 14, 24, 34, 255 }, 0.34f));
            DrawRectangle((int)(cx + halfW - 1.0f), (int)(fy - (float)tex->height * 0.52f),
                          5, (int)((float)tex->height * 0.52f) + 3,
                          Fade(Color{ 14, 24, 34, 255 }, 0.26f));
            // Subtle per-town Lufia II architectural palette modulation (distinct regional identity:
            // terracotta Elcid, slate-blue moat town, indigo hill-town, spruce alpine, warm ochre!)
            static const Color kRoofTints[5] = {
                Color{ 246, 238, 234, 255 }, // 0: warm terracotta / cream
                Color{ 218, 234, 252, 255 }, // 1: cool slate-blue bastion
                Color{ 230, 222, 252, 255 }, // 2: soft indigo-violet hill town
                Color{ 222, 244, 232, 255 }, // 3: alpine spruce
                Color{ 252, 242, 218, 255 }, // 4: sunlit warm ochre
            };
            Color thisBldTint = (b.kind == apfa::TB_TEMPLE || b.kind == apfa::TB_CASTLE)
                              ? bldTint
                              : kRoofTints[t.roofPalette % 5u];
            float bldPadBot = (b.kind == apfa::TB_TEMPLE) ? 1.0f : 0.0f;
            texFootT(*tex, cx, fy + bldPadBot, thisBldTint);
        } else if (it.kind == 1) {
            const auto& p = t.props[it.idx];
            Texture2D* tex = nullptr;
            switch (p.kind) {
                case apfa::TP_WELL:
                    tex = (p.variant == 1 && g.assets.fountain.id != 0) ? &g.assets.fountain
                        : (p.variant == 2 && g.assets.tidewell.id != 0) ? &g.assets.tidewell
                                                                        : &g.assets.well;
                    break;
                case apfa::TP_NOTICEBOARD:           tex = &g.assets.noticeboard; break;
                case apfa::TP_SIGN_GOODS:            tex = &g.assets.townSignGoods; break;
                case apfa::TP_SIGN_INN:              tex = &g.assets.townSignInn; break;
                case apfa::TP_SIGN_WEAPON:           tex = &g.assets.townSignWeapon; break;
                case apfa::TP_BANNER_VERT:           tex = &g.assets.townBannerVert; break;
                case apfa::TP_BANNER_SHORT:          tex = &g.assets.townBannerShort; break;
                case apfa::TP_MARKET_FLOWERS_RED:    tex = &g.assets.townMarketRed; break;
                case apfa::TP_MARKET_FLOWERS_ORANGE: tex = &g.assets.townMarketOrange; break;
                case apfa::TP_MARKET_SACKS:          tex = &g.assets.townMarketSacks; break;
                case apfa::TP_BENCH:                 tex = &g.assets.bench; break;
                case apfa::TP_TORCH:                 tex = &g.assets.torch; break;
                case apfa::TP_FLOWERBED:             tex = &g.assets.flowerbed; break;
                case apfa::TP_BARREL:                tex = &g.assets.barrel; break;
                case apfa::TP_CRATE:                 tex = &g.assets.crate; break;
                case apfa::TP_TREE:
                    tex = (t.climate == apfa::OWC_SNOW) ? &g.assets.treeSnow
                                                        : &g.assets.tree[p.variant % 3];
                    break;
                case apfa::TP_PINE:                  tex = &g.assets.pine[p.variant % 3]; break;
                case apfa::TP_BUSH:                  tex = &g.assets.bush[p.variant & 1]; break;
                case apfa::TP_ROCK:                  tex = &g.assets.rock[p.variant % 3]; break;
                case apfa::TP_FENCE_H:               tex = &g.assets.fence; break;
                case apfa::TP_FENCE_POST:            tex = &g.assets.fencePost; break;
                case apfa::TP_TURRET:
                    tex = (p.variant == 1 && g.assets.townSpireTurret.id != 0)
                        ? &g.assets.townSpireTurret : &g.assets.townRoundTurret;
                    break;
                case apfa::TP_GATE_DOUBLE:           tex = &g.assets.townGateDouble; break;
                case apfa::TP_WALL_IVY:              tex = &g.assets.townWallIvy; break;
                case apfa::TP_STATUE:                tex = &g.assets.statue; break;
                case apfa::TP_HEDGE:                 tex = &g.assets.hedge; break;
                case apfa::TP_HEDGE_FLOWER:          tex = &g.assets.hedgeFlower; break;
                case apfa::TP_GATE_POST:             tex = &g.assets.gatePost; break;
                case apfa::TP_CAMPFIRE:              tex = &g.assets.campfire; break;
                case apfa::TP_CONE:                  tex = &g.assets.cone; break;
                case apfa::TP_BARRIER:             tex = &g.assets.barrier; break;
                case apfa::TP_TIRES:                 tex = &g.assets.tires; break;
                case apfa::TP_PITBARREL:
                    tex = (p.variant & 1) ? &g.assets.pitbarrelBlue : &g.assets.pitbarrelRed;
                    break;
                default: break;
            }
            if (p.kind == apfa::TP_CAR) {
                int carIdx = std::max(0, std::min(5, (int)(p.variant / 2)));
                int rot = (int)(p.variant % 2); // 0 north-south, 1 east-west
                Texture2D& carTex = g.assets.car[carIdx];
                if (carTex.id == 0) continue;
                float cx = floorf(((float)p.tx + 0.5f) * TILE) - camXi;
                float fy = floorf(((float)p.ty + 0.5f) * TILE) - camYi;
                float rw = (float)carTex.width;   // native pixel-snapped 20x34!
                float rh = (float)carTex.height;
                float sw = rot ? rh : rw;
                float sh = rot ? rw : rh;
                DrawEllipse((int)(cx + 1.0f), (int)(fy + sh * 0.36f), sw * 0.44f, 3.5f,
                            Fade(Color{ 10, 16, 26, 255 }, 0.46f));
                DrawTexturePro(carTex, { 0, 0, rw, rh },
                               { cx, fy - 2.0f, rw * 0.85f, rh * 0.85f },
                               { rw * 0.425f, rh * 0.425f },
                               rot ? 90.0f : 0.0f, Color{ 244, 246, 252, 255 });
                continue;
            }
            if (!tex || tex->id == 0) continue;
            float cx = floorf(((float)p.tx + 0.5f) * TILE) - camXi;
            float fy = (float)((p.ty + 1) * TILE) - camYi;
            if (p.kind == apfa::TP_BARRIER) {
                DrawTexturePro(*tex, { 0, 0, (float)tex->width, (float)tex->height },
                               { cx - 14.0f, fy - 7.0f, 28.0f, 7.0f }, { 0, 0 }, 0.0f, WHITE);
                continue;
            }
            if (p.kind == apfa::TP_GATE_DOUBLE || (p.kind == apfa::TP_WELL && p.variant == 1))
                cx += 8.0f;
            bool isTreeBorder = (p.kind == apfa::TP_TREE || p.kind == apfa::TP_PINE);
            if ((p.solid || isTreeBorder || p.kind == apfa::TP_GATE_POST) &&
                p.kind != apfa::TP_FENCE_H && p.kind != apfa::TP_HEDGE && p.kind != apfa::TP_HEDGE_FLOWER) {
                float rad = isTreeBorder ? (float)tex->width * 0.36f : (float)tex->width * 0.30f;
                DrawEllipse((int)(cx + 1.0f), (int)fy - 1, rad, 3.0f, Fade(Color{ 14, 24, 30, 255 }, 0.32f));
            }
            bool litProp = (p.kind == apfa::TP_CONE || p.kind == apfa::TP_TIRES ||
                            p.kind == apfa::TP_PITBARREL || p.kind == apfa::TP_TORCH ||
                            p.kind == apfa::TP_GATE_POST || p.kind == apfa::TP_CAMPFIRE);
            Color thisPropTint = litProp ? WHITE : propTint;
            if (p.kind == apfa::TP_TURRET || p.kind == apfa::TP_GATE_DOUBLE) {
                bool warmStone = t.isStartTown || t.roofPalette == 0 || t.roofPalette == 4;
                thisPropTint = warmStone ? WHITE : Color{ 196, 214, 240, 255 };
            }
            // Compensate bottom transparent pixels so grounded town props sit flush on shadows.
            float propPadBot = 0.0f;
            if (p.kind == apfa::TP_ROCK && (p.variant % 3) != 2) propPadBot = 2.0f;
            else if (p.kind == apfa::TP_BUSH) propPadBot = 1.0f;
            else if (p.kind == apfa::TP_WELL && p.variant <= 1) propPadBot = 1.0f;
            else if (p.kind == apfa::TP_TREE && t.climate != apfa::OWC_SNOW && (p.variant % 3) == 1) propPadBot = 1.0f;
            else if (p.kind == apfa::TP_GATE_DOUBLE) propPadBot = 1.0f;
            texFootT(*tex, cx, fy + propPadBot, thisPropTint);
            if (p.kind == apfa::TP_WELL && p.variant >= 1) {
                // Gentle animated water sparkle glints on plaza fountains & spring basins
                int phase = ((int)(g.totalTime * 4.5f) + p.tx * 3) & 3;
                int syOff = (p.variant == 1) ? -14 : -11;
                if (phase == 0 || phase == 2)
                    DrawRectangle((int)cx - 5 + phase * 2, (int)fy + syOff, 2, 1, Color{ 235, 252, 255, 235 });
                if (phase == 1 || phase == 3)
                    DrawRectangle((int)cx + 4 - phase, (int)fy + syOff - 2, 2, 1, Color{ 235, 252, 255, 225 });
            }
        } else if (it.kind == 2) {
            const auto& c = t.chests[it.idx];
            bool opened = g.openedChests.count(c.id) > 0;
            Texture2D& tex = opened ? g.assets.chestOpen : g.assets.chestClosed;
            float cx = floorf(((float)c.tx + 0.5f) * TILE) - camXi;
            float fy = (float)((c.ty + 1) * TILE) - camYi;
            DrawEllipse((int)cx, (int)fy - 1, 6.0f, 2.5f, Fade(BLACK, 0.30f));
            texFootT(tex, cx, fy, chrTint);
        } else if (it.kind == 3) {
            const auto& n = sTown.npcs[it.idx];
            Texture2D& sheet = (n.heroKlassSprite >= 0 && n.heroKlassSprite < 3)
                ? g.assets.heroWalk[n.heroKlassSprite]
                : g.assets.npc[std::max(0, std::min((int)NS_KIND_COUNT - 1, n.npcSprite))];
            int frame = n.moving ? (1 + ((int)(n.animT * 6.0f) & 1)) : 0;
            float cx = floorf(n.x * TILE) - camXi;
            float fy = floorf((n.y + 0.35f) * TILE) - camYi;
            DrawEllipse((int)cx, (int)fy - 2, 5.5f, 2.5f, Fade(BLACK, 0.32f));
            drawCharT(sheet, n.facing, frame, cx, fy, n.facing == 2 && n.sideFlip, chrTint);
            if (n.heroKlassSprite >= 0) {
                float bob = sinf(g.totalTime * 4.2f) * 1.6f;
                drawWorldLabel("PIP!", cx, fy - 39.0f + bob, Color{ 255, 234, 124, 255 }, 8);
            } else if (n.isTutorialGuide && !(g.tutorialMask & TUT_MENTOR)) {
                float bob = sinf(g.totalTime * 4.2f) * 1.6f;
                drawWorldLabel("GUIDE!", cx, fy - 39.0f + bob, Color{ 255, 234, 124, 255 }, 8);
            } else if (n.isTutorialGuide && !(g.tutorialMask & TUT_SPAR)) {
                float bob = sinf(g.totalTime * 3.6f) * 1.4f;
                drawWorldLabel("SPAR?", cx, fy - 39.0f + bob, Color{ 148, 240, 178, 255 }, 8);
            }
            if (t.isStartTown && n.spec.questId >= 0) {
                char qm = 0;
                int qid = n.spec.questId;
                if (qid == QUEST_SLIMES) {
                    if (g.quests[QUEST_SLIMES].state <= QS_OFFERED) qm = '!';
                    else if (g.quests[QUEST_SLIMES].state == QS_ACTIVE &&
                             (g.quests[QUEST_SLIMES].progress >= 6 || g.slimesSlain >= 6)) qm = '?';
                } else if (qid == QUEST_LOCKET) {
                    if (g.quests[QUEST_LOCKET].state <= QS_OFFERED) qm = '!';
                    else if (g.quests[QUEST_LOCKET].state != QS_DONE &&
                             (g.locketFound || itemCount(IT_LOCKET) > 0)) qm = '?';
                } else if (qid == QUEST_CROWN) {
                    if (g.quests[QUEST_CROWN].state <= QS_OFFERED) qm = '!';
                    else if (g.quests[QUEST_CROWN].state != QS_DONE &&
                             (itemCount(IT_CROWN) > 0 || g.bossDefeated)) qm = '?';
                } else if (qid == QUEST_DEEP) {
                    if (g.quests[QUEST_DEEP].state <= QS_OFFERED) qm = '!';
                    else if (g.quests[QUEST_DEEP].state != QS_DONE &&
                             itemCount(IT_STAR_METAL) > 0) qm = '?';
                } else if (qid == QUEST_TIDE) {
                    if (!g.hasBoat && g.gil >= 40) qm = '!';
                    else if (g.quests[QUEST_TIDE].state != QS_DONE && g.tideFound >= TIDE_ISLANDS) qm = '?';
                }
                if (qm) {
                    char mbuf[2] = { qm, 0 };
                    float bob = sinf(g.totalTime * 3.5f + (float)it.idx) * 1.5f;
                    Color mc = (qm == '?') ? Color{ 130, 245, 165, 255 } : Color{ 255, 228, 120, 255 };
                    drawWorldLabel(mbuf, cx, fy - 39.0f + bob, mc, 8);
                }
            }
        } else if (it.kind == 5) {
            duncombatDrawHero(it.idx, camXi, camYi);
        } else if (it.kind == 6) {
            duncombatDrawFoe(it.idx, camXi, camYi);
        } else {
            int frame = g.moving ? (1 + ((int)(g.walkAnimT * 7.0f) & 1)) : 0;
            float cx = floorf(g.px * TILE) - camXi;
            float fy = floorf((g.py + 0.35f) * TILE) - camYi;
            if (g.interactT > 0.0f) fy -= sinf((0.22f - g.interactT) * 14.0f) * 2.0f;
            DrawEllipse((int)cx, (int)fy - 2, 6.0f, 3.0f, Fade(BLACK, 0.34f));
            drawHeroWalkSprite(g.party[0], g.facing, frame,
                               { floorf(cx - 12.0f), floorf(fy - 32.0f), 24.0f, 32.0f },
                               g.facing == 2 && g.sideFlip, chrTint);
        }
    }

    if (sFishPhase != 0) {
        float hx = floorf(g.px * TILE) - camXi, hy = floorf(g.py * TILE) - camYi - 12.0f;
        float bx = ((float)sFishTx + 0.5f) * TILE - camXi, by = ((float)sFishTy + 0.5f) * TILE - camYi;
        float len = std::max(1.0f, hypotf(bx - hx, by - hy));
        float swing = (sFishPhase == 2) ? sinf(g.totalTime * 40.0f) * 3.0f : 0.0f;
        float tipX = hx + (bx - hx) / len * 10.0f, tipY = hy + (by - hy) / len * 10.0f - 6.0f + swing;
        DrawLineEx({ hx, hy }, { tipX, tipY }, 1.0f, Color{ 120, 84, 48, 255 });
        DrawLineEx({ tipX, tipY }, { bx, by + swing }, 1.0f, Fade(WHITE, 0.8f));
        DrawRectangle((int)bx - 1, (int)(by + swing) - 1, 3, 3, Color{ 230, 60, 52, 255 });
        if (sFishPhase == 2) drawWorldLabel("!", hx, hy - 30.0f, Color{ 255, 228, 120, 255 }, 8);
    }

    drawClickFlash();
    drawBlockedPulse();

    if (duncombatSession()) duncombatDrawOverlay(camXi, camYi);
}

