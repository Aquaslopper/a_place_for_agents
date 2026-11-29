// battle.cpp — classic side-view ATB combat
#include "game.hpp"
#include "battle.hpp"
#include "world.hpp"
#include "overworld_gen.hpp"
#include <cstdio>

enum BattlePhase : uint8_t {
    BP_INTRO = 0, BP_ACTIVE, BP_COMMAND, BP_MAGIC, BP_ITEM, BP_TARGET_FOE, BP_TARGET_ALLY,
    BP_VICTORY, BP_DEFEAT, BP_FLED
};

enum FxKind : uint8_t { FX_SLASH = 0, FX_FIREBALL, FX_SPARK, FX_SPARKLE, FX_IMPACT, FX_POOF };

struct BattleEnemy {
    EnemyKind kind = EN_SLIME;
    int hp = 1, maxHp = 1;
    int atk = 1, def = 1, spd = 1;
    int xp = 1, gil = 1;
    int weak = 0;
    int drop = -1, dropChance = 0;
    bool alive = true;
    bool boss = false;
    float atb = 0;
    float x = 0, y = 0;
    float hitT = 0;
    float lungeT = 0;
};

struct Floater {
    std::string text;
    float x, y, vy, life;
    Color col;
};

struct BattleFx {
    FxKind kind;
    float x, y, life, maxLife;
};

struct BattleState {
    BattlePhase phase = BP_INTRO;
    float phaseT = 0;
    std::vector<BattleEnemy> foes;
    int activeHero = -1;
    int cmdCursor = 0;
    int subCursor = 0;
    int targetCursor = 0;
    bool defending[3] = {};
    float atb[3] = {};
    float heroHitT[3] = {};
    float heroLungeT[3] = {};
    float screenShake = 0;
    std::string banner;
    float bannerT = 0;
    std::vector<Floater> floaters;
    std::vector<BattleFx> fx;
    int xpGain = 0, gilGain = 0;
    std::vector<std::string> rewards;
    uint64_t fieldMonsterId = 0;
    bool isBoss = false;
    bool crownDropped = false;
    bool kingKilled = false;
    GuardianReward guardianReward = GUARDIAN_NONE;
    int zoneLevel = 1;
};

static BattleState B;
MusicCue battleMusicCue() {
    if (B.phase == BP_VICTORY) return MUS_VICTORY;
    if (B.phase == BP_DEFEAT) return MUS_GAMEOVER;
    return B.isBoss ? MUS_BOSS : MUS_BATTLE;
}
static int gPendingSpellIdx = -1; // index into spellsFor(activeHero)
static int gPendingItem = -1;     // ItemId or -1

bool battleIsActive() { return g.mode == MODE_BATTLE; }

static void spawnFloater(const std::string& t, float x, float y, Color c) {
    B.floaters.push_back({ t, x, y, -26.0f, 1.15f, c });
}

static void spawnFx(FxKind kind, float x, float y, float dur = 0.34f) {
    B.fx.push_back({ kind, x, y, dur, dur });
}

static void setBanner(const std::string& s, float dur = 1.6f) {
    B.banner = s; B.bannerT = dur;
}

static inline float btOx()    { return floorf((g.vw - BASE_VW) * 0.5f); }
static inline float btTrayY() { return (float)g.vh - 102.0f; }
static inline float btStageY(){ return (btTrayY() - 186.0f) * 0.55f; }

static float foeScreenX(const BattleEnemy& f) { return btOx() + f.x; }
static float foeScreenY(const BattleEnemy& f) { return btStageY() + f.y; }
static float heroX(int i) { return btOx() + 372.0f + (g.party[i].row == 1 ? 18.0f : 0.0f) + i * 16.0f; }
static float heroY(int i) { return btStageY() + 102.0f + i * 32.0f; }

static int firstAliveFoe() {
    for (int i = 0; i < (int)B.foes.size(); i++) if (B.foes[i].alive) return i;
    return -1;
}
static int aliveFoeCount() {
    int n = 0; for (auto& f : B.foes) if (f.alive) n++;
    return n;
}
static int aliveHeroCount() {
    int n = 0; for (int i = 0; i < 3; i++) if (!g.party[i].ko) n++;
    return n;
}

void battleStart(const std::vector<EnemyKind>& kinds, int zoneLevel, uint64_t fieldMonsterId,
                 bool isBoss, GuardianReward guardianReward) {
    B = BattleState{};
    B.fieldMonsterId = fieldMonsterId;
    B.zoneLevel = std::max(1, zoneLevel);
    B.isBoss = isBoss;
    B.guardianReward = guardianReward;
    B.phase = BP_INTRO;
    B.phaseT = 0.55f;
    gPendingSpellIdx = -1;
    gPendingItem = -1;

    int count = std::max(1, std::min(4, (int)kinds.size()));
    for (int i = 0; i < count; i++) {
        EnemyKind k = kinds[i];
        const EnemyDef& d = enemyDef(k);
        if (k == EN_SLIME_KING) B.isBoss = true;
        bool guardian = isBoss && i == 0 && k != EN_SLIME_KING;
        float scale = (k == EN_SLIME_KING)
            ? (1.0f + 0.08f * std::max(0, B.zoneLevel - 4))
            : guardian ? (1.0f + 0.06f * std::max(0, B.zoneLevel - 1))
                       : (1.0f + 0.14f * (B.zoneLevel - 1));
        BattleEnemy e;
        e.kind = k;
        e.boss = (k == EN_SLIME_KING || guardian);
        e.maxHp = std::max(10, (int)roundf(d.hp * scale * (guardian ? 1.55f : 1.0f)));
        e.hp = e.maxHp;
        e.atk = std::max(4, (int)roundf(d.atk * scale));
        e.def = std::max(1, (int)roundf(d.def * scale));
        e.spd = d.spd;
        e.xp  = (int)roundf(d.xp * scale * (guardian ? 2.0f : 1.0f));
        e.gil = (int)roundf(d.gil * scale * (guardian ? 2.0f : 1.0f));
        e.weak = d.weak;
        e.drop = d.drop;
        e.dropChance = d.dropChance;
        e.alive = true;
        e.atb = 0.15f + 0.2f * hashf(i, B.zoneLevel, 13u);
        e.hitT = 0;
        e.lungeT = 0;
        e.x = (e.boss ? 94.0f : 76.0f) + (i % 2) * 58.0f;
        e.y = (count == 1) ? 132.0f : (104.0f + i * (66.0f / std::max(1, count - 1)));
        B.foes.push_back(e);
    }

    for (int i = 0; i < 3; i++) {
        B.atb[i] = g.party[i].ko ? 0.0f : (0.28f + i * 0.14f);
        B.defending[i] = false;
        B.heroHitT[i] = 0;
        B.heroLungeT[i] = 0;
    }

    if (B.isBoss && kinds[0] == EN_SLIME_KING) setBanner("The Slime King blocks the gate!", 2.2f);
    else if (B.isBoss) setBanner(std::string("The vault guardian: ") + enemyDef(kinds[0]).name + "!", 2.2f);
    else if (count == 1) setBanner(std::string("A wild ") + enemyDef(kinds[0]).name + " draws near!", 1.8f);
    else setBanner("A band of monsters attacks!", 1.8f);

    g.battleReturn = (g.mode == MODE_DUNGEON) ? MODE_DUNGEON
                   : (g.mode == MODE_SAIL ? MODE_SAIL : MODE_OVERWORLD);
    g.mode = MODE_BATTLE;
    g.fade = 1.0f; g.fadeDir = -1;
    playSoundIf(g.assets.encounter);
}

// ================================================================ damage math
static int physicalDamage(int atk, int def, bool defenderBackRow, bool defending, bool& crit) {
    float r = 0.88f + hashf(GetRandomValue(0, 9999), (int)(g.totalTime * 100), 17u) * 0.24f;
    float base = std::max(1.0f, atk * 1.45f - def * 0.65f);
    crit = (GetRandomValue(0, 99) < 10);
    if (crit) base *= 1.55f;
    if (defenderBackRow) base *= 0.70f;
    if (defending) base *= 0.50f;
    return std::max(1, (int)roundf(base * r));
}

