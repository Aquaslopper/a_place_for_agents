// overworld.cpp — Lufia II-style miniature overworld movement, ship sailing,
// site entry, step-based encounters, world map toggle, and camera tracking.
#include "game.hpp"
#include "world.hpp"
#include "overworld_gen.hpp"
#include "battle.hpp"
#include "cinema.hpp"
#include "dungeon_combat.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

void overworldSnapCamera() {
    g.camX = g.px * TILE - (float)g.vw * 0.5f;
    g.camY = g.py * TILE - (float)g.vh * 0.5f;
}

void pulseBlocked() {
    g.blockedFx = 0.25f;
}

static bool owClickWalkable(bool canSail, int tx, int ty) {
    auto cell = apfa::owSampleTile(g.worldSeed, tx, ty);
    if (canSail) return apfa::owIsSailable(cell.kind) || apfa::owIsWalkableOnFoot(cell.kind);
    return apfa::owIsWalkableOnFoot(cell.kind);
}

// Left-click anywhere on the open map: pathfind there with BFS over the
// infinite world's walkability and queue the steps. Clicking a site icon
// walks the hero onto it and the existing site auto-enter takes it from there.
static void overworldClickMove() {
    if (g.hotButtons > 0) return;
    if (duncombatMenuOpen()) return;   // the open menu owns the click
    Vector2 m = getVirtualMouse();
    if (m.x < 0 || m.y < 0 || m.x >= (float)g.vw || m.y >= (float)g.vh) return;
    int tx = (int)floorf((m.x + g.camX) / TILE);
    int ty = (int)floorf((m.y + g.camY) / TILE);
    // Dungeon rule: clicking any of the three heroes opens that hero's menu.
    int hslot = duncombatPartySlotAt(tx, ty);
    if (hslot >= 0) { duncombatSelectHero(hslot); return; }
    int sx = (int)floorf(g.px), sy = (int)floorf(g.py);
    if (tx == sx && ty == sy) {
        worldEnterSiteAt(sx, sy);
        return;
    }
    bool canSail = g.onShip || g.hasBoat;
    if (!owClickWalkable(canSail, tx, ty)) { pulseBlocked(); return; }
    std::vector<std::pair<int, int>> path;
    bool ok = gridFindPath(sx, sy, tx, ty, 12000,
                           [canSail](int x, int y) { return owClickWalkable(canSail, x, y); },
                           path);
    if (!ok) { pulseBlocked(); return; }
    g.walkQueue = std::move(path);
    g.hasMoveTarget = true;
    clearInteractionTargets();
    g.clickFlashT = 0.4f;
    g.clickFlashX = tx + 0.5f;
    g.clickFlashY = ty + 0.5f;
}

const char* interactionPrompt() {
    int tx = (int)floorf(g.px);
    int ty = (int)floorf(g.py);
    if (const char* p = worldSitePrompt(tx, ty)) return p;
    // Also check one tile ahead in facing direction so approaching a town/cave highlights immediately
    int fx = tx + (g.facing == 2 ? (g.sideFlip ? -1 : 1) : 0);
    int fy = ty + (g.facing == 0 ? 1 : (g.facing == 1 ? -1 : 0));
    return worldSitePrompt(fx, fy);
}

void overworldInteract() {
    int tx = (int)floorf(g.px);
    int ty = (int)floorf(g.py);
    if (worldEnterSiteAt(tx, ty)) return;
    int fx = tx + (g.facing == 2 ? (g.sideFlip ? -1 : 1) : 0);
    int fy = ty + (g.facing == 0 ? 1 : (g.facing == 1 ? -1 : 0));
    if (worldEnterSiteAt(fx, fy)) return;
}

