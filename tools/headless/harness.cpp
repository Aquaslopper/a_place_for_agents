// harness.cpp — plays the real game headlessly through the software raylib
// shim. The game's own main() runs unmodified; this file installs a frame
// hook that scripts input, asserts on live game state and captures PNGs.
//
// Build & run:  python3 tools/headless/run.py [--scenario smoke]
#include "game.hpp"
#include "shim.h"
#include "world.hpp"
#include "overworld_gen.hpp"
#include "town.hpp"

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cstdarg>
#include <csignal>
#include <functional>
#include <string>
#include <vector>

static std::string gOutDir = "docs/screenshots/headless";
static int gFailures = 0;
static int gChecks = 0;
static std::vector<std::string> gLog;

// A command runs across frames; the queue advances when a command returns true.
struct Cmd {
    std::function<bool()> tick;   // return true when done
};
static std::vector<Cmd> gScript;
static size_t gScriptPos = 0;
static int gCmdFrames = 0;

static void logf(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    gLog.push_back(buf);
    printf("[harness] %s\n", buf);
    fflush(stdout);
}

static void check(bool cond, const char* what) {
    ++gChecks;
    if (!cond) {
        ++gFailures;
        logf("FAIL: %s (mode=%d px=%.2f py=%.2f frame=%lu)", what, (int)g.mode, g.px, g.py, shimFrame());
    } else {
        logf("ok: %s", what);
    }
}

static void capture(const char* name) {
    std::string n = name;
    gScript.push_back({ [n]() {
        char path[512];
        snprintf(path, sizeof path, "%s/%s.png", gOutDir.c_str(), n.c_str());
        if (shimCapturePNG(path)) logf("captured %s", path);
        else logf("CAPTURE FAILED %s", path);
        return true;
    } });
}

static const char* modeName(Mode m) {
    switch (m) {
        case MODE_TITLE: return "TITLE";
        case MODE_OVERWORLD: return "OVERWORLD";
        case MODE_TOWN: return "TOWN";
        case MODE_BATTLE: return "BATTLE";
        case MODE_MENU: return "MENU";
        case MODE_DIALOG: return "DIALOG";
        case MODE_ROOM: return "ROOM";
        case MODE_GAMEOVER: return "GAMEOVER";
        case MODE_INTRO: return "INTRO";
        case MODE_DUNGEON: return "DUNGEON";
        case MODE_SAIL: return "SAIL";
    }
    return "?";
}

// ------------------------------------------------------------------ script
static void wait(int frames) {
    gScript.push_back({ [frames]() { return ++gCmdFrames >= frames; } });
}
static void tap(int key) {
    gScript.push_back({ [key]() { shimTapKey(key); return true; } });
}
static void hold(int key, int frames) {
    gScript.push_back({ [key, frames]() {
        if (gCmdFrames == 0) shimSetKey(key, true);
        if (++gCmdFrames >= frames) { shimSetKey(key, false); return true; }
        return false;
    } });
}
static void mouse(float vx, float vy) {
    gScript.push_back({ [vx, vy]() {
        // virtual canvas -> window coordinates (presentation fills window)
        shimSetMouse(vx * GetScreenWidth() / (float)g.vw, vy * GetScreenHeight() / (float)g.vh);
        return true;
    } });
}
static void click(int button = MOUSE_LEFT_BUTTON) {
    gScript.push_back({ [button]() { shimTapMouseButton(button); return true; } });
}
static void fn(std::function<void()> f) {
    gScript.push_back({ [f]() { f(); return true; } });
}
static void waitMode(Mode m, int timeoutFrames, const char* what) {
    gScript.push_back({ [m, timeoutFrames, what]() {
        if (g.mode == m) return true;
        if (++gCmdFrames >= timeoutFrames) {
            check(false, what);
            return true;
        }
        return false;
    } });
}
// Steer with movement keys toward a tile position (works in town/overworld).
// Stops early if the mode changes (e.g. stepping through a gate mid-walk).
static void walkTo(float tx, float ty, int timeoutFrames, float arriveDist = 0.35f) {
    gScript.push_back({ [tx, ty, timeoutFrames, arriveDist]() {
        static Mode startMode = MODE_TITLE;
        if (gCmdFrames == 0) startMode = g.mode;
        if (g.mode != startMode) { shimReleaseAllKeys(); return true; }
        float dx = tx - g.px, dy = ty - g.py;
        if (fabsf(dx) <= arriveDist && fabsf(dy) <= arriveDist) {
            shimReleaseAllKeys();
            return true;
        }
        if (++gCmdFrames >= timeoutFrames) {
            shimReleaseAllKeys();
            char buf[160];
            snprintf(buf, sizeof buf, "walkTo(%.1f,%.1f) timed out at (%.2f,%.2f)", tx, ty, g.px, g.py);
            check(false, buf);
            return true;
        }
        shimSetKey(KEY_RIGHT, dx > 0.12f);
        shimSetKey(KEY_LEFT, dx < -0.12f);
        shimSetKey(KEY_DOWN, dy > 0.12f);
        shimSetKey(KEY_UP, dy < -0.12f);
        return false;
    } });
}