static int magicDamage(int mag, int power, int def, bool weak) {
    float r = 0.90f + hashf(GetRandomValue(0, 9999), (int)(g.totalTime * 100), 23u) * 0.20f;
    float base = std::max(2.0f, (power + mag * 1.6f) - def * 0.35f);
    if (weak) base *= 1.5f;
    return std::max(2, (int)roundf(base * r));
}

static FxKind spellFxKind(int fx) {
    switch (fx) {
        case 1: return FX_FIREBALL;
        case 2: return FX_SPARK;
        case 3: return FX_SPARKLE;
        case 4: return FX_SPARKLE;
        default: return FX_SLASH;
    }
}

static void checkBattleEnd();

static void damageFoe(int idx, int dmg, bool crit, bool weak, FxKind fx = FX_SLASH) {
    BattleEnemy& f = B.foes[idx];
    if (!f.alive) return;
    f.hp = std::max(0, f.hp - dmg);
    f.hitT = 0.26f;
    spawnFx(crit ? FX_IMPACT : fx, foeScreenX(f), foeScreenY(f) - 16);
    char buf[32];
    snprintf(buf, sizeof(buf), crit ? "%d!" : "%d", dmg);
    Color col = weak ? Color{ 255, 224, 96, 255 } : (crit ? Color{ 255, 232, 130, 255 } : WHITE);
    spawnFloater(buf, foeScreenX(f), foeScreenY(f) - 24, col);
    if (weak) spawnFloater("WEAK!", foeScreenX(f), foeScreenY(f) - 38, Color{ 255, 185, 80, 255 });
    playSoundIf(fx == FX_SLASH ? g.assets.sword : g.assets.spell);
    if (f.hp <= 0) {
        f.alive = false;
        B.xpGain += f.xp;
        B.gilGain += f.gil;
        g.defeatedCount++;
        spawnFx(FX_POOF, foeScreenX(f), foeScreenY(f) - 14, 0.45f);
        if (f.kind == EN_SLIME) {
            g.slimesSlain++;
            if (g.quests[QUEST_SLIMES].state == QS_ACTIVE)
                g.quests[QUEST_SLIMES].progress = std::min(6, g.slimesSlain);
        }
        if (g.quests[QUEST_COMMONS].state == QS_ACTIVE && g.quests[QUEST_COMMONS].progress < 2) {
            g.quests[QUEST_COMMONS].progress++;
        }
        if (f.kind == EN_SLIME_KING) {
            // The guards can still defeat the party. Do not open a region or
            // grant its key until the whole encounter has actually been won.
            B.kingKilled = true;
        } else if (f.drop >= 0 && f.drop < IT_COUNT && f.drop != IT_CROWN &&
                   GetRandomValue(0, 99) < f.dropChance) {
            addItem(f.drop, 1, true);
            B.rewards.push_back(std::string("Found ") + itemDef(f.drop).name + "!");
        }
    }
    checkBattleEnd();
}

static void damageHero(int idx, int dmg, bool crit, bool canPoison = false) {
    Hero& h = g.party[idx];
    if (h.ko) return;
    h.hp = std::max(0, h.hp - dmg);
    B.heroHitT[idx] = 0.28f;
    B.screenShake = std::max(B.screenShake, crit ? 0.22f : 0.12f);
    spawnFx(crit ? FX_IMPACT : FX_SLASH, heroX(idx), heroY(idx) - 10);
    char buf[32];
    snprintf(buf, sizeof(buf), "%d", dmg);
    spawnFloater(buf, heroX(idx), heroY(idx) - 18, Color{ 255, 110, 110, 255 });
    playSoundIf(g.assets.hit);
    if (h.hp <= 0) {
        h.ko = true;
        h.poisoned = false;
        B.atb[idx] = 0;
        spawnFloater("K.O.", heroX(idx), heroY(idx) - 30, Color{ 255, 80, 80, 255 });
    } else if (canPoison && !h.poisoned && GetRandomValue(0, 99) < 22) {
        h.poisoned = true;
        spawnFloater("POISON!", heroX(idx), heroY(idx) - 30, Color{ 195, 115, 255, 255 });
    }
    checkBattleEnd();
}

static void checkBattleEnd() {
    if (B.phase == BP_VICTORY || B.phase == BP_DEFEAT || B.phase == BP_FLED) return;
    if (aliveFoeCount() == 0) {
        B.phase = BP_VICTORY;
        B.phaseT = 0.45f;
        g.gil += B.gilGain;
        if (B.fieldMonsterId != 0) g.defeatedMonsters.insert(B.fieldMonsterId);
        if (B.kingKilled) {
            g.bossDefeated = true;
            if (itemCount(IT_CROWN) == 0) {
                addItem(IT_CROWN, 1, true);
                B.crownDropped = true;
            }
            if (g.quests[QUEST_CROWN].state == QS_ACTIVE) g.quests[QUEST_CROWN].progress = 1;
            B.rewards.push_back("Crown found! Far passes open.");
            B.rewards.push_back("Follow the road beyond the castle.");
        } else if (B.guardianReward == GUARDIAN_WAYSTONE) {
            g.hasWaystone = true;
            B.rewards.push_back("Waystone found! Vale passes open.");
        } else if (B.guardianReward == GUARDIAN_FRONTIER) {
            g.frontierGuardian = true;
            addItem(IT_ELIXIR, 1, true);
            B.rewards.push_back("Frontier guardian felled! Elixir found.");
        }
        for (int i = 0; i < 3; i++) {
            Hero& h = g.party[i];
            int share = h.ko ? std::max(1, B.xpGain / 4) : B.xpGain;
            h.xp += share;
            if (levelUpCheck(h) > 0) {
                char buf[64];
                snprintf(buf, sizeof(buf), "%s reached Lv.%d!", heroName(h.klass), h.level);
                B.rewards.push_back(buf);
            }
        }
        playSoundIf(g.assets.levelup);
        setBanner(B.kingKilled ? "The Slime King dissolves into harmless jelly!"
                              : (B.isBoss ? "The vault guardian falls!" : "Victory!"), 4.0f);
    } else if (aliveHeroCount() == 0) {
        B.phase = BP_DEFEAT;
        B.phaseT = 1.4f;
        playSoundIf(g.assets.cancel);
        setBanner("The party has fallen...", 3.0f);
    }
}

// ================================================================ enemy turn
static void runEnemyTurn(int fi) {
    BattleEnemy& f = B.foes[fi];
    if (!f.alive) return;
    f.atb = 0.0f;
    f.lungeT = 0.24f;

    std::vector<int> targets;
    for (int i = 0; i < 3; i++) if (!g.party[i].ko) targets.push_back(i);
    if (targets.empty()) return;

    // Slime King special: Royal Quake AoE
    if (f.kind == EN_SLIME_KING && GetRandomValue(0, 99) < 35) {
        setBanner("Slime King uses Royal Quake!", 1.5f);
        for (int ti : targets) {
            int dmg = magicDamage(f.atk / 2, 14, heroDef(g.party[ti]), false);
            if (B.defending[ti]) dmg = std::max(1, dmg / 2);
            damageHero(ti, dmg, false, true);
            if (B.phase != BP_ACTIVE) break;
        }
        return;
    }

    // Arcane enemies cast Shadow Bolt
    if ((f.kind == EN_WISP || f.kind == EN_GHOST || f.kind == EN_NIGHT_RIDER) && GetRandomValue(0, 99) < 40) {
        int ti = targets[GetRandomValue(0, (int)targets.size() - 1)];
        int dmg = magicDamage(f.atk / 2 + 4, 10, heroDef(g.party[ti]), false);
        if (B.defending[ti]) dmg = std::max(1, dmg / 2);
        char b[96];
        snprintf(b, sizeof(b), "%s casts Shadow Bolt!", enemyDef(f.kind).name);
        setBanner(b, 1.3f);
        spawnFx(FX_SPARK, heroX(ti), heroY(ti) - 10);
        damageHero(ti, dmg, false, false);
        return;
    }

    int ti = targets[GetRandomValue(0, (int)targets.size() - 1)];
    bool crit = false;
    int dmg = physicalDamage(f.atk, heroDef(g.party[ti]), g.party[ti].row == 1, B.defending[ti], crit);
    bool poisonous = (f.kind == EN_SLIME || f.kind == EN_HORNET || f.kind == EN_SERPENT || f.kind == EN_SLIME_KING);
    char b[96];
    snprintf(b, sizeof(b), "%s strikes %s!", enemyDef(f.kind).name, heroName(g.party[ti].klass));
    setBanner(b, 1.2f);
    damageHero(ti, dmg, crit, poisonous);
}

