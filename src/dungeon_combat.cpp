// dungeon_combat.cpp — seamless, on-map, turn-based tile combat.
//
// Replaces the MODE_BATTLE cut for field encounters: the party stays on the
// same tile grid (dungeon / town / overworld), walks as a three-hero
// caterpillar (leader + locked followers), and every turn resolves inside that
// viewport with PVFX sheets, floaters, WEAK!/RESIST tags and the old battle
// banner drawn straight onto the map.
#include "dungeon_combat.hpp"
#include "combat_math.hpp"
#include "town.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

// Entry points shared between the internal helpers and the public section.
void duncombatOpenHeroMenu(int heroIdx);
void duncombatSelectHero(int heroIdx);
void duncombatCloseMenu();

namespace {

constexpr float CHAIN_LERP  = 0.12f;   // sprite glide between tiles
constexpr int   AWAKE_TILES  = 8;      // awake = within 8 tiles AND visible (task note)

DunCombatState C;

// ---------------------------------------------------------------- helpers
inline float tileCx(int tx) { return (float)tx + 0.5f; }
inline float tileFy(int ty) { return (float)ty + 0.5f; }
inline float foeDrawX(const DunEnemyCombat& f) { return tileCx(f.tx); }
inline float foeDrawY(const DunEnemyCombat& f) { return tileFy(f.ty); }

bool heroAlive(int i) { return heroJoined(i) && !g.party[i].ko; }

int aliveHeroes() {
    int n = 0;
    for (int i = 0; i < 3; ++i) if (heroAlive(i)) ++n;
    return n;
}

void setBanner(const std::string& s, float dur = 1.6f) {
    C.banner = s;
    C.bannerT = dur;
}

void logAction(const std::string& s) {
    C.logLine = s;
    C.logT = 2.0f;
    appendEventLog(s);
}

void spawnFloater(const std::string& t, float x, float y, Color c, float scale = 1.0f) {
    C.floaters.push_back({ t, x, y, -26.0f, 1.15f, c, scale });
}

void spawnSheet(int pvfx, float x, float y, float scale = 1.0f, bool flip = false) {
    DunCombatFx e;
    e.pvfx = pvfx;
    e.x = x;
    e.y = y;
    e.t = 0.0f;
    e.scale = scale;
    e.flip = flip;
    if (pvfx >= 0 && pvfx < FXPV_COUNT) {
        e.frames = FX_PVFX[pvfx].frames;
        e.frameMs = FX_PVFX[pvfx].frameMs;
        e.maxLife = (float)FX_PVFX[pvfx].frames * (float)FX_PVFX[pvfx].frameMs / 1000.0f;
    }
    C.fx.push_back(e);
}

void spawnPop(float x, float y, float dur = 0.45f) {
    DunCombatFx e;
    e.pvfx = -1;
    e.legacy = 5;               // poof
    e.x = x;
    e.y = y;
    e.t = 0.0f;
    e.maxLife = dur;
    C.fx.push_back(e);
}

bool inBounds(int tx, int ty) {
    return tx >= C.field.minX && ty >= C.field.minY &&
           tx <= C.field.maxX && ty <= C.field.maxY;
}

bool fieldOpen(int tx, int ty) {
    if (!inBounds(tx, ty)) return false;
    if (!C.field.cellFn) return false;
    return C.field.cellFn(C.field.ctx, tx, ty);
}


bool walkable(int tx, int ty) { return fieldOpen(tx, ty); }

// Walls stop line-of-sight; open field tiles carry it. Hero tiles never block
// the party's own sight, so the mid guard may strike through the leader.
bool visible(int x0, int y0, int x1, int y1) {
    if (C.field.losFn) return C.field.losFn(C.field.ctx, x0, y0, x1, y1);
    int dx = std::abs(x1 - x0), dy = std::abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx - dy, x = x0, y = y0;
    while (true) {
        if (!fieldOpen(x, y)) return false;
        if (x == x1 && y == y1) return true;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x += sx; }
        if (e2 < dx) { err += dx; y += sy; }
    }
}

int manhattan(int x0, int y0, int x1, int y1) {
    return std::abs(x1 - x0) + std::abs(y1 - y0);
}

int enemyAt(int tx, int ty, int ignore = -1) {
    for (int i = 0; i < (int)C.foes.size(); ++i) {
        if (i == ignore) continue;
        const DunEnemyCombat& f = C.foes[i];
        if (f.alive && f.tx == tx && f.ty == ty) return i;
    }
    return -1;
}

bool partyAt(int tx, int ty, int* slot = nullptr) {
    for (int i = 0; i < 3; ++i) {
        if (!heroJoined(i)) continue;
        if (C.trail[i].tx == tx && C.trail[i].ty == ty) {
            if (slot) *slot = i;
            return true;
        }
    }
    return false;
}