static bool canMoveToOw(float x, float y, bool& wouldBoardShip, bool& wouldDisembark) {
    wouldBoardShip = false;
    wouldDisembark = false;
    int tx = (int)floorf(x);
    int ty = (int)floorf(y);
    auto cell = apfa::owSampleTile(g.worldSeed, tx, ty);

    if (g.onShip) {
        if (apfa::owIsSailable(cell.kind)) return true;
        if (apfa::owIsWalkableOnFoot(cell.kind)) {
            wouldDisembark = true;
            return true;
        }
        return false;
    } else {
        if (apfa::owIsWalkableOnFoot(cell.kind)) return true;
        if (g.hasBoat && apfa::owIsSailable(cell.kind)) {
            wouldBoardShip = true;
            return true;
        }
        return false;
    }
}

// ---------------------------------------------------------------- on-map combat
// The overworld answers the combat grid from the procedural atlas; the whole
// map is one continuous floor, so any sampled land/sea tile is standable.
bool dunFieldOwCell(void* ctx, int tx, int ty) {
    (void)ctx;
    auto cell = apfa::owSampleTile(g.worldSeed, tx, ty);
    if (g.onShip) return apfa::owIsSailable(cell.kind) || apfa::owIsWalkableOnFoot(cell.kind);
    return apfa::owIsWalkableOnFoot(cell.kind);
}
bool dunFieldOwLos(void* ctx, int x0, int y0, int x1, int y1) {
    (void)ctx; (void)x0; (void)y0; (void)x1; (void)y1;
    return true;   // open sky over the plate: nothing occludes a fight
}

DunFieldView overworldCombatField() {
    DunFieldView f;
    f.cellFn = dunFieldOwCell;
    f.losFn = dunFieldOwLos;
    f.minX = INT_MIN / 4; f.minY = INT_MIN / 4;
    f.maxX = INT_MAX / 4; f.maxY = INT_MAX / 4;
    return f;
}

// ------------------------------------------------- roaming overworld mobs
// A continuous LOCAL population only: mobs always spawn outside the player's
// view (screen half-view is 8+2 tiles) and reach — 16..30 tiles out. Each
// mob IS a dungeon-combat roster entry (same duncombatSpawnFoe feed), so the
// dungeon rules apply unchanged: bump = Basic Attack, one round per party
// tile-cross (enemy turns move/attack them), menu Attack targets them, and
// kills pay out through killFoe(). A capped pool + far despawn means the CPU
// never tracks a whole continent.
namespace {
struct OwRoamMob {
    uint64_t id = 0;            // roster id (high prefix, never a dungeon id)
    int   kind = EN_SLIME;
    int   zoneLv = 1;
    bool  alive = false;
};
constexpr int   OW_MOB_COUNT     = 24;
constexpr float OW_MOB_SPAWN_MIN = 16.0f;   // beyond view (10) and reach (8)
constexpr float OW_MOB_SPAWN_MAX = 30.0f;
constexpr float OW_MOB_DESPAWN   = 46.0f;
constexpr uint64_t OW_MOB_ID_BASE = 0x0E00000000000000ull;
OwRoamMob owMobs[OW_MOB_COUNT];
float owSpawnT = 0.0f;
uint64_t owMobSerial = 0;

void trySpawnOwMob() {
    int slot = -1;
    for (int i = 0; i < OW_MOB_COUNT; ++i)
        if (!owMobs[i].alive) { slot = i; break; }
    if (slot < 0) return;
    for (int t = 0; t < 14; ++t) {
        float ang = (float)GetRandomValue(0, 6283) * 0.001f;
        float rad = OW_MOB_SPAWN_MIN +
                    (float)GetRandomValue(0, (int)((OW_MOB_SPAWN_MAX - OW_MOB_SPAWN_MIN) * 100.0f)) * 0.01f;
        int tx = (int)floorf(g.px + cosf(ang) * rad);
        int ty = (int)floorf(g.py + sinf(ang) * rad);
        // Account for the actual camera and viewport, including sprite overhang.
        float sx = tx * TILE - g.camX, sy = ty * TILE - g.camY;
        if (sx + 2 * TILE >= 0 && sx - TILE < g.vw &&
            sy + 2 * TILE >= 0 && sy - 2 * TILE < g.vh) continue;
        if (!owClickWalkable(false, tx, ty)) continue;      // land mobs only
        apfa::OwSiteInfo site;
        bool complete = true;
        if (apfa::owNearestSiteCached(g.worldSeed, tx, ty, 4, site,
                                      true, false, &complete) && complete)
            continue;                                        // never at a settlement
        int zone = zoneLevelAt(tx + 0.5f, ty + 0.5f);
        OwRoamMob& m = owMobs[slot];
        m.id = OW_MOB_ID_BASE | (++owMobSerial);
        m.kind = (int)rollBiomeEnemy(tx, ty, zone);
        m.zoneLv = zone;
        m.alive = true;
        duncombatSpawnFoe(m.id, (EnemyKind)m.kind, tx, ty, zone); // off-view roster entry
        return;
    }
}
} // namespace