// Navigate using the game's own BFS pathfinder (gridFindPath) so obstacles are
// routed around, then follow the cell path with movement keys. Bails on a mode
// change (stepping through a gate / onto a site mid-walk).
static std::vector<std::pair<int, int>> gNavPath;
static size_t gNavIdx = 0;
static float gNavTx = 0, gNavTy = 0;
static void navTo(std::function<std::pair<float, float>()> target, int budget,
                  std::function<bool(int, int)> walkable) {
    gScript.push_back({ [target, budget, walkable]() {
        static Mode startMode = MODE_TITLE;
        if (gCmdFrames == 0) {
            startMode = g.mode;
            auto t = target();
            gNavTx = t.first; gNavTy = t.second;
            gNavPath.clear(); gNavIdx = 0;
            int sx = (int)floorf(g.px), sy = (int)floorf(g.py);
            gridFindPath(sx, sy, (int)floorf(gNavTx), (int)floorf(gNavTy), 40000, walkable, gNavPath);
        }
        if (g.mode != startMode) { shimReleaseAllKeys(); return true; }
        if (++gCmdFrames > budget) { shimReleaseAllKeys(); check(false, "navTo timed out"); return true; }
        float wx = gNavTx, wy = gNavTy;
        if (gNavIdx < gNavPath.size()) { wx = gNavPath[gNavIdx].first + 0.5f; wy = gNavPath[gNavIdx].second + 0.5f; }
        float dx = wx - g.px, dy = wy - g.py;
        if (fabsf(dx) < 0.30f && fabsf(dy) < 0.30f) {
            if (gNavIdx < gNavPath.size()) { ++gNavIdx; return false; }
            shimReleaseAllKeys(); return true;
        }
        shimSetKey(KEY_RIGHT, dx > 0.10f);
        shimSetKey(KEY_LEFT, dx < -0.10f);
        shimSetKey(KEY_DOWN, dy > 0.10f);
        shimSetKey(KEY_UP, dy < -0.10f);
        return false;
    } });
}
static bool townWalk(int x, int y) {
    const apfa::TownDef* t = townCurrent();
    return t && apfa::townCellWalkable(*t, x, y);
}
static bool owWalk(int x, int y) {
    auto cell = apfa::owSampleTile(g.worldSeed ? g.worldSeed : 1337u, x, y);
    return apfa::owIsWalkableOnFoot(cell.kind);
}

static void onFrameEnd() {
    if (gScriptPos >= gScript.size()) {
        shimQuit();
        return;
    }
    if (gScript[gScriptPos].tick()) {
        ++gScriptPos;
        gCmdFrames = 0;
    }
}

static void crashHandler(int sig) {
    fprintf(stderr, "\n[harness] CRASH signal %d at frame %lu, mode=%s px=%.2f py=%.2f\n",
            sig, shimFrame(), modeName(g.mode), g.px, g.py);
    fprintf(stderr, "[harness] last log lines:\n");
    for (size_t i = gLog.size() > 12 ? gLog.size() - 12 : 0; i < gLog.size(); i++)
        fprintf(stderr, "  %s\n", gLog[i].c_str());
    shimCapturePNG("/tmp/apfa_crash.png");
    _exit(128 + sig);
}