int nearestHeroSlot(int tx, int ty) {
    int best = -1, bestD = 1 << 30;
    for (int i = 0; i < 3; ++i) {
        if (!heroAlive(i)) continue;
        int d = manhattan(tx, ty, C.trail[i].tx, C.trail[i].ty);
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

int partyDistance(int tx, int ty) {
    int best = 1 << 30;
    for (int i = 0; i < 3; ++i) {
        if (!heroJoined(i)) continue;
        best = std::min(best, manhattan(tx, ty, C.trail[i].tx, C.trail[i].ty));
    }
    return best;
}

// "Awake bubble" (brief note): anything within ~10 tiles that can see the
// caterpillar runs its pathing; everything else is asleep and never pathfinds.
bool enemyAwake(const DunEnemyCombat& f) {
    int d = partyDistance(f.tx, f.ty);
    if (d > AWAKE_TILES) return false;
    int slot = nearestHeroSlot(f.tx, f.ty);
    if (slot < 0) return false;
    return visible(f.tx, f.ty, C.trail[slot].tx, C.trail[slot].ty);
}

// ---------------------------------------------------------------- caterpillar
void faceToward(int slot, int dx, int dy) {
    if (dx == 0 && dy == 0) return;
    if (std::abs(dx) >= std::abs(dy)) {
        C.face[slot].row = 2;
        C.face[slot].flip = (dx < 0);
    } else {
        C.face[slot].row = (dy > 0) ? 0 : 1;
        C.face[slot].flip = false;
    }
}

void snapVisual(int slot, float x, float y) {
    C.vis[slot].x = x;
    C.vis[slot].y = y;
    C.vis[slot].fromX = x;
    C.vis[slot].fromY = y;
    C.vis[slot].t = 0.0f;
}

// Leader steps to (x1,y1): slot 2 takes the leader's old tile, slot 3 takes
// slot 2's old tile. A 180° turn swaps the followers and their sprites pass
// through each other under the lerp.
void moveChain(int x1, int y1) {
    ChainTile old[3] = { C.trail[0], C.trail[1], C.trail[2] };
    C.trail[0] = { x1, y1 };
    C.trail[1] = old[0];
    C.trail[2] = old[1];
    for (int i = 0; i < 3; ++i) {
        C.vis[i].fromX = C.vis[i].x;
        C.vis[i].fromY = C.vis[i].y;
        C.vis[i].t = 0.0f;
    }
    int dx = x1 - old[0].tx, dy = y1 - old[0].ty;
    for (int i = 0; i < 3; ++i) if (heroJoined(i)) faceToward(i, dx, dy);
    C.lastStepDx = dx;
    C.lastStepDy = dy;
}

void snapChain(int leadTx, int leadTy) {
    C.trail[0] = { leadTx, leadTy };
    C.trail[1] = { leadTx - C.lastStepDx, leadTy - C.lastStepDy };
    C.trail[2] = { leadTx - 2 * C.lastStepDx, leadTy - 2 * C.lastStepDy };
    for (int i = 0; i < 3; ++i) {
        snapVisual(i, tileCx(C.trail[i].tx), tileFy(C.trail[i].ty));
        C.face[i].row = 0;
        C.face[i].flip = false;
    }
}

void resolveRound(bool requireAction = false, int actionHero = 0);

// ---------------------------------------------------------------- bookkeeping
void killFoe(int idx);

void applyFoeDamage(int idx, int dmg, bool crit, ElemRank rank, float fxX, float fxY) {
    if (idx < 0 || idx >= (int)C.foes.size()) return;
    DunEnemyCombat& f = C.foes[idx];
    if (!f.alive) return;
    if (f.defending) dmg = std::max(1, dmg / 2);
    f.hp = std::max(0, f.hp - dmg);
    f.hitT = 0.26f;
    const bool isWeak = (rank == ER_A || rank == ER_B);
    const bool isResist = (rank == ER_D || rank == ER_E);
    char buf[32];
    snprintf(buf, sizeof(buf), crit ? "%d!" : "%d", dmg);
    Color col = isWeak ? Color{ 255, 224, 96, 255 }
              : isResist ? Color{ 165, 195, 225, 255 }
              : (crit ? Color{ 255, 232, 130, 255 } : WHITE);
    spawnFloater(buf, fxX, fxY - 0.95f, col, crit ? 1.25f : 1.0f);
    if (isWeak) spawnFloater("WEAK!", fxX, fxY - 1.6f, Color{ 255, 185, 80, 255 });
    else if (isResist) spawnFloater("RESIST", fxX, fxY - 1.6f, Color{ 148, 186, 230, 255 });
    playSoundIf(g.assets.hit);
    if (f.hp <= 0) killFoe(idx);
}

void killFoe(int idx) {
    DunEnemyCombat& f = C.foes[idx];
    if (!f.alive) return;
    f.alive = false;
    f.collapsing = true;
    f.fade = 1.0f;
    f.hitFlash = 0.18f;
    spawnPop(foeDrawX(f), foeDrawY(f));
    g.defeatedCount++;
    if (f.id != 0) g.defeatedMonsters.insert(f.id);

    // Rewards land the moment the monster drops (brief §5), not in a results
    // curtain: gil, XP for every joined hero, and any level-up it triggers.
    g.gil += f.gil;
    for (int i = 0; i < 3; ++i) {
        if (!heroJoined(i)) continue;
        Hero& h = g.party[i];
        h.xp += f.xp;
        if (levelUpCheck(h) > 0) {
            spawnSheet(FXPV_UI_LEVEL_UP, C.vis[i].x, C.vis[i].y + 0.05f, 0.8f);
            spawnFloater("LEVEL UP!", C.vis[i].x, C.vis[i].y - 1.3f,
                         Color{ 255, 236, 140, 255 });
        }
    }
    char rew[96];
    snprintf(rew, sizeof(rew), "%s down: +%d XP  +%d Gil",
             enemyDef(f.kind).name, f.xp, f.gil);
    logAction(rew);

    if (f.kind == EN_SLIME || f.kind == EN_FROST_SLIME || f.kind == EN_BOG_SLIME ||
        f.kind == EN_GOLD_SLIME || f.kind == EN_SLIME_KING) {
        g.slimesSlain++;
        if (g.quests[QUEST_SLIMES].state == QS_ACTIVE)
            g.quests[QUEST_SLIMES].progress = std::min(6, g.slimesSlain);
    }
    if (f.drop >= 0 && f.drop < IT_COUNT && f.drop != IT_CROWN &&
        GetRandomValue(0, 99) < f.dropChance) {
        int loot = rollLootVariant(f.drop);
        addItem(loot, 1, true);
        pushToast(std::string("Found ") + itemDef(loot).name + "!");
    }
    if (f.boss) {
        g.bossDefeated = true;
        if (f.bossKind == EN_SLIME_KING) {
            if (itemCount(IT_CROWN) == 0) {
                addItem(IT_CROWN, 1, true);
                pushToast("Crown reclaimed! Return to Chief Rowan.");
            }
            if (g.quests[QUEST_CROWN].state == QS_ACTIVE) g.quests[QUEST_CROWN].progress = 1;
        } else if (C.guardianReward == GUARDIAN_WAYSTONE) {
            g.hasWaystone = true;
            pushToast("Waystone found! Vault cleared.");
        } else if (C.guardianReward == GUARDIAN_FRONTIER) {
            g.frontierGuardian = true;
            addItem(IT_ELIXIR, 1, true);
            pushToast("Frontier guardian felled! Elixir found.");
        }
    }
}

void applyHeroDamage(int slot, int dmg, bool crit, bool canPoison) {
    if (slot < 0 || slot >= 3) return;
    Hero& h = g.party[slot];
    if (h.ko) return;
    // Enemies strike every round now (was once per three hero turns), so
    // their damage is cut to a third here — the single funnel for all
    // enemy-to-hero hits (attack, skill, dual). Never below 1.
    dmg = std::max(1, dmg / 3);
    h.hp = std::max(0, h.hp - dmg);
    char buf[32];
    snprintf(buf, sizeof(buf), "%d", dmg);
    float x = C.vis[slot].x, y = C.vis[slot].y - 0.7f;
    spawnFloater(buf, x, y, Color{ 255, 110, 110, 255 }, crit ? 1.2f : 1.0f);
    playSoundIf(g.assets.hit);
    if (h.hp <= 0) {
        h.ko = true;
        h.poisoned = false;
        h.speedActions = 0;
        spawnFloater("K.O.", x, y - 0.7f, Color{ 255, 80, 80, 255 });
    } else if (canPoison && !h.poisoned && GetRandomValue(0, 99) < 22) {
        h.poisoned = true;
        spawnFloater("POISON!", x, y - 0.7f, Color{ 195, 115, 255, 255 });
    }
}

// ---------------------------------------------------------------- hero reach
bool physicalTileReach(int slot, int tx, int ty) {
    int dx = tx - C.trail[slot].tx, dy = ty - C.trail[slot].ty;
    if (std::abs(dx) <= 1 && std::abs(dy) <= 1)
        return dx != 0 || dy != 0;

    // The extra tiles extend only in this hero's current facing direction.
    int fx = 0, fy = 0;
    if (C.face[slot].row == 2) fx = C.face[slot].flip ? -1 : 1;
    else fy = C.face[slot].row == 1 ? -1 : 1;
    for (int distance = 2; distance <= slot + 1; ++distance)
        if (dx == fx * distance && dy == fy * distance) return true;

    // Preserve the existing additional cardinal range for bows.
    int weapon = itemBaseId(g.party[slot].weapon);
    int bowRange = weapon == IT_HUNTER_BOW ? 3 : weapon == IT_ELVEN_BOW ? 4 : 0;
    return bowRange > 0 && (dx == 0 || dy == 0) &&
           std::abs(dx) + std::abs(dy) <= bowRange &&
           visible(C.trail[slot].tx, C.trail[slot].ty, tx, ty);
}
bool spellTileReach(int slot, int tx, int ty) {
    int d = manhattan(C.trail[slot].tx, C.trail[slot].ty, tx, ty);
    return d > 0 && d <= 5 && visible(C.trail[slot].tx, C.trail[slot].ty, tx, ty);
}

// Physical reach follows the displayed slot pattern; spells need line of sight within range 5.
bool foeInMeleeReach(int slot, int foeIdx) {
    if (foeIdx < 0 || foeIdx >= (int)C.foes.size()) return false;
    const DunEnemyCombat& f = C.foes[foeIdx];
    return physicalTileReach(slot, f.tx, f.ty);
}

bool foeInSpellReach(int slot, int foeIdx, const SpellDef& sp) {
    (void)sp;   // SpellDef carries no range field; grid range is 5 + LoS (§4)
    if (foeIdx < 0 || foeIdx >= (int)C.foes.size()) return false;
    const DunEnemyCombat& f = C.foes[foeIdx];
    return spellTileReach(slot, f.tx, f.ty);
}

// Nearest foe the slot can actually strike, or -1.
int nearestMeleeFoe(int slot) {
    int best = -1, bestD = 1 << 30;
    for (int i = 0; i < (int)C.foes.size(); ++i) {
        if (!C.foes[i].alive || !foeInMeleeReach(slot, i)) continue;
        int d = manhattan(C.trail[slot].tx, C.trail[slot].ty, C.foes[i].tx, C.foes[i].ty);
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

int heroHitFoe(int slot, int foeIdx, const SpellDef* sp) {
    DunEnemyCombat& f = C.foes[foeIdx];
    Hero& h = g.party[slot];
    const bool viaSpell = (sp != nullptr);
    const int school = viaSpell ? sp->school : SCH_PHYS;
    ElemRank rank = enemyElemRank(f.kind, (school == SCH_NONE) ? SCH_PHYS : school);
    float mult = enemyElemMult(f.kind, (school == SCH_NONE) ? SCH_PHYS : school);
    bool crit = false;
    int dmg = 0;
    if (viaSpell && school != SCH_PHYS && school != SCH_NONE) {
        dmg = magicDamage(heroMag(h), sp->power, f.spi, mult) + slotMagicBonus(slot);
    } else {
        int atk = viaSpell ? (heroAtk(h) + sp->power / 2) : heroAtk(h);
        dmg = physicalDamage(atk, f.def, false, false, crit, 10, mult);
        dmg += slotPhysicalBonus(slot, h);
    }
    int pvfx = viaSpell ? spellPvfx(*sp)
                        : (crit ? FXPV_IMPACTS_CRIT_HIT : FXPV_MELEE_SWORD_COMBO);
    float fxX = foeDrawX(f), fxY = foeDrawY(f);
    spawnSheet(pvfx, fxX, fxY, viaSpell ? 1.0f : (crit ? 1.0f : 0.85f),
               school == SCH_FIRE || school == SCH_STORM);
    applyFoeDamage(foeIdx, dmg, crit, rank, fxX, fxY);
    return dmg;
}

int heroHealSpell(int slot, const SpellDef& sp, int targetHero) {
    Hero& h = g.party[slot];
    if (h.mp < sp.cost) return 0;
    h.mp -= sp.cost;
    if (strcmp(sp.name, "Speed") == 0) {
        g.party[targetHero].speedActions = 2;
        spawnFloater("SPEED!", C.vis[targetHero].x, C.vis[targetHero].y - 0.9f,
                     Color{ 150, 220, 255, 255 });
        logAction(std::string(heroDisplayName(h)) + " casts Speed on " + heroDisplayName(g.party[targetHero]) + "!");
        return 1;
    }
    if (strcmp(sp.name, "Revive") == 0) {
        Hero& t = g.party[targetHero];
        if (!t.ko) return 0;
        t.ko = false;
        t.poisoned = false;
        t.hp = std::max(1, t.maxHp / 2);
        spawnSheet(FXPV_HOLY_RESURRECT, C.vis[targetHero].x, C.vis[targetHero].y + 0.05f, 0.9f);
        spawnFloater("REVIVE!", C.vis[targetHero].x, C.vis[targetHero].y - 1.1f,
                     Color{ 255, 240, 140, 255 });
        playSoundIf(g.assets.heal);
        logAction(std::string(heroDisplayName(h)) + " revives " + heroDisplayName(t) + "!");
        return 1;
    }
    int amt = sp.power + heroMag(h) * 2 + slotMagicBonus(slot);
    int healed = 0;
    if (sp.aoe) {
        for (int i = 0; i < 3; ++i) {
            if (!heroJoined(i) || g.party[i].ko) continue;
            int before = g.party[i].hp;
            g.party[i].hp = std::min(g.party[i].maxHp, g.party[i].hp + amt);
            healed += g.party[i].hp - before;
            spawnSheet(FXPV_HOLY_REGEN_AURA, C.vis[i].x, C.vis[i].y + 0.05f, 0.8f);
            spawnFloater("+" + std::to_string(g.party[i].hp - before),
                         C.vis[i].x, C.vis[i].y - 0.9f, Color{ 110, 255, 140, 255 });
        }
        logAction(std::string(heroDisplayName(h)) + " casts " + sp.name + "!");
    } else {
        Hero& t = g.party[targetHero];
        if (!t.ko) {
            int before = t.hp;
            t.hp = std::min(t.maxHp, t.hp + amt);
            healed += t.hp - before;
            spawnFloater("+" + std::to_string(t.hp - before), C.vis[targetHero].x,
                         C.vis[targetHero].y - 0.9f, Color{ 110, 255, 140, 255 });
        }
        spawnSheet(spellPvfx(sp), C.vis[targetHero].x, C.vis[targetHero].y + 0.05f, 0.85f);
        logAction(std::string(heroDisplayName(h)) + " casts " + sp.name + " on " +
                  heroDisplayName(t) + "!");
    }
    playSoundIf(g.assets.heal);
    return std::max(1, healed);
}

int heroUseItem(int slot, int itemId, int targetHero) {
    Hero& t = g.party[targetHero];
    bool wasPoisoned = t.poisoned;
    bool applied = applyConsumable(itemId, targetHero);
    if (!applied && itemId == IT_TURBO_TONIC && !t.ko)
        applied = takeItem(itemId, 1);
    if (!applied) return 0;
    if (itemId == IT_TURBO_TONIC) t.speedActions = 2;
    int pvfx = FXPV_UI_TREASURE_GLINT;
    const char* tag = "+";
    if (itemId == IT_PHOENIX || itemId == IT_STAR_ELIXIR) { pvfx = FXPV_HOLY_RESURRECT; tag = "REVIVE!"; }
    else if (wasPoisoned && (itemId == IT_ANTIDOTE || itemId == IT_REMEDY)) tag = "CURED!";
    spawnSheet(pvfx, C.vis[targetHero].x, C.vis[targetHero].y + 0.05f, 0.85f);
    spawnFloater(tag, C.vis[targetHero].x, C.vis[targetHero].y - 0.95f,
                 Color{ 170, 255, 190, 255 });
    playSoundIf(g.assets.potion);
    logAction(std::string(heroDisplayName(g.party[slot])) + " uses " + itemDef(itemId).name +
              " on " + heroDisplayName(t) + "!");
    return 1;
}

// ---------------------------------------------------------------- outcomes
bool anyFoeAlive() {
    for (const auto& f : C.foes) if (f.alive) return true;
    return false;
}

void closeMenu() {
    C.menuOpen = false;
    C.menuStage = 0;
    C.pendingSpell = -1;
    C.pendingItem = -1;
}

void beginDefeat() {
    if (C.defeatT >= 0.0f) return;
    C.defeatT = 1.6f;
    closeMenu();
    setBanner("The party has fallen...", 3.0f);
    playSoundIf(g.assets.cancel);
}

// No victory curtain exists: every kill pays out on the spot in killFoe(), so
// the only outcome left to watch for is a wipe.
void checkOutcome() {
    if (C.defeatT >= 0.0f) return;
    if (aliveHeroes() == 0) beginDefeat();
}

// ---------------------------------------------------------------- turn flow
void beginPlayerPhase() {
    C.phase = DUN_TURN_PLAYER;
    C.leaderMoved = false;
    C.menuRow = 0;
    C.menuStage = 0;
    C.actingHero = 0;
    for (int i = 0; i < 3; ++i) {
        if (!heroAlive(i)) continue;
        C.actingHero = i;
        break;
    }
    C.menuHero = C.actingHero;
}

void autoFaceLeader() {
    int best = -1, bestD = 1 << 30;
    for (int i = 0; i < (int)C.foes.size(); ++i) {
        if (!C.foes[i].alive) continue;
        int d = manhattan(C.trail[0].tx, C.trail[0].ty, C.foes[i].tx, C.foes[i].ty);
        if (d < bestD) { bestD = d; best = i; }
    }
    if (best >= 0)
        faceToward(0, C.foes[best].tx - C.trail[0].tx, C.foes[best].ty - C.trail[0].ty);
}

// One enemy turn: the same weighted action selector the ATB battle uses, or a
// single greedy Manhattan step when the party is out of reach.
void enemyStep(int fi) {
    DunEnemyCombat& f = C.foes[fi];
    if (!f.alive) return;
    f.defending = false;
    f.energy = 0.0f;
    const EnemyDef& d = enemyDef(f.kind);
    int slot = nearestHeroSlot(f.tx, f.ty);
    if (slot < 0) return;
    int hx = C.trail[slot].tx, hy = C.trail[slot].ty;
    int dist = manhattan(f.tx, f.ty, hx, hy);

    const EnemyActionDef* act = nullptr;
    {
        int total = 0;
        const EnemyActionDef* cand[3]{};
        int w[3]{};
        int n = 0;
        const float hpPct = (float)f.hp / (float)std::max(1, f.maxHp);
        for (int i = 0; i < 3; ++i) {
            const EnemyActionDef& a = d.actions[i];
            if (a.rating == 0) continue;
            if (a.spCost > 0 && f.mp < a.spCost) continue;
            if (a.cond == ECOND_HP_HALF && hpPct > 0.50f) continue;
            if (a.cond == ECOND_HP_LOW && hpPct > 0.30f) continue;
            if (a.kind == EACT_CHARGE && f.charged) continue;
            if (a.kind == EACT_ESCAPE) continue;   // an on-map fight has nowhere to go
            if (a.kind == EACT_HEAL) {
                bool need = false;
                for (const auto& ally : C.foes)
                    if (ally.alive && ally.hp * 10 < ally.maxHp * 7) { need = true; break; }
                if (!need) continue;
            }
            cand[n] = &a; w[n] = a.rating; total += a.rating; ++n;
        }
        if (n > 0 && total > 0) {
            int roll = GetRandomValue(0, total - 1);
            for (int i = 0; i < n; ++i) {
                roll -= w[i];
                if (roll < 0) { act = cand[i]; break; }
            }
            if (!act) act = cand[0];
        }
    }
    const EnemyActKind kind = act ? act->kind : EACT_ATTACK;
    const float chg = f.charged ? 1.65f : 1.0f;
    int reach = 1;
    if (act && kind == EACT_SKILL) reach = (act->flags & EAF_AOE) ? 4 : 3;
    const bool inRange = dist <= reach && (dist <= 1 || visible(f.tx, f.ty, hx, hy));

    char b[128];
    if (inRange) {
        int sx = hx - f.tx, sy = hy - f.ty;
        if (std::abs(sx) >= std::abs(sy)) f.dir = (sx < 0) ? 3 : 1;
        else f.dir = (sy < 0) ? 0 : 2;
        switch (kind) {
            case EACT_DEFEND:
                f.defending = true;
                spawnSheet(FXPV_HOLY_BARRIER_BLOCK, foeDrawX(f), foeDrawY(f) - 0.2f, 0.6f);
                spawnFloater("GUARD", foeDrawX(f), foeDrawY(f) - 1.1f, Color{ 150, 210, 255, 255 });
                snprintf(b, sizeof(b), "%s braces for impact!", d.name);
                setBanner(b, 1.0f);
                break;
            case EACT_CHARGE:
                f.charged = true;
                spawnSheet(FXPV_STATUS_POWER_UP_AURA, foeDrawX(f), foeDrawY(f), 0.7f);
                spawnFloater("POWER UP!", foeDrawX(f), foeDrawY(f) - 1.2f, Color{ 255, 212, 92, 255 });
                snprintf(b, sizeof(b), "%s uses %s!", d.name,
                         (act->name && act->name[0]) ? act->name : "Charge");
                setBanner(b, 1.1f);
                break;
            case EACT_HEAL: {
                int best = fi;
                float low = (float)f.hp / (float)std::max(1, f.maxHp);
                for (int j = 0; j < (int)C.foes.size(); ++j) {
                    if (!C.foes[j].alive) continue;
                    float p = (float)C.foes[j].hp / (float)std::max(1, C.foes[j].maxHp);
                    if (p < low) { low = p; best = j; }
                }
                DunEnemyCombat& ally = C.foes[best];
                int amt = std::max(8, (int)roundf(act->power + f.spi * 0.9f));
                ally.hp = std::min(ally.maxHp, ally.hp + amt);
                spawnSheet(FXPV_HOLY_HOLY_HEAL, foeDrawX(ally), foeDrawY(ally), 0.75f);
                spawnFloater("+" + std::to_string(amt), foeDrawX(ally), foeDrawY(ally) - 1.1f,
                             Color{ 140, 255, 165, 255 });
                snprintf(b, sizeof(b), "%s casts %s!", d.name, act->name ? act->name : "Heal");
                setBanner(b, 1.15f);
                break;
            }
            case EACT_DUAL:
                snprintf(b, sizeof(b), "%s uses %s!", d.name, act->name ? act->name : "Double");
                setBanner(b, 1.2f);
                for (int hit = 0; hit < 2; ++hit) {
                    int ti = nearestHeroSlot(f.tx, f.ty);
                    if (ti < 0) break;
                    bool crit = false;
                    int dmg = physicalDamage((int)roundf(f.atk * chg), heroDef(g.party[ti]),
                                             false, false, crit, f.critChance);
                    dmg = std::max(1, (int)roundf((float)dmg * 0.68f));
                    spawnSheet(hit == 0 ? FXPV_MELEE_SHADOW_CLAW : FXPV_IMPACTS_CRIT_HIT,
                               C.vis[ti].x, C.vis[ti].y - 0.2f, 0.75f, true);
                    applyHeroDamage(ti, dmg, crit, false);
                }
                break;
            case EACT_SKILL: {
                const bool aoe = (act->flags & EAF_AOE) != 0;
                const bool drain = (act->flags & EAF_DRAIN) != 0;
                const bool poison = (act->flags & EAF_POISON) != 0;
                const bool phys = act->school == SCH_PHYS;
                snprintf(b, sizeof(b), "%s uses %s!", d.name, act->name ? act->name : "Skill");
                setBanner(b, 1.25f);
                if (act->spCost > 0) f.mp = std::max(0, f.mp - act->spCost);
                spawnSheet(FXPV_STATUS_POWER_UP_AURA, foeDrawX(f), foeDrawY(f), 0.6f);
                int pvfx = enemyPvfx(*act);
                int drained = 0;
                for (int ti = 0; ti < 3; ++ti) {
                    if (!heroAlive(ti)) continue;
                    if (!aoe && ti != slot) continue;
                    bool crit = false;
                    int dmg = 0;
                    if (phys) {
                        int powAtk = (int)roundf((float)(f.atk + act->power * 0.45f) * chg);
                        dmg = physicalDamage(powAtk, heroDef(g.party[ti]), false, false, crit, f.critChance);
                        if (aoe) dmg = std::max(1, (int)roundf((float)dmg * 0.72f));
                    } else {
                        int magStat = (int)roundf(std::max(f.spi, f.atk * 2 / 3) * 0.58f * chg);
                        dmg = magicDamage(magStat, act->power, heroSpirit(g.party[ti]), 1.0f);
                        if (aoe) dmg = std::max(1, (int)roundf((float)dmg * 0.78f));
                    }
                    spawnSheet(pvfx, C.vis[ti].x, C.vis[ti].y - 0.1f, phys ? 0.75f : 0.9f, !phys);
                    applyHeroDamage(ti, dmg, crit, poison);
                    drained += std::max(4, dmg / 2);
                    if (act->power >= 70) { C.flash = 0.4f; C.flashCol = schoolGlowColor(act->school); }
                }
                if (drain && drained > 0) {
                    f.hp = std::min(f.maxHp, f.hp + drained);
                    spawnFloater("+" + std::to_string(drained), foeDrawX(f), foeDrawY(f) - 1.1f,
                                 Color{ 150, 255, 165, 255 });
                }
                break;
            }
            case EACT_ATTACK:
            default: {
                bool crit = false;
                bool poison = act && (act->flags & EAF_POISON);
                int dmg = physicalDamage((int)roundf(f.atk * chg), heroDef(g.party[slot]),
                                         false, false, crit, f.critChance);
                f.charged = false;
                snprintf(b, sizeof(b), "%s strikes %s!", d.name, heroDisplayName(g.party[slot]));
                setBanner(b, 1.1f);
                spawnSheet(crit ? FXPV_IMPACTS_CRIT_HIT : FXPV_MELEE_SHADOW_CLAW,
                           C.vis[slot].x, C.vis[slot].y - 0.2f, crit ? 0.85f : 0.7f, true);
                applyHeroDamage(slot, dmg, crit, poison);
                break;
            }
        }
        logAction(b);
        return;
    }

    // Out of range: one greedy step toward the party (asleep mobs never move).
    // The dungeon's roaming residents walk the floor with the same rule.
    if (!enemyAwake(f)) return;
    int dx = hx - f.tx, dy = hy - f.ty;
    int dxs = (dx > 0) - (dx < 0);
    int dys = (dy > 0) - (dy < 0);
    int opts[2][2];
    if (std::abs(dy) > std::abs(dx)) {
        opts[0][0] = 0;       opts[0][1] = dys;
        opts[1][0] = dxs;     opts[1][1] = 0;
    } else {
        opts[0][0] = dxs;     opts[0][1] = 0;
        opts[1][0] = 0;       opts[1][1] = dys;
    }
    for (auto& o : opts) {
        if (o[0] == 0 && o[1] == 0) continue;
        int nx = f.tx + o[0], ny = f.ty + o[1];
        if (!walkable(nx, ny)) continue;
        if (partyAt(nx, ny)) continue;
        if (enemyAt(nx, ny, fi) >= 0) continue;
        f.fromX = foeDrawX(f);
        f.fromY = foeDrawY(f);
        f.tx = nx;
        f.ty = ny;
        f.visT = 0.0f;
        f.moving = true;
        if (std::abs(o[0]) >= std::abs(o[1])) f.dir = (o[0] < 0) ? 3 : 1;
        else f.dir = (o[1] < 0) ? 0 : 2;
        break;
    }
}

// ---------------------------------------------------------------- hero actions
bool executeHeroAction(int slot) {
    if (!heroAlive(slot)) return false;
    Hero& h = g.party[slot];
    int cmd = C.orderCmd[slot];
    if (cmd == 0) { logAction(std::string(heroDisplayName(h)) + " waits."); return false; }

    if (cmd == 1) {   // attack
        int fi = C.orderTarget[slot];
        if (fi < 0 || fi >= (int)C.foes.size() || !C.foes[fi].alive || !foeInMeleeReach(slot, fi))
            fi = nearestMeleeFoe(slot);
        if (fi < 0) {
            logAction(std::string(heroDisplayName(h)) + " has no enemy in reach.");
            return false;
        }
        faceToward(slot, C.foes[fi].tx - C.trail[slot].tx, C.foes[fi].ty - C.trail[slot].ty);
        heroHitFoe(slot, fi, nullptr);
        logAction(std::string(heroDisplayName(h)) + " attacks " +
                  enemyDef(C.foes[fi].kind).name + "!");
        return true;
    }
    if (cmd == 2) {   // skill
        SpellList sl = spellsFor(h.klass, h.level);
        int si = C.orderSpell[slot];
        if (si < 0 || si >= sl.count) return false;
        const SpellDef& sp = sl.spells[si];
        if (h.mp < sp.cost) { logAction("Not enough MP!"); return false; }
        if (sp.ally) {
            int ti = C.orderTarget[slot];
            if (ti < 0 || ti >= 3 || !heroJoined(ti)) ti = slot;
            return heroHealSpell(slot, sp, ti) > 0;
        }
        int fi = C.orderTarget[slot];
        if (fi < 0 || fi >= (int)C.foes.size() || !C.foes[fi].alive ||
            !foeInSpellReach(slot, fi, sp)) {   // AoE centers must be in reach too
            fi = -1;
            int bestD = 1 << 30;
            for (int i = 0; i < (int)C.foes.size(); ++i) {
                if (!C.foes[i].alive || !foeInSpellReach(slot, i, sp)) continue;
                int d = manhattan(C.trail[slot].tx, C.trail[slot].ty, C.foes[i].tx, C.foes[i].ty);
                if (d < bestD) { bestD = d; fi = i; }
            }
        }
        if (fi < 0) {
            logAction(std::string(sp.name) + ": no target in range.");
            return false;
        }
        h.mp = std::max(0, h.mp - sp.cost);
        faceToward(slot, C.foes[fi].tx - C.trail[slot].tx, C.foes[fi].ty - C.trail[slot].ty);
        if (sp.aoe) {
            // AoE hits every enemy in the 3x3 tile radius around the target.
            ElemRank rank = enemyElemRank(C.foes[fi].kind, (sp.school == SCH_NONE) ? SCH_PHYS : sp.school);
            float mult = enemyElemMult(C.foes[fi].kind, (sp.school == SCH_NONE) ? SCH_PHYS : sp.school);
            int pvfx = spellPvfx(sp);
            int tx0 = C.foes[fi].tx, ty0 = C.foes[fi].ty;
            for (int i = 0; i < (int)C.foes.size(); ++i) {
                DunEnemyCombat& f = C.foes[i];
                if (!f.alive) continue;
                if (std::abs(f.tx - tx0) > 1 || std::abs(f.ty - ty0) > 1) continue;
                bool crit = false;
                int dmg = 0;
                if (sp.school == SCH_PHYS) {
                    dmg = physicalDamage(heroAtk(h) + sp.power / 2, f.def, false, false, crit, 12, mult);
                    dmg += slotPhysicalBonus(slot, h);
                } else {
                    dmg = magicDamage(heroMag(h), sp.power, f.spi, mult) + slotMagicBonus(slot);
                }
                spawnSheet(pvfx, foeDrawX(f), foeDrawY(f), 1.05f,
                           sp.school == SCH_FIRE || sp.school == SCH_STORM);
                applyFoeDamage(i, dmg, crit, rank, foeDrawX(f), foeDrawY(f));
            }
            if (sp.power >= 70) { C.flash = 0.5f; C.flashCol = schoolGlowColor(sp.school); }
        } else {
            heroHitFoe(slot, fi, &sp);
        }
        logAction(std::string(heroDisplayName(h)) + " uses " + sp.name + "!");
        return true;
    }
    if (cmd == 3) {   // item
        int id = C.orderItem[slot];
        int ti = C.orderTarget[slot];
        if (ti < 0 || ti >= 3 || !heroJoined(ti)) ti = slot;
        if (id == IT_SMOKE_BOMB) {
            int fi = C.orderTarget[slot];
            if (fi < 0 || fi >= (int)C.foes.size() || !C.foes[fi].alive ||
                !spellTileReach(slot, C.foes[fi].tx, C.foes[fi].ty)) return false;
            if (!takeItem(id, 1)) return false;
            int tx = C.foes[fi].tx, ty = C.foes[fi].ty;
            spawnSheet(FXPV_EXPLOSIONS_SMALL_EXPLOSION, tx + 0.5f, ty + 0.5f);
            for (int i = 0; i < (int)C.foes.size(); ++i) {
                auto& f = C.foes[i];
                if (f.alive && std::abs(f.tx - tx) <= 1 && std::abs(f.ty - ty) <= 1 &&
                    visible(tx, ty, f.tx, f.ty))
                    applyFoeDamage(i, itemDef(id).power, false, ER_C, foeDrawX(f), foeDrawY(f));
            }
            logAction(std::string(heroDisplayName(h)) + " throws a Bomb!");
            return true;
        }
        if (id >= 0 && id < IT_COUNT && heroUseItem(slot, id, ti)) return true;
        logAction("Item has no effect.");
        return false;
    }
    return false;
}

// ---------------------------------------------------------------- auto turns
// Task note: a KO'd hero sinks to slot 3 automatically — slot 2 goes to slot 1,
// slot 3 goes to slot 2 (survivors shift forward, relative order preserved).
void sinkDeadHeroes() {
    int n = partyCount();
    if (n < 2) return;
    Hero aliveH[3], deadH[3];
    int na = 0, nd = 0;
    for (int i = 0; i < n; ++i) {
        if (g.party[i].ko) deadH[nd++] = g.party[i];
        else               aliveH[na++] = g.party[i];
    }
    if (nd == 0) return;
    int k = 0;
    for (int i = 0; i < na; ++i) g.party[k++] = aliveH[i];
    for (int i = 0; i < nd; ++i) g.party[k++] = deadH[i];
}

// Resolve a player action or step, followed by one turn for each active enemy.
void resolveRound(bool requireAction, int actionHero) {
    if (!C.session || C.defeatT >= 0.0f || actionHero < 0 || actionHero >= 3) return;
    int speedBefore = g.party[actionHero].speedActions;
    bool refreshSpeed = false;
    if (requireAction && C.orderTarget[actionHero] == actionHero) {
        int cmd = C.orderCmd[actionHero];
        if (cmd == 3 && C.orderItem[actionHero] == IT_TURBO_TONIC) refreshSpeed = true;
        if (cmd == 2) {
            SpellList sl = spellsFor(g.party[actionHero].klass, g.party[actionHero].level);
            int si = C.orderSpell[actionHero];
            refreshSpeed = si >= 0 && si < sl.count && strcmp(sl.spells[si].name, "Speed") == 0;
        }
    }
    std::vector<bool> defending;
    if (requireAction) {
        defending.reserve(C.foes.size());
        for (const auto& f : C.foes) defending.push_back(f.defending);
    }
    for (auto& f : C.foes) if (f.alive) f.defending = false;

    // Execute the selected hero’s command before the enemy phase.
    C.phase = DUN_TURN_FOLLOWERS;
    bool acted = false;
    for (int i = 0; i < 3; ++i) {
        if (!C.orderCmd[i]) continue;
        acted |= executeHeroAction(i);
        C.orderCmd[i] = 0;
        if (C.defeatT >= 0.0f) { C.phase = DUN_TURN_PLAYER; return; }
    }
    if (requireAction && !acted) {
        for (size_t i = 0; i < defending.size(); ++i) C.foes[i].defending = defending[i];
        C.phase = DUN_TURN_PLAYER;
        return;
    }
    const bool freeAction = advanceSpeedBuff(speedBefore, g.party[actionHero].speedActions, refreshSpeed);
    // Poison ticks at the end of the party's half, as in the old battle.
    for (int i = 0; i < 3; ++i) {
        if (!heroJoined(i) || g.party[i].ko || !g.party[i].poisoned) continue;
        int pdmg = std::max(1, g.party[i].maxHp / 14);
        g.party[i].hp = std::max(1, g.party[i].hp - pdmg);
        spawnFloater("-" + std::to_string(pdmg) + " PSN", C.vis[i].x, C.vis[i].y - 1.0f,
                     Color{ 195, 115, 255, 255 });
    }
    for (int i = 0; i < 3; ++i) {
        C.orderSpell[i] = -1;
        C.orderItem[i] = -1;
        C.orderTarget[i] = -1;
    }
    C.turn++;

    // Enemy phase: every active DunMob takes 1 turn — an action if it is in
    // range/Line-of-Sight of a party tile, otherwise one greedy step toward
    // the caterpillar (asleep mobs beyond the awake bubble skip pathfinding).
    C.phase = DUN_TURN_ENEMIES;
    for (int i = 0; !freeAction && i < (int)C.foes.size(); ++i) {
        if (!C.foes[i].alive) continue;
        enemyStep(i);
        if (C.defeatT >= 0.0f) break;
    }
    sinkDeadHeroes();   // KO'd heroes sink to slot 3 before the next phase
    checkOutcome();     // party wiped during the round → game-over curtain
    C.phase = DUN_TURN_PLAYER;
    C.leaderMoved = false;
}

// One leader step (town/overworld chain sessions): move or bump, then the
// whole turn loop resolves in the same instant.
int tryStep(int dx, int dy) {
    if (!C.session || C.phase != DUN_TURN_PLAYER) return 0;
    if (C.menuOpen || C.defeatT >= 0.0f) return 0;
    if (!heroAlive(0)) return 0;
    if (dx == 0 && dy == 0) return 0;
    int tx = C.trail[0].tx + dx, ty = C.trail[0].ty + dy;
    faceToward(0, dx, dy);
    int fi = enemyAt(tx, ty);
    if (fi >= 0 && std::abs(dx) + std::abs(dy) == 1) {
        // Bump attack: no menu, the strike is the move.
        setBanner(std::string(heroDisplayName(g.party[0])) + " attacks " +
                  enemyDef(C.foes[fi].kind).name + "!", 1.0f);
        heroHitFoe(0, fi, nullptr);
        checkOutcome();
        if (C.defeatT < 0.0f) resolveRound();
        return 1;
    }
    if (!walkable(tx, ty) || enemyAt(tx, ty) >= 0) { pulseBlocked(); return 0; }
    moveChain(tx, ty);
    playSoundIf(g.assets.cursor);
    resolveRound();
    return 1;
}

} // namespace

// ================================================================ public API
namespace { void stepToward(int tx, int ty); }
void duncombatEnter(const DunFieldView& field, int leadTx, int leadTy, int zoneLevel,
                    int leadDx, int leadDy, bool persistent) {
    C = DunCombatState{};
    C.session = true;
    C.persistent = persistent;
    C.field = field;
    C.zoneLevel = std::max(1, zoneLevel);
    C.lastStepDx = (leadDx != 0 || leadDy != 0) ? leadDx : 0;
    C.lastStepDy = (leadDx != 0 || leadDy != 0) ? leadDy : 1;
    snapChain(leadTx, leadTy);
    beginPlayerPhase();
}

void duncombatLeave() {
    C = DunCombatState{};
}

bool duncombatSession() { return C.session; }

void duncombatSpawnFoe(uint64_t id, EnemyKind kind, int tx, int ty, int zoneLevel) {
    DunEnemyCombat f;
    f.id = id;
    f.kind = kind;
    f.tx = tx; f.ty = ty;
    const EnemyDef& d = enemyDef(kind);
    f.maxHp = std::max(12, d.hp);
    f.hp = f.maxHp;
    f.maxMp = std::max(0, d.mp);
    f.mp = f.maxMp;
    f.atk = std::max(4, d.atk);
    f.def = std::max(1, d.def);
    f.spi = std::max(1, d.spi);
    f.spd = d.spd;
    f.critChance = d.critChance;
    // The same native-tier scaling battleStart() used for a wandering mob.
    int nativeLv = enemyNativeLevel(d.tier);
    int delta = std::max(-3, std::min(12, std::max(1, zoneLevel) - nativeLv));
    f.maxHp = std::max(6, (int)roundf(d.hp * std::max(0.75f, 1.0f + delta * 0.08f) * 0.75f));
    f.hp = f.maxHp;
    f.atk = std::max(4, (int)roundf(d.atk * std::max(0.78f, 1.0f + delta * 0.055f)));
    f.def = std::max(1, (int)roundf(d.def * std::max(0.78f, 1.0f + delta * 0.045f)));
    f.spi = std::max(1, (int)roundf(d.spi * std::max(0.78f, 1.0f + delta * 0.045f)));
    f.xp = std::max(8, (int)roundf(d.xp * std::max(0.80f, 1.0f + delta * 0.07f)));
    f.gil = std::max(6, (int)roundf(d.gil * std::max(0.80f, 1.0f + delta * 0.07f)));
    f.drop = d.drop;
    f.dropChance = d.dropChance;
    f.fromX = foeDrawX(f);
    f.fromY = foeDrawY(f);
    f.visT = 1.0f;
    C.foes.push_back(f);
}

bool duncombatBeginEncounter(const std::vector<EnemyKind>& kinds, int zoneLevel,
                             bool isBoss, GuardianReward reward, uint64_t fieldMonsterId,
                             int spawnTx, int spawnTy, bool spar) {
    C.spar = spar;
    C.isBoss = isBoss;
    C.guardianReward = reward;
    C.zoneLevel = std::max(1, zoneLevel);
    C.defeatT = -1.0f;
    C.turn = 1;
    // Scripted fights on towns/overworld start from a fresh roster; a dungeon
    // keeps its roaming residents (`DunMob`s) alive on the floor, so only the
    // previous fight's corpses are swept away here.
    if (!C.persistent) C.foes.clear();
    else C.foes.erase(std::remove_if(C.foes.begin(), C.foes.end(),
                                     [](const DunEnemyCombat& f) { return !f.alive; }),
                      C.foes.end());
    C.fx.clear();
    C.floaters.clear();
    beginPlayerPhase();

    // Scale exactly like battleStart(): relative to the native tier anchor.
    const int crewSize = partyCount();
    for (int i = 0; i < (int)kinds.size(); ++i) {
        EnemyKind k = kinds[i];
        const EnemyDef& d = enemyDef(k);
        int nativeLv = enemyNativeLevel(d.tier);
        int delta = std::max(-3, std::min(12, C.zoneLevel - nativeLv));
        float hpScale  = std::max(0.75f, 1.0f + delta * 0.08f);
        float atkScale = std::max(0.78f, 1.0f + delta * 0.055f);
        float defScale = std::max(0.78f, 1.0f + delta * 0.045f);
        float rewScale = std::max(0.80f, 1.0f + delta * 0.07f);
        bool boss = (k == EN_SLIME_KING) || (isBoss && i == 0);
        if (!boss) {
            if (crewSize == 1) { hpScale *= 0.80f; atkScale *= 0.78f; }
            else if (crewSize == 2) { hpScale *= 0.90f; atkScale *= 0.88f; }
        }
        if (k == EN_SLIME_KING) {
            int bossDelta = std::max(0, std::min(10, C.zoneLevel - 6));
            hpScale  = 1.0f + bossDelta * 0.06f;
            atkScale = 1.0f + bossDelta * 0.04f;
            defScale = 1.0f + bossDelta * 0.03f;
            rewScale = 1.0f + bossDelta * 0.05f;
        } else if (isBoss && i == 0) {
            hpScale *= 1.48f;
            atkScale *= 1.08f;
            defScale *= 1.06f;
            rewScale *= 1.85f;
        }
        DunEnemyCombat f;
        f.kind = k;
        f.id = (i == 0) ? fieldMonsterId : (uint64_t)(fieldMonsterId ^ (0x9e3779b97f4a7c15ull * (uint64_t)(i + 1)));
        f.boss = boss;
        f.bossKind = k;
        f.maxHp = std::max(6, (int)roundf(d.hp * hpScale * 0.75f));
        f.hp = f.maxHp;
        f.maxMp = std::max(0, (int)roundf(d.mp * (boss ? 1.35f : 1.0f)));
        f.mp = f.maxMp;
        f.atk = std::max(4, (int)roundf(d.atk * atkScale));
        f.def = std::max(1, (int)roundf(d.def * defScale));
        f.spi = std::max(1, (int)roundf(d.spi * defScale));
        f.spd = d.spd;
        f.critChance = d.critChance;
        f.xp  = std::max(8, (int)roundf(d.xp * rewScale));
        f.gil = std::max(6, (int)roundf(d.gil * rewScale));
        f.drop = d.drop;
        f.dropChance = d.dropChance;
        // Ring the party, preferring the tile the ambush came from.
        static const int ring[8][2] = { {0,1},{0,-1},{1,0},{-1,0},{1,1},{-1,1},{1,-1},{-1,-1} };
        int px = C.trail[0].tx, py = C.trail[0].ty;
        bool placed = false;
        if (i == 0 && walkable(spawnTx, spawnTy) && !partyAt(spawnTx, spawnTy) &&
            enemyAt(spawnTx, spawnTy) < 0) {
            f.tx = spawnTx; f.ty = spawnTy; placed = true;
        }
        for (int r = 1; r <= 5 && !placed; ++r) {
            for (const auto& o : ring) {
                int tx = px + o[0] * r, ty = py + o[1] * r;
                if (!walkable(tx, ty) || partyAt(tx, ty) || enemyAt(tx, ty) >= 0) continue;
                f.tx = tx; f.ty = ty; placed = true;
                break;
            }
        }
        if (!placed) { f.tx = spawnTx; f.ty = spawnTy; }
        f.fromX = foeDrawX(f);
        f.fromY = foeDrawY(f);
        f.visT = 1.0f;
        C.foes.push_back(f);
    }
    if (!C.foes.empty()) {
        if (isBoss) setBanner(std::string("The guardian: ") + enemyDef(C.foes[0].kind).name + "!", 2.2f);
        else if (C.foes.size() == 1) setBanner(std::string("A wild ") + enemyDef(C.foes[0].kind).name + " attacks!", 1.6f);
        else setBanner("Monsters attack!", 1.6f);
    }
    autoFaceLeader();
    if (!(g.tutorialMask & TUT_BATTLE)) {
        g.tutorialMask |= TUT_BATTLE;
        logAction("TIP: bump an enemy to attack. Click a hero for commands.");
    }
    playSoundIf(g.assets.encounter);
    return !C.foes.empty();
}

bool duncombatBeginBoss(EnemyKind kind, int zoneLevel, GuardianReward reward,
                        uint64_t guardianId, int spawnTx, int spawnTy) {
    return duncombatBeginEncounter({ kind }, zoneLevel, true, reward, guardianId, spawnTx, spawnTy);
}

void duncombatOnFieldClick(int tx, int ty) {
    if (!C.session) return;
    if (C.phase != DUN_TURN_PLAYER || C.menuOpen || C.defeatT >= 0.0f) return;
    // Clicking any of the three heroes opens that hero's action menu (task §2).
    int slot = -1;
    if (partyAt(tx, ty, &slot)) {
        duncombatSelectHero(slot);
        return;
    }
    stepToward(tx, ty);
}

void duncombatOpenHeroMenu(int heroIdx) {
    C.menuOpen = true;
    C.menuStage = 0;
    C.menuHero = std::max(0, std::min(2, heroIdx));
    C.menuRow = 0;
    C.subCursor = 0;
    C.targetCursor = 0;
    C.pendingSpell = -1;
    C.pendingItem = -1;
    playSoundIf(g.assets.confirm);
}

void duncombatCloseMenu() {
    closeMenu();
    playSoundIf(g.assets.cancel);
}

void duncombatSelectHero(int heroIdx) {
    if (!heroJoined(heroIdx) || !heroAlive(heroIdx)) return;
    duncombatOpenHeroMenu(heroIdx);
}

void duncombatSetCam(float camX, float camY) {
    if (!C.session) return;
    C.camX = camX;
    C.camY = camY;
}

void duncombatUpdate(float dt) {
    if (!C.session) return;
    if (C.bannerT > 0.0f) C.bannerT = std::max(0.0f, C.bannerT - dt);
    if (C.logT > 0.0f) C.logT = std::max(0.0f, C.logT - dt);
    if (C.flash > 0.0f) C.flash = std::max(0.0f, C.flash - dt * 2.6f);

    // sprite lerps
    for (int i = 0; i < 3; ++i) {
        if (C.vis[i].t < CHAIN_LERP) {
            C.vis[i].t = std::min(CHAIN_LERP, C.vis[i].t + dt);
            float k = C.vis[i].t / CHAIN_LERP;
            C.vis[i].x = C.vis[i].fromX + (tileCx(C.trail[i].tx) - C.vis[i].fromX) * k;
            C.vis[i].y = C.vis[i].fromY + (tileFy(C.trail[i].ty) - C.vis[i].fromY) * k;
        } else {
            C.vis[i].x = tileCx(C.trail[i].tx);
            C.vis[i].y = tileFy(C.trail[i].ty);
        }
    }
    for (auto& f : C.foes) {
        if (f.visT < CHAIN_LERP) {
            f.visT = std::min(CHAIN_LERP, f.visT + dt);
        }
        if (f.hitT > 0.0f) f.hitT = std::max(0.0f, f.hitT - dt);
        if (f.hitFlash > 0.0f) f.hitFlash = std::max(0.0f, f.hitFlash - dt);
        if (f.collapsing && f.fade > 0.0f) f.fade = std::max(0.0f, f.fade - dt * 2.4f);
    }
    // floaters / fx
    for (auto& fl : C.floaters) { fl.life -= dt; fl.y += fl.vy * dt * 0.035f; }
    C.floaters.erase(std::remove_if(C.floaters.begin(), C.floaters.end(),
                                    [](const DunCombatFloater& f) { return f.life <= 0.0f; }),
                     C.floaters.end());
    for (auto& e : C.fx) e.t += dt;
    C.fx.erase(std::remove_if(C.fx.begin(), C.fx.end(),
                              [](const DunCombatFx& e) { return e.t > std::max(e.maxLife, 0.01f); }),
               C.fx.end());

    // A wipe is the only curtain: hand the party to the game-over screen.
    if (C.defeatT >= 0.0f) {
        C.defeatT -= dt;
        if (C.defeatT <= 0.0f) {
            C.defeatT = -1.0f;
            if (C.spar) {
                // Practice bout: the guide patches the crew up, exactly as the
                // ATB spar did on its way back to town.
                for (int i = 0; i < 3; ++i) {
                    g.party[i].hp = g.party[i].maxHp;
                    g.party[i].mp = g.party[i].maxMp;
                    g.party[i].ko = false;
                    g.party[i].poisoned = false;
                }
                pushToast("The guide calls the bout. HP & MP restored.");
                if (!C.persistent) C = DunCombatState{};
                else beginPlayerPhase();
            } else {
                g.mode = MODE_GAMEOVER;
            }
        }
        return;
    }
    // A town / overworld fight is transient: once its roster is cleared the
    // map gets its field back. (No results curtain — killFoe already paid out.)
    if (!C.persistent && !anyFoeAlive()) {
        if (C.spar) {
            for (int i = 0; i < 3; ++i) {
                g.party[i].hp = g.party[i].maxHp;
                g.party[i].mp = g.party[i].maxMp;
                g.party[i].ko = false;
                g.party[i].poisoned = false;
            }
            pushToast("Great spar! Guide Mara restored HP & MP.");
        }
        C = DunCombatState{};
        g.encounterGrace = 3.5f;
        return;
    }
    if (C.bumpCd > 0.0f) C.bumpCd = std::max(0.0f, C.bumpCd - dt);
}

// ================================================================ drawing
float duncombatHeroSortY(int slot) { return C.vis[slot].y * TILE; }

void duncombatDrawHero(int slot, float camX, float camY) {
    if (!heroJoined(slot)) return;
    const Hero& h = g.party[slot];
    float cx = floorf(C.vis[slot].x * TILE) - camX;
    float fy = floorf((C.vis[slot].y + 0.35f) * TILE) - camY;
    int frame = (C.vis[slot].t < CHAIN_LERP) ? (1 + ((int)(g.totalTime * 9.0f) & 1)) : 0;
    Color tint = WHITE;
    if (h.ko) tint = Color{ 130, 120, 150, 220 };
    else if (h.poisoned) tint = Color{ 215, 175, 255, 255 };
    else if (slot == C.actingHero && C.phase == DUN_TURN_PLAYER && !C.menuOpen) {
        float p = 0.6f + 0.4f * sinf(g.totalTime * 7.0f);
        DrawEllipse((int)cx, (int)fy - 1, 7.0f, 2.6f, Fade(Color{ 255, 232, 118, 255 }, 0.35f * p));
    }
    DrawEllipse((int)cx, (int)fy - 1, 5.5f, 2.5f, Fade(BLACK, 0.30f));
    if (h.ko) {
        drawHeroWalkSprite(h, 2, frame, { floorf(cx - 12.0f), floorf(fy - 12.0f), 24.0f, 32.0f },
                           true, tint, 90.0f, { 12.0f, 16.0f });
    } else {
        drawHeroWalkSprite(h, C.face[slot].row, frame,
                           { floorf(cx - 12.0f), floorf(fy - 32.0f), 24.0f, 32.0f },
                           C.face[slot].row == 2 && C.face[slot].flip, tint);
    }
    if (!h.ko && h.speedActions > 0)
        drawWorldLabel("SPD", cx, fy - 41.0f, Color{ 150, 220, 255, 255 }, 8);
}

int duncombatFoeCount() { return (int)C.foes.size(); }

bool duncombatFoeInfo(uint64_t id, bool* alive, int* tx, int* ty) {
    for (int i = 0; i < (int)C.foes.size(); ++i) {
        if (C.foes[i].id != id) continue;
        if (alive) *alive = C.foes[i].alive;
        if (tx) *tx = C.foes[i].tx;
        if (ty) *ty = C.foes[i].ty;
        return true;
    }
    return false;
}

void duncombatRemoveFoe(uint64_t id) {
    C.foes.erase(std::remove_if(C.foes.begin(), C.foes.end(),
                                [id](const DunEnemyCombat& f) { return f.id == id; }),
                 C.foes.end());
}
int duncombatGraveyardOccupancy(int width, int height, std::vector<uint8_t>& occupied) {
    C.foes.erase(std::remove_if(C.foes.begin(), C.foes.end(),
        [](const DunEnemyCombat& f) { return !f.alive && f.fade <= 0.01f; }), C.foes.end());
    occupied.assign((size_t)width * height, 0);
    int alive = 0;
    for (const auto& f : C.foes) {
        if (!f.alive) continue;
        ++alive;
        if (f.tx >= 0 && f.tx < width && f.ty >= 0 && f.ty < height)
            occupied[(size_t)f.ty * width + f.tx] = 1;
    }
    return alive;
}
float duncombatFoeSortY(int idx) {
    if (idx < 0 || idx >= (int)C.foes.size()) return 0.0f;
    const DunEnemyCombat& f = C.foes[idx];
    float y = (f.visT < CHAIN_LERP)
                ? f.fromY + (tileFy(f.ty) - f.fromY) * (f.visT / CHAIN_LERP)
                : tileFy(f.ty);
    return (y + 0.35f) * TILE;
}

void duncombatDrawFoe(int idx, float camX, float camY) {
    if (idx < 0 || idx >= (int)C.foes.size()) return;
    const DunEnemyCombat& f = C.foes[idx];
    if (!f.alive && !(f.collapsing && f.fade > 0.01f)) return;
    const float sc = enemyDungeonScale(f.kind, f.boss);
    const bool flying = enemyIsFlying(f.kind);
    float xx = (f.visT < CHAIN_LERP)
                 ? f.fromX + (foeDrawX(f) - f.fromX) * (f.visT / CHAIN_LERP)
                 : foeDrawX(f);
    float yy = (f.visT < CHAIN_LERP)
                 ? f.fromY + (foeDrawY(f) - f.fromY) * (f.visT / CHAIN_LERP)
                 : foeDrawY(f);
    float bob = flying ? (-2.6f + sinf(g.totalTime * 3.4f + idx) * 1.3f) : 0.0f;
    float sx = floorf(xx * TILE) - camX;
    float sy = floorf((yy + 0.35f) * TILE) - camY;
    float shRx = std::max(5.5f, 24.0f * sc * 0.32f);
    DrawEllipse((int)sx, (int)sy - 1, shRx, 2.5f, Fade(BLACK, flying ? 0.26f : 0.38f));
    Color tint = WHITE;
    if (f.hitFlash > 0.0f) tint = WHITE;
    else if (f.hitT > 0.0f && ((int)(f.hitT * 30.0f) & 1)) tint = Color{ 255, 130, 130, 255 };
    else if (f.charged) {
        float glow = 0.5f + 0.5f * sinf(g.totalTime * 11.0f);
        tint = Color{ 255, (unsigned char)(230 + glow * 25), (unsigned char)(150 + glow * 55), 255 };
    }
    int animStep = (int)floorf(g.totalTime * (flying ? 5.2f : (f.moving ? 4.2f : 2.0f)) + idx);
    if (f.collapsing) {
        float k = std::max(0.0f, std::min(1.0f, f.fade));
        float shrink = 0.35f + 0.65f * k;
        tint.a = (unsigned char)(255.0f * k);
        drawMonsterSprite(f.kind, f.dir, animStep, sx, sy + bob, sc * shrink, tint);
    } else {
        drawMonsterSprite(f.kind, f.dir, animStep, sx, sy + bob, sc, tint);
        if (f.defending) {
            float rr = std::max(10.0f, 24.0f * sc * 0.45f);
            DrawRing({ sx, sy - rr * 0.7f }, rr - 1.5f, rr, 0, 360, 18,
                     Fade(Color{ 130, 200, 255, 255 }, 0.52f));
        }
        // Health pip above the foe (kept tiny so the map stays readable).
        float bw = std::max(16.0f, 22.0f * sc);
        float hpPct = (float)f.hp / std::max(1, f.maxHp);
        DrawRectangle((int)floorf(sx - bw * 0.5f) - 1, (int)floorf(sy + 3.0f), (int)bw + 2, 4,
                      Color{ 8, 10, 20, 190 });
        drawBar(floorf(sx - bw * 0.5f), floorf(sy + 4.0f), bw, 2, hpPct,
                f.boss ? Color{ 255, 192, 68, 255 }
                       : (hpPct > 0.35f ? Color{ 232, 88, 88, 255 } : Color{ 255, 148, 64, 255 }),
                Color{ 32, 20, 28, 230 });
        if (!enemyAwake(f)) {
            drawWorldLabel("Zzz", sx, sy - (float)enemyVisualHeight(f.kind, f.dir) * sc - 8.0f,
                           Fade(Color{ 180, 200, 230, 255 }, 0.7f), 8);
        } else {
            float blink = 0.55f + 0.45f * sinf(g.totalTime * 4.0f);
            drawWorldLabel("!", sx, sy - (float)enemyVisualHeight(f.kind, f.dir) * sc - 10.0f,
                           Fade(Color{ 255, 120, 110, 255 }, blink), 8);
        }
    }
}

// Legacy effect sprites (fxSlash etc.) for the plain "poof" pops.
static Texture2D* legacyFxTex(int kind) {
    switch (kind) {
        case 4: return &g.assets.fxImpact;
        case 5: return &g.assets.fxPoof;
        case 2: return &g.assets.fxSpark;
        case 3: return &g.assets.fxSparkle;
        default: return &g.assets.fxSlash;
    }
}

void duncombatDrawOverlay(float camX, float camY) {
    if (C.menuOpen) {
        bool showAttack = C.menuRow == DUN_CMD_ATTACK && C.menuStage != 1;
        SpellList sl = spellsFor(g.party[C.menuHero].klass, g.party[C.menuHero].level);
        int si = C.menuStage == 1 ? C.subCursor : C.pendingSpell;
        bool showSpell = C.menuRow == DUN_CMD_SKILL && si >= 0 && si < sl.count && !sl.spells[si].ally;
        bool showBomb = C.menuRow == DUN_CMD_ITEM && C.menuStage == 2 && C.pendingItem == IT_SMOKE_BOMB;
        if (showAttack || showSpell || showBomb) {
            int slot = C.menuHero, range = showAttack ? slot + 1 : 5;
            if (showAttack && itemBaseId(g.party[slot].weapon) == IT_HUNTER_BOW) range = std::max(range, 3);
            if (showAttack && itemBaseId(g.party[slot].weapon) == IT_ELVEN_BOW) range = std::max(range, 4);
            int hx = C.trail[slot].tx, hy = C.trail[slot].ty;
            for (int dy = -range; dy <= range; ++dy) for (int dx = -range; dx <= range; ++dx) {
                int tx = hx + dx, ty = hy + dy;
                if (!fieldOpen(tx, ty)) continue;
                bool reach = showAttack ? physicalTileReach(slot, tx, ty) : spellTileReach(slot, tx, ty);
                if (!reach) continue;
                int x = (int)floorf(tx * TILE - camX), y = (int)floorf(ty * TILE - camY);
                DrawRectangle(x, y, TILE, TILE, Color{85, 200, 240, 55});
                DrawRectangleLines(x, y, TILE, TILE, Color{140, 225, 255, 150});
            }
        }
    }
    // PVFX sheets, anchored on the foot tile (like every other world label).
    for (const auto& e : C.fx) {
        if (e.pvfx < 0 || e.pvfx >= FXPV_COUNT) continue;
        Texture2D& tex = g.assets.fxPvfx[e.pvfx];
        if (!tex.id) continue;
        const FxPvfxDef& d = FX_PVFX[e.pvfx];
        int frame = (int)(e.t * 1000.0f / std::max(1, d.frameMs));
        if (d.loop) frame = ((frame % d.frames) + d.frames) % d.frames;
        else frame = std::max(0, std::min(d.frames - 1, frame));
        int col = frame % d.cols, row = frame / d.cols;
        Rectangle src{ (float)(col * d.cellW), (float)(row * d.cellH),
                       (float)d.cellW, (float)d.cellH };
        if (e.flip) { src.x += src.width; src.width = -src.width; }
        float sc = e.scale;
        Vector2 origin{ (float)d.pivotX, (float)d.pivotY };
        Rectangle dst{ floorf(e.x * TILE) - camX, floorf((e.y + 0.35f) * TILE) - camY,
                       (float)d.cellW * sc, (float)d.cellH * sc };
        float left = std::max(0.0f, e.maxLife - e.t);
        float a = std::min(1.0f, std::min(e.t / 0.045f, left / 0.16f + 0.35f));
        Color c = WHITE; c.a = (unsigned char)(std::max(0.0f, std::min(1.0f, a)) * 255.0f);
        DrawTexturePro(tex, src, dst, origin, 0.0f, c);
    }
    for (const auto& e : C.fx) {
        if (e.pvfx >= 0) continue;
        Texture2D* t = legacyFxTex(e.legacy);
        if (!t || t->id == 0) continue;
        float a = std::max(0.0f, 1.0f - e.t / std::max(0.01f, e.maxLife));
        float sc = 1.0f + (1.0f - a) * 0.45f;
        DrawTexturePro(*t, { 0, 0, (float)t->width, (float)t->height },
                       { e.x * TILE - camX - t->width * sc * 0.5f,
                         e.y * TILE - camY - t->height * sc * 0.5f,
                         t->width * sc, t->height * sc },
                       { 0, 0 }, 0.0f, Fade(e.legacy == 5 ? Color{ 230, 230, 240, 255 } : WHITE, a));
    }
    for (const auto& fl : C.floaters) {
        float a = std::min(1.0f, fl.life * 2.0f);
        Color c = fl.col; c.a = (unsigned char)(255.0f * a);
        drawWorldLabel(fl.text.c_str(), fl.x * TILE - camX, fl.y * TILE - camY, c, 8);
    }
    if (C.flash > 0.01f) {
        DrawRectangle(0, 0, g.vw, g.vh, Fade(C.flashCol, std::min(0.4f, C.flash * 0.4f)));
    }
}

bool duncombatBossOnField() {
    for (const auto& f : C.foes) if (f.alive && f.boss) return true;
    return false;
}

int duncombatLeaderTx() { return C.trail[0].tx; }
int duncombatLeaderTy() { return C.trail[0].ty; }

bool duncombatMenuOpen() { return C.menuOpen; }

int duncombatPartySlotAt(int tx, int ty) {
    int slot = -1;
    if (partyAt(tx, ty, &slot)) return slot;
    return -1;
}

// The leader slides at the map's own float position — the original D.px/D.py
// presentation — while the two followers glide tile-to-tile behind him.
// Crossing into a new tile is one player step: the chain shifts and one full
// round resolves (followers, then every DunMob), so three clicked steps means
// three enemy steps.
void duncombatSyncLeader(float px, float py, bool moving) {
    if (!C.session) return;
    int tx = (int)floorf(px), ty = (int)floorf(py);
    if (tx != C.trail[0].tx || ty != C.trail[0].ty) {
        ChainTile old0 = C.trail[0], old1 = C.trail[1];
        C.trail[0] = { tx, ty };
        C.trail[1] = old0;
        C.trail[2] = old1;
        for (int i = 1; i < 3; ++i) {
            C.vis[i].fromX = C.vis[i].x;
            C.vis[i].fromY = C.vis[i].y;
            C.vis[i].t = 0.0f;
        }
        int dx = tx - old0.tx, dy = ty - old0.ty;
        for (int i = 0; i < 3; ++i) if (heroJoined(i)) faceToward(i, dx, dy);
        C.lastStepDx = dx;
        C.lastStepDy = dy;
        resolveRound();
    }
    C.vis[0].x = px;
    C.vis[0].y = py;
    C.vis[0].fromX = px;
    C.vis[0].fromY = py;
    C.vis[0].t = moving ? 0.0f : CHAIN_LERP;   // t < LERP drives the walk frames
}

// Bump attack (task §2): walking into a tile held by a live DunMob executes a
// Basic Attack with no menu. The foe's tile is never entered; a short cooldown
// keeps holding-direction into a mob from striking every frame.
bool duncombatTryBump(int tx, int ty) {
    if (!C.session) return false;
    int fi = enemyAt(tx, ty);
    if (fi < 0) return false;
    if (C.menuOpen || C.defeatT >= 0.0f) return true;
    if (C.bumpCd <= 0.0f && C.phase == DUN_TURN_PLAYER && heroAlive(0)) {
        C.bumpCd = 0.45f;
        faceToward(0, tx - C.trail[0].tx, ty - C.trail[0].ty);
        setBanner(std::string(heroDisplayName(g.party[0])) + " attacks " +
                  enemyDef(C.foes[fi].kind).name + "!", 1.0f);
        heroHitFoe(0, fi, nullptr);
        checkOutcome();
        if (C.defeatT < 0.0f) resolveRound();
    }
    return true;
}

// ================================================================ input
namespace {

// Click-to-step: one orthogonal step toward the clicked tile (range 2 keeps
// the movement strictly local, like a key press).
void stepToward(int tx, int ty) {
    if (C.phase != DUN_TURN_PLAYER || C.menuOpen) return;
    int x = C.trail[0].tx, y = C.trail[0].ty;
    if (x == tx && y == ty) return;
    int dx = (tx > x) - (tx < x), dy = (ty > y) - (ty < y);
    if (dx != 0 && dy != 0) {
        if (std::abs(tx - x) >= std::abs(ty - y)) dy = 0; else dx = 0;
    }
    tryStep(dx, dy);
}

// The old battle tray's exact geometry (battle.cpp cmdRect/subListRect/cardBox).
float btTrayY() { return (float)g.vh - 76.0f; }
Rectangle cmdRowRect(int i) {
    return { 7.0f, btTrayY() + 8.0f + i * 12.0f, 68.0f, 12.0f };
}
Rectangle listRowRect(int i) {
    return { 7.0f, btTrayY() - 86.0f + i * 16.0f, 168.0f, 15.0f };
}
Rectangle allyCardRect(int i) {
    int vs = 0;
    for (int k = 0; k < i; ++k) if (heroJoined(k)) ++vs;
    return { 86.0f, btTrayY() + 8.0f + vs * 20.0f, 163.0f, 19.0f };
}

std::vector<int> battleItems() {
    std::vector<int> out;
    for (int i = 0; i < IT_BASE_COUNT; ++i)
        if (g.inventory[i] > 0 && itemDef(i).kind == IK_CONSUMABLE) out.push_back(i);
    if (g.inventory[IT_SUSHI] > 0) out.push_back(IT_SUSHI);
    if (g.inventory[IT_HEARTH_COAL] > 0) out.push_back(IT_HEARTH_COAL);
    if (g.inventory[IT_LANTERN_OIL] > 0) out.push_back(IT_LANTERN_OIL);
    if (g.inventory[IT_FAR_LANTERN_WICK] > 0) out.push_back(IT_FAR_LANTERN_WICK);
    return out;
}

bool spellTargetsDead(const SpellDef& sp) { return strcmp(sp.name, "Revive") == 0; }

bool partyHasDownedHero() {
    for (int i = 0; i < 3; ++i) if (heroJoined(i) && g.party[i].ko) return true;
    return false;
}

void commitOrder(int hero, int cmd, int spell, int item, int target) {
    C.orderCmd[hero] = (uint8_t)cmd;
    C.orderSpell[hero] = spell;
    C.orderItem[hero] = item;
    C.orderTarget[hero] = target;
    closeMenu();
    resolveRound(true, hero);
}

void beginTargeting(int hero) {
    C.menuStage = 2;
    C.targetCursor = 0;
    C.targetAllies = false;
    if (C.menuRow == DUN_CMD_SKILL) {
        SpellList sl = spellsFor(g.party[hero].klass, g.party[hero].level);
        if (C.subCursor < 0 || C.subCursor >= sl.count) { C.menuStage = 0; return; }
        const SpellDef& sp = sl.spells[C.subCursor];
        if (sp.ally) {
            C.targetAllies = true;
            C.targetCursor = hero;
            for (int i = 0; i < 3; ++i)
                if (heroJoined(i) && (spellTargetsDead(sp) ? g.party[i].ko : !g.party[i].ko)) {
                    C.targetCursor = i;
                    break;
                }
            if (spellTargetsDead(sp) && !partyHasDownedHero()) {
                logAction("Nobody needs reviving.");
                C.menuStage = 1;
                return;
            }
        } else {
            // Nearest living foe WITHIN RANGE + LoS gets the cursor (task §4).
            int best = -1, bestD = 1 << 30;
            for (int i = 0; i < (int)C.foes.size(); ++i) {
                if (!C.foes[i].alive || !foeInSpellReach(hero, i, sp)) continue;
                int d = manhattan(C.trail[hero].tx, C.trail[hero].ty, C.foes[i].tx, C.foes[i].ty);
                if (d < bestD) { bestD = d; best = i; }
            }
            if (best < 0) { C.menuStage = 1; return; }
            C.targetCursor = best;
        }
        playSoundIf(g.assets.confirm);
        return;
    }
    if (C.menuRow == DUN_CMD_ITEM) {
        std::vector<int> items = battleItems();
        if (C.subCursor < 0 || C.subCursor >= (int)items.size()) { C.menuStage = 0; return; }
        C.pendingItem = items[C.subCursor];
        if (C.pendingItem == IT_SMOKE_BOMB) {
            int best = -1, bestD = 1 << 30;
            for (int i = 0; i < (int)C.foes.size(); ++i) {
                const auto& f = C.foes[i];
                int d = manhattan(C.trail[hero].tx, C.trail[hero].ty, f.tx, f.ty);
                if (f.alive && spellTileReach(hero, f.tx, f.ty) && d < bestD) { best = i; bestD = d; }
            }
            if (best < 0) { logAction("No enemy in range."); C.menuStage = 1; return; }
            C.targetCursor = best;
            playSoundIf(g.assets.confirm);
            return;
        }
        C.targetAllies = true;
        C.targetCursor = hero;
        playSoundIf(g.assets.confirm);
        return;
    }
    // Plain attacks target enemies in the selected slot's displayed reach.
    int best = -1, bestD = 1 << 30;
    for (int i = 0; i < (int)C.foes.size(); ++i) {
        if (!C.foes[i].alive || !foeInMeleeReach(hero, i)) continue;
        int d = manhattan(C.trail[hero].tx, C.trail[hero].ty, C.foes[i].tx, C.foes[i].ty);
        if (d < bestD) { bestD = d; best = i; }
    }
    if (best < 0) { C.menuStage = 0; return; }
    C.targetCursor = best;
    C.menuStage = 2;
    playSoundIf(g.assets.confirm);
}

void confirmTarget(int hero) {
    if (C.targetAllies) {
        int ti = C.targetCursor;
        if (ti < 0 || ti > 2 || !heroJoined(ti)) return;
        SpellList sl = spellsFor(g.party[hero].klass, g.party[hero].level);
        const SpellDef* sp = (C.pendingSpell >= 0 && C.pendingSpell < sl.count) ? &sl.spells[C.pendingSpell] : nullptr;
        if (sp && spellTargetsDead(*sp) && !g.party[ti].ko) { logAction("That hero is still standing."); return; }
        if (sp && !spellTargetsDead(*sp) && g.party[ti].ko) { logAction("That hero is down."); return; }
        if (C.pendingItem >= 0) {
            const bool revives = (C.pendingItem == IT_PHOENIX || C.pendingItem == IT_ELIXIR ||
                                  C.pendingItem == IT_STAR_ELIXIR);
            if (revives && !g.party[ti].ko) { logAction("That hero is still standing."); return; }
            if (!revives && g.party[ti].ko) { logAction("That hero is down."); return; }
            commitOrder(hero, 3, -1, C.pendingItem, ti);
        } else if (sp) {
            commitOrder(hero, 2, C.pendingSpell, -1, ti);
        }
        return;
    }
    int fi = C.targetCursor;
    if (fi < 0 || fi >= (int)C.foes.size() || !C.foes[fi].alive) return;
    if (C.pendingItem == IT_SMOKE_BOMB) commitOrder(hero, 3, -1, C.pendingItem, fi);
    else if (C.pendingSpell >= 0) commitOrder(hero, 2, C.pendingSpell, -1, fi);
    else commitOrder(hero, 1, -1, -1, fi);
}

} // namespace

void duncombatMenuInput(float dt) {
    (void)dt;
    if (!C.menuOpen) return;
    if (C.defeatT >= 0.0f) { closeMenu(); return; }
    Vector2 m = getVirtualMouse();
    bool clicked = IsMouseButtonPressed(MOUSE_LEFT_BUTTON);
    int hero = C.menuHero;
    SpellList sl = spellsFor(g.party[hero].klass, g.party[hero].level);
    std::vector<int> items = battleItems();

    bool back = IsKeyPressed(KEY_ESCAPE) || IsMouseButtonPressed(MOUSE_RIGHT_BUTTON);
    if (back) {
        if (C.menuStage == 0) { duncombatCloseMenu(); return; }
        C.menuStage = (C.menuStage == 2 && (C.pendingSpell >= 0 || C.pendingItem >= 0)) ? 1 : 0;
        C.pendingSpell = -1;
        C.pendingItem = -1;
        playSoundIf(g.assets.cancel);
        return;
    }

    const bool up = IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W);
    const bool down = IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S);
    const bool left = IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A);
    const bool right = IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D);
    const bool ok = IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_Z);

    if (C.menuStage == 0) {
        if (up) { C.menuRow = (C.menuRow + (int)DUN_CMD_ROWS - 1) % (int)DUN_CMD_ROWS; playSoundIf(g.assets.cursor); }
        if (down) { C.menuRow = (C.menuRow + 1) % (int)DUN_CMD_ROWS; playSoundIf(g.assets.cursor); }
        if (clicked) {
            for (int i = 0; i < (int)DUN_CMD_ROWS; ++i) {
                if (CheckCollisionPointRec(m, cmdRowRect(i))) {
                    C.menuRow = i;
                    g.hotButtons++;
                    if (C.menuRow == DUN_CMD_ATTACK) { beginTargeting(hero); return; }
                    if (C.menuRow == DUN_CMD_ROTATE) {
                        Hero lead = g.party[0], mid = g.party[1], rear = g.party[2];
                        g.party[0] = mid; g.party[1] = rear; g.party[2] = lead;
                        logAction(std::string("Rotation: ") + heroDisplayName(g.party[0]) + " takes the lead!");
                        duncombatCloseMenu();
                        resolveRound(false, (hero + 2) % 3);
                        return;
                    }
                    if (C.menuRow == DUN_CMD_SKILL) {
                        if (sl.count == 0) { logAction("No skills learned yet."); return; }
                        C.menuStage = 1; C.subCursor = 0;
                    } else if (C.menuRow == DUN_CMD_ITEM) {
                        if (items.empty()) { logAction("No usable items in the bag."); return; }
                        C.menuStage = 1; C.subCursor = 0;
                    }
                    playSoundIf(g.assets.confirm);
                    return;
                }
            }
        }
        if (ok) {
            if (C.menuRow == DUN_CMD_ATTACK) beginTargeting(hero);
            else if (C.menuRow == DUN_CMD_SKILL) {
                if (sl.count == 0) { logAction("No skills learned yet."); return; }
                C.menuStage = 1; C.subCursor = 0;
            } else if (C.menuRow == DUN_CMD_ITEM) {
                if (items.empty()) { logAction("No usable items in the bag."); return; }
                C.menuStage = 1; C.subCursor = 0;
            }
        }
        return;
    }

    if (C.menuStage == 1) {
        int count = (C.menuRow == DUN_CMD_SKILL) ? sl.count : (int)items.size();
        if (count <= 0) { C.menuStage = 0; return; }
        if (up) { C.subCursor = (C.subCursor + count - 1) % count; playSoundIf(g.assets.cursor); }
        if (down) { C.subCursor = (C.subCursor + 1) % count; playSoundIf(g.assets.cursor); }
        float wheel = GetMouseWheelMove();
        if (wheel != 0.0f && count > 5) {
            int scroll = std::max(0, std::min(count - 5, C.subCursor - 4));
            scroll = std::max(0, std::min(count - 5, scroll + (wheel < 0 ? 1 : -1)));
            C.subCursor = scroll + 4;
        }
        auto chooseRow = [&](int i) {
            C.subCursor = i;
            g.hotButtons++;
            if (C.menuRow == DUN_CMD_SKILL) {
                const SpellDef& sp = sl.spells[i];
                C.pendingSpell = i;
                if (g.party[hero].mp < sp.cost) {
                    logAction("Not enough MP!");
                    playSoundIf(g.assets.cancel);
                    C.pendingSpell = -1;
                    return;
                }
            }
            playSoundIf(g.assets.confirm);
            beginTargeting(hero);
        };
        if (clicked) {
            // Five visible rows above the tray, scrolled like the old battle.
            int scroll = std::max(0, std::min(C.subCursor - 4, count - 5));
            for (int row = 0; row < count && row < 5; ++row) {
                int i = scroll + row;
                if (i >= count) break;
                if (CheckCollisionPointRec(m, listRowRect(row))) { chooseRow(i); return; }
            }
        }
        if (ok) chooseRow(C.subCursor);
        return;
    }

    // stage 2: pick a target
    if (C.targetAllies) {
        if (up || left) { C.targetCursor = nextJoinedHero(C.targetCursor, -1); playSoundIf(g.assets.cursor); }
        if (down || right) { C.targetCursor = nextJoinedHero(C.targetCursor, 1); playSoundIf(g.assets.cursor); }
        if (clicked) {
            for (int i = 0; i < 3; ++i) {
                if (heroJoined(i) && CheckCollisionPointRec(m, allyCardRect(i))) {
                    C.targetCursor = i; g.hotButtons++;
                    confirmTarget(hero);
                    return;
                }
            }
        }
        if (ok) confirmTarget(hero);
        return;
    }
    // Cycle only through foes this command can actually reach (task §4):
    // Spells and physical attacks use the same reach checks as their overlays.
    std::vector<int> targets;
    const bool viaSpell = (C.menuRow == DUN_CMD_SKILL && C.pendingSpell >= 0 &&
                           C.pendingSpell < sl.count);
    for (int i = 0; i < (int)C.foes.size(); ++i) {
        if (!C.foes[i].alive) continue;
        bool reachable = viaSpell ? foeInSpellReach(C.menuHero, i, sl.spells[C.pendingSpell])
                         : C.pendingItem == IT_SMOKE_BOMB ? spellTileReach(C.menuHero, C.foes[i].tx, C.foes[i].ty)
                         : foeInMeleeReach(C.menuHero, i);
        if (reachable) targets.push_back(i);
    }
    if (targets.empty()) { closeMenu(); return; }
    int cur = 0;
    for (int i = 0; i < (int)targets.size(); ++i) if (targets[i] == C.targetCursor) cur = i;
    if (up || left) { C.targetCursor = targets[(cur + (int)targets.size() - 1) % (int)targets.size()]; playSoundIf(g.assets.cursor); }
    if (down || right) { C.targetCursor = targets[(cur + 1) % (int)targets.size()]; playSoundIf(g.assets.cursor); }
    if (clicked || ok) {
        bool selected = ok;
        for (int i = 0; i < (int)C.foes.size(); ++i) {
            if (std::find(targets.begin(), targets.end(), i) == targets.end()) continue;
            float sx = (float)C.foes[i].tx * TILE - C.camX;
            float sy = (float)C.foes[i].ty * TILE - C.camY;
            if (clicked && CheckCollisionPointRec(m, { sx, sy, (float)TILE * 2.0f, (float)TILE * 2.0f })) {
                C.targetCursor = i; g.hotButtons++;
                selected = true;
                break;
            }
        }
        if (selected) confirmTarget(hero);
    }
}