// ================================================================ hero actions
static std::vector<int> usableBattleItems() {
    std::vector<int> out;
    for (int i = 0; i < IT_COUNT; i++)
        if (g.inventory[i] > 0 && itemDef(i).kind == IK_CONSUMABLE) out.push_back(i);
    return out;
}

static void endHeroTurn() {
    if (B.activeHero >= 0 && B.activeHero < 3) B.atb[B.activeHero] = 0.0f;
    B.activeHero = -1;
    gPendingSpellIdx = -1;
    gPendingItem = -1;
    if (B.phase != BP_VICTORY && B.phase != BP_DEFEAT && B.phase != BP_FLED)
        B.phase = BP_ACTIVE;
}

static void executeHeroAttack(int hi, int fi) {
    Hero& h = g.party[hi];
    B.heroLungeT[hi] = 0.22f;
    bool crit = false;
    int dmg = physicalDamage(heroAtk(h), B.foes[fi].def, h.row == 1, false, crit);
    char b[96];
    snprintf(b, sizeof(b), "%s attacks %s!", heroName(h.klass), enemyDef(B.foes[fi].kind).name);
    setBanner(b, 1.2f);
    damageFoe(fi, dmg, crit, false, FX_SLASH);
    endHeroTurn();
}

static void executeHeroSpellOnFoe(int hi, const SpellDef& sp, int fi) {
    Hero& h = g.party[hi];
    if (h.mp < sp.cost) { playSoundIf(g.assets.cancel); setBanner("Not enough MP!", 1.2f); return; }
    h.mp -= sp.cost;
    B.heroLungeT[hi] = 0.24f;
    char b[96];
    snprintf(b, sizeof(b), "%s uses %s!", heroName(h.klass), sp.name);
    setBanner(b, 1.3f);
    FxKind fx = spellFxKind(sp.fx);

    auto hitOne = [&](int idx) {
        bool weak = (sp.school != SCH_NONE) && ((B.foes[idx].weak & (1 << sp.school)) != 0);
        if (sp.school == SCH_PHYS) {
            bool crit = false;
            int dmg = physicalDamage(heroAtk(h) + sp.power / 2, B.foes[idx].def, false, false, crit);
            damageFoe(idx, dmg, crit, weak, fx);
        } else {
            int dmg = magicDamage(heroMag(h), sp.power, B.foes[idx].def, weak);
            damageFoe(idx, dmg, false, weak, fx);
        }
    };

    if (sp.aoe) {
        for (int i = 0; i < (int)B.foes.size(); i++) {
            if (!B.foes[i].alive) continue;
            hitOne(i);
            if (B.phase == BP_VICTORY) break;
        }
    } else if (fi >= 0 && fi < (int)B.foes.size() && B.foes[fi].alive) {
        hitOne(fi);
    }
    endHeroTurn();
}

static void executeHeroHealSpell(int hi, const SpellDef& sp, int targetHero) {
    Hero& h = g.party[hi];
    if (h.mp < sp.cost) { playSoundIf(g.assets.cancel); setBanner("Not enough MP!", 1.2f); return; }

    bool isRevive = (strcmp(sp.name, "Revive") == 0);
    if (isRevive) {
        Hero& t = g.party[targetHero];
        if (!t.ko) {
            playSoundIf(g.assets.cancel);
            setBanner("That ally is not fallen!", 1.2f);
            return;
        }
        h.mp -= sp.cost;
        t.ko = false;
        t.poisoned = false;
        t.hp = std::max(1, t.maxHp / 2);
        B.atb[targetHero] = 0.25f;
        spawnFx(FX_SPARKLE, heroX(targetHero), heroY(targetHero) - 10);
        spawnFloater("REVIVE!", heroX(targetHero), heroY(targetHero) - 22, Color{ 255, 240, 140, 255 });
        playSoundIf(g.assets.heal);
        setBanner(std::string(heroName(h.klass)) + " revives " + heroName(t.klass) + "!", 1.4f);
        endHeroTurn();
        return;
    }

    h.mp -= sp.cost;
    int amt = sp.power + heroMag(h) * 2;
    if (sp.aoe) {
        for (int i = 0; i < 3; i++) {
            if (g.party[i].ko) continue;
            g.party[i].hp = std::min(g.party[i].maxHp, g.party[i].hp + amt);
            spawnFx(FX_SPARKLE, heroX(i), heroY(i) - 10);
            spawnFloater("+" + std::to_string(amt), heroX(i), heroY(i) - 20, Color{ 110, 255, 140, 255 });
        }
        setBanner(std::string(heroName(h.klass)) + " casts " + sp.name + "!", 1.4f);
    } else {
        Hero& t = g.party[targetHero];
        if (!t.ko) {
            t.hp = std::min(t.maxHp, t.hp + amt);
            if (strcmp(sp.name, "Last Stand") == 0) B.defending[targetHero] = true;
            spawnFx(FX_SPARKLE, heroX(targetHero), heroY(targetHero) - 10);
            spawnFloater("+" + std::to_string(amt), heroX(targetHero), heroY(targetHero) - 20, Color{ 110, 255, 140, 255 });
        }
        setBanner(std::string(heroName(h.klass)) + " casts " + sp.name + " on " + heroName(t.klass) + "!", 1.3f);
    }
    playSoundIf(g.assets.heal);
    endHeroTurn();
}

static void executeHeroItem(int hi, int id, int targetHero) {
    Hero& t = g.party[targetHero];
    bool wasPoisoned = t.poisoned;
    if (applyConsumable(id, targetHero)) {
        spawnFx(FX_SPARKLE, heroX(targetHero), heroY(targetHero) - 10);
        if (id == IT_PHOENIX) {
            B.atb[targetHero] = 0.25f;
            spawnFloater("REVIVE!", heroX(targetHero), heroY(targetHero) - 20, Color{ 255, 240, 140, 255 });
        } else if (id == IT_ANTIDOTE) {
            spawnFloater(wasPoisoned ? "CURED!" : "+20 HP", heroX(targetHero), heroY(targetHero) - 20,
                         Color{ 170, 255, 190, 255 });
        } else if (id == IT_ETHER || id == IT_HIETHER) {
            spawnFloater("+" + std::to_string(itemDef(id).power) + " MP", heroX(targetHero), heroY(targetHero) - 20,
                         Color{ 120, 190, 255, 255 });
        } else if (id == IT_ELIXIR) {
            spawnFloater("FULL!", heroX(targetHero), heroY(targetHero) - 20, Color{ 255, 240, 140, 255 });
        } else {
            spawnFloater("+" + std::to_string(itemDef(id).power), heroX(targetHero), heroY(targetHero) - 20,
                         Color{ 110, 255, 140, 255 });
        }
        playSoundIf(g.assets.potion);
        setBanner(std::string(heroName(g.party[hi].klass)) + " uses " + itemDef(id).name + " on " + heroName(t.klass) + "!", 1.3f);
        endHeroTurn();
    } else {
        playSoundIf(g.assets.cancel);
        setBanner("It had no effect!", 1.0f);
    }
}

// ================================================================ shared layout geometry
static Rectangle cmdRect(int i)     { return { btOx() + 12.0f,  btTrayY() + 8.0f + i * 17.0f, 86.0f,  15.0f }; }
static Rectangle subListRect(int i) { return { btOx() + 108.0f, btTrayY() + 8.0f + i * 16.0f, 150.0f, 15.0f }; }