// Converge to MODE_TOWN from a shop/room/dialog/menu nest: back out of menus,
// advance dialog, and walk out the room's bottom door gap.
static void settleToTown(int budget) {
    gScript.push_back({ [budget]() {
        if (g.mode == MODE_TOWN) { shimReleaseAllKeys(); return true; }
        if (++gCmdFrames > budget) { shimReleaseAllKeys(); check(false, "settleToTown timed out"); return true; }
        if (g.mode == MODE_MENU) { shimSetKey(KEY_DOWN, false); if (gCmdFrames % 10 == 0) shimTapKey(KEY_ESCAPE); }
        else if (g.mode == MODE_DIALOG) { shimSetKey(KEY_DOWN, false); if (gCmdFrames % 8 == 0) shimTapKey(KEY_Z); }
        else if (g.mode == MODE_ROOM) { shimSetKey(KEY_DOWN, true); }
        else shimSetKey(KEY_DOWN, false);
        return false;
    } });
}

// Walk to the start cavern on the overworld, fighting through any encounters
// that fire en route, until the dungeon loads.
static void travelToCavern(int budget) {
    gScript.push_back({ [budget]() {
        if (g.mode == MODE_DUNGEON) { shimReleaseAllKeys(); return true; }
        if (++gCmdFrames > budget) { shimReleaseAllKeys(); check(false, "cavern travel timed out"); return true; }
        if (g.mode == MODE_BATTLE) {
            shimReleaseAllKeys();
            if (gCmdFrames % 7 == 0) shimTapKey(KEY_SPACE);
            return false;
        }
        if (g.mode != MODE_OVERWORLD) { shimReleaseAllKeys(); return false; }
        int cx = 0, cy = 0; startCavernSite(cx, cy);
        if (gNavPath.empty() || gNavIdx >= gNavPath.size() || gCmdFrames % 45 == 0) {
            gridFindPath((int)floorf(g.px), (int)floorf(g.py), cx, cy, 60000, owWalk, gNavPath);
            gNavIdx = 0;
        }
        float wx = cx + 0.5f, wy = cy + 0.5f;
        if (gNavIdx < gNavPath.size()) { wx = gNavPath[gNavIdx].first + 0.5f; wy = gNavPath[gNavIdx].second + 0.5f; }
        float dx = wx - g.px, dy = wy - g.py;
        if (fabsf(dx) < 0.30f && fabsf(dy) < 0.30f && gNavIdx < gNavPath.size()) { ++gNavIdx; return false; }
        shimSetKey(KEY_RIGHT, dx > 0.10f); shimSetKey(KEY_LEFT, dx < -0.10f);
        shimSetKey(KEY_DOWN, dy > 0.10f);  shimSetKey(KEY_UP, dy < -0.10f);
        return false;
    } });
}

// ------------------------------------------------------------------ phases
static void scriptBootToTown() {
    wait(70);
    fn([] { check(g.mode == MODE_TITLE, "boots to title"); });
    capture("01_title");
    tap(KEY_ENTER);
    waitMode(MODE_INTRO, 30, "Enter starts the intro");
    fn([] { g.worldSeed = 20261128u; });
    wait(75);   // intro only accepts a skip after introT > 0.9s (54 frames)
    capture("02_intro");
    tap(KEY_SPACE);
    waitMode(MODE_TOWN, 60, "intro drops the party in Elmswick");
    wait(80);
    capture("03_town");
    fn([] { check(g.mode == MODE_TOWN, "in town after intro"); });
}

static void scriptExitToOverworld() {
    navTo([]() -> std::pair<float, float> {
        const apfa::TownDef* t = townCurrent();
        if (t && !t->gates.empty()) {
            const apfa::TownGate* best = &t->gates[0];
            for (auto& gt : t->gates) if (gt.dir == 2) best = &gt;
            return { best->tx + 0.5f, best->ty + 0.5f };
        }
        return { g.px, g.py + 3 };
    }, 1500, townWalk);
    waitMode(MODE_OVERWORLD, 60, "stepping through the south gate reaches the overworld");
    wait(40);
    fn([] { check(g.mode == MODE_OVERWORLD, "on the overworld after the gate"); });
}