void duncombatHandleInput(float dt) {
    (void)dt;
    if (!C.session) return;
    if (C.defeatT >= 0.0f) return;
    if (C.menuOpen) { duncombatMenuInput(dt); return; }
    // A round hands its turns to the followers/enemies automatically; the
    // player only drives the caterpillar at the top of a round.
    if (C.phase != DUN_TURN_PLAYER) return;

    // The three bottom cards are drawn only while the menu is open, so they
    // are only clickable then (inside duncombatMenuInput) — a closed menu must
    // never treat a click on the world (a chest a few tiles ahead) as a hero.
    Vector2 m = getVirtualMouse();
    // The dungeon slides its leader in real time (D.px/D.py) and fires its own
    // rounds; only town/overworld chain sessions use tile-step field input.
    if (C.persistent) return;
    // Click a field tile to step one tile that way (or bump the enemy on it).
    if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && g.hotButtons <= 0) {
        int tx = (int)floorf((m.x + C.camX) / TILE);
        int ty = (int)floorf((m.y + C.camY) / TILE);
        duncombatOnFieldClick(tx, ty);
        if (C.phase != DUN_TURN_PLAYER) return;
    }

    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) { tryStep(0, -1); return; }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) { tryStep(0, 1); return; }
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) { tryStep(-1, 0); return; }
    if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) { tryStep(1, 0); return; }
}