void overworldMobsUpdate(float dt) {
    // Continuous flow: refill the pool — always outside view and reach.
    owSpawnT -= dt;
    if (owSpawnT <= 0.0f) {
        owSpawnT = 0.4f;
        int aliveN = 0;
        for (int i = 0; i < OW_MOB_COUNT; ++i) if (owMobs[i].alive) ++aliveN;
        if (aliveN < OW_MOB_COUNT) trySpawnOwMob();
    }
    // Roster housekeeping: a missing or slain foe retires its mob entry
    // (killFoe already paid the reward); anything far off the player is
    // removed from the roster and despawns off-map.
    for (int i = 0; i < OW_MOB_COUNT; ++i) {
        OwRoamMob& m = owMobs[i];
        if (!m.alive) continue;
        bool fAlive = false;
        int ftx = 0, fty = 0;
        if (!duncombatFoeInfo(m.id, &fAlive, &ftx, &fty) || !fAlive) {
            m.alive = false;
            continue;
        }
        float dx = (float)ftx + 0.5f - g.px, dy = (float)fty + 0.5f - g.py;
        if (dx * dx + dy * dy > OW_MOB_DESPAWN * OW_MOB_DESPAWN) {
            duncombatRemoveFoe(m.id);
            m.alive = false;
        }
    }
}

static bool overworldCombatUpdate(float dt) {
    if (!duncombatSession()) return false;
    duncombatSetCam(g.camX, g.camY);
    duncombatUpdate(dt);
    duncombatHandleInput(dt);
    return false;   // the overworld owns its movement (dungeon rules)
}