// Roam the overworld in a square until a wild encounter fires.
static void roamUntilBattle(int budget) {
    gScript.push_back({ [budget]() {
        if (g.mode != MODE_OVERWORLD) { shimReleaseAllKeys(); return true; }
        if (++gCmdFrames > budget) { shimReleaseAllKeys(); return true; }
        int phase = (gCmdFrames / 80) % 4;
        shimSetKey(KEY_RIGHT, phase == 0);
        shimSetKey(KEY_DOWN,  phase == 1);
        shimSetKey(KEY_LEFT,  phase == 2);
        shimSetKey(KEY_UP,    phase == 3);
        return false;
    } });
}

// Drive a battle to its end by confirming the default (Attack) command.
static void fightBattle(int budget, const char* shot) {
    gScript.push_back({ [budget, shot]() {
        if (g.mode != MODE_BATTLE) { shimReleaseAllKeys(); return true; }
        if (gCmdFrames == 0 && shot) capture(shot);
        if (++gCmdFrames > budget) { check(false, "battle did not resolve in budget"); return true; }
        if (gCmdFrames % 7 == 0) shimTapKey(KEY_SPACE);
        return false;
    } });
}

// ------------------------------------------------------------------ scenarios
static void scenarioSmoke() {
    scriptBootToTown();
    hold(KEY_RIGHT, 45);
    hold(KEY_UP, 40);
    capture("04_town_walk");
    tap(KEY_ESCAPE);
    waitMode(MODE_MENU, 30, "ESC opens the pause menu");
    wait(10);
    capture("05_menu_party");
    tap(KEY_RIGHT); wait(8); capture("06_menu_items");
    tap(KEY_RIGHT); wait(8); capture("07_menu_equip");
    tap(KEY_RIGHT); wait(8); capture("08_menu_quests");
    tap(KEY_RIGHT); wait(8); capture("09_menu_options");
    tap(KEY_ESCAPE);
    waitMode(MODE_TOWN, 30, "ESC closes the menu back to town");
    tap(KEY_F5);
    wait(20);
    fn([] { check(saveExists(), "F5 quicksave writes a save"); });
    scriptExitToOverworld();
    capture("11_overworld");
    hold(KEY_RIGHT, 60);
    hold(KEY_DOWN, 40);
    capture("12_roam");
    tap(KEY_M); wait(20); capture("13_travel_map"); tap(KEY_M); wait(10);
    fn([] { returnToTitle(); });
    wait(30);
    capture("14_title_with_save");
    fn([] { check(g.saveExists, "title sees the save"); });
    tap(KEY_DOWN); wait(6); tap(KEY_ENTER);
    wait(90);
    fn([] {
        logf("continue -> mode=%s pos=(%.2f,%.2f) gil=%d", modeName(g.mode), g.px, g.py, g.gil);
        check(g.mode != MODE_TITLE, "Continue loads the save");
    });
    capture("15_loaded");
}

static void scenarioHouse() {
    scriptBootToTown();
    navTo([]() -> std::pair<float, float> {
        const apfa::TownDef* t = townCurrent();
        if (t) for (const auto& b : t->buildings) if (b.kind == apfa::TB_SHOP)
            return { b.doorTx + 0.5f, b.doorTy + 1.5f };
        return { g.px, g.py };
    }, 1500, townWalk);
    wait(30);
    capture("town_west");
    navTo([]() -> std::pair<float, float> {
        const apfa::TownDef* t = townCurrent();
        if (t) for (const auto& b : t->buildings) if (b.kind == apfa::TB_HOUSE0)
            return { b.doorTx + 0.5f, b.doorTy + 1.5f };
        return { g.px, g.py };
    }, 1500, townWalk);
    wait(30);
    capture("house");
    navTo([]() -> std::pair<float, float> {
        const apfa::TownDef* t = townCurrent();
        if (t) for (const auto& b : t->buildings) if (b.kind == apfa::TB_HOUSE0)
            return { b.doorTx + 0.5f, b.doorTy + 0.5f };
        return { g.px, g.py };
    }, 1500, townWalk);
    hold(KEY_UP, 20);
    waitMode(MODE_ROOM, 60, "house doorway opens its interior");
    fn([] { check(g.mode == MODE_ROOM, "entered the house"); });
}