// ================================================================ HUD draw
namespace {

void drawFoePlate(const DunEnemyCombat& f, float x, float y, bool selected) {
    const EnemyDef& d = enemyDef(f.kind);
    char line[96];
    snprintf(line, sizeof(line), "%s", d.name);
    float w = std::max(52.0f, measureText(line, 8).x + 22.0f);
    Rectangle r{ floorf(x - w * 0.5f), floorf(y), w, 11.0f };
    drawPixelPanel(r, selected);
    drawText(fitText(line, w - 26.0f).c_str(), r.x + 4, r.y + 1,
             selected ? UiCol::CREAM_HI : UiCol::CREAM, 8);
    drawBar(r.x + 4, r.y + 8, w - 8, 2, (float)f.hp / std::max(1, f.maxHp),
            f.defending ? Color{ 120, 190, 255, 255 } : UiCol::HP_GREEN, UiCol::BAR_BACK);
    if (f.defending) drawText("G", r.x + w - 10, r.y + 1, Color{ 130, 200, 255, 255 }, 8);
    if (f.charged)   drawText("!", r.x + w - 8, r.y + 1, Color{ 255, 212, 92, 255 }, 8);
}

} // namespace

void duncombatDrawHud() {
    if (!C.session) return;

    // Combat banner: the compact turn/action ribbon, top centre.
    if (C.bannerT > 0.0f && !C.banner.empty()) {
        float bw = std::min((float)g.vw - 20.0f, measureText(C.banner.c_str(), 8).x + 24.0f);
        Rectangle r{ floorf((g.vw - bw) * 0.5f), 22.0f, bw, 13.0f };
        drawWindow(r, false);
        drawTextCentered(C.banner.c_str(), r.x + r.width * 0.5f, r.y + 3, UiCol::CREAM_HI, 8);
    }

    // Foe plates float above their heads while the menu asks for a target.
    if (C.menuOpen && C.menuStage == 2 && !C.targetAllies) {
        for (int i = 0; i < (int)C.foes.size(); ++i) {
            const DunEnemyCombat& f = C.foes[i];
            if (!f.alive) continue;
            float sx = foeDrawX(f) * TILE - C.camX;
            float sy = (foeDrawY(f) + 0.35f) * TILE - C.camY
                     - (float)enemyVisualHeight(f.kind, f.dir) * enemyDungeonScale(f.kind, f.boss) - 16.0f;
            drawFoePlate(f, sx, sy, C.targetCursor == i);
        }
    }

    // The old battle command tray — identical windows, rows, icons, cursors
    // and party cards as battle.cpp's battleDraw(). Drawn only while a
    // character's menu is open (task §5).
    if (C.menuOpen) {
        const Hero& h = g.party[C.menuHero];
        float trayY = btTrayY();
        DrawRectangle(0, (int)trayY - 2, g.vw, g.vh - ((int)trayY - 2), UiCol::GUTTER);
        DrawLine(0, (int)trayY - 2, g.vw, (int)trayY - 2, Color{ 178, 132, 62, 230 });
        DrawLine(0, (int)trayY - 1, g.vw, (int)trayY - 1, UiCol::MAHOGANY);

        drawWindow({ 2, trayY + 1, 78, 74 }, false);
        const char* cmds[4] = { "Attack", "Skill", "Item", "Rotate" };
        const IconId cmdIcons[4] = { ICON_SWORD1, ICON_STAR, ICON_POTION, ICON_BOOTS };
        for (int i = 0; i < 4; i++) {
            Rectangle r = cmdRowRect(i);
            bool sel = (C.menuStage == 0 && C.menuRow == i);
            if (sel) drawPixelPanel(r, UiCol::SADDLE, UiCol::GILD);
            Color c = sel ? UiCol::CREAM_HI : UiCol::CREAM;
            if (sel) drawCursor(r.x + 2, r.y + 2, UiCol::GILD_LT);
            Texture2D& ic = g.assets.icon[cmdIcons[i]];
            if (ic.id) {
                DrawTexturePro(ic, { 0, 0, (float)ic.width, (float)ic.height },
                               { r.x + 11.0f, r.y + 2.0f, 8.0f, 8.0f }, { 0, 0 }, 0.0f, WHITE);
            }
            drawText(cmds[i], r.x + 21, r.y + 2, c, 8);
        }

        // Skill / item sub-list pops above the tray, SNES style.
        if (C.menuStage == 1 && C.menuRow == DUN_CMD_SKILL) {
            drawWindow({ 2, trayY - 92, 178, 88 }, true);
            SpellList sl = spellsFor(h.klass, h.level);
            int scroll = std::max(0, std::min(C.subCursor - 4, sl.count - 5));
            for (int row = 0; row < 5 && scroll + row < sl.count; row++) {
                int i = scroll + row;
                Rectangle r = listRowRect(row);
                bool sel = (C.subCursor == i);
                if (sel) { drawPixelPanel(r, UiCol::SADDLE, UiCol::GILD); drawCursor(r.x + 2, r.y + 4); }
                const SpellDef& sp = sl.spells[i];
                bool ok = h.mp >= sp.cost;
                drawText(fitText(sp.name, 96.0f).c_str(), r.x + 11, r.y + 4,
                         ok ? (sel ? UiCol::CREAM_HI : UiCol::CREAM) : UiCol::DISABLED, 8);
                const char* schLbl = sp.ally ? (sp.aoe ? "HEAL*" : "HEAL")
                                   : (sp.school == SCH_FIRE  ? (sp.aoe ? "FIR*" : "FIR")
                                   : (sp.school == SCH_STORM ? (sp.aoe ? "STM*" : "STM")
                                   : (sp.school == SCH_HOLY  ? (sp.aoe ? "HLY*" : "HLY")
                                                             : (sp.aoe ? "PHY*" : "PHY"))));
                Color schCol = sp.ally ? UiCol::POSITIVE
                             : (sp.school == SCH_FIRE  ? Color{ 248, 152, 92, 255 }
                             : (sp.school == SCH_STORM ? UiCol::MP_TEXT
                             : (sp.school == SCH_HOLY  ? UiCol::GILD_LT
                                                       : UiCol::MUTED)));
                drawText(schLbl, r.x + 108, r.y + 4, ok ? schCol : UiCol::DISABLED, 8);
                char mp[16]; snprintf(mp, sizeof(mp), "%dM", sp.cost);
                Vector2 sz = measureText(mp, 8);
                drawText(mp, r.x + r.width - sz.x - 3, r.y + 4,
                         ok ? UiCol::MP_TEXT : UiCol::DANGER, 8);
            }
        } else if (C.menuStage == 1 && C.menuRow == DUN_CMD_ITEM) {
            drawWindow({ 2, trayY - 92, 178, 88 }, true);
            std::vector<int> items = battleItems();
            int n = (int)items.size();
            int scroll = std::max(0, std::min(C.subCursor - 4, n - 5));
            for (int row = 0; row < 5 && scroll + row < n; row++) {
                int i = scroll + row;
                Rectangle r = listRowRect(row);
                bool sel = (C.subCursor == i);
                if (sel) { drawPixelPanel(r, UiCol::SADDLE, UiCol::GILD); drawCursor(r.x + 2, r.y + 4); }
                const ItemDef& idf = itemDef(items[i]);
                if (idf.icon >= 0 && idf.icon < ICON_COUNT && g.assets.icon[idf.icon].id) {
                    Texture2D& ic = g.assets.icon[idf.icon];
                    DrawTexturePro(ic, { 0, 0, (float)ic.width, (float)ic.height },
                                   { r.x + 11.0f, r.y + 3.0f, 9.0f, 9.0f }, { 0, 0 }, 0.0f, WHITE);
                }
                drawText(fitText(idf.name, 114.0f).c_str(), r.x + 22, r.y + 4,
                         sel ? UiCol::CREAM_HI : UiCol::CREAM, 8);
                char q[16]; snprintf(q, sizeof(q), "x%d", itemCount(items[i]));
                Vector2 sz = measureText(q, 8);
                drawText(q, r.x + r.width - sz.x - 3, r.y + 4, UiCol::GILD_LT, 8);
            }
            if (n > 5) {
                char sc[24]; snprintf(sc, sizeof(sc), "%d/%d", C.subCursor + 1, n);
                float sw = measureText(sc, 8).x;
                drawText(sc, 172.0f - sw, trayY - 12.0f, UiCol::GILD_LT, 8);
            }
        }

        // Party status window: the old battle's warm espresso gilded window
        // with saddle-leather card glow — HP/MP only (no ATB on the field).
        drawWindow({ 81, trayY + 1, 173, 74 }, true);
        for (int i = 0; i < 3; i++) {
            if (!heroJoined(i)) continue;
            const Hero& hh = g.party[i];
            Rectangle r = allyCardRect(i);
            float y = r.y;
            bool act = (C.menuHero == i);
            bool allySel = (C.menuStage == 2 && C.targetAllies && C.targetCursor == i);
            if (act || allySel) {
                float glow = 0.72f + 0.28f * sinf(g.totalTime * 6.0f);
                Color border = allySel ? UiCol::POSITIVE
                                       : Color{ 244, (unsigned char)(192 + 30 * glow), 108, 255 };
                drawPixelPanel(r, allySel ? Color{ 44, 78, 48, 240 } : UiCol::SADDLE, border);
            } else if (i < 2 && heroJoined(i + 1)) {
                DrawLine(87, (int)(y + 19), 247, (int)(y + 19), Color{ 82, 52, 32, 185 });
            }
            Color nc = hh.ko ? UiCol::DANGER
                     : (hh.poisoned ? UiCol::POISON
                                    : (act ? UiCol::GILD_LT : UiCol::CREAM));
            drawText(fitText(heroDisplayName(hh), 41.0f).c_str(), 89, y + 2, nc, 8);
            if (hh.ko) drawText("KO", 132, y + 2, UiCol::DANGER, 8);
            else if (hh.poisoned) drawText("PSN", 132, y + 2, UiCol::POISON, 8);
            if (!hh.ko) {
                char mp[24]; snprintf(mp, sizeof(mp), "MP%d", hh.mp);
                drawText(mp, 160, y + 2, UiCol::MP_TEXT, 8);
            }
            char hp[32]; snprintf(hp, sizeof(hp), "%d/%d", hh.hp, hh.maxHp);
            Vector2 hsz = measureText(hp, 8);
            float hpPct = (float)hh.hp / std::max(1, hh.maxHp);
            Color hpTxt = hh.ko ? UiCol::DANGER
                        : (hpPct <= 0.25f ? UiCol::DANGER : UiCol::CREAM);
            drawText(hp, 246.0f - hsz.x, y + 2, hpTxt, 8);
            Color hpCol = hh.poisoned ? UiCol::POISON
                        : (hpPct <= 0.25f ? UiCol::HP_CRIT
                        : (hpPct <= 0.50f ? UiCol::HP_WARN
                                          : UiCol::HP_GREEN));
            drawBar(89, y + 12, 86, 4, hpPct, hpCol, UiCol::BAR_BACK);
            drawBar(178, y + 12, 28, 4, (float)hh.mp / std::max(1, hh.maxMp),
                    UiCol::MP_BLUE, UiCol::BAR_BACK);
        }
    }

    if (C.logT > 0.0f && !C.logLine.empty()) {
        float lw = std::min((float)g.vw - 16.0f, measureText(C.logLine.c_str(), 8).x + 10.0f);
        DrawRectangle(4, (int)g.vh - 20, (int)lw, 10, Color{ 14, 10, 18, 190 });
        drawText(C.logLine.c_str(), 9, (float)g.vh - 18, UiCol::CREAM, 8);
    }

}