// ================================================================ update
void battleUpdate(float dt) {
    gAnimTime += dt;
    g.totalTime += dt;
    g.runTime += dt;
    if (g.toastT > 0) g.toastT = std::max(0.0f, g.toastT - dt);
    if (B.bannerT > 0) B.bannerT = std::max(0.0f, B.bannerT - dt);
    if (B.screenShake > 0) B.screenShake = std::max(0.0f, B.screenShake - dt);
    for (int i = 0; i < 3; i++) {
        if (B.heroHitT[i] > 0) B.heroHitT[i] = std::max(0.0f, B.heroHitT[i] - dt);
        if (B.heroLungeT[i] > 0) B.heroLungeT[i] = std::max(0.0f, B.heroLungeT[i] - dt);
    }
    for (auto& f : B.foes) {
        if (f.hitT > 0) f.hitT = std::max(0.0f, f.hitT - dt);
        if (f.lungeT > 0) f.lungeT = std::max(0.0f, f.lungeT - dt);
    }
    for (auto& fl : B.floaters) { fl.y += fl.vy * dt; fl.life -= dt; }
    B.floaters.erase(std::remove_if(B.floaters.begin(), B.floaters.end(),
                                    [](const Floater& f) { return f.life <= 0; }), B.floaters.end());
    for (auto& e : B.fx) e.life -= dt;
    B.fx.erase(std::remove_if(B.fx.begin(), B.fx.end(),
                              [](const BattleFx& e) { return e.life <= 0; }), B.fx.end());

    if (B.phase == BP_INTRO) {
        B.phaseT -= dt;
        if (B.phaseT <= 0) B.phase = BP_ACTIVE;
        return;
    }

    if (B.phase == BP_VICTORY || B.phase == BP_FLED) {
        B.phaseT = std::max(0.0f, B.phaseT - dt);
        if (B.phaseT <= 0 && (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) || IsMouseButtonPressed(MOUSE_LEFT_BUTTON))) {
            g.mode = (g.battleReturn == MODE_DUNGEON) ? MODE_DUNGEON
                   : (g.battleReturn == MODE_SAIL ? MODE_SAIL : MODE_OVERWORLD);
            g.fade = 1.0f; g.fadeDir = -1;
            g.encounterGrace = 3.5f;
        }
        return;
    }

    if (B.phase == BP_DEFEAT) {
        B.phaseT -= dt;
        if (B.phaseT <= 0) {
            g.mode = MODE_GAMEOVER;
            g.fade = 1.0f; g.fadeDir = -1;
        }
        return;
    }

    // Advance ATB gauges (WAIT pauses while any command menu is open,
    // including the main command tray; ACTIVE never pauses).
    bool pauseAtb = g.waitBattle && (B.phase == BP_COMMAND || B.phase == BP_MAGIC ||
                                     B.phase == BP_ITEM || B.phase == BP_TARGET_FOE ||
                                     B.phase == BP_TARGET_ALLY);
    if (!pauseAtb) {
        for (int i = 0; i < 3; i++) {
            Hero& h = g.party[i];
            if (h.ko || i == B.activeHero) continue;
            B.atb[i] = std::min(1.0f, B.atb[i] + dt * (0.14f + heroSpd(h) * 0.014f));
        }
        for (int i = 0; i < (int)B.foes.size(); i++) {
            BattleEnemy& f = B.foes[i];
            if (!f.alive) continue;
            f.atb += dt * (0.12f + f.spd * 0.012f);
            if (f.atb >= 1.0f && B.phase == BP_ACTIVE) {
                runEnemyTurn(i);
                if (B.phase != BP_ACTIVE) return;
            }
        }
    }

    // Ready hero opens command tray
    if (B.phase == BP_ACTIVE) {
        for (int i = 0; i < 3; i++) {
            if (!g.party[i].ko && B.atb[i] >= 1.0f) {
                B.activeHero = i;
                B.defending[i] = false;
                if (g.party[i].poisoned) {
                    int pdmg = std::max(1, g.party[i].maxHp / 14);
                    g.party[i].hp = std::max(1, g.party[i].hp - pdmg);
                    spawnFloater("-" + std::to_string(pdmg) + " PSN", heroX(i), heroY(i) - 24,
                                 Color{ 195, 115, 255, 255 });
                }
                B.phase = BP_COMMAND;
                B.cmdCursor = 0;
                gPendingSpellIdx = -1;
                gPendingItem = -1;
                playSoundIf(g.assets.cursor);
                return;
            }
        }
        return;
    }

    if (B.activeHero >= 0 && g.party[B.activeHero].ko) {
        endHeroTurn();
        return;
    }

    Vector2 m = getVirtualMouse();
    bool clicked = IsMouseButtonPressed(MOUSE_LEFT_BUTTON);

    // ---- Command menu (0=Attack, 1=Skill, 2=Item, 3=Defend, 4=Flee)
    if (B.phase == BP_COMMAND) {
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) { B.cmdCursor = (B.cmdCursor + 4) % 5; playSoundIf(g.assets.cursor); }
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) { B.cmdCursor = (B.cmdCursor + 1) % 5; playSoundIf(g.assets.cursor); }

        auto triggerCmd = [&](int c) {
            gPendingSpellIdx = -1;
            gPendingItem = -1;
            if (c == 0) {
                B.targetCursor = firstAliveFoe();
                B.phase = BP_TARGET_FOE;
                playSoundIf(g.assets.confirm);
            } else if (c == 1) {
                SpellList sl = spellsFor(g.party[B.activeHero].klass, g.party[B.activeHero].level);
                if (sl.count == 0) {
                    playSoundIf(g.assets.cancel);
                    setBanner("No skills learned yet.", 1.1f);
                } else {
                    B.subCursor = 0; B.phase = BP_MAGIC; playSoundIf(g.assets.confirm);
                }
            } else if (c == 2) {
                if (usableBattleItems().empty()) {
                    playSoundIf(g.assets.cancel);
                    setBanner("No usable items in bag.", 1.1f);
                } else {
                    B.subCursor = 0; B.phase = BP_ITEM; playSoundIf(g.assets.confirm);
                }
            } else if (c == 3) {
                B.defending[B.activeHero] = true;
                setBanner(std::string(heroName(g.party[B.activeHero].klass)) + " braces for impact.", 1.1f);
                playSoundIf(g.assets.confirm);
                endHeroTurn();
            } else if (c == 4) {
                if (B.isBoss) {
                    playSoundIf(g.assets.cancel);
                    setBanner("You can't flee from a guardian!", 1.5f);
                } else if (GetRandomValue(0, 99) < 68) {
                    B.phase = BP_FLED;
                    B.phaseT = 0.25f;
                    playSoundIf(g.assets.flee);
                    setBanner("Escaped safely!", 1.6f);
                } else {
                    playSoundIf(g.assets.cancel);
                    setBanner("Couldn't get away!", 1.2f);
                    endHeroTurn();
                }
            }
        };

        if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) triggerCmd(B.cmdCursor);
        for (int i = 0; i < 5; i++) if (CheckCollisionPointRec(m, cmdRect(i))) { B.cmdCursor = i; g.hotButtons++; }   // hover-follows mouse
        if (clicked) {
            for (int i = 0; i < 5; i++) {
                if (CheckCollisionPointRec(m, cmdRect(i))) { B.cmdCursor = i; triggerCmd(i); return; }
            }
            for (int i = 0; i < (int)B.foes.size(); i++) {
                if (!B.foes[i].alive) continue;
                if (CheckCollisionPointRec(m, { foeScreenX(B.foes[i]) - 24, foeScreenY(B.foes[i]) - 44, 48, 48 })) {
                    executeHeroAttack(B.activeHero, i);
                    return;
                }
            }
        }
        return;
    }

    // ---- Magic / Skills
    if (B.phase == BP_MAGIC) {
        SpellList sl = spellsFor(g.party[B.activeHero].klass, g.party[B.activeHero].level);
        if (sl.count == 0 || IsKeyPressed(KEY_ESCAPE) || IsMouseButtonPressed(MOUSE_RIGHT_BUTTON)) { B.phase = BP_COMMAND; playSoundIf(g.assets.cancel); return; }
        if (B.subCursor >= sl.count) B.subCursor = 0;
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) { B.subCursor = (B.subCursor + sl.count - 1) % sl.count; playSoundIf(g.assets.cursor); }
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) { B.subCursor = (B.subCursor + 1) % sl.count; playSoundIf(g.assets.cursor); }

        auto chooseSpell = [&](int idx) {
            const SpellDef& sp = sl.spells[idx];
            if (g.party[B.activeHero].mp < sp.cost) {
                playSoundIf(g.assets.cancel);
                setBanner("Not enough MP!", 1.1f);
                return;
            }
            gPendingSpellIdx = idx;
            gPendingItem = -1;
            if (sp.ally) {
                if (sp.aoe) {
                    executeHeroHealSpell(B.activeHero, sp, 0);
                } else {
                    B.targetCursor = B.activeHero;
                    if (strcmp(sp.name, "Revive") == 0) {
                        for (int k = 0; k < 3; k++) if (g.party[k].ko) { B.targetCursor = k; break; }
                    }
                    B.phase = BP_TARGET_ALLY;
                    playSoundIf(g.assets.confirm);
                }
            } else if (sp.aoe) {
                executeHeroSpellOnFoe(B.activeHero, sp, firstAliveFoe());
            } else {
                B.targetCursor = firstAliveFoe();
                B.phase = BP_TARGET_FOE;
                playSoundIf(g.assets.confirm);
            }
        };

        if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) chooseSpell(B.subCursor);
        for (int i = 0; i < sl.count && i < 5; i++) if (CheckCollisionPointRec(m, subListRect(i))) { B.subCursor = i; g.hotButtons++; }
        if (clicked) {
            for (int i = 0; i < sl.count && i < 5; i++) {
                if (CheckCollisionPointRec(m, subListRect(i))) { B.subCursor = i; chooseSpell(i); return; }
            }
        }
        return;
    }

    // ---- Items (scrolls: there are 7 consumable types, only 5 rows fit)
    if (B.phase == BP_ITEM) {
        auto items = usableBattleItems();
        int n = (int)items.size();
        if (n == 0 || IsKeyPressed(KEY_ESCAPE) || IsMouseButtonPressed(MOUSE_RIGHT_BUTTON)) { B.phase = BP_COMMAND; playSoundIf(g.assets.cancel); return; }
        if (B.subCursor >= n) B.subCursor = 0;
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) { B.subCursor = (B.subCursor + n - 1) % n; playSoundIf(g.assets.cursor); }
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) { B.subCursor = (B.subCursor + 1) % n; playSoundIf(g.assets.cursor); }
        int scroll = std::max(0, std::min(B.subCursor - 4, n - 5));

        auto chooseItem = [&](int idx) {
            gPendingItem = items[idx];
            gPendingSpellIdx = -1;
            // Smoke bombs need no target — they end the fight on the spot.
            if (gPendingItem == IT_SMOKE_BOMB) {
                if (itemCount(IT_SMOKE_BOMB) > 0) {
                    takeItem(IT_SMOKE_BOMB, 1);
                    B.phase = BP_FLED;
                    B.phaseT = 0.25f;
                    playSoundIf(g.assets.flee);
                    setBanner("Smoke bomb! The party slips away.", 1.6f);
                } else {
                    setBanner("No smoke bombs left!", 1.2f);
                }
                return;
            }
            B.targetCursor = B.activeHero;
            if (gPendingItem == IT_PHOENIX) {
                for (int k = 0; k < 3; k++) if (g.party[k].ko) { B.targetCursor = k; break; }
            }
            B.phase = BP_TARGET_ALLY;
            playSoundIf(g.assets.confirm);
        };

        if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) chooseItem(B.subCursor);
        for (int row = 0; row < 5 && scroll + row < n; row++)
            if (CheckCollisionPointRec(m, subListRect(row))) { B.subCursor = scroll + row; g.hotButtons++; }
        if (clicked) {
            for (int row = 0; row < 5 && scroll + row < n; row++) {
                if (CheckCollisionPointRec(m, subListRect(row))) { B.subCursor = scroll + row; chooseItem(scroll + row); return; }
            }
        }
        return;
    }

    // ---- Target enemy
    if (B.phase == BP_TARGET_FOE) {
        if (IsKeyPressed(KEY_ESCAPE) || IsMouseButtonPressed(MOUSE_RIGHT_BUTTON)) {
            gPendingSpellIdx = -1;
            B.phase = BP_COMMAND;
            playSoundIf(g.assets.cancel);
            return;
        }
        if (B.targetCursor < 0 || B.targetCursor >= (int)B.foes.size() || !B.foes[B.targetCursor].alive)
            B.targetCursor = firstAliveFoe();
        if (B.targetCursor < 0) { checkBattleEnd(); return; }

        int dir = 0;
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_W) || IsKeyPressed(KEY_A)) dir = -1;
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_S) || IsKeyPressed(KEY_D)) dir = 1;
        if (dir != 0) {
            int n = (int)B.foes.size();
            for (int step = 1; step <= n; step++) {
                int cand = (B.targetCursor + dir * step + n) % n;
                if (B.foes[cand].alive) { B.targetCursor = cand; playSoundIf(g.assets.cursor); break; }
            }
        }
        auto commitFoe = [&](int fi) {
            if (gPendingSpellIdx >= 0) {
                SpellList sl = spellsFor(g.party[B.activeHero].klass, g.party[B.activeHero].level);
                if (gPendingSpellIdx < sl.count) {
                    executeHeroSpellOnFoe(B.activeHero, sl.spells[gPendingSpellIdx], fi);
                    return;
                }
            }
            executeHeroAttack(B.activeHero, fi);
        };
        if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) { commitFoe(B.targetCursor); return; }
        for (int i = 0; i < (int)B.foes.size(); i++) {
            if (!B.foes[i].alive) continue;
            if (CheckCollisionPointRec(m, { foeScreenX(B.foes[i]) - 28, foeScreenY(B.foes[i]) - 48, 56, 54 }))
                { B.targetCursor = i; g.hotButtons++; }
        }
        if (clicked) {
            for (int i = 0; i < (int)B.foes.size(); i++) {
                if (!B.foes[i].alive) continue;
                if (CheckCollisionPointRec(m, { foeScreenX(B.foes[i]) - 28, foeScreenY(B.foes[i]) - 48, 56, 54 })) {
                    commitFoe(i);
                    return;
                }
            }
        }
        return;
    }

    // ---- Target ally
    if (B.phase == BP_TARGET_ALLY) {
        if (IsKeyPressed(KEY_ESCAPE) || IsMouseButtonPressed(MOUSE_RIGHT_BUTTON)) {
            gPendingSpellIdx = -1;
            gPendingItem = -1;
            B.phase = BP_COMMAND;
            playSoundIf(g.assets.cancel);
            return;
        }
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W) || IsKeyPressed(KEY_LEFT)) {
            B.targetCursor = (B.targetCursor + 2) % 3; playSoundIf(g.assets.cursor);
        }
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S) || IsKeyPressed(KEY_RIGHT)) {
            B.targetCursor = (B.targetCursor + 1) % 3; playSoundIf(g.assets.cursor);
        }
        auto commitAlly = [&](int ti) {
            if (gPendingSpellIdx >= 0) {
                SpellList sl = spellsFor(g.party[B.activeHero].klass, g.party[B.activeHero].level);
                if (gPendingSpellIdx < sl.count) { executeHeroHealSpell(B.activeHero, sl.spells[gPendingSpellIdx], ti); return; }
            }
            if (gPendingItem >= 0) executeHeroItem(B.activeHero, gPendingItem, ti);
        };
        if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) { commitAlly(B.targetCursor); return; }
        for (int i = 0; i < 3; i++) {
            Rectangle spriteBox{ heroX(i) - 18, heroY(i) - 26, 36, 34 };
            Rectangle cardBox{ btOx() + 266.0f, btTrayY() + 8.0f + i * 28.0f, 236.0f, 26.0f };
            if (CheckCollisionPointRec(m, spriteBox) || CheckCollisionPointRec(m, cardBox)) { B.targetCursor = i; g.hotButtons++; }
        }
        if (clicked) {
            for (int i = 0; i < 3; i++) {
                Rectangle spriteBox{ heroX(i) - 18, heroY(i) - 26, 36, 34 };
                Rectangle cardBox{ btOx() + 266.0f, btTrayY() + 8.0f + i * 28.0f, 236.0f, 26.0f };
                if (CheckCollisionPointRec(m, spriteBox) || CheckCollisionPointRec(m, cardBox)) {
                    commitAlly(i);
                    return;
                }
            }
        }
    }
}