static void scenarioDeep() {
    scriptBootToTown();
    // ---- visit the shop interior (runtime coverage of MODE_ROOM + economy)
    navTo([]() -> std::pair<float, float> {
        const apfa::TownDef* t = townCurrent();
        if (t) for (auto& b : t->buildings) if (b.kind == apfa::TB_SHOP)
            return { b.doorTx + 0.5f, b.doorTy + 0.5f };
        return { g.px, g.py };
    }, 1500, townWalk);
    tap(KEY_Z); wait(30);
    fn([] { logf("after shop door Z: mode=%s", modeName(g.mode)); });
    capture("20_shop_room");
    hold(KEY_UP, 55); tap(KEY_Z); wait(30); capture("21_shop_dialog");
    tap(KEY_Z); wait(25); tap(KEY_Z); wait(25);
    capture("22_shop_menu");
    settleToTown(700);
    fn([] { logf("after shop settle: mode=%s", modeName(g.mode)); check(g.mode == MODE_TOWN, "returned to town from the shop"); });
    scriptExitToOverworld();
    capture("23_overworld_deep");
    // ---- two wild battles
    for (int b = 0; b < 2; b++) {
        roamUntilBattle(2500);
        fn([] { logf("roam ended: mode=%s pos=(%.2f,%.2f)", modeName(g.mode), g.px, g.py); });
        gScript.push_back({ []() {
            if (g.mode == MODE_BATTLE) { logf("battle started"); return true; }
            check(false, "no encounter triggered while roaming");
            return true;
        } });
        fightBattle(2000, b == 0 ? "24_battle" : "26_battle2");
        wait(30);
        fn([] { logf("battle resolved: mode=%s gil=%d", modeName(g.mode), g.gil); });
        capture(b == 0 ? "25_after_battle" : "27_after_battle2");
    }
    // ---- enter the guaranteed start cavern (Hollow Hill) and explore
    gScript.push_back({ []() {
        int cx = 0, cy = 0;
        if (!startCavernSite(cx, cy)) { check(false, "start cavern site missing"); return true; }
        logf("Hollow Hill at (%d,%d); hero (%.2f,%.2f)", cx, cy, g.px, g.py);
        return true;
    } });
    travelToCavern(9000);
    fn([] { check(g.mode == MODE_DUNGEON, "reached Hollow Hill dungeon"); });
    wait(50);
    capture("28_dungeon");
    fn([] { check(g.mode == MODE_DUNGEON, "inside the dungeon"); logf("dungeon: %s", dungeonFullName()); });
    // explore: walk around, interact with whatever is near
    hold(KEY_RIGHT, 70); tap(KEY_Z); wait(15);
    hold(KEY_DOWN, 70); tap(KEY_Z); wait(15);
    hold(KEY_LEFT, 50); tap(KEY_Z); wait(15);
    capture("29_dungeon_explore");
    // leave the dungeon (find stairs up / exit via prompt) — try Z then ESC
    tap(KEY_Z); wait(20);
    fn([] { logf("dungeon after explore: mode=%s", modeName(g.mode)); });
    capture("30_dungeon_end");
}

static float gCarReturnX = 0.0f, gCarReturnY = 0.0f;