// ================================================================ whole-map entry
// Dialogs (the Works Phantom boss, the guide's practice spar) hand their fight
// to whichever map the party is standing on. Dungeons keep their own persistent
// caterpillar session; towns and the overworld get a transient one.
bool duncombatStartFieldEncounter(const std::vector<EnemyKind>& kinds, int zoneLevel,
                                  bool isBoss, GuardianReward reward, uint64_t fieldMonsterId,
                                  bool spar) {
    Mode src = g.mode;
    DunFieldView f{};
    // A dungeon "knows if it's a dungeon": on MODE_DUNGEON it keeps its own
    // persistent caterpillar and rebuilds the field grid itself here, instead
    // of borrowing the town/overworld layout.
    if (src == MODE_DUNGEON && dungeonActive()) {
        f = dungeonCombatField();
        duncombatEnter(f, (int)floorf(g.px), (int)floorf(g.py), std::max(1, zoneLevel), false);
        dungeonFeedCombatFoes(std::max(1, zoneLevel));
    } else if (src == MODE_TOWN) {
        f = townCombatField();
        duncombatEnter(f, (int)floorf(g.px), (int)floorf(g.py), std::max(1, zoneLevel), false);
    } else {
        f = overworldCombatField();
        duncombatEnter(f, (int)floorf(g.px), (int)floorf(g.py), std::max(1, zoneLevel), false);
    }
    int tx = (int)floorf(g.px), ty = (int)floorf(g.py);
    bool ok = duncombatBeginEncounter(kinds, zoneLevel, isBoss, reward, fieldMonsterId,
                                      tx, ty + 1, spar);
    g.encounterGrace = 3.5f;
    return ok;
}