void overworldUpdate(float dt) {
    // Warm the neighbourhood on the worker thread while the player walks,
    // so crossing a continent border (or entering a town near one) finds
    // its continents resident instead of generating them inside the frame.
    apfa::owPrefetchAround(g.worldSeed,
                           (int)floorf(g.px), (int)floorf(g.py));
    g.totalTime += dt;
    g.runTime += dt;
    // Dungeon rules on the overworld: the chain state is always live
    // (initialized exactly the way a dungeon floor enters it) — no fight
    // start, enemies are simply on the map.
    if (!duncombatSession()) {
        int itx = (int)floorf(g.px), ity = (int)floorf(g.py);
        duncombatEnter(overworldCombatField(), itx, ity,
                       std::max(1, apfa::owDangerTier(itx, ity) * 2 - 1),
                       0, 0, true);
    }
    bool combatMenuHadInput = duncombatMenuOpen();
    overworldCombatUpdate(dt);
    if (!combatMenuHadInput && !duncombatMenuOpen()) overworldMobsUpdate(dt);
    // One party tile-cross = one enemy step (dungeon rule).
    duncombatSyncLeader(g.px, g.py, g.moving);
    if (g.owSiteDebounce > 0.0f) g.owSiteDebounce -= dt;
    if (g.blockedFx > 0.0f) g.blockedFx -= dt;
    if (g.clickFlashT > 0.0f) g.clickFlashT = std::max(0.0f, g.clickFlashT - dt);

    // Toggle [M] parchment World Map
    if (IsKeyPressed(KEY_M)) {
        g.travelMap = !g.travelMap;
        playSoundIf(g.assets.cursor);
        return;
    }
    if (g.travelMap) {
        if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_X) || IsKeyPressed(KEY_TAB) ||
            IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE) ||
            IsMouseButtonPressed(MOUSE_LEFT_BUTTON) || IsMouseButtonPressed(MOUSE_RIGHT_BUTTON)) {
            g.travelMap = false;
            playSoundIf(g.assets.cancel);
        }
        return;
    }

    // Pause menu (ESC / Tab / X / right-click)
    if (!combatMenuHadInput && (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_TAB) || IsKeyPressed(KEY_X) ||
        IsMouseButtonPressed(MOUSE_RIGHT_BUTTON))) {
        openPauseMenu(MODE_OVERWORLD);
        return;
    }

    // Quicksave
    if (IsKeyPressed(KEY_F5)) {
        if (saveGame()) { playSoundIf(g.assets.chime); pushToast("World Map progress saved."); }
        else pushToast("Save failed.");
    }

    // Explicit site entry button (Space / Enter)
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) {
        int tx = (int)floorf(g.px);
        int ty = (int)floorf(g.py);
        if (worldEnterSiteAt(tx, ty)) return;
        int fx = tx + (g.facing == 2 ? (g.sideFlip ? -1 : 1) : 0);
        int fy = ty + (g.facing == 0 ? 1 : (g.facing == 1 ? -1 : 0));
        if (worldEnterSiteAt(fx, fy)) return;
    }

    // Left-click anywhere walkable: path there
    if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) overworldClickMove();

    // Directional input — keyboard, or the queued click-to-move path
    float dx = 0.0f, dy = 0.0f;
    bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    float speed = g.onShip ? (shift ? 7.8f : 6.0f) : (shift ? 6.2f : 4.4f);

    bool kbInput = IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D) || IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A) ||
                   IsKeyDown(KEY_UP) || IsKeyDown(KEY_W) || IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S);
    if (!duncombatMenuOpen() && kbInput && !g.walkQueue.empty()) clearWalkTargets(); // keyboard takes back control

    bool snapped = false;
    if (duncombatMenuOpen()) {
        g.moving = false;               // the open menu owns the character (dungeon rule)
    } else if (!g.walkQueue.empty()) {
        const auto& wp = g.walkQueue.front();
        // Dungeon rule: a live enemy holds the next tile — bump attack and
        // stop the path instead of stepping in.
        if (duncombatTryBump(wp.first, wp.second)) {
            g.walkQueue.erase(g.walkQueue.begin());
            if (g.walkQueue.empty()) g.hasMoveTarget = false;
        } else {
        float cx = wp.first + 0.5f, cy = wp.second + 0.5f;
        float ddx = cx - g.px, ddy = cy - g.py;
        float dist = hypotf(ddx, ddy);
        float step = speed * dt;
        if (dist <= step + 0.03f) {
            bool board = false, disembark = false;
            if (canMoveToOw(cx, cy, board, disembark)) {
                if (dist > 0.001f) {
                    if (fabsf(ddx) >= fabsf(ddy)) {
                        g.facing = 2;
                        g.sideFlip = (ddx < 0.0f);
                    } else {
                        g.facing = (ddy > 0.0f) ? 0 : 1;
                    }
                }
                g.px = cx; g.py = cy;
                if (board) { g.onShip = true; pushToast("Set sail!"); }
                else if (disembark) { g.onShip = false; }
                snapped = true;
            }
            g.walkQueue.erase(g.walkQueue.begin());
            if (g.walkQueue.empty()) g.hasMoveTarget = false;
        } else {
            dx = ddx / dist; dy = ddy / dist;
        }
        }
    } else {
        if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) dx += 1.0f;
        if (IsKeyDown(KEY_LEFT)  || IsKeyDown(KEY_A)) dx -= 1.0f;
        if (IsKeyDown(KEY_DOWN)  || IsKeyDown(KEY_S)) dy += 1.0f;
        if (IsKeyDown(KEY_UP)    || IsKeyDown(KEY_W)) dy -= 1.0f;
    }

    if (!duncombatMenuOpen() && (snapped || dx != 0.0f || dy != 0.0f)) {
        bool moved = snapped;

        if (!snapped) {
            if (dx != 0.0f && dy != 0.0f) { dx *= 0.7071f; dy *= 0.7071f; }
            if (fabsf(dx) >= fabsf(dy)) {
                g.facing = 2;
                g.sideFlip = (dx < 0.0f);
            } else {
                g.facing = (dy > 0.0f) ? 0 : 1;
            }

            float nx = g.px + dx * speed * dt;
            float ny = g.py + dy * speed * dt;

            bool wasOnShip = g.onShip;
            bool board = false, disembark = false;

            // Try sliding on X and Y independently for crisp overworld
            // navigation — never stepping onto a live enemy (dungeon rule:
            // the tile holds a bump Basic Attack instead).
            if (dx != 0.0f) {
                int tx = (int)floorf(nx);
                if (tx != (int)floorf(g.px) && duncombatTryBump(tx, (int)floorf(g.py))) {
                    // bump fired (or cooling down) — never enter the tile
                } else if (canMoveToOw(nx, g.py, board, disembark)) {
                    g.px = nx; moved = true;
                }
            }
            board = disembark = false;
            if (dy != 0.0f) {
                int ty = (int)floorf(ny);
                if (ty != (int)floorf(g.py) && duncombatTryBump((int)floorf(g.px), ty)) {
                    // bump fired (or cooling down) — never enter the tile
                } else if (canMoveToOw(g.px, ny, board, disembark)) {
                    g.py = ny; moved = true;
                }
            }
            if (moved) {
                auto endCell = apfa::owSampleTile(g.worldSeed,
                                                  (int)floorf(g.px), (int)floorf(g.py));
                if (!wasOnShip && g.hasBoat && apfa::owIsWater(endCell.kind)) {
                    g.onShip = true;
                    pushToast("Set sail!");
                } else if (wasOnShip && apfa::owIsWalkableOnFoot(endCell.kind) &&
                           !apfa::owIsSailable(endCell.kind)) {
                    g.onShip = false;
                }
            }
        }

        g.moving = moved;
        if (moved) {
            g.walkAnimT += dt;
            int curTx = (int)floorf(g.px);
            int curTy = (int)floorf(g.py);

            // Clear site re-entry guard once player walks off the exited site tile
            if (curTx != g.owLastSiteTx || curTy != g.owLastSiteTy) {
                g.owLastSiteTx = INT_MIN;
                g.owLastSiteTy = INT_MIN;
            }

            // Update region banner when entering a new land. Frame code must
            // never build a continent (overworld_gen.hpp): if this one is not
            // resident yet the banner waits for the prefetch worker.
            std::string reg;
            if (apfa::owRegionTitleCached(g.worldSeed, curTx, curTy, reg) &&
                reg != g.regionName) {
                g.regionName = reg;
                g.regionBannerT = 2.4f;
            }

            // Auto-enter site upon stepping cleanly onto a site icon tile (classic Lufia II!)
            if (g.owSiteDebounce <= 0.0f &&
                (curTx != g.owLastSiteTx || curTy != g.owLastSiteTy)) {
                apfa::OwSiteInfo s;
                bool resident = true;
                if (apfa::owSiteAtTileCached(g.worldSeed,
                                             curTx, curTy, s, &resident) && resident) {
                    float cx = (float)s.tx + 0.5f, cy = (float)s.ty + 0.5f;
                    if (hypotf(g.px - cx, g.py - cy) < 0.36f) {
                        if (worldEnterSiteAt(curTx, curTy)) return;
                    }
                }
            }

        }
    } else {
        g.moving = false;
    }

    // Following a path but nothing moved (collision on the next tile): bail out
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

    // Smooth camera follow — an establishing shot owns the camera while it
    // glides, so the follow easing waits for it (cinema.cpp drives the pan).
    if (!cinemaOwnsCamera()) {
        float targetX = g.px * TILE - (float)g.vw * 0.5f;
        float targetY = g.py * TILE - (float)g.vh * 0.5f;
        float k = std::min(1.0f, dt * 11.0f);
        g.camX += (targetX - g.camX) * k;
        g.camY += (targetY - g.camY) * k;
    }
}