// ================================================================ draw
static Texture2D* fxTex(FxKind k) {
    switch (k) {
        case FX_SLASH:    return &g.assets.fxSlash;
        case FX_FIREBALL: return &g.assets.fxFireball;
        case FX_SPARK:    return &g.assets.fxSpark;
        case FX_SPARKLE:  return &g.assets.fxSparkle;
        case FX_IMPACT:   return &g.assets.fxImpact;
        case FX_POOF:     return &g.assets.fxPoof;
    }
    return &g.assets.fxSlash;
}

static void drawBattleBackdrop(float sx, float sy) {
    if (g.battleReturn == MODE_DUNGEON && dungeonActive()) {
        // A cavern encounter should not suddenly take place in a sunny field.
        // Compose a battle chamber from the same OpenRTP-derived materials as
        // the explored floor; no additional or replacement art is needed.
        int th = std::max(0, std::min((int)TH_COUNT - 1, dungeonTheme()));
        const Color tints[TH_COUNT] = {
            {175,190,158,255}, {184,169,151,255}, {220,192,150,255},
            {143,182,165,255}, {183,186,181,255}, {168,196,222,255},
            {226,194,153,255}, WHITE
        };
        bool natural = th != TH_CRYPT && g.assets.caveRock[0].id && g.assets.caveFloor[0].id;
        int stageH = (int)btTrayY() + 6;
        int wallH = stageH * 52 / 100;
        ClearBackground(Color{25, 24, 31, 255});
        for (int y = 0; y < stageH; y += TILE) for (int x = 0; x < g.vw + TILE; x += TILE) {
            bool wall = y < wallH;
            unsigned variant = hash2i(x / TILE, y / TILE, (uint32_t)th * 971u + 0x217u) % 4u;
            Texture2D tex = natural ? (wall ? g.assets.caveRock[variant] : g.assets.caveFloor[variant])
                                    : (wall ? g.assets.dunWall[th] : g.assets.dunFloor[th]);
            if (!tex.id) continue;
            Color tint = wall ? Color{(unsigned char)(tints[th].r * 0.68f),
                                       (unsigned char)(tints[th].g * 0.68f),
                                       (unsigned char)(tints[th].b * 0.68f), 255} : tints[th];
            DrawTexturePro(tex, {0, 0, (float)tex.width, (float)tex.height},
                           {(float)x + sx, (float)y + sy, TILE, TILE}, {0, 0}, 0, tint);
        }
        DrawRectangle(0, wallH - 4, g.vw, 6, Fade(BLACK, 0.55f));
        DrawRectangleGradientV(0, 0, g.vw, stageH, Fade(BLACK, 0.32f), Fade(BLACK, 0.05f));
        if (g.assets.torch.id) for (int x : {48, g.vw - 48}) {
            float pulse = 0.5f + 0.5f * sinf(g.totalTime * 4.0f + x);
            DrawCircleGradient(x, wallH / 2, 36 + pulse * 5, Fade(Color{255, 177, 80, 255}, 0.25f), BLANK);
            DrawTexturePro(g.assets.torch, {0, 0, (float)g.assets.torch.width, (float)g.assets.torch.height},
                           {(float)x - 8 + sx, (float)wallH / 2 - 8 + sy, 16, 20}, {0, 0}, 0, WHITE);
        }
        return;
    }
    Texture2D tex;
    if (B.isBoss) tex = g.assets.castleBattlefield;
    else {
        auto cell = apfa::owSampleTile(g.worldSeed ? g.worldSeed : 1337u, (int)floorf(g.px), (int)floorf(g.py));
        Biome bi = BI_MEADOW;
        if (cell.kind == apfa::OWT_SAND) bi = BI_DUNES;
        else if (cell.kind == apfa::OWT_SNOW || cell.kind == apfa::OWT_FOREST_SNOW || cell.kind == apfa::OWT_MOUNTAIN_SNOW) bi = BI_FROST;
        else if (cell.kind == apfa::OWT_SWAMP) bi = BI_FEN;
        else if (cell.kind == apfa::OWT_FOREST_LEAF || cell.kind == apfa::OWT_FOREST_PINE) bi = BI_FOREST;
        tex = g.assets.battlefield[bi];
    }
    if (!tex.id) { ClearBackground(Color{ 30, 40, 70, 255 }); return; }
    float stageH = btTrayY() + 6.0f;
    // Scale proportionally to cover width and stage height while keeping sky/castle towers framed
    float scale = std::max(((float)g.vw + 12.0f) / (float)tex.width,
                           (stageH + 10.0f) / 196.0f);
    float dw = roundf((float)tex.width * scale);
    float dh = roundf((float)tex.height * scale);
    float dx = floorf(((float)g.vw - dw) * 0.5f + sx);
    float visibleBattleH = 196.0f * scale;
    float dy = floorf((stageH - visibleBattleH) * 0.32f + sy);
    if (dy > -2.0f) dy = -2.0f;
    if (dy + dh < stageH + 4.0f) dy = stageH + 4.0f - dh;
    DrawTexturePro(tex, { 0, 0, (float)tex.width, (float)tex.height },
                   { dx, dy, dw, dh }, { 0, 0 }, 0.0f, Color{ 168, 178, 208, 255 });
    DrawRectangleGradientV(0, 0, g.vw, (int)(stageH * 0.48f), Color{ 4, 6, 16, 210 }, BLANK);
}