static void scenarioCars() {
    scriptBootToTown();
    fn([] {
        // Remember the entrance tile before we wander off; navTo needs a
        // reachable start, and the pit lane sits off the main street.
        gCarReturnX = g.px; gCarReturnY = g.py;
        check(g.assets.car[0].id != 0 && g.assets.car[3].id != 0, "car textures loaded");
        check(g.assets.cone.id != 0 && g.assets.barrier.id != 0, "highway props loaded");
        const apfa::TownDef* t = townCurrent();
        check(t != nullptr, "town generated");
        if (t) {
            int cars = 0;
            float carX = g.px, carY = g.py;
            for (const auto& p : t->props) {
                if (p.kind != apfa::TP_CAR) continue;
                if (cars == 0) { carX = p.tx + 0.5f; carY = p.ty + 1.6f; }
                ++cars;
            }
            logf("Elmswick pit lane: %d parked cars", cars);
            check(cars >= 2, "town has parked pit-lane cars");
            std::string reason;
            check(apfa::townVerify(*t, &reason), "town verifies with pit lane");
            if (cars > 0) { g.px = carX; g.py = carY; g.facing = 0; }
        }
    });
    capture("40_pitlane");
    // Frame the machines: stand just south of the first parked car.
    hold(KEY_UP, 20);
    capture("41_pitlane_walk");
    fn([] { g.px = gCarReturnX; g.py = gCarReturnY; });
    scriptExitToOverworld();
    fn([] {
        // Teleport onto the nearest road tile and show the machine avatar.
        uint32_t seed = g.worldSeed ? g.worldSeed : 1337u;
        int sx = (int)floorf(g.px), sy = (int)floorf(g.py);
        bool found = false;
        for (int r = 0; r <= 40 && !found; ++r) {
            for (int dy = -r; dy <= r && !found; ++dy) {
                for (int dx = -r; dx <= r && !found; ++dx) {
                    if (std::max(abs(dx), abs(dy)) != r) continue;
                    auto cell = apfa::owSampleTile(seed, sx + dx, sy + dy);
                    // Keep clear of site icons/labels so the machine is the subject.
                    std::vector<apfa::OwSiteInfo> near;
                    apfa::owSitesInRect(seed, sx + dx - 3, sy + dy - 3,
                                        sx + dx + 3, sy + dy + 3, near);
                    if (!near.empty()) continue;
                    if (cell.hasRoad && apfa::owIsWalkableOnFoot(cell.kind)) {
                        g.px = sx + dx + 0.5f;
                        g.py = sy + dy + 0.5f;
                        g.facing = 2;   // drive east
                        found = true;
                    }
                }
            }
        }
        check(found, "found a road tile for the highway avatar");
        if (found) {
            auto cell = apfa::owSampleTile(seed, (int)floorf(g.px), (int)floorf(g.py));
            logf("highway avatar at (%.1f,%.1f) hasRoad=%d", g.px, g.py, (int)cell.hasRoad);
            check(cell.hasRoad, "avatar stands on a road tile");
        }
        overworldSnapCamera();
    });
    wait(20);
    capture("42_highway_avatar");
}

int main(int argc, char** argv) {
    const char* scenario = "smoke";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--out") && i + 1 < argc) gOutDir = argv[++i];
        else if (!strcmp(argv[i], "--scenario") && i + 1 < argc) scenario = argv[++i];
    }
    signal(SIGSEGV, crashHandler);
    signal(SIGABRT, crashHandler);
    signal(SIGFPE, crashHandler);
    char cmd[600];
    snprintf(cmd, sizeof cmd, "mkdir -p %s", gOutDir.c_str());
    if (system(cmd) != 0) { fprintf(stderr, "cannot create out dir\n"); return 2; }

    if (!strcmp(scenario, "smoke")) scenarioSmoke();
    else if (!strcmp(scenario, "deep")) scenarioDeep();
    else if (!strcmp(scenario, "house")) scenarioHouse();
    else if (!strcmp(scenario, "cars")) scenarioCars();
    else { fprintf(stderr, "unknown scenario %s\n", scenario); return 2; }

    shim_on_frame_end = onFrameEnd;
    // hand control to the game's real main() (renamed by the build to game_main)
    extern int game_main();
    int rc = game_main();

    logf("finished: %d checks, %d failures, %lu frames", gChecks, gFailures, shimFrame());
    FILE* f = fopen((gOutDir + "/report.txt").c_str(), "w");
    if (f) {
        for (auto& l : gLog) fprintf(f, "%s\n", l.c_str());
        fprintf(f, "\n%d checks, %d failures\n", gChecks, gFailures);
        fclose(f);
    }
    return gFailures == 0 ? rc : 1;
}
