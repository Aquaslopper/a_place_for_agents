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
    Vector2 m = getVirtualMouse();
    if (m.x < 0 || m.y < 0 || m.x >= (float)g.vw || m.y >= (float)g.vh) return;
    int tx = (int)floorf((m.x + g.camX) / TILE);
    int ty = (int)floorf((m.y + g.camY) / TILE);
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

static void overworldStartCombat(const std::vector<EnemyKind>& group, int zoneLv, bool sea) {
    DunFieldView f = overworldCombatField();
    int tx = (int)floorf(g.px), ty = (int)floorf(g.py);
    (void)sea;
    duncombatEnter(f, tx, ty, zoneLv, false);
    g.owReturnX = g.px;
    g.owReturnY = g.py;
    duncombatBeginEncounter(group, zoneLv, false, GUARDIAN_NONE, 0, tx, ty - 1);
    g.encounterGrace = 3.5f;
}

static bool overworldCombatUpdate(float dt) {
    if (!duncombatSession()) return false;
    duncombatSetCam(g.camX, g.camY);
    duncombatUpdate(dt);
    if (!duncombatSession()) return false;   // fight resolved and handed the map back
    if (!duncombatBusy()) {
        // A dungeon-owned session can never surface here; leave defensively.
        duncombatLeave();
        apfa::owPrefetchAround(g.worldSeed, (int)floorf(g.px), (int)floorf(g.py));
        return false;
    }
    g.moving = false;
    g.px = (float)duncombatLeaderTx() + 0.5f;
    g.py = (float)duncombatLeaderTy() + 0.5f;
    duncombatHandleInput(dt);
    if (!cinemaOwnsCamera()) {
        float targetX = g.px * TILE - (float)g.vw * 0.5f;
        float targetY = g.py * TILE - (float)g.vh * 0.5f;
        float k = std::min(1.0f, dt * 11.0f);
        g.camX += (targetX - g.camX) * k;
        g.camY += (targetY - g.camY) * k;
        duncombatSetCam(g.camX, g.camY);
    }
    return true;
}

void overworldUpdate(float dt) {
    // Warm the neighbourhood on the worker thread while the player walks,
    // so crossing a continent border (or entering a town near one) finds
    // its continents resident instead of generating them inside the frame.
    apfa::owPrefetchAround(g.worldSeed,
                           (int)floorf(g.px), (int)floorf(g.py));
    g.totalTime += dt;
    g.runTime += dt;
    // A seamless on-map encounter owns the field until it resolves.
    if (overworldCombatUpdate(dt)) return;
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
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_TAB) || IsKeyPressed(KEY_X) ||
        IsMouseButtonPressed(MOUSE_RIGHT_BUTTON)) {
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
    if (kbInput && !g.walkQueue.empty()) clearWalkTargets();   // keyboard takes back control

    bool snapped = false;
    float snapOldX = g.px, snapOldY = g.py;
    if (!g.walkQueue.empty()) {
        const auto& wp = g.walkQueue.front();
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
    } else {
        if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) dx += 1.0f;
        if (IsKeyDown(KEY_LEFT)  || IsKeyDown(KEY_A)) dx -= 1.0f;
        if (IsKeyDown(KEY_DOWN)  || IsKeyDown(KEY_S)) dy += 1.0f;
        if (IsKeyDown(KEY_UP)    || IsKeyDown(KEY_W)) dy -= 1.0f;
    }

    if (snapped || dx != 0.0f || dy != 0.0f) {
        float oldX = snapped ? snapOldX : g.px;
        float oldY = snapped ? snapOldY : g.py;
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

            // Try sliding on X and Y independently for crisp overworld navigation
            if (dx != 0.0f && canMoveToOw(nx, g.py, board, disembark)) {
                g.px = nx; moved = true;
            }
            board = disembark = false;
            if (dy != 0.0f && canMoveToOw(g.px, ny, board, disembark)) {
                g.py = ny; moved = true;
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
            float dist = hypotf(g.px - oldX, g.py - oldY);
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

            // Step-based wild encounters (never within 3 tiles of any settlement!)
            if (g.encounterGrace > 0.0f) g.encounterGrace = std::max(0.0f, g.encounterGrace - dt);
            apfa::OwSiteInfo nearTown;
            bool sitesComplete = true;
            bool safeNearTown = apfa::owNearestSiteCached(g.worldSeed,
                                                          curTx, curTy, 3, nearTown,
                                                          true, false, &sitesComplete);
            // Incomplete answer (continent still generating): skip this frame's
            // roll rather than blocking; the prefetch is already running.
            if (sitesComplete && !safeNearTown && g.encounterGrace <= 0.0f) {
                auto cell = apfa::owSampleTile(g.worldSeed, curTx, curTy);
                bool atSea = g.onShip || apfa::owIsWater(cell.kind);
                float rateMul = atSea ? 0.65f
                              : (cell.hasRoad ? 0.45f
                              : (cell.kind == apfa::OWT_FOREST_LEAF || cell.kind == apfa::OWT_FOREST_PINE ||
                                 cell.kind == apfa::OWT_FOREST_SNOW || cell.kind == apfa::OWT_SWAMP ? 1.30f : 1.0f));
                g.stepDist += dist * rateMul;
                uint32_t eh = hash2i(g.stepCounter, g.defeatedCount, g.worldSeed ^ 0x91e3u);
                float threshold = 26.0f + (float)(eh % 9u); // 26..34 land (~40..52 sea)
                if (g.stepDist >= threshold) {
                    g.stepDist = 0.0f;
                    g.stepCounter++;
                    g.encounterGrace = 3.5f;
                    int tier = apfa::owDangerTier(curTx, curTy);
                    int zoneLv = std::max(1, tier * 2 - 1);
                    EnemyKind lead = atSea ? rollSeaEnemy(curTx, curTy, zoneLv)
                                           : rollBiomeEnemy(curTx, curTy, zoneLv);
                    auto group = atSea ? buildSeaEncounterGroup(lead, curTx, curTy, zoneLv)
                                       : buildEncounterGroup(lead, curTx, curTy, zoneLv);
                    overworldStartCombat(group, zoneLv, atSea);
                    return;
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