void battleDraw() {
    float ox = btOx();
    float trayY = btTrayY();
    float sx = (B.screenShake > 0) ? sinf(g.totalTime * 70.0f) * 3.0f : 0.0f;
    float sy = (B.screenShake > 0) ? cosf(g.totalTime * 57.0f) * 2.0f : 0.0f;

    drawBattleBackdrop(sx, sy);

    // 1. Enemies (left side)
    for (int i = 0; i < (int)B.foes.size(); i++) {
        const BattleEnemy& f = B.foes[i];
        if (!f.alive) continue;
        Texture2D& t = (g.assets.enemyBig[f.kind].id ? g.assets.enemyBig[f.kind] : g.assets.enemy[f.kind]);
        float lunge = (f.lungeT > 0) ? sinf(f.lungeT / 0.24f * 3.14159f) * 14.0f : 0.0f;
        float bob = sinf(g.totalTime * 3.2f + i * 1.3f) * 1.8f;
        float scale = f.boss ? 0.68f : 0.56f;
        float ex = foeScreenX(f) + lunge + sx;
        float ey = foeScreenY(f) + sy;
        DrawEllipse((int)ex, (int)ey - 2, t.width * scale * 0.34f, 4.0f, Fade(BLACK, 0.30f));
        Color tint = (f.hitT > 0 && ((int)(f.hitT * 30) & 1)) ? Color{ 255, 130, 130, 255 } : WHITE;
        float srcW = (f.kind == EN_SLIME || f.kind == EN_GHOST || f.kind == EN_SLIME_KING)
            ? (float)t.width : -(float)t.width;
        DrawTexturePro(t, { 0, 0, srcW, (float)t.height },
                       { floorf(ex - t.width * scale * 0.5f), floorf(ey - t.height * scale + bob),
                         t.width * scale, t.height * scale },
                       { 0, 0 }, 0.0f, tint);
        float bw = f.boss ? 56.0f : 34.0f;
        drawBar(floorf(ex - bw * 0.5f), floorf(ey + 3.0f), bw, 4, (float)f.hp / std::max(1, f.maxHp),
                f.boss ? Color{ 255, 190, 70, 255 } : Color{ 235, 95, 95, 255 }, Color{ 26, 20, 32, 220 });
    }

    // 2. Heroes (right side, facing left)
    for (int i = 0; i < 3; i++) {
        const Hero& h = g.party[i];
        float lunge = (B.heroLungeT[i] > 0) ? -sinf(B.heroLungeT[i] / 0.22f * 3.14159f) * 16.0f : 0.0f;
        float hx = heroX(i) + lunge + sx;
        float hy = heroY(i) + sy;
        DrawEllipse((int)hx, (int)hy - 1, 7.0f, 3.0f, Fade(BLACK, 0.30f));

        Texture2D& sheet = g.assets.heroWalk[std::max(0, std::min(2, h.klass))];
        int frame = (B.activeHero == i) ? (1 + ((int)(g.totalTime * 5.0f) & 1)) : 0;
        Color tint = WHITE;
        if (h.ko) tint = Color{ 130, 120, 150, 210 };
        else if (B.heroHitT[i] > 0 && ((int)(B.heroHitT[i] * 30) & 1)) tint = Color{ 255, 130, 130, 255 };
        else if (h.poisoned) tint = Color{ 215, 175, 255, 255 };

        Rectangle src{ (float)(frame * 24), 64.0f, -24.0f, 32.0f };
        if (h.ko) {
            DrawTexturePro(sheet, src, { floorf(hx), floorf(hy - 6.0f), 24, 32 },
                           { 12, 16 }, 90.0f, tint);
        } else {
            DrawTexturePro(sheet, src, { floorf(hx - 12.0f), floorf(hy - 30.0f), 24, 32 },
                           { 0, 0 }, 0.0f, tint);
        }

        if (B.defending[i] && !h.ko)
            DrawRing({ hx, hy - 14 }, 13, 15, 0, 360, 18, Fade(Color{ 130, 200, 255, 255 }, 0.55f));
    }

    // 3. FX sprites
    for (const auto& e : B.fx) {
        Texture2D* t = fxTex(e.kind);
        if (!t || t->id == 0) continue;
        float a = std::max(0.0f, e.life / std::max(0.01f, e.maxLife));
        float sc = 1.0f + (1.0f - a) * 0.45f;
        DrawTexturePro(*t, { 0, 0, (float)t->width, (float)t->height },
                       { e.x - t->width * sc * 0.5f, e.y - t->height * sc * 0.5f,
                         t->width * sc, t->height * sc },
                       { 0, 0 }, 0.0f, Fade(WHITE, a));
    }

    // 4. Top action banner & targeting hint
    float minMarkerY = 6.0f;
    if (B.bannerT > 0 && !B.banner.empty()) {
        float bw = std::min((float)(g.vw - 32), std::max(260.0f, measureText(B.banner.c_str(), 8).x + 28.0f));
        drawWindow({ floorf(g.vw * 0.5f - bw * 0.5f), 5.0f, bw, 21.0f });
        drawTextCentered(B.banner.c_str(), g.vw * 0.5f, 12.0f, Color{ 255, 236, 176, 255 }, 8);
        minMarkerY = 29.0f;
    }
    if (B.phase == BP_TARGET_FOE || B.phase == BP_TARGET_ALLY) {
        const char* hint = (B.phase == BP_TARGET_FOE)
            ? "Target foe: Arrows/Click, SPACE confirm, ESC back"
            : "Target ally: Arrows/Click, SPACE confirm, ESC back";
        float hw = measureText(hint, 8).x + 22.0f;
        float hy = minMarkerY;
        drawWindowBlue({ floorf(g.vw * 0.5f - hw * 0.5f), hy, hw, 18.0f });
        drawTextCentered(hint, g.vw * 0.5f, hy + 5.0f, Color{ 185, 245, 205, 255 }, 8);
        minMarkerY = hy + 21.0f;
    }

    // 5. Post-sprite target pointers, active markers & damage floaters (never occluded or overlapping banners!)
    if (B.phase == BP_TARGET_FOE && B.targetCursor >= 0 && B.targetCursor < (int)B.foes.size()) {
        const BattleEnemy& f = B.foes[B.targetCursor];
        if (f.alive) {
            Texture2D& t = (g.assets.enemyBig[f.kind].id ? g.assets.enemyBig[f.kind] : g.assets.enemy[f.kind]);
            float scale = f.boss ? 0.68f : 0.56f;
            float ex = foeScreenX(f) + sx;
            float ey = foeScreenY(f) + sy;
            float ptrBob = sinf(g.totalTime * 8.0f) * 2.0f;
            float labelY = std::max(minMarkerY + 2.0f, ey - t.height * scale - 24.0f + ptrBob);
            drawWorldLabel(enemyDef(f.kind).name, ex, labelY, Color{ 255, 240, 180, 255 }, 8);
            float ax = floorf(ex);
            float ay = labelY + 13.0f;
            DrawTriangle({ ax - 4.0f, ay }, { ax + 4.0f, ay }, { ax, ay + 5.0f }, Color{ 255, 232, 110, 255 });
        }
    }
    for (int i = 0; i < 3; i++) {
        const Hero& h = g.party[i];
        if (h.ko && B.phase != BP_TARGET_ALLY) continue;
        float hx = heroX(i) + sx;
        float hy = heroY(i) + sy;
        if (B.activeHero == i && !h.ko) {
            drawCursor(hx - 21.0f, hy - 20.0f, Color{ 255, 232, 120, 255 });
        }
        if (B.phase == BP_TARGET_ALLY && B.targetCursor == i) {
            float ptrBob = sinf(g.totalTime * 8.0f) * 2.0f;
            float labelY = std::max(minMarkerY + 2.0f, hy - 46.0f + ptrBob);
            drawWorldLabel(heroName(h.klass), hx, labelY, Color{ 150, 255, 180, 255 }, 8);
            float ax = floorf(hx);
            float ay = labelY + 13.0f;
            DrawTriangle({ ax - 4.0f, ay }, { ax + 4.0f, ay }, { ax, ay + 5.0f }, Color{ 130, 255, 170, 255 });
        }
    }
    for (const auto& fl : B.floaters) {
        float a = std::min(1.0f, fl.life * 2.0f);
        drawWorldLabel(fl.text.c_str(), fl.x, fl.y, Fade(fl.col, a), 8);
    }

    // 6. Bottom combat tray
    DrawRectangle(0, (int)trayY - 2, g.vw, g.vh - ((int)trayY - 2), Color{ 8, 12, 28, 255 });
    DrawLine(0, (int)trayY - 2, g.vw, (int)trayY - 2, Color{ 96, 118, 196, 220 });

    // Left panel: Commands (96px wide, indented text clear of cursor)
    drawWindow({ ox + 6, trayY, 96, 96 });
    const char* cmds[5] = { "Attack", "Skill", "Item", "Defend", "Flee" };
    for (int i = 0; i < 5; i++) {
        Rectangle r = cmdRect(i);
        bool sel = (B.phase == BP_COMMAND && B.cmdCursor == i);
        bool dis = (i == 4 && B.isBoss);
        if (sel) {
            drawPixelPanel(r, Color{ 56, 86, 164, 255 }, Color{ 255, 232, 150, 255 });
        }
        Color c = dis ? Color{ 130, 130, 155, 220 }
                : (B.phase == BP_COMMAND ? (sel ? Color{ 255, 236, 176, 255 } : WHITE)
                                         : Color{ 165, 175, 210, 220 });
        if (sel) drawCursor(r.x + 2, r.y + 4);
        drawText(cmds[i], r.x + 12, r.y + 4, c, 8);
    }

    // Middle panel: Sub-list OR living enemies (158px wide so "Phoenix Down" + "x9" never collide)
    drawWindow({ ox + 104, trayY, 158, 96 });
    if (B.phase == BP_MAGIC && B.activeHero >= 0) {
        SpellList sl = spellsFor(g.party[B.activeHero].klass, g.party[B.activeHero].level);
        for (int i = 0; i < sl.count && i < 5; i++) {
            Rectangle r = subListRect(i);
            bool sel = (B.subCursor == i);
            if (sel) DrawRectangle((int)r.x, (int)r.y, (int)r.width, (int)r.height, Color{ 56, 86, 164, 255 });
            const SpellDef& sp = sl.spells[i];
            bool ok = g.party[B.activeHero].mp >= sp.cost;
            if (sel) drawCursor(r.x + 2, r.y + 4);
            drawText(sp.name, r.x + 11, r.y + 4, ok ? WHITE : Color{ 140, 145, 175, 255 }, 8);
            char mp[16]; snprintf(mp, sizeof(mp), "%dM", sp.cost);
            Vector2 sz = measureText(mp, 8);
            drawText(mp, r.x + r.width - sz.x - 3, r.y + 4,
                     ok ? Color{ 130, 195, 255, 255 } : Color{ 210, 110, 110, 255 }, 8);
        }
    } else if (B.phase == BP_ITEM) {
        auto items = usableBattleItems();
        int n = (int)items.size();
        int scroll = std::max(0, std::min(B.subCursor - 4, n - 5));
        for (int row = 0; row < 5 && scroll + row < n; row++) {
            int i = scroll + row;
            Rectangle r = subListRect(row);
            bool sel = (B.subCursor == i);
            if (sel) DrawRectangle((int)r.x, (int)r.y, (int)r.width, (int)r.height, Color{ 56, 86, 164, 255 });
            if (sel) drawCursor(r.x + 2, r.y + 4);
            drawText(itemDef(items[i]).name, r.x + 11, r.y + 4, WHITE, 8);
            char q[16]; snprintf(q, sizeof(q), "x%d", itemCount(items[i]));
            Vector2 sz = measureText(q, 8);
            drawText(q, r.x + r.width - sz.x - 3, r.y + 4, Color{ 255, 232, 150, 255 }, 8);
        }
        if (n > 5) {
            char sc[24]; snprintf(sc, sizeof(sc), "ITEM %d/%d", B.subCursor + 1, n);
            float sw = measureText(sc, 8).x + 12.0f;
            drawWindowBlue({ ox + 260.0f - sw, trayY - 10.0f, sw, 16.0f });
            drawText(sc, ox + 260.0f - sw + 6.0f, trayY - 6.0f, Color{ 255, 232, 150, 255 }, 8);
        }
    } else {
        int row = 0;
        for (int i = 0; i < (int)B.foes.size(); i++) {
            if (!B.foes[i].alive) continue;
            float y = trayY + 8.0f + row * 17.0f;
            bool tgt = (B.phase == BP_TARGET_FOE && B.targetCursor == i);
            if (tgt) {
                DrawRectangle((int)ox + 108, (int)y - 1, 150, 15, Color{ 56, 86, 164, 230 });
                drawCursor(ox + 110, y + 3);
            }
            drawText(enemyDef(B.foes[i].kind).name, ox + (tgt ? 120.0f : 112.0f), y + 3,
                     tgt ? Color{ 255, 236, 176, 255 } : Color{ 225, 232, 250, 255 }, 8);
            char hp[24]; snprintf(hp, sizeof(hp), "%d", B.foes[i].hp);
            Vector2 sz = measureText(hp, 8);
            drawText(hp, ox + 255.0f - sz.x, y + 3, Color{ 245, 165, 165, 255 }, 8);
            row++;
        }
    }

    // Right panel: Party status & ATB bars (clean 2-line columns, zero overlaps!)
    drawWindow({ ox + 264, trayY, 242, 96 });
    for (int i = 0; i < 3; i++) {
        const Hero& h = g.party[i];
        float y = trayY + 7.0f + i * 29.0f;
        bool act = (B.activeHero == i);
        bool allySel = (B.phase == BP_TARGET_ALLY && B.targetCursor == i);
        if (act || allySel) {
            drawPixelPanel({ ox + 268, y - 2, 234, 25 },
                             allySel ? Color{ 44, 92, 118, 230 } : Color{ 44, 68, 138, 220 },
                             allySel ? Color{ 255, 232, 150, 255 } : Color{ 90, 110, 160, 255 });
        }
        Color nc = h.ko ? Color{ 225, 110, 110, 255 }
                 : (h.poisoned ? Color{ 210, 155, 255, 255 }
                               : (act ? Color{ 255, 236, 176, 255 } : WHITE));
        // Row line 1: Name [271..324] | KO/PSN [329..355] | HP [..444] | MP [..499]
        drawText(heroName(h.klass), ox + 271, y + 1, nc, 8);
        if (h.ko) drawText("KO", ox + 329, y + 1, Color{ 255, 110, 110, 255 }, 8);
        else if (h.poisoned) drawText("PSN", ox + 329, y + 1, Color{ 205, 135, 255, 255 }, 8);

        char hp[32]; snprintf(hp, sizeof(hp), "%d/%d", h.hp, h.maxHp);
        Vector2 hsz = measureText(hp, 8);
        drawText(hp, ox + 446.0f - hsz.x, y + 1, WHITE, 8);

        char mp[24]; snprintf(mp, sizeof(mp), "%dM", h.mp);
        Vector2 msz = measureText(mp, 8);
        drawText(mp, ox + 499.0f - msz.x, y + 1, Color{ 130, 195, 255, 255 }, 8);

        // Row line 2: HP gauge [271..419] | ATB gauge [431..499]
        drawBar(ox + 271, y + 13, 148, 5, (float)h.hp / std::max(1, h.maxHp),
                h.poisoned ? Color{ 187, 138, 192, 255 } : Color{ 96, 220, 120, 255 },
                Color{ 22, 32, 64, 255 });
        drawBar(ox + 431, y + 13, 68, 5, B.atb[i],
                B.atb[i] >= 1.0f ? Color{ 255, 230, 110, 255 } : Color{ 110, 180, 255, 255 },
                Color{ 22, 32, 64, 255 });
    }

    // Victory / Fled summary modal
    if (B.phase == BP_VICTORY || B.phase == BP_FLED) {
        DrawRectangle(0, 0, g.vw, g.vh, Fade(BLACK, 0.48f));
        int showRows = std::min(5, (int)B.rewards.size());
        float mw = 312.0f;
        float mh = (B.phase == BP_VICTORY) ? (96.0f + (float)showRows * 14.0f) : 70.0f;
        float mx = floorf(g.vw * 0.5f - mw * 0.5f);
        float my = floorf(g.vh * 0.5f - mh * 0.5f - 10.0f);
        drawWindow({ mx, my, mw, mh });
        if (B.phase == BP_VICTORY) {
            drawTextCentered(B.isBoss ? "BOSS DEFEATED!" : "VICTORY!", g.vw * 0.5f, my + 12,
                             Color{ 255, 236, 176, 255 }, 8);
            char rew[96];
            snprintf(rew, sizeof(rew), "Gained +%d XP   +%d Gil", B.xpGain, B.gilGain);
            drawTextCentered(rew, g.vw * 0.5f, my + 32, Color{ 150, 240, 175, 255 }, 8);
            for (int i = 0; i < showRows; i++) {
                drawTextCentered(B.rewards[i].c_str(), g.vw * 0.5f, my + 50 + i * 14,
                                 Color{ 255, 224, 120, 255 }, 8);
            }
        } else {
            drawTextCentered("ESCAPED!", g.vw * 0.5f, my + 18, Color{ 200, 225, 255, 255 }, 8);
        }
        drawTextCentered("SPACE or CLICK to continue", g.vw * 0.5f, my + mh - 18,
                         Color{ 210, 225, 250, 235 }, 8);
    }
    drawToast();
}
