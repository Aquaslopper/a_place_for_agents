// battle.cpp — classic side-view ATB combat
#include "game.hpp"
#include "battle.hpp"
#include "world.hpp"
#include "overworld_gen.hpp"
#include <cstdio>

enum BattlePhase : uint8_t {
    BP_INTRO = 0, BP_ACTIVE, BP_COMMAND, BP_MAGIC, BP_ITEM, BP_TARGET_FOE, BP_TARGET_ALLY,
    BP_RESOLVING,               // a cast is playing out; ATB holds its breath
    BP_VICTORY, BP_DEFEAT, BP_FLED
};

// Cheap legacy sprites stay for the odd sparkle; the PVFX sheets carry the show.
enum FxKind : uint8_t { FX_SLASH = 0, FX_FIREBALL, FX_SPARK, FX_SPARKLE, FX_IMPACT, FX_POOF };

// One scheduled spell/attack effect. The damage is applied at `impactT`, not
// when the player presses the button, so the number lands with the picture.
struct BattleFx {
    FxKind kind = FX_SLASH;
    float x = 0, y = 0, life = 0, maxLife = 0;
    bool legacy = true;

    int pvfx = -1;               // FxPvfx, when this is a sheet animation
    int frames = 1, frameMs = 70;
    bool loop = false;
    float pivotX = 0, pivotY = 0; // anchor inside the cell, source pixels
    float sx = 1.0f, sy = 1.0f;   // scale, applied outside the atlas cell
    float rot = 0.0f;             // degrees, spun about the pivot
    bool flip = false;            // mirror about the pivot
    float t = 0.0f;               // seconds alive
    float t0 = 0.0f;              // start time in the beat's clock
    bool hitDone = true;          // nothing to resolve (plain legacy spark)
    float impactT = 0.0f;
    int foeIdx = -1, heroIdx = -1; // damage target, resolved on impact
    int dmg = 0;
    bool crit = false;
    bool poison = false;
    bool kill = false;            // foe was finished off by this hit
    uint8_t rank = 0;             // ElemRank, for WEAK!/RESIST tags
    Color tint = WHITE;
    Color glow = BLANK;           // additive halo behind the effect
};

// A whole action's worth of effects, played on one clock while the ATB waits.
struct FxBeat {
    float t = 0.0f;
    std::vector<BattleFx> items;
    int pending = 0;              // effects that still have damage to resolve
};

// Result-screen reveal stages (Lufia-ish, one beat at a time).
enum ResultStage : uint8_t { RES_NONE = 0, RES_TITLE, RES_REWARDS, RES_LEVELS, RES_DONE };
// How the party leaves the field.
enum BattleExit : uint8_t { EXIT_NONE = 0, EXIT_CURTAIN, EXIT_GAMEOVER };

struct BattleEnemy {
    EnemyKind kind = EN_SLIME;
    int hp = 1, maxHp = 1;
    int mp = 0, maxMp = 0;
    int atk = 1, def = 1, spi = 1, spd = 1;
    int critChance = 8;
    int xp = 1, gil = 1;
    int weak = 0;
    int resist = 0;
    int drop = -1, dropChance = 0;
    bool alive = true;
    bool boss = false;
    bool defending = false;
    bool charged = false;
    float atb = 0;
    float animPhase = 0;
    float x = 0, y = 0;
    float hitT = 0;
    float lungeT = 0;
    float fade = 1.0f;           // death collapse: 1 alive .. 0 gone
    bool collapsing = false;     // finished off; fades instead of vanishing
    float hitFlash = 0.0f;       // white flash on the killing blow
    bool charging = false;       // mid cast, shows a school glow at the feet
    int  chargePvfx = -1;
};

struct Floater {
    std::string text;
    float x, y, vy, life;
    Color col;
    float delay = 0.0f;          // hold before it starts rising
    float scale = 1.0f;          // punchier for crits and level-ups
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
    Biome backdropBiome = BI_MEADOW;
    bool isSeaBattle = false;

    // --- effect scheduling -------------------------------------------------
    FxBeat beat;                 // the action currently playing out
    float flash = 0.0f;          // full-screen flash strength
    Color flashCol = WHITE;

    // --- victory / flee / defeat ------------------------------------------
    ResultStage resStage = RES_NONE;
    float resT = 0.0f;
    bool  resReady = false;      // prompt is live, input is accepted
    bool  resRushed = false;     // player skipped the reveal
    float xpShown = 0.0f, gilShown = 0.0f;
    int   levelCount = 0;
    int   resLevelShown = 0;
    float victoryHold = 0.0f;    // arena stays clean this long after the deaths
    float resTransition = 0.0f;  // 0..1 opacity of the whole result overlay
    BattleExit exitState = EXIT_NONE;
    float exitT = 0.0f;
};

static BattleState B;

// The result overlay fades in once and stays opaque: it dims the arena, then the
// window pops a beat later. Stage deadlines are absolute positions on that clock.
static constexpr float RES_FADE_IN = 0.22f;
static constexpr float TITLE_AT    = 0.30f;
static constexpr float REWARDS_AT  = 0.52f;
static constexpr float LEVELS_AT   = 0.74f;
static constexpr float DONE_AT     = 0.99f;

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

static void setBanner(const std::string& s, float dur = 1.6f) {
    B.banner = s; B.bannerT = dur;
}

static inline float btOx()    { return 0.0f; }
static inline float btTrayY() { return (float)g.vh - 76.0f; }

static float foeScreenX(const BattleEnemy& f) { return btOx() + f.x; }
static float foeScreenY(const BattleEnemy& f) { return f.y; }

// Unified proportional scaling directly from the native 24x32 OpenRTP CharSet frames:
// intrinsic body size comes from the artist-drawn sprite, scaled by clean EnemySize class
// (1.0x standard = 1:1 with heroes, 1.5x large elite, 2.0x boss/apex dragon).
static void foeDrawSize(const BattleEnemy& f, float& outW, float& outH) {
    float sc = enemyBattleScale(f.kind, f.boss);
    outW = roundf(24.0f * sc);
    outH = std::max(14.0f, roundf((float)enemyVisualHeight(f.kind, 1) * sc));
}

static Rectangle foeHitRect(const BattleEnemy& f, float pad = 5.0f) {
    float dw, dh;
    foeDrawSize(f, dw, dh);
    float w = std::max(28.0f, dw + pad * 2.0f);
    float h = std::max(28.0f, dh + pad * 2.0f);
    return { foeScreenX(f) - w * 0.5f, foeScreenY(f) - h + pad, w, h };
}
static int heroVisualSlot(int i) {
    int slot = 0;
    for (int k = 0; k < i; ++k) if (heroJoined(k)) ++slot;
    return slot;
}
static float heroX(int i) {
    int n = partyCount();
    int s = heroVisualSlot(i);
    float base = (n == 1) ? 206.0f : (n == 2 ? 200.0f : 194.0f);
    return btOx() + base + (g.party[i].row == 1 ? 10.0f : 0.0f) + s * 14.0f;
}
static float heroY(int i) {
    int n = partyCount();
    int s = heroVisualSlot(i);
    if (n == 1) return 112.0f;
    if (n == 2) return 98.0f + s * 28.0f;
    return 88.0f + s * 24.0f;
}

static int firstAliveFoe() {
    for (int i = 0; i < (int)B.foes.size(); i++) if (B.foes[i].alive) return i;
    return -1;
}
static int aliveFoeCount() {
    int n = 0; for (auto& f : B.foes) if (f.alive) n++;
    return n;
}
static int aliveHeroCount() {
    int n = 0; for (int i = 0; i < 3; i++) if (heroJoined(i) && !g.party[i].ko) n++;
    return n;
}

// ================================================================ effect layer
// A PVFX sheet at `age` seconds old, anchored on (x, y). Pure drawing, no state.
static void drawPvfxSheet(const BattleFx& e, float x, float y, float age,
                          Color tint, float alpha, float extraRot = 0.0f) {
    if (e.pvfx < 0 || e.pvfx >= FXPV_COUNT) return;
    Texture2D& tex = g.assets.fxPvfx[e.pvfx];
    if (!tex.id) return;
    const FxPvfxDef& d = FX_PVFX[e.pvfx];
    int frame = (int)floorf(age * 1000.0f / std::max(1, e.frameMs));
    if (d.loop) frame = ((frame % d.frames) + d.frames) % d.frames;
    else frame = std::max(0, std::min(d.frames - 1, frame));
    const int col = frame % d.cols, row = frame / d.cols;
    Rectangle src{ (float)(col * d.cellW), (float)(row * d.cellH),
                   (float)d.cellW, (float)d.cellH };
    const float sc = (e.sx > 0.0f ? e.sx : 1.0f);
    if (e.flip) { src.x += src.width; src.width = -src.width; }   // mirror in place
    Vector2 origin{ (float)d.pivotX, (float)d.pivotY };
    Rectangle dst{ floorf(x), floorf(y), (float)d.cellW * sc, (float)d.cellH * sc };
    Color c = tint; c.a = (unsigned char)std::max(0, std::min(255, (int)(alpha * 255.0f)));
    DrawTexturePro(tex, src, dst, origin, e.rot + extraRot, c);
}

static FxPvfx spellPvfx(const SpellDef& sp) {
    const char* n = sp.name;
    if (sp.ally) {
        if (strcmp(n, "Revive") == 0) return FXPV_HOLY_RESURRECT;
        if (strcmp(n, "Cure All") == 0) return FXPV_HOLY_ANGEL_FEATHERS;
        if (strcmp(n, "Sanctuary") == 0) return FXPV_HOLY_REGEN_AURA;
        if (strcmp(n, "Last Stand") == 0) return FXPV_HOLY_SHIELD_BUBBLE;
        return FXPV_HOLY_HOLY_HEAL;
    }
    if (strcmp(n, "Power Slash") == 0 || strcmp(n, "Backstab") == 0 ||
        strcmp(n, "Power Shot") == 0) return FXPV_MELEE_SWORD_COMBO;
    if (strcmp(n, "Shield Bash") == 0) return FXPV_IMPACTS_PARRY;
    if (strcmp(n, "Whirlwind") == 0) return FXPV_WIND_WHIRLWIND;
    if (strcmp(n, "Fan Knives") == 0) return FXPV_WIND_WIND_GUST;
    if (strcmp(n, "Venom Edge") == 0) return FXPV_MELEE_SHADOW_CLAW;
    if (strcmp(n, "Shadow Cut") == 0) return FXPV_SHADOW_SHADOW_BOLT;
    if (strcmp(n, "Quick Cut") == 0) return FXPV_MELEE_SPEAR_THRUST;
    if (strcmp(n, "Fire") == 0) return FXPV_FIRE_FIREBALL_IMPACT;
    if (strcmp(n, "Firaga") == 0) return FXPV_FIRE_FIRE_PILLAR;
    if (strcmp(n, "Spark") == 0) return FXPV_LIGHTNING_LIGHTNING_STRIKE;
    if (strcmp(n, "Frost") == 0) return FXPV_ICE_ICE_SPIKE;
    if (strcmp(n, "Stormcall") == 0) return FXPV_LIGHTNING_CHAIN_LIGHTNING;
    if (strcmp(n, "Holy Bolt") == 0 || strcmp(n, "Holy Strike") == 0) return FXPV_HOLY_DIVINE_BEAM;
    if (strcmp(n, "Storm Arrow") == 0) return FXPV_LIGHTNING_BALL_LIGHTNING;
    if (strcmp(n, "Volley") == 0) return FXPV_PROJECTILES_ARROW_IMPACT;
    if (strcmp(n, "Gale Arrow") == 0) return FXPV_WIND_WIND_BLADE;
    switch (sp.school) {
        case SCH_FIRE:  return FXPV_FIRE_FIREBALL_IMPACT;
        case SCH_STORM: return FXPV_LIGHTNING_STATIC_BURST;
        case SCH_HOLY:  return FXPV_HOLY_HOLY_SMITE;
        default:        return FXPV_IMPACTS_HIT_SPARK;
    }
}

// Enemy skills map by school + area, so new species get effects for free.
static FxPvfx enemyPvfx(const EnemyActionDef& act) {
    const bool aoe = (act.flags & EAF_AOE) != 0;
    switch (act.school) {
        case SCH_FIRE:  return aoe ? FXPV_EXPLOSIONS_FIRE_NOVA : FXPV_FIRE_FIREBALL_IMPACT;
        case SCH_STORM: return aoe ? FXPV_LIGHTNING_CHAIN_LIGHTNING : FXPV_LIGHTNING_STATIC_BURST;
        case SCH_HOLY:  return FXPV_HOLY_HOLY_SMITE;
        default:        return aoe ? FXPV_WIND_WIND_GUST : FXPV_IMPACTS_HIT_SPARK;
    }
}

static Color schoolGlowColor(int school) {
    switch (school) {
        case SCH_FIRE:  return Color{ 255, 148, 64, 255 };
        case SCH_STORM: return Color{ 140, 200, 255, 255 };
        case SCH_HOLY:  return Color{ 255, 236, 150, 255 };
        default:        return Color{ 226, 226, 236, 255 };
    }
}

// Damage maths lives further down; these forward declarations let the effect
// scheduler resolve a hit the frame its animation lands.
static int physicalDamage(int atk, int def, bool defenderBackRow, bool defending, bool& crit,
                          int critChance = 10, float elemMult = 1.0f);
static int magicDamage(int mag, int power, int targetSpirit, float elemMult = 1.0f);
static inline int heroSpirit(const Hero& h);
static void checkBattleEnd();
static void endHeroTurn();
static void finishBeat();

static BattleFx makeSheetFx(FxPvfx id, float x, float y, float start, float scale = 1.0f) {
    BattleFx e;
    e.legacy = false;
    e.pvfx = id;
    e.x = x; e.y = y;
    e.t0 = start;
    const FxPvfxDef& d = FX_PVFX[id];
    e.frames = d.frames;
    e.frameMs = d.frameMs;
    e.loop = d.loop;
    e.pivotX = (float)d.pivotX;
    e.pivotY = (float)d.pivotY;
    e.sx = e.sy = scale;
    e.maxLife = (float)d.frames * (float)d.frameMs / 1000.0f;
    return e;
}

static void queueFx(const BattleFx& e) {
    B.beat.items.push_back(e);
    if (!e.hitDone) B.beat.pending++;
}

// Splash a small glow behind an effect.
static void withGlow(BattleFx& e, Color glow) { e.glow = glow; }

// Legacy pop used by the plain "X attacks!" paths: still has a real beat, so a
// basic attack reads as wind-up -> impact rather than a number appearing.
static void spawnFx(FxKind kind, float x, float y, float dur = 0.34f) {
    BattleFx e;
    e.legacy = true;
    e.kind = kind; e.x = x; e.y = y;
    e.life = e.maxLife = dur;
    B.fx.push_back(e);
}

static void applyFoeHit(BattleFx& e) {
    if (e.foeIdx < 0 || e.foeIdx >= (int)B.foes.size()) return;
    BattleEnemy& f = B.foes[e.foeIdx];
    if (!f.alive || e.dmg <= 0) return;
    int dmg = e.dmg;
    if (f.defending) dmg = std::max(1, dmg / 2);
    f.hp = std::max(0, f.hp - dmg);
    f.hitT = 0.26f;
    float dw = 0.0f, dh = 0.0f;
    foeDrawSize(f, dw, dh);
    const bool isWeak   = (e.rank == ER_A || e.rank == ER_B);
    const bool isResist = (e.rank == ER_D || e.rank == ER_E);
    char buf[32];
    snprintf(buf, sizeof(buf), e.crit ? "%d!" : "%d", dmg);
    Color col = isWeak   ? Color{ 255, 224, 96, 255 }
              : isResist ? Color{ 165, 195, 225, 255 }
              : (e.crit    ? Color{ 255, 232, 130, 255 } : WHITE);
    spawnFloater(buf, foeScreenX(f), foeScreenY(f) - dh * 0.72f - 4.0f, col);
    B.floaters.back().scale = e.crit ? 1.25f : 1.0f;
    if (isWeak)
        spawnFloater("WEAK!", foeScreenX(f), foeScreenY(f) - dh * 0.72f - 17.0f, Color{ 255, 185, 80, 255 });
    else if (isResist)
        spawnFloater("RESIST", foeScreenX(f), foeScreenY(f) - dh * 0.72f - 17.0f, Color{ 148, 186, 230, 255 });
    playSoundIf(e.kind == FX_SLASH ? g.assets.sword : g.assets.spell);
    if (f.hp <= 0) {
        f.alive = false;
        f.collapsing = true;
        f.hitFlash = 0.18f;
        f.fade = 1.0f;
        B.xpGain += f.xp;
        B.gilGain += f.gil;
        g.defeatedCount++;
        spawnFx(FX_POOF, foeScreenX(f), foeScreenY(f) - 14, 0.45f);
        if (f.kind == EN_SLIME || f.kind == EN_FROST_SLIME || f.kind == EN_BOG_SLIME ||
            (!f.boss && g.battleReturn == MODE_OVERWORLD && g.quests[QUEST_SLIMES].state == QS_ACTIVE)) {
            g.slimesSlain++;
            if (g.quests[QUEST_SLIMES].state == QS_ACTIVE)
                g.quests[QUEST_SLIMES].progress = std::min(6, g.slimesSlain);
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
}

static void applyHeroHit(BattleFx& e) {
    if (e.heroIdx < 0 || e.heroIdx >= 3) return;
    Hero& h = g.party[e.heroIdx];
    if (h.ko || e.dmg <= 0) return;
    h.hp = std::max(0, h.hp - e.dmg);
    B.heroHitT[e.heroIdx] = 0.28f;
    B.screenShake = std::max(B.screenShake, e.crit ? 0.22f : 0.12f);
    char buf[32];
    snprintf(buf, sizeof(buf), "%d", e.dmg);
    spawnFloater(buf, heroX(e.heroIdx), heroY(e.heroIdx) - 18, Color{ 255, 110, 110, 255 });
    B.floaters.back().scale = e.crit ? 1.2f : 1.0f;
    playSoundIf(g.assets.hit);
    if (h.hp <= 0) {
        h.ko = true;
        h.poisoned = false;
        B.atb[e.heroIdx] = 0;
        spawnFloater("K.O.", heroX(e.heroIdx), heroY(e.heroIdx) - 30, Color{ 255, 80, 80, 255 });
    } else if (e.poison && !h.poisoned && GetRandomValue(0, 99) < 22) {
        h.poisoned = true;
        spawnFloater("POISON!", heroX(e.heroIdx), heroY(e.heroIdx) - 30, Color{ 195, 115, 255, 255 });
    }
}

// Land every hit that has come due on this beat's clock.
static void tickBeatHits() {
    bool landed = false;
    for (auto& e : B.beat.items) {
        if (e.hitDone || B.beat.t < e.t0 + e.impactT) continue;
        e.hitDone = true;
        if (B.beat.pending > 0) B.beat.pending--;
        if (e.foeIdx >= 0) applyFoeHit(e);
        else if (e.heroIdx >= 0) applyHeroHit(e);
        landed = true;
    }
    if (landed) checkBattleEnd();
}

// Start playing an action. From here the ATB waits until every hit has landed.
static void beginBeat() {
    if (B.beat.items.empty()) { endHeroTurn(); return; }
    B.beat.t = 0.0f;
    B.phase = BP_RESOLVING;
}

void battleStart(const std::vector<EnemyKind>& kinds, int zoneLevel, uint64_t fieldMonsterId,
                 bool isBoss, GuardianReward guardianReward) {
    B = BattleState{};
    const std::vector<EnemyKind> safeKinds = kinds.empty()
        ? std::vector<EnemyKind>{ EN_SLIME } : kinds;
    B.fieldMonsterId = fieldMonsterId;
    B.zoneLevel = std::max(1, zoneLevel);
    B.isBoss = isBoss;
    B.guardianReward = guardianReward;
    B.phase = BP_INTRO;
    B.phaseT = 0.55f;
    gPendingSpellIdx = -1;
    gPendingItem = -1;

    const int crewSize = partyCount();
    int count = std::max(1, std::min(4, (int)safeKinds.size()));
    // Scale wild non-boss formations gently while recruiting the Act 1 crew
    if (!isBoss && safeKinds[0] != EN_SLIME_KING) {
        if (crewSize == 1) count = 1;
        else if (crewSize == 2) count = std::min(count, 2);
    }
    for (int i = 0; i < count; i++) {
        EnemyKind k = safeKinds[i];
        const EnemyDef& d = enemyDef(k);
        if (k == EN_SLIME_KING) B.isBoss = true;
        bool guardian = isBoss && i == 0 && k != EN_SLIME_KING;
        // Scale RELATIVE to the monster's native tier anchor level instead of
        // double-scaling high-tier foes from level 1. This guarantees smooth,
        // predictable combat from early slimes all the way through deep vaults.
        int nativeLv = enemyNativeLevel(d.tier);
        int delta = std::max(-3, std::min(12, B.zoneLevel - nativeLv));
        float hpScale  = std::max(0.75f, 1.0f + delta * 0.08f);
        float atkScale = std::max(0.78f, 1.0f + delta * 0.055f);
        float defScale = std::max(0.78f, 1.0f + delta * 0.045f);
        float rewScale = std::max(0.80f, 1.0f + delta * 0.07f);
        if (!B.isBoss && !guardian) {
            if (crewSize == 1) { hpScale *= 0.80f; atkScale *= 0.78f; }
            else if (crewSize == 2) { hpScale *= 0.90f; atkScale *= 0.88f; }
        }
        if (k == EN_SLIME_KING) {
            int bossDelta = std::max(0, std::min(10, B.zoneLevel - 6));
            hpScale  = 1.0f + bossDelta * 0.06f;
            atkScale = 1.0f + bossDelta * 0.04f;
            defScale = 1.0f + bossDelta * 0.03f;
            rewScale = 1.0f + bossDelta * 0.05f;
        } else if (guardian) {
            hpScale  *= 1.48f;
            atkScale *= 1.08f;
            defScale *= 1.06f;
            rewScale *= 1.85f;
        }
        BattleEnemy e;
        e.kind = k;
        e.boss = (k == EN_SLIME_KING || guardian);
        e.maxHp = std::max(12, (int)roundf(d.hp * hpScale));
        e.hp = e.maxHp;
        e.maxMp = std::max(0, (int)roundf(d.mp * (e.boss ? 1.35f : 1.0f)));
        e.mp = e.maxMp;
        e.atk = std::max(4, (int)roundf(d.atk * atkScale));
        e.def = std::max(1, (int)roundf(d.def * defScale));
        e.spi = std::max(1, (int)roundf(d.spi * defScale));
        e.spd = d.spd;
        e.critChance = d.critChance;
        e.xp  = std::max(8, (int)roundf(d.xp * rewScale));
        e.gil = std::max(6, (int)roundf(d.gil * rewScale));
        e.weak = enemyWeakMask(k);
        e.resist = enemyResistMask(k);
        e.drop = d.drop;
        e.dropChance = d.dropChance;
        e.alive = true;
        e.defending = false;
        e.charged = false;
        e.atb = 0.15f + 0.2f * hashf(i, B.zoneLevel, 13u);
        e.animPhase = hashf(i, (int)k, 91u) * 4.0f;
        e.hitT = 0;
        e.lungeT = 0;
        const bool leadBoss = (count == 3 && (safeKinds[0] == EN_SLIME_KING || isBoss));
        if (count == 1) {
            e.x = 64.0f;
            e.y = 124.0f;
        } else if (count == 2) {
            e.x = (i == 0) ? 44.0f : 94.0f;
            e.y = (i == 0) ? 106.0f : 132.0f;
        } else if (leadBoss) {
            static const float bx[3] = { 46.0f, 98.0f, 96.0f };
            static const float by[3] = { 120.0f, 98.0f, 134.0f };
            e.x = bx[i];
            e.y = by[i];
        } else if (count == 3) {
            static const float kx[3] = { 38.0f, 94.0f, 52.0f };
            static const float ky[3] = { 96.0f, 112.0f, 134.0f };
            e.x = kx[i];
            e.y = ky[i];
        } else {
            static const float kx[4] = { 36.0f, 94.0f, 34.0f, 88.0f };
            static const float ky[4] = { 94.0f, 100.0f, 130.0f, 136.0f };
            e.x = kx[i];
            e.y = ky[i];
        }
        B.foes.push_back(e);
    }

    for (int i = 0; i < 3; i++) {
        B.atb[i] = (!heroJoined(i) || g.party[i].ko) ? 0.0f : (0.28f + heroVisualSlot(i) * 0.14f);
        B.defending[i] = false;
        B.heroHitT[i] = 0;
        B.heroLungeT[i] = 0;
    }

    if (B.isBoss && safeKinds[0] == EN_SLIME_KING) setBanner("The Works Phantom blocks the garage!", 2.2f);
    else if (B.isBoss) setBanner(std::string("The vault guardian: ") + enemyDef(safeKinds[0]).name + "!", 2.2f);
    else if (count == 1) setBanner(std::string("A wild ") + enemyDef(safeKinds[0]).name + " draws near!", 1.8f);
    else setBanner("A band of monsters attacks!", 1.8f);

    Mode srcMode = (g.mode == MODE_DIALOG) ? g.dialogReturn : g.mode;
    g.battleReturn = (srcMode == MODE_DUNGEON) ? MODE_DUNGEON
                   : (srcMode == MODE_TOWN     ? MODE_TOWN : MODE_OVERWORLD);
    B.isSeaBattle = (g.battleReturn == MODE_OVERWORLD && !B.isBoss && g.onShip);
    B.backdropBiome = (g.battleReturn == MODE_DUNGEON || g.battleReturn == MODE_TOWN || B.isBoss)
                    ? BI_MEADOW
                    : worldSurveyTerrain((int)floorf(g.px), (int)floorf(g.py)).biome;

    if (!(g.tutorialMask & TUT_BATTLE) && !B.isBoss) {
        g.tutorialMask |= TUT_BATTLE;
        setBanner("TIP: SPD fills ATB! Use SKILL on WEAK! foes.", 4.8f);
    }
    g.mode = MODE_BATTLE;
    g.fade = 1.0f; g.fadeDir = -1;
    playSoundIf(g.assets.encounter);
}

// ================================================================ damage math
static int physicalDamage(int atk, int def, bool defenderBackRow, bool defending, bool& crit,
                          int critChance, float elemMult) {
    float r = 0.88f + hashf(GetRandomValue(0, 9999), (int)(g.totalTime * 100), 17u) * 0.24f;
    float base = std::max(1.0f, atk * 1.45f - def * 0.65f);
    crit = (GetRandomValue(0, 99) < std::max(0, std::min(60, critChance)));
    if (crit) {
        base *= 1.55f;
        // Crits soften heavy physical resistance (e.g. Gilded Slime), classic JRPG feel.
        if (elemMult < 1.0f) elemMult = std::max(elemMult, 0.75f);
    }
    base *= elemMult;
    if (defenderBackRow) base *= 0.70f;
    if (defending) base *= 0.50f;
    return std::max(1, (int)roundf(base * r));
}

// RM2k3 spirit-defended magic formula with A-E attribute rank multiplier.
static int magicDamage(int mag, int power, int targetSpirit, float elemMult) {
    float r = 0.90f + hashf(GetRandomValue(0, 9999), (int)(g.totalTime * 100), 23u) * 0.20f;
    float base = std::max(2.0f, (power + mag * 1.50f) - targetSpirit * 0.72f);
    base *= elemMult;
    return std::max(1, (int)roundf(base * r));
}

static inline int heroSpirit(const Hero& h) {
    return (int)roundf(heroMag(h) * 0.65f + heroDef(h) * 0.35f);
}

static FxKind schoolFxKind(int school) {
    switch (school) {
        case SCH_FIRE:  return FX_FIREBALL;
        case SCH_STORM: return FX_SPARK;
        case SCH_HOLY:  return FX_SPARKLE;
        default:        return FX_SLASH;
    }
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

// ------------------------------------------------------------------ legacy
// The plain "X attacks!" paths still resolve immediately; the visible hit is a
// short legacy pop on top, so nothing draws before the beat finishes.
static void damageFoe(int idx, int dmg, bool crit, ElemRank rank, FxKind fx = FX_SLASH) {
    if (idx < 0 || idx >= (int)B.foes.size()) return;
    BattleFx e;
    e.foeIdx = idx;
    e.dmg = dmg;
    e.crit = crit;
    e.rank = (uint8_t)rank;
    e.kind = fx;
    applyFoeHit(e);
    checkBattleEnd();
}

static void damageHero(int idx, int dmg, bool crit, bool canPoison = false) {
    BattleFx e;
    e.heroIdx = idx;
    e.dmg = dmg;
    e.crit = crit;
    e.poison = canPoison;
    e.kind = crit ? FX_IMPACT : FX_SLASH;
    applyHeroHit(e);
    checkBattleEnd();
}

// Shut the book on a won fight: rewards, quest flags, XP, level-ups. Called
// once, from finishBeat, after the last effect of the final action has landed.
static void bankVictory() {
    B.phase = BP_VICTORY;
    B.phaseT = 0.0f;
    B.victoryHold = B.isBoss ? 1.45f : 0.95f;
    B.resStage = RES_NONE;
    B.resT = 0.0f;
    B.resReady = false;
    g.gil += B.gilGain;
    if (B.fieldMonsterId != 0) g.defeatedMonsters.insert(B.fieldMonsterId);
    if (B.kingKilled) {
        g.bossDefeated = true;
        if (itemCount(IT_CROWN) == 0) {
            addItem(IT_CROWN, 1, true);
            B.crownDropped = true;
        }
        if (g.quests[QUEST_CROWN].state == QS_ACTIVE) g.quests[QUEST_CROWN].progress = 1;
        B.rewards.push_back("Crown reclaimed! Return to Chief Rowan.");
    } else if (B.guardianReward == GUARDIAN_WAYSTONE) {
        g.hasWaystone = true;
        B.rewards.push_back("Waystone found! Vault cleared.");
    } else if (B.guardianReward == GUARDIAN_FRONTIER) {
        g.frontierGuardian = true;
        addItem(IT_ELIXIR, 1, true);
        B.rewards.push_back("Frontier guardian felled! Elixir found.");
    }
    B.levelCount = 0;
    for (int i = 0; i < 3; i++) {
        if (!heroJoined(i)) continue;
        Hero& h = g.party[i];
        int share = h.ko ? std::max(1, B.xpGain / 4) : B.xpGain;
        h.xp += share;
        if (levelUpCheck(h) > 0) B.levelCount++;
    }
    setBanner(B.kingKilled ? "The Works Phantom yields the Crown!"
                          : (B.isBoss ? "The vault guardian falls!" : "Victory!"), 2.2f);
}

static void checkBattleEnd() {
    if (B.phase == BP_VICTORY || B.phase == BP_DEFEAT || B.phase == BP_FLED) return;
    // A cast in flight is allowed to finish before anyone is declared the loser.
    if (B.phase == BP_RESOLVING) return;
    if (aliveFoeCount() == 0) {
        bankVictory();
    } else if (aliveHeroCount() == 0) {
        B.phase = BP_DEFEAT;
        B.phaseT = 1.4f;
        playSoundIf(g.assets.cancel);
        setBanner("The party has fallen...", 3.0f);
    }
}

// ================================================================ enemy turn
// Data-driven RM2k/2k3 lcf::rpg::EnemyAction weighted selector (condition + MP check).
static const EnemyActionDef* pickEnemyAction(const BattleEnemy& f) {
    const EnemyDef& d = enemyDef(f.kind);
    const EnemyActionDef* cand[3]{};
    int weights[3]{};
    int n = 0, total = 0;
    const float hpPct = (float)f.hp / (float)std::max(1, f.maxHp);
    for (int i = 0; i < 3; ++i) {
        const EnemyActionDef& a = d.actions[i];
        if (a.rating == 0) continue;
        if (a.spCost > 0 && f.mp < a.spCost) continue;
        if (a.cond == ECOND_HP_HALF && hpPct > 0.50f) continue;
        if (a.cond == ECOND_HP_LOW  && hpPct > 0.30f) continue;
        if (a.kind == EACT_CHARGE && f.charged) continue;
        if (a.kind == EACT_ESCAPE && f.boss) continue;
        if (a.kind == EACT_HEAL) {
            bool needHeal = false;
            for (const auto& ally : B.foes) {
                if (ally.alive && ally.hp * 10 < ally.maxHp * 7) { needHeal = true; break; }
            }
            if (!needHeal) continue;
        }
        cand[n] = &a;
        weights[n] = a.rating;
        total += a.rating;
        ++n;
    }
    if (n == 0 || total <= 0) return nullptr;
    int roll = GetRandomValue(0, total - 1);
    for (int i = 0; i < n; ++i) {
        roll -= weights[i];
        if (roll < 0) return cand[i];
    }
    return cand[0];
}

static void runEnemyTurn(int fi) {
    BattleEnemy& f = B.foes[fi];
    if (!f.alive) return;
    f.atb = 0.0f;
    f.defending = false;

    std::vector<int> targets;
    for (int i = 0; i < 3; i++) if (heroJoined(i) && !g.party[i].ko) targets.push_back(i);
    if (targets.empty()) return;

    const EnemyDef& d = enemyDef(f.kind);
    const EnemyActionDef* act = pickEnemyAction(f);
    const float chgMult = f.charged ? 1.65f : 1.0f;
    char b[96];

    if (!act || act->kind == EACT_ATTACK) {
        f.lungeT = 0.24f;
        f.charged = false;
        int ti = targets[GetRandomValue(0, (int)targets.size() - 1)];
        bool crit = false;
        bool pierce = act && ((act->flags & EAF_PIERCE) != 0);
        bool poison = act && ((act->flags & EAF_POISON) != 0);
        int atkVal = (int)roundf(f.atk * chgMult);
        int dmg = physicalDamage(atkVal, heroDef(g.party[ti]),
                                 !pierce && g.party[ti].row == 1, B.defending[ti], crit, f.critChance);
        snprintf(b, sizeof(b), "%s strikes %s!", d.name, heroDisplayName(g.party[ti]));
        setBanner(b, 1.2f);
        // The creature leans in, then the claw mark lands on the hero.
        float hx = heroX(ti), hy = heroY(ti) - 10;
        BattleFx e = makeSheetFx(crit ? FXPV_IMPACTS_CRIT_HIT : FXPV_MELEE_SHADOW_CLAW,
                                 hx, hy, 0.10f, crit ? 0.85f : 0.7f);
        e.heroIdx = ti; e.dmg = dmg; e.crit = crit; e.poison = poison;
        e.hitDone = false; e.impactT = 0.20f;
        e.flip = true;
        withGlow(e, crit ? Color{ 255, 226, 150, 255 } : Color{ 210, 200, 255, 255 });
        queueFx(e);
        beginBeat();
        return;
    }

    if (act->spCost > 0) f.mp = std::max(0, f.mp - act->spCost);

    switch (act->kind) {
        case EACT_DEFEND: {
            f.defending = true;
            snprintf(b, sizeof(b), "%s braces for impact!", d.name);
            setBanner(b, 1.1f);
            spawnFloater("GUARD", foeScreenX(f), foeScreenY(f) - 24, Color{ 150, 210, 255, 255 });
            BattleFx e = makeSheetFx(FXPV_HOLY_BARRIER_BLOCK, foeScreenX(f), foeScreenY(f) - 12,
                                     0.0f, 0.6f);
            withGlow(e, Color{ 150, 210, 255, 255 });
            queueFx(e);
            playSoundIf(g.assets.cursor);
            beginBeat();
            return;
        }

        case EACT_CHARGE: {
            f.charged = true;
            snprintf(b, sizeof(b), "%s uses %s!", d.name, (act->name && act->name[0]) ? act->name : "Charge");
            setBanner(b, 1.2f);
            spawnFloater("POWER UP!", foeScreenX(f), foeScreenY(f) - 26, Color{ 255, 212, 92, 255 });
            BattleFx e = makeSheetFx(FXPV_STATUS_POWER_UP_AURA, foeScreenX(f), foeScreenY(f) + 2,
                                     0.0f, 0.7f);
            withGlow(e, Color{ 255, 212, 92, 255 });
            queueFx(e);
            playSoundIf(g.assets.spell);
            beginBeat();
            return;
        }

        case EACT_ESCAPE: {
            f.alive = false;
            f.collapsing = true;
            f.fade = 1.0f;
            snprintf(b, sizeof(b), "%s slipped away!", d.name);
            setBanner(b, 1.4f);
            spawnFloater("FLED!", foeScreenX(f), foeScreenY(f) - 24, Color{ 255, 232, 130, 255 });
            BattleFx e = makeSheetFx(FXPV_SMOKE_DUST_PUFF, foeScreenX(f), foeScreenY(f) + 2, 0.0f, 0.9f);
            queueFx(e);
            playSoundIf(g.assets.cancel);
            if (aliveFoeCount() == 0 && B.xpGain == 0 && B.gilGain == 0) {
                B.phase = BP_FLED;
                B.phaseT = 0.65f;
                B.beat.items.clear();
                B.beat.pending = 0;
            } else {
                checkBattleEnd();
                beginBeat();
            }
            return;
        }

        case EACT_HEAL: {
            int best = fi;
            float lowPct = (float)f.hp / (float)std::max(1, f.maxHp);
            for (int j = 0; j < (int)B.foes.size(); ++j) {
                if (!B.foes[j].alive) continue;
                float p = (float)B.foes[j].hp / (float)std::max(1, B.foes[j].maxHp);
                if (p < lowPct) { lowPct = p; best = j; }
            }
            BattleEnemy& ally = B.foes[best];
            int amt = std::max(8, (int)roundf(act->power + f.spi * 0.9f));
            ally.hp = std::min(ally.maxHp, ally.hp + amt);
            snprintf(b, sizeof(b), "%s casts %s!", d.name, act->name);
            setBanner(b, 1.25f);
            spawnFloater("+" + std::to_string(amt), foeScreenX(ally), foeScreenY(ally) - 26,
                         Color{ 140, 255, 165, 255 });
            BattleFx e = makeSheetFx(FXPV_HOLY_HOLY_HEAL, foeScreenX(ally), foeScreenY(ally) + 2,
                                     0.05f, 0.75f);
            withGlow(e, Color{ 140, 255, 165, 255 });
            queueFx(e);
            playSoundIf(g.assets.heal);
            beginBeat();
            return;
        }

        case EACT_DUAL: {
            f.lungeT = 0.28f;
            f.charged = false;
            snprintf(b, sizeof(b), "%s uses %s!", d.name, act->name);
            setBanner(b, 1.3f);
            for (int hit = 0; hit < 2; ++hit) {
                std::vector<int> live;
                for (int i = 0; i < 3; ++i) if (heroJoined(i) && !g.party[i].ko) live.push_back(i);
                if (live.empty()) break;
                int ti = live[GetRandomValue(0, (int)live.size() - 1)];
                bool crit = false;
                int raw = physicalDamage((int)roundf(f.atk * chgMult), heroDef(g.party[ti]),
                                         g.party[ti].row == 1, B.defending[ti], crit, f.critChance);
                int dmg = std::max(1, (int)roundf(raw * 0.68f));
                BattleFx e = makeSheetFx(hit == 0 ? FXPV_MELEE_SHADOW_CLAW : FXPV_IMPACTS_CRIT_HIT,
                                         heroX(ti), heroY(ti) - 10, 0.14f + hit * 0.16f, 0.75f);
                e.heroIdx = ti; e.dmg = dmg; e.crit = crit;
                e.hitDone = false; e.impactT = 0.20f;
                e.flip = true;
                withGlow(e, Color{ 226, 200, 255, 255 });
                queueFx(e);
            }
            beginBeat();
            return;
        }

        case EACT_SKILL:
        default: {
            f.lungeT = 0.26f;
            f.charged = false;
            const bool isAoe    = (act->flags & EAF_AOE) != 0;
            const bool isDrain  = (act->flags & EAF_DRAIN) != 0;
            const bool isPoison = (act->flags & EAF_POISON) != 0;
            const bool isPierce = (act->flags & EAF_PIERCE) != 0;
            const bool isPhys   = (act->school == SCH_PHYS);
            snprintf(b, sizeof(b), "%s uses %s!", d.name, act->name);
            setBanner(b, 1.35f);

            // A cast glow at the creature's feet, then the school's sheet lands
            // on each hero (staggered when it hits the whole party).
            BattleFx windup = makeSheetFx(FXPV_STATUS_POWER_UP_AURA, foeScreenX(f), foeScreenY(f) + 2,
                                          0.0f, 0.6f);
            withGlow(windup, schoolGlowColor(act->school));
            queueFx(windup);

            FxPvfx sheet = enemyPvfx(*act);
            const float stagger = isAoe ? 0.115f : 0.0f;
            int order = 0;
            auto addStrike = [&](int ti) {
                int dmg = 1;
                bool crit = false;
                if (isPhys) {
                    int powAtk = (int)roundf((f.atk + act->power * 0.45f) * chgMult);
                    dmg = physicalDamage(powAtk, heroDef(g.party[ti]),
                                         !isPierce && g.party[ti].row == 1, B.defending[ti], crit, f.critChance);
                    if (isAoe) dmg = std::max(1, (int)roundf(dmg * 0.72f));
                } else {
                    int magStat = (int)roundf(std::max(f.spi, f.atk * 2 / 3) * 0.58f * chgMult);
                    dmg = magicDamage(magStat, act->power, heroSpirit(g.party[ti]), 1.0f);
                    if (isAoe) dmg = std::max(1, (int)roundf(dmg * 0.78f));
                    if (B.defending[ti]) dmg = std::max(1, dmg / 2);
                }
                const bool heavyEnemy = (act->power >= 70);
                float start = (heavyEnemy ? 0.42f : 0.30f) + stagger * order++;
                if (heavyEnemy) { B.flash = 0.45f; B.flashCol = schoolGlowColor(act->school); }
                BattleFx e = makeSheetFx(sheet, heroX(ti), heroY(ti) - 8, start,
                                         isPhys ? 0.7f : 0.9f);
                e.heroIdx = ti; e.dmg = dmg; e.crit = crit; e.poison = isPoison;
                e.hitDone = false;
                e.impactT = 0.16f;
                e.flip = !isPhys;      // magic sheets are authored left-facing
                withGlow(e, schoolGlowColor(act->school));
                queueFx(e);
                return dmg;
            };

            std::vector<int> hit = targets;
            if (!isAoe) hit.assign(1, targets[GetRandomValue(0, (int)targets.size() - 1)]);
            int drained = 0;
            for (int ti : hit) drained += std::max(4, addStrike(ti) / 2);
            if (isDrain && drained > 0) {
                f.hp = std::min(f.maxHp, f.hp + drained);
                spawnFloater("+" + std::to_string(drained), foeScreenX(f), foeScreenY(f) - 26,
                             Color{ 150, 255, 165, 255 });
            }
            beginBeat();
            return;
        }
    }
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

// Every queued effect has finished drawing. Settle the books for whatever the
// beat was worth, then hand control back (or roll credits on the fight).
static void finishBeat() {
    const bool heroBeat = (B.activeHero >= 0);
    B.beat.items.clear();
    B.beat.pending = 0;
    B.beat.t = 0.0f;
    if (aliveFoeCount() == 0) { bankVictory(); return; }
    if (aliveHeroCount() == 0) {
        B.phase = BP_DEFEAT;
        B.phaseT = 1.4f;
        playSoundIf(g.assets.cancel);
        setBanner("The party has fallen...", 3.0f);
        return;
    }
    if (B.phase == BP_VICTORY || B.phase == BP_DEFEAT || B.phase == BP_FLED) return;
    if (heroBeat) endHeroTurn();
    else B.phase = BP_ACTIVE;
}

static void executeHeroAttack(int hi, int fi) {
    if (fi < 0 || fi >= (int)B.foes.size() || !B.foes[fi].alive) { endHeroTurn(); return; }
    Hero& h = g.party[hi];
    B.heroLungeT[hi] = 0.22f;
    bool crit = false;
    ElemRank rank = enemyElemRank(B.foes[fi].kind, SCH_PHYS);
    float mult = enemyElemMult(B.foes[fi].kind, SCH_PHYS);
    int dmg = physicalDamage(heroAtk(h), B.foes[fi].def, h.row == 1, false, crit, 10, mult);
    char b[96];
    snprintf(b, sizeof(b), "%s attacks %s!", heroDisplayName(h), enemyDef(B.foes[fi].kind).name);
    setBanner(b, 1.2f);

    // The hero leans in; the slash lands a beat later on the creature.
    BattleEnemy& f = B.foes[fi];
    float dw = 0.0f, dh = 0.0f;
    foeDrawSize(f, dw, dh);
    BattleFx e = makeSheetFx(crit ? FXPV_IMPACTS_CRIT_HIT : FXPV_MELEE_SWORD_COMBO,
                             foeScreenX(f), foeScreenY(f) - dh * 0.5f, 0.08f,
                             crit ? 1.0f : 0.85f);
    e.foeIdx = fi; e.dmg = dmg; e.crit = crit; e.rank = (uint8_t)rank;
    e.hitDone = false; e.impactT = 0.19f;
    withGlow(e, crit ? Color{ 255, 226, 150, 255 } : Color{ 230, 230, 240, 255 });
    queueFx(e);
    beginBeat();
}

static void executeHeroSpellOnFoe(int hi, const SpellDef& sp, int fi) {
    Hero& h = g.party[hi];
    if (h.mp < sp.cost) { playSoundIf(g.assets.cancel); setBanner("Not enough MP!", 1.2f); return; }
    h.mp -= sp.cost;
    B.heroLungeT[hi] = 0.24f;
    char b[96];
    snprintf(b, sizeof(b), "%s uses %s!", heroDisplayName(h), sp.name);
    setBanner(b, 1.3f);

    bool isShieldBash = (strcmp(sp.name, "Shield Bash") == 0);
    if (isShieldBash) B.defending[hi] = true;

    const bool physical = (sp.school == SCH_PHYS);
    FxPvfx sheet = spellPvfx(sp);
    Color glow = schoolGlowColor(sp.school == SCH_NONE ? SCH_PHYS : sp.school);

    // Wind-up at the caster: the school's colour gathers before anything flies.
    BattleFx windup = makeSheetFx(FXPV_HOLY_BARRIER_BLOCK, heroX(hi), heroY(hi) - 12, 0.0f, 0.55f);
    windup.flip = true;
    withGlow(windup, glow);
    queueFx(windup);

    // Top-tier spells punch the screen: a white flash and a shove on impact.
    const bool heavy = (strcmp(sp.name, "Firaga") == 0 || strcmp(sp.name, "Sanctuary") == 0 ||
                        strcmp(sp.name, "Stormcall") == 0 || strcmp(sp.name, "Meteor") == 0);
    const float castStart = sp.aoe ? (heavy ? 0.46f : 0.34f) : (heavy ? 0.40f : 0.30f);
    if (heavy) {
        B.flash = 0.55f;
        B.flashCol = schoolGlowColor(sp.school == SCH_NONE ? SCH_PHYS : sp.school);
        B.screenShake = 0.16f;
    }
    const float stagger = 0.10f;
    int order = 0;
    for (int i = 0; i < (int)B.foes.size(); i++) {
        if (!B.foes[i].alive) continue;
        if (!sp.aoe && i != fi) continue;
        ElemRank rank = (sp.school != SCH_NONE) ? enemyElemRank(B.foes[i].kind, sp.school) : ER_C;
        float mult = (sp.school != SCH_NONE) ? enemyElemMult(B.foes[i].kind, sp.school) : 1.0f;
        int dmg = 0;
        bool crit = false;
        if (physical) {
            dmg = physicalDamage(heroAtk(h) + sp.power / 2, B.foes[i].def, false, false, crit, 12, mult);
        } else {
            dmg = magicDamage(heroMag(h), sp.power, B.foes[i].spi, mult);
        }
        BattleEnemy& f = B.foes[i];
        float dw = 0.0f, dh = 0.0f;
        foeDrawSize(f, dw, dh);
        BattleFx e = makeSheetFx(sheet, foeScreenX(f), foeScreenY(f) - (physical ? dh * 0.5f : 10.0f),
                                 castStart + stagger * order++, physical ? 0.95f : 1.0f);
        e.foeIdx = i; e.dmg = dmg; e.crit = crit; e.rank = (uint8_t)rank;
        e.hitDone = false; e.impactT = 0.15f;
        withGlow(e, glow);
        queueFx(e);
    }
    if (B.beat.items.size() <= 1) {   // no living target resolved
        B.beat.items.clear();
        endHeroTurn();
        return;
    }
    beginBeat();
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
        spawnFloater("REVIVE!", heroX(targetHero), heroY(targetHero) - 30, Color{ 255, 240, 140, 255 });
        playSoundIf(g.assets.heal);
        setBanner(std::string(heroDisplayName(h)) + " revives " + heroDisplayName(t) + "!", 1.4f);
        BattleFx st = makeSheetFx(FXPV_HOLY_BARRIER_BLOCK, heroX(hi), heroY(hi) - 12, 0.0f, 0.55f);
        st.flip = true;
        withGlow(st, Color{ 255, 236, 150, 255 });
        queueFx(st);
        BattleFx e = makeSheetFx(FXPV_HOLY_RESURRECT, heroX(targetHero), heroY(targetHero) + 2,
                                 0.26f, 0.9f);
        withGlow(e, Color{ 255, 236, 150, 255 });
        queueFx(e);
        beginBeat();
        return;
    }

    h.mp -= sp.cost;
    int amt = sp.power + heroMag(h) * 2;
    FxPvfx sheet = spellPvfx(sp);
    BattleFx windup = makeSheetFx(FXPV_HOLY_BARRIER_BLOCK, heroX(hi), heroY(hi) - 12, 0.0f, 0.55f);
    windup.flip = true;
    withGlow(windup, Color{ 255, 236, 150, 255 });
    queueFx(windup);

    int order = 0;
    if (sp.aoe) {
        for (int i = 0; i < 3; i++) {
            if (!heroJoined(i) || g.party[i].ko) continue;
            g.party[i].hp = std::min(g.party[i].maxHp, g.party[i].hp + amt);
            spawnFloater("+" + std::to_string(amt), heroX(i), heroY(i) - 20, Color{ 110, 255, 140, 255 });
            BattleFx e = makeSheetFx(i == hi ? FXPV_HOLY_REGEN_AURA : sheet,
                                     heroX(i), heroY(i) + 2, 0.24f + 0.09f * order++, 0.8f);
            withGlow(e, Color{ 255, 236, 150, 255 });
            queueFx(e);
        }
        setBanner(std::string(heroDisplayName(h)) + " casts " + sp.name + "!", 1.4f);
    } else {
        Hero& t = g.party[targetHero];
        if (!t.ko) {
            t.hp = std::min(t.maxHp, t.hp + amt);
            if (strcmp(sp.name, "Last Stand") == 0) B.defending[targetHero] = true;
            spawnFloater("+" + std::to_string(amt), heroX(targetHero), heroY(targetHero) - 20,
                         Color{ 110, 255, 140, 255 });
        }
        BattleFx e = makeSheetFx(sheet, heroX(targetHero), heroY(targetHero) + 2, 0.24f, 0.85f);
        withGlow(e, Color{ 255, 236, 150, 255 });
        queueFx(e);
        setBanner(std::string(heroDisplayName(h)) + " casts " + sp.name + " on " + heroDisplayName(t) + "!", 1.3f);
    }
    playSoundIf(g.assets.heal);
    beginBeat();
}

static void executeHeroItem(int hi, int id, int targetHero) {
    Hero& t = g.party[targetHero];
    bool wasPoisoned = t.poisoned;
    bool wasKo = t.ko;
    if (applyConsumable(id, targetHero)) {
        if (id == IT_PHOENIX) {
            B.atb[targetHero] = 0.25f;
            spawnFloater("REVIVE!", heroX(targetHero), heroY(targetHero) - 20, Color{ 255, 240, 140, 255 });
        } else if (id == IT_STAR_ELIXIR) {
            if (wasKo) B.atb[targetHero] = 0.50f;
            spawnFloater(wasKo ? "FULL REVIVE!" : "FULL!", heroX(targetHero), heroY(targetHero) - 20,
                         Color{ 255, 244, 155, 255 });
        } else if (id == IT_ANTIDOTE) {
            spawnFloater(wasPoisoned ? "CURED!" : "+20 HP", heroX(targetHero), heroY(targetHero) - 20,
                         Color{ 170, 255, 190, 255 });
        } else if (id == IT_REMEDY) {
            spawnFloater(wasPoisoned ? "CURED! +40" : "+40 HP", heroX(targetHero), heroY(targetHero) - 20,
                         Color{ 155, 255, 185, 255 });
        } else if (id == IT_ETHER || id == IT_HIETHER || id == IT_MAGIC_DROP) {
            spawnFloater("+" + std::to_string(itemDef(id).power) + " MP", heroX(targetHero), heroY(targetHero) - 20,
                         Color{ 120, 190, 255, 255 });
        } else if (id == IT_TURBO_TONIC) {
            spawnFloater("+140HP +40MP", heroX(targetHero), heroY(targetHero) - 20, Color{ 140, 245, 220, 255 });
        } else if (id == IT_ELIXIR) {
            if (wasKo) B.atb[targetHero] = 0.25f;
            spawnFloater(wasKo ? "FULL REVIVE!" : "FULL!", heroX(targetHero), heroY(targetHero) - 20,
                         Color{ 255, 240, 140, 255 });
        } else {
            spawnFloater("+" + std::to_string(itemDef(id).power), heroX(targetHero), heroY(targetHero) - 20,
                         Color{ 110, 255, 140, 255 });
        }
        playSoundIf(g.assets.potion);
        setBanner(std::string(heroDisplayName(g.party[hi])) + " uses " + itemDef(id).name + " on " + heroDisplayName(t) + "!", 1.3f);
        bool revive = (id == IT_PHOENIX || id == IT_STAR_ELIXIR);
        BattleFx e = makeSheetFx(revive ? FXPV_HOLY_RESURRECT
                                        : (id == IT_ETHER || id == IT_HIETHER || id == IT_MAGIC_DROP
                                           ? FXPV_HOLY_SHIELD_BUBBLE : FXPV_UI_TREASURE_GLINT),
                                 heroX(targetHero), heroY(targetHero) + 1, 0.06f, 0.85f);
        withGlow(e, revive ? Color{ 255, 236, 150, 255 } : Color{ 150, 240, 200, 255 });
        queueFx(e);
        beginBeat();
    } else {
        playSoundIf(g.assets.cancel);
        setBanner("It had no effect!", 1.0f);
    }
}

// ================================================================ shared layout geometry
static Rectangle cmdRect(int i)     { return { 7.0f,  btTrayY() + 8.0f + i * 12.0f, 68.0f, 12.0f }; }
static Rectangle subListRect(int i) { return { 7.0f,  btTrayY() - 86.0f + i * 16.0f, 168.0f, 15.0f }; }

// ================================================================ update
// The party leaves the field behind a real curtain: fade to black, swap mode
// under the cover of darkness, then fade back in. No hard cut either way.
static void startExit(BattleExit kind) {
    if (B.exitState != EXIT_NONE) return;
    B.exitState = kind;
    B.exitT = 0.0f;
    g.fadeDir = 0;
    g.fade = 0.0f;
}

static void runExit(float dt) {
    B.exitT += dt;
    g.fade = std::min(1.0f, B.exitT / 0.30f);
    if (g.fade < 1.0f) return;

    const bool wasSpar = (g.battleReturn == MODE_TOWN);
    if (B.exitState == EXIT_GAMEOVER) {
        g.mode = MODE_GAMEOVER;
        g.fadeDir = -1;
        return;
    }
    g.mode = (g.battleReturn == MODE_DUNGEON) ? MODE_DUNGEON
           : (wasSpar                         ? MODE_TOWN : MODE_OVERWORLD);
    // fadeDir is left at 0 with fade at 1 so the destination holds black for a
    // frame, then the ordinary fade-in takes over.
    g.fadeDir = -1;
    g.encounterGrace = 3.5f;
    if (wasSpar) {
        const bool wonSpar = (B.phase == BP_VICTORY);
        for (int i = 0; i < 3; ++i) {
            g.party[i].hp = g.party[i].maxHp;
            g.party[i].mp = g.party[i].maxMp;
            g.party[i].ko = false;
            g.party[i].poisoned = false;
        }
        pushToast(wonSpar
            ? "Great spar! Guide Mara restored HP & MP."
            : "Spar ended. Guide Mara restored HP & MP.");
    } else if (g.mode == MODE_DUNGEON) {
        dungeonAfterBattle();
    }
}

// Stage the result window in beats: title, then rewards, then level-ups, then
// the prompt. A press during the reveal fast-forwards to the finished window.
static void updateResult(float dt) {
    B.resT += dt;
    const bool pressed = IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) ||
                         IsKeyPressed(KEY_Z) || IsMouseButtonPressed(MOUSE_LEFT_BUTTON);
    if (B.phase == BP_VICTORY) {
        if (B.victoryHold > 0.0f) {
            B.victoryHold = std::max(0.0f, B.victoryHold - dt);
            return;
        }
        B.resTransition = std::min(1.0f, B.resT / RES_FADE_IN);
        // Rolling counters, SNES style.
        B.xpShown = std::min((float)B.xpGain, B.xpShown + dt * std::max(24.0f, (float)B.xpGain / 0.55f));
        B.gilShown = std::min((float)B.gilGain, B.gilShown + dt * std::max(18.0f, (float)B.gilGain / 0.55f));
        if (B.resStage == RES_NONE) {
            B.resStage = RES_TITLE;
            B.resT = 0.0f;      // clock starts with the window, once
            playSoundIf(g.assets.chime);
        } else if (pressed && !B.resReady) {
            B.resRushed = true;
        }
        const bool rush = B.resRushed;
        // Stage deadlines are absolute positions on the window clock.
        if (B.resStage == RES_TITLE && (B.resT > (rush ? 0.05f : TITLE_AT))) {
            B.resStage = RES_REWARDS;   // resT keeps running; the fades need a fixed origin
        } else if (B.resStage == RES_REWARDS &&
                   (B.resT > (rush ? 0.05f : REWARDS_AT + 0.16f * (float)B.rewards.size()))) {
            B.resStage = RES_LEVELS;   // resT keeps running; the fades need a fixed origin
            if (B.levelCount > 0) playSoundIf(g.assets.levelup);
        } else if (B.resStage == RES_LEVELS &&
                   (B.resT > (rush ? 0.05f : LEVELS_AT + 0.20f * (float)B.levelCount))) {
            B.resStage = RES_DONE;   // resT keeps running; the fades need a fixed origin
        } else if (B.resStage == RES_DONE && B.resT > (rush ? 0.05f : DONE_AT)) {
            B.resReady = true;
        }
        if (B.resRushed) {   // snap the counters so the rushed window is honest
            B.xpShown = (float)B.xpGain;
            B.gilShown = (float)B.gilGain;
            B.resLevelShown = B.levelCount;
        } else {
            B.resLevelShown = (B.resStage > RES_LEVELS) ? B.levelCount
                : std::max(0, std::min(B.levelCount, (int)((B.resT - LEVELS_AT) / 0.20f) + 1));
        }
        if (B.resReady && pressed) startExit(EXIT_CURTAIN);
        return;
    }

    // Fled: a single short beat, then out.
    if (B.phase == BP_FLED) {
        if (B.victoryHold > 0.0f) { B.victoryHold = std::max(0.0f, B.victoryHold - dt); return; }
        if (B.resStage == RES_NONE) { B.resStage = RES_TITLE; B.resT = 0.0f; }
        B.resTransition = std::min(1.0f, B.resT / RES_FADE_IN);
        if (B.resT > 0.45f) B.resReady = true;
        if (B.resReady && (pressed || B.resT > 2.4f)) startExit(EXIT_CURTAIN);
        return;
    }

    // Defeat: let the fall land, then black.
    if (B.phase == BP_DEFEAT) {
        B.phaseT -= dt;
        if (B.phaseT <= 0) startExit(EXIT_GAMEOVER);
        return;
    }
}

void battleUpdate(float dt) {
    g.totalTime += dt;
    g.runTime += dt;
    if (B.bannerT > 0) B.bannerT = std::max(0.0f, B.bannerT - dt);
    if (B.screenShake > 0) B.screenShake = std::max(0.0f, B.screenShake - dt);
    if (B.flash > 0) B.flash = std::max(0.0f, B.flash - dt * 2.6f);
    for (int i = 0; i < 3; i++) {
        if (B.heroHitT[i] > 0) B.heroHitT[i] = std::max(0.0f, B.heroHitT[i] - dt);
        if (B.heroLungeT[i] > 0) B.heroLungeT[i] = std::max(0.0f, B.heroLungeT[i] - dt);
    }
    for (auto& f : B.foes) {
        if (f.hitT > 0) f.hitT = std::max(0.0f, f.hitT - dt);
        if (f.lungeT > 0) f.lungeT = std::max(0.0f, f.lungeT - dt);
        if (f.hitFlash > 0) f.hitFlash = std::max(0.0f, f.hitFlash - dt);
        // Finished foes shrink and fade out instead of blinking off screen.
        if (f.collapsing && f.fade > 0.0f) f.fade = std::max(0.0f, f.fade - dt * 2.4f);
    }
    for (auto& fl : B.floaters) {
        if (fl.delay > 0) { fl.delay -= dt; continue; }
        fl.y += fl.vy * dt; fl.life -= dt;
    }
    B.floaters.erase(std::remove_if(B.floaters.begin(), B.floaters.end(),
                                    [](const Floater& f) { return f.life <= 0 && f.delay <= 0; }), B.floaters.end());
    for (auto& e : B.fx) e.life -= dt;
    B.fx.erase(std::remove_if(B.fx.begin(), B.fx.end(),
                              [](const BattleFx& e) { return e.life <= 0; }), B.fx.end());

    // A result screen is a one-way door: nothing else ticks while it plays.
    if (B.phase == BP_VICTORY || B.phase == BP_FLED || B.phase == BP_DEFEAT) {
        updateResult(dt);
        if (B.exitState != EXIT_NONE) runExit(dt);
        return;
    }

    if (B.phase == BP_INTRO) {
        B.phaseT -= dt;
        if (B.phaseT <= 0) B.phase = BP_ACTIVE;
        return;
    }

    // ---- an action is playing out ----------------------------------------
    if (B.phase == BP_RESOLVING) {
        B.beat.t += dt;
        tickBeatHits();
        if (B.exitState != EXIT_NONE) return;
        if (B.phase == BP_VICTORY || B.phase == BP_DEFEAT || B.phase == BP_FLED) return;

        bool finished = true;
        for (const auto& e : B.beat.items) {
            float span = e.legacy ? e.maxLife : (e.t0 + e.maxLife);
            if (B.beat.t < span) { finished = false; break; }
        }
        if (!finished) return;
        finishBeat();
        return;
    }

    // Advance ATB gauges (WAIT pauses while any command menu is open,
    // including the main command tray; ACTIVE never pauses).
    bool pauseAtb = g.waitBattle && (B.phase == BP_COMMAND || B.phase == BP_MAGIC ||
                                     B.phase == BP_ITEM || B.phase == BP_TARGET_FOE ||
                                     B.phase == BP_TARGET_ALLY);
    if (B.phase == BP_RESOLVING) pauseAtb = true;   // holds its breath mid-cast
    if (!pauseAtb) {
        for (int i = 0; i < 3; i++) {
            if (!heroJoined(i)) continue;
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
                return;   // either a beat started or the fight ended
            }
        }
    }

    // Ready hero opens command tray
    if (B.phase == BP_ACTIVE) {
        for (int i = 0; i < 3; i++) {
            if (heroJoined(i) && !g.party[i].ko && B.atb[i] >= 1.0f) {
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
                setBanner(std::string(heroDisplayName(g.party[B.activeHero])) + " braces for impact.", 1.1f);
                playSoundIf(g.assets.confirm);
                endHeroTurn();
            } else if (c == 4) {
                if (B.isBoss) {
                    playSoundIf(g.assets.cancel);
                    setBanner("You can't flee from a guardian!", 1.5f);
                } else if (GetRandomValue(0, 99) < 68) {
                    B.phase = BP_FLED;
                    B.phaseT = 0.25f;
                    B.victoryHold = 0.35f;
                    B.resStage = RES_NONE;
                    B.resReady = false;
                    B.beat.items.clear();
                    B.beat.pending = 0;
                    playSoundIf(g.assets.flee);
                    setBanner("Escaped safely!", 1.6f);
                    BattleFx smoke = makeSheetFx(FXPV_SMOKE_DUST_PUFF, g.vw * 0.62f, 120.0f, 0.0f, 1.1f);
                    B.fx.push_back(smoke);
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
                if (CheckCollisionPointRec(m, foeHitRect(B.foes[i], 6.0f))) {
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
                        for (int k = 0; k < 3; k++) if (heroJoined(k) && g.party[k].ko) { B.targetCursor = k; break; }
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
            // Smoke bombs need no target — they end normal fights on the spot.
            if (gPendingItem == IT_SMOKE_BOMB) {
                if (B.isBoss) {
                    playSoundIf(g.assets.cancel);
                    setBanner("You can't escape a guardian!", 1.4f);
                    return;
                }
                if (itemCount(IT_SMOKE_BOMB) > 0) {
                    takeItem(IT_SMOKE_BOMB, 1);
                    B.phase = BP_FLED;
                    B.phaseT = 0.25f;
                    B.victoryHold = 0.35f;
                    B.resStage = RES_NONE;
                    B.resReady = false;
                    B.beat.items.clear();
                    B.beat.pending = 0;
                    playSoundIf(g.assets.flee);
                    setBanner("Smoke bomb! The party slips away.", 1.6f);
                    BattleFx smoke = makeSheetFx(FXPV_SMOKE_SMOKE_BOMB, g.vw * 0.55f, 118.0f, 0.0f, 1.2f);
                    B.fx.push_back(smoke);
                } else {
                    setBanner("No smoke bombs left!", 1.2f);
                }
                return;
            }
            B.targetCursor = B.activeHero;
            if (gPendingItem == IT_PHOENIX || gPendingItem == IT_STAR_ELIXIR || gPendingItem == IT_ELIXIR) {
                for (int k = 0; k < 3; k++) if (heroJoined(k) && g.party[k].ko) { B.targetCursor = k; break; }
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
            if (CheckCollisionPointRec(m, foeHitRect(B.foes[i], 6.0f)))
                { B.targetCursor = i; g.hotButtons++; }
        }
        if (clicked) {
            for (int i = 0; i < (int)B.foes.size(); i++) {
                if (!B.foes[i].alive) continue;
                if (CheckCollisionPointRec(m, foeHitRect(B.foes[i], 6.0f))) {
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
        if (!heroJoined(B.targetCursor)) B.targetCursor = 0;
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W) || IsKeyPressed(KEY_LEFT)) {
            B.targetCursor = nextJoinedHero(B.targetCursor, -1); playSoundIf(g.assets.cursor);
        }
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S) || IsKeyPressed(KEY_RIGHT)) {
            B.targetCursor = nextJoinedHero(B.targetCursor, 1); playSoundIf(g.assets.cursor);
        }
        auto commitAlly = [&](int ti) {
            if (!heroJoined(ti)) return;
            if (gPendingSpellIdx >= 0) {
                SpellList sl = spellsFor(g.party[B.activeHero].klass, g.party[B.activeHero].level);
                if (gPendingSpellIdx < sl.count) { executeHeroHealSpell(B.activeHero, sl.spells[gPendingSpellIdx], ti); return; }
            }
            if (gPendingItem >= 0) executeHeroItem(B.activeHero, gPendingItem, ti);
        };
        if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) { commitAlly(B.targetCursor); return; }
        for (int i = 0; i < 3; i++) {
            if (!heroJoined(i)) continue;
            int vs = heroVisualSlot(i);
            Rectangle spriteBox{ heroX(i) - 18, heroY(i) - 26, 36, 34 };
            Rectangle cardBox{ 86.0f, btTrayY() + 8.0f + vs * 20.0f, 163.0f, 19.0f };
            if (CheckCollisionPointRec(m, spriteBox) || CheckCollisionPointRec(m, cardBox)) { B.targetCursor = i; g.hotButtons++; }
        }
        if (clicked) {
            for (int i = 0; i < 3; i++) {
                if (!heroJoined(i)) continue;
                int vs = heroVisualSlot(i);
                Rectangle spriteBox{ heroX(i) - 18, heroY(i) - 26, 36, 34 };
                Rectangle cardBox{ 86.0f, btTrayY() + 8.0f + vs * 20.0f, 163.0f, 19.0f };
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
    int stageH = (int)btTrayY() + 2;
    if (g.battleReturn == MODE_DUNGEON && dungeonActive()) {
        // Lufia II-style 3-band dungeon chamber panorama composed from authentic
        // OpenRTP materials, themed water/lava/rail mid-bands, pillars, crystals & braziers.
        int th = std::max(0, std::min((int)TH_COUNT - 1, dungeonTheme()));
        const Color floorTints[TH_COUNT] = {
            {158,180,142,255}, {172,152,128,255}, {208,176,132,255},
            {126,168,148,255}, {166,170,174,255}, {154,188,224,255},
            {218,178,134,255}, {166,164,184,255},
            {168,154,232,255}, {228,214,182,255}, {172,102, 92,255},
            {186,162,130,255}
        };
        const Color wallTints[TH_COUNT] = {
            {106,126, 98,255}, {116,102, 86,255}, {148,118, 86,255},
            { 84,116,104,255}, {114,118,128,255}, {102,136,178,255},
            {158,122, 88,255}, {108,108,128,255},
            {108, 98,166,255}, {176,162,132,255}, {112, 62, 58,255},
            {124,106, 84,255}
        };
        bool masonry = (th == TH_CRYPT || th == TH_SANCTUM || th == TH_HEATH);
        bool hasCave = g.assets.caveRock[0].id && g.assets.caveFloor[0].id;
        int ox = (int)floorf(sx);
        int oy = (int)floorf(sy);
        int wallH = 60;
        bool hasLava  = (th == TH_VOLCANO || th == TH_SUNSCORCH);
        bool hasWater = (th == TH_CRYSTAL || th == TH_MIRE || th == TH_MOSSY || th == TH_FROST);
        bool hasRail  = (th == TH_MINE);
        int bandH = (hasLava || hasWater) ? 14 : (hasRail ? 10 : 0);
        int floorY = wallH + bandH;

        ClearBackground(Color{ 14, 14, 22, 255 });

        // 1. Back wall tiles
        for (int y = -4; y < wallH; y += TILE) {
            for (int x = -TILE; x < g.vw + TILE; x += TILE) {
                unsigned variant = hash2i(x / TILE + 3, y / TILE + 7, (uint32_t)th * 971u + 0x217u) % 4u;
                Texture2D tex = (!masonry && hasCave) ? g.assets.caveRock[variant] : g.assets.dunWall[th];
                if (!tex.id) continue;
                int dh = std::min((int)TILE, wallH - y);
                float srcH = (float)tex.height * ((float)dh / (float)TILE);
                DrawTexturePro(tex, { 0, 0, (float)tex.width, srcH },
                               { (float)(x + ox), (float)(y + oy), (float)TILE, (float)dh },
                               { 0, 0 }, 0.0f, wallTints[th]);
            }
        }
        // Dark vaulted ceiling overhang shadow + masonry cornice ledge
        DrawRectangleGradientV(0, 0, g.vw, 22, Color{ 6, 6, 12, 220 }, Color{ 6, 6, 12, 0 });
        DrawRectangle(0, wallH - 3 + oy, g.vw, 3, Color{ 10, 10, 18, 175 });
        DrawRectangle(0, wallH - 4 + oy, g.vw, 1, Fade(floorTints[th], 0.35f));

        // 2. Signature mid-wall environmental band (lava trench / crystal water / minecart track)
        if (hasLava) {
            int ly = wallH + oy;
            bool fiery = (th == TH_VOLCANO);
            Color deep = fiery ? Color{ 128, 22, 12, 255 } : Color{ 148, 54, 16, 255 };
            Color mid  = fiery ? Color{ 222, 74, 18, 255 } : Color{ 218, 114, 34, 255 };
            Color hot  = fiery ? Color{ 255, 206, 78, 255 } : Color{ 255, 218, 112, 255 };
            DrawRectangle(0, ly, g.vw, bandH, deep);
            float flow = g.totalTime * 12.0f;
            for (int r = 0; r < bandH; r += 2) {
                for (int x = -16; x < g.vw + 16; x += 18) {
                    int rx = x + (int)fmodf(flow * (r % 4 == 0 ? 1.0f : -0.6f) + r * 7.0f, 18.0f);
                    DrawRectangle(rx, ly + r, 11, 2, (r == 6 || r == 8) ? hot : mid);
                }
            }
            // Fiery rim glow reflecting up onto the back wall
            DrawRectangleGradientV(0, ly - 16, g.vw, 16, BLANK, Color{ 255, 92, 24, 64 });
            DrawRectangle(0, ly, g.vw, 2, Color{ 24, 10, 10, 210 });
            // Rugged rocky bank lip
            for (int x = 0; x < g.vw; x += 6) {
                int h = 2 + (hash2i(x, th, 91u) & 1);
                DrawRectangle(x, ly + bandH - h, 6, h, Color{ 34, 20, 20, 255 });
            }
        } else if (hasWater) {
            int wy = wallH + oy;
            Color deep = (th == TH_CRYSTAL) ? Color{ 28, 48, 118, 255 }
                       : (th == TH_FROST)   ? Color{ 34, 78, 134, 255 }
                       : (th == TH_MIRE)    ? Color{ 22, 56, 48, 255 }
                                            : Color{ 26, 68, 92, 255 };
            Color shmr = (th == TH_CRYSTAL) ? Color{ 126, 178, 255, 210 }
                       : (th == TH_FROST)   ? Color{ 194, 234, 255, 220 }
                       : (th == TH_MIRE)    ? Color{ 104, 168, 134, 180 }
                                            : Color{ 124, 198, 224, 195 };
            DrawRectangle(0, wy, g.vw, bandH, deep);
            float wave = g.totalTime * 8.0f;
            for (int r = 2; r < bandH - 2; r += 3) {
                for (int x = -12; x < g.vw + 12; x += 24) {
                    int rx = x + (int)fmodf(wave + r * 9.0f, 24.0f);
                    DrawRectangle(rx, wy + r, 8 + (r & 3), 1, shmr);
                }
            }
            DrawRectangle(0, wy, g.vw, 2, Color{ 8, 14, 24, 195 });
            DrawRectangle(0, wy + bandH - 2, g.vw, 2, Color{ 12, 22, 32, 185 });
        }

        // 3. Textured combat floor with subtle perspective darkening near back wall & edges
        for (int y = floorY; y < stageH + TILE; y += TILE) {
            for (int x = -TILE; x < g.vw + TILE; x += TILE) {
                unsigned variant = hash2i(x / TILE + 5, y / TILE + 11, (uint32_t)th * 577u + 0x511u) % 4u;
                Texture2D tex = (!masonry && hasCave) ? g.assets.caveFloor[variant] : g.assets.dunFloor[th];
                if (!tex.id) continue;
                DrawTexturePro(tex, { 0, 0, (float)tex.width, (float)tex.height },
                               { (float)(x + ox), (float)(y + oy), (float)TILE, (float)TILE },
                               { 0, 0 }, 0.0f, floorTints[th]);
            }
        }
        if (hasRail) {
            int ry = wallH + oy;
            DrawRectangle(0, ry, g.vw, bandH, Color{ 44, 34, 28, 255 });
            for (int x = (ox & 7) - 8; x < g.vw + 8; x += 8)
                DrawRectangle(x, ry + 1, 3, bandH - 2, Color{ 96, 68, 44, 255 });
            DrawRectangle(0, ry + 2, g.vw, 2, Color{ 176, 186, 202, 255 });
            DrawRectangle(0, ry + bandH - 4, g.vw, 2, Color{ 176, 186, 202, 255 });
            DrawRectangle(0, ry, g.vw, 1, Color{ 18, 14, 12, 220 });
        }
        // Soft ground contact shadow along wall/trench lip
        DrawRectangleGradientV(0, floorY + oy, g.vw, 14, Color{ 6, 8, 14, 155 }, BLANK);
        // Subtle vignette framing bottom/top
        DrawRectangleGradientV(0, stageH - 18, g.vw, 18, BLANK, Color{ 4, 6, 12, 110 });

        // 4. Themed architectural props against back wall (pillars, arch, statues, crystals, timber)
        auto drawProp = [&](const Texture2D& t, int cx, int by, float sc, Color tint) {
            if (!t.id) return;
            float dw = roundf((float)t.width * sc);
            float dh = roundf((float)t.height * sc);
            DrawTexturePro(t, { 0, 0, (float)t.width, (float)t.height },
                           { floorf(cx - dw * 0.5f + ox), floorf(by - dh + oy), dw, dh },
                           { 0, 0 }, 0.0f, tint);
        };
        if (th == TH_SANCTUM || th == TH_CRYPT || th == TH_HEATH) {
            if (g.assets.ruinArch.id) drawProp(g.assets.ruinArch, g.vw / 2, wallH + 2, 1.0f, floorTints[th]);
            if (th == TH_SANCTUM && g.assets.statue.id) {
                drawProp(g.assets.statue, g.vw / 2, wallH + 1, 0.85f, Color{ 246, 236, 208, 255 });
            }
            for (int px : { 24, 78, g.vw - 78, g.vw - 24 }) {
                drawProp(g.assets.pillar, px, wallH + 3, 1.0f, floorTints[th]);
            }
            // Crimson velvet banners in Sanctum
            if (th == TH_SANCTUM) {
                for (int bx : { 50, g.vw - 50 }) {
                    DrawRectangle(bx - 5 + ox, 12 + oy, 10, 26, Color{ 138, 26, 38, 255 });
                    DrawRectangleLinesEx({ (float)(bx - 5 + ox), (float)(12 + oy), 10, 26 }, 1.0f, Color{ 226, 186, 92, 255 });
                    DrawRectangle(bx - 1 + ox, 18 + oy, 2, 14, Color{ 242, 212, 122, 255 });
                }
            }
            // Iron cell bars in Crypt
            if (th == TH_CRYPT) {
                for (int ax : { 50, g.vw - 50 }) {
                    DrawRectangle(ax - 9 + ox, 18 + oy, 18, 26, Color{ 10, 10, 18, 230 });
                    for (int bx = -6; bx <= 6; bx += 4)
                        DrawRectangle(ax + bx + ox, 18 + oy, 2, 26, Color{ 118, 126, 144, 255 });
                    DrawRectangleLinesEx({ (float)(ax - 9 + ox), (float)(18 + oy), 18, 26 }, 1.0f, Color{ 78, 82, 98, 255 });
                }
            }
        } else if (th == TH_CRYSTAL || th == TH_FROST) {
            Color cTint = (th == TH_CRYSTAL) ? Color{ 208, 168, 255, 255 } : Color{ 176, 232, 255, 255 };
            for (int cx : { 22, 92, g.vw - 88, g.vw - 22 }) {
                drawProp(g.assets.crystal.id ? g.assets.crystal : g.assets.rock[0], cx, wallH + 2, 0.95f, cTint);
            }
            if (g.assets.crystalCluster.id) {
                drawProp(g.assets.crystalCluster, g.vw / 2, wallH + 2, 0.9f, cTint);
            }
        } else if (th == TH_MINE) {
            // Heavy timber support beams along mine back wall
            for (int bx : { 22, 86, g.vw - 86, g.vw - 22 }) {
                DrawRectangle(bx - 4 + ox, 0, 8, wallH + oy, Color{ 98, 66, 38, 255 });
                DrawRectangle(bx - 4 + ox, 0, 2, wallH + oy, Color{ 138, 98, 58, 255 });
                DrawRectangle(bx + 2 + ox, 0, 2, wallH + oy, Color{ 56, 36, 20, 255 });
            }
            DrawRectangle(0, 10 + oy, g.vw, 6, Color{ 84, 56, 32, 255 });
            DrawRectangle(0, 10 + oy, g.vw, 1, Color{ 132, 94, 54, 255 });
        } else {
            // Natural cavern boulders & hanging moss/vines
            for (int i = 0; i < 4; i++) {
                int rx = (i == 0) ? 20 : (i == 1 ? 104 : (i == 2 ? g.vw - 102 : g.vw - 22));
                drawProp(g.assets.rock[i % 3], rx, wallH + 2, 0.85f, floorTints[th]);
            }
            if (th == TH_MOSSY || th == TH_ROOTED || th == TH_MIRE) {
                Color vc = (th == TH_ROOTED) ? Color{ 88, 66, 44, 220 } : Color{ 44, 104, 56, 220 };
                for (int vx = 14; vx < g.vw; vx += 29) {
                    int vh = 14 + (int)(hash2i(vx, th, 73u) % 22u);
                    DrawRectangle(vx + ox, 0, 2, vh, vc);
                    DrawRectangle(vx + 2 + ox, 4, 1, vh - 6, Fade(vc, 0.7f));
                }
            }
        }

        // 5. Animated warm torches / glowing crystal sconces
        if (g.assets.torch.id) {
            Color glowCol = (th == TH_CRYSTAL) ? Color{ 156, 132, 255, 255 }
                          : (th == TH_FROST)   ? Color{ 118, 208, 255, 255 }
                          : (th == TH_MIRE)    ? Color{ 122, 236, 168, 255 }
                                               : Color{ 255, 174, 72, 255 };
            const int t0 = (th == TH_SANCTUM || th == TH_CRYPT) ? 100 : 38;
            for (int x : { t0, g.vw - t0 }) {
                float pulse = 0.5f + 0.5f * sinf(g.totalTime * 5.2f + (float)x * 0.3f);
                DrawCircleGradient(x + ox, 34 + oy, 30.0f + pulse * 6.0f, Fade(glowCol, 0.28f), BLANK);
                DrawTexturePro(g.assets.torch, { 0, 0, (float)g.assets.torch.width, (float)g.assets.torch.height },
                               { (float)(x - 8 + ox), (float)(26 + oy), 16.0f, 20.0f }, { 0, 0 }, 0.0f, WHITE);
            }
        }
        return;
    }

    // Open-Sea Battle Stage (16-bit twilight ocean + moonlit swells + launch deck)
    if (B.isSeaBattle) {
        int ox = (int)floorf(sx);
        int oy = (int)floorf(sy);
        const int horizonY = 58 + oy;

        // 1. Deep twilight sky gradient
        DrawRectangleGradientV(0, 0, g.vw, std::max(1, horizonY),
                               Color{ 10, 18, 46, 255 }, Color{ 28, 56, 108, 255 });
        DrawRectangle(0, horizonY - 4, g.vw, 4, Color{ 56, 98, 152, 160 });

        // 2. Twinkling pixel stars + bright crescent-glow moon
        for (int i = 0; i < 26; ++i) {
            int stx = (int)(hash2i(i, 11, 0x5ea1u) % (uint32_t)g.vw);
            int sty = 4 + (int)(hash2i(i, 29, 0x5ea2u) % 44u);
            float tw = 0.55f + 0.45f * sinf(g.totalTime * 2.4f + (float)i * 1.7f);
            DrawRectangle(stx + ox / 2, sty + oy / 2, 1, 1, Fade(Color{ 225, 240, 255, 255 }, tw));
        }
        int moonX = 112 + ox / 2;
        int moonY = 24 + oy / 2;
        DrawCircleGradient(moonX, moonY, 22.0f, Fade(Color{ 180, 220, 255, 255 }, 0.28f), BLANK);
        DrawCircle(moonX, moonY, 8.0f, Color{ 244, 248, 255, 255 });
        DrawCircle(moonX + 3, moonY - 2, 7.0f, Color{ 18, 36, 74, 255 });

        // 3. Distant shadowed sea-stack islands along horizon
        DrawTriangle({ (float)(14 + ox), (float)horizonY },
                     { (float)(56 + ox), (float)horizonY },
                     { (float)(34 + ox), (float)(horizonY - 12) }, Color{ 16, 30, 62, 255 });
        DrawTriangle({ (float)(166 + ox), (float)horizonY },
                     { (float)(220 + ox), (float)horizonY },
                     { (float)(190 + ox), (float)(horizonY - 9) }, Color{ 14, 28, 58, 255 });

        // 4. Deep ocean surface + shimmering moonlight path
        DrawRectangleGradientV(0, horizonY, g.vw, stageH - horizonY + 8,
                               Color{ 16, 48, 96, 255 }, Color{ 8, 26, 58, 255 });
        for (int row = 0; row < 12; ++row) {
            int wy = horizonY + 3 + row * 8;
            if (wy >= stageH) break;
            float sway = sinf(g.totalTime * 2.6f + row * 0.75f) * (3.0f + row * 0.4f);
            int shimmerW = 10 + row * 2;
            DrawRectangle((int)(moonX - shimmerW / 2 + sway), wy, shimmerW, 2,
                          Fade(Color{ 195, 232, 255, 255 }, 0.32f - row * 0.018f));
        }

        // 5. Layered animated pixel wave crests across the sea
        for (int band = 0; band < 7; ++band) {
            int wy = horizonY + 8 + band * 14;
            if (wy >= stageH) break;
            Color crest = (band % 2 == 0) ? Color{ 68, 138, 198, 255 } : Color{ 44, 102, 162, 255 };
            float shift = fmodf(g.totalTime * (12.0f + band * 3.5f), 28.0f);
            for (int x = -28; x < g.vw + 28; x += 28) {
                int wx = x + (int)shift + ox;
                DrawRectangle(wx, wy, 14, 2, crest);
                DrawRectangle(wx + 3, wy - 1, 8, 1, Color{ 158, 214, 248, 200 });
            }
        }

        // 6. Launch boat wooden deck on the right half for the party
        int deckBob = (int)roundf(sinf(g.totalTime * 2.8f) * 1.5f);
        int deckLeft = 148 + ox;
        int deckTop = 78 + oy + deckBob;
        int deckH = stageH - deckTop + 6;
        // Hull shadow in the water
        DrawRectangle(deckLeft - 6, deckTop + 10, g.vw - deckLeft + 14, deckH, Fade(Color{ 4, 12, 30, 255 }, 0.55f));
        // Outer blue-painted gunwale rail
        DrawRectangle(deckLeft - 3, deckTop - 3, g.vw - deckLeft + 12, 6, Color{ 38, 76, 132, 255 });
        DrawRectangle(deckLeft - 3, deckTop - 3, g.vw - deckLeft + 12, 2, Color{ 126, 178, 230, 255 });
        // Warm timber deck planking
        DrawRectangle(deckLeft, deckTop + 3, g.vw - deckLeft + 10, deckH, Color{ 102, 70, 44, 255 });
        for (int py = deckTop + 9; py < stageH + 4; py += 9) {
            DrawRectangle(deckLeft, py, g.vw - deckLeft + 10, 1, Color{ 68, 44, 26, 255 });
            DrawRectangle(deckLeft, py + 1, g.vw - deckLeft + 10, 1, Color{ 126, 90, 58, 180 });
        }
        // Bow vertical hull trim & cleats
        DrawRectangle(deckLeft - 3, deckTop - 3, 4, deckH + 4, Color{ 46, 86, 144, 255 });
        DrawRectangle(deckLeft + 1, deckTop + 3, 2, deckH, Color{ 74, 48, 30, 255 });
        // White wake foam lapping against the hull edge
        for (int fy = deckTop + 6; fy < stageH; fy += 12) {
            int foff = (int)(sinf(g.totalTime * 4.0f + fy * 0.25f) * 2.0f);
            DrawRectangle(deckLeft - 7 + foff, fy, 4, 2, Color{ 205, 236, 255, 210 });
        }

        DrawRectangleGradientV(0, 0, g.vw, 24, Color{ 6, 10, 24, 86 }, BLANK);
        DrawRectangleGradientV(0, stageH - 12, g.vw, 12, BLANK, Color{ 6, 8, 18, 72 });
        return;
    }

    // Overworld / Boss Courtyard native 272x168 1:1 SNES pixel backdrop
    Texture2D tex = B.isBoss ? g.assets.castleBattlefield : g.assets.battlefield[B.backdropBiome];
    if (!tex.id) { ClearBackground(Color{ 30, 40, 70, 255 }); return; }
    if (tex.width == 272 && tex.height == 168) {
        // Exact 1.0f integer pixel density with 8px horizontal / 4px vertical shake bleed
        float dx = floorf(-8.0f + sx);
        float dy = floorf(-4.0f + sy);
        DrawTexturePro(tex, { 0, 0, (float)tex.width, (float)tex.height },
                       { dx, dy, (float)tex.width, (float)tex.height }, { 0, 0 }, 0.0f, WHITE);
        // Subtle animated brazier pulse on boss castle courtyard
        if (B.isBoss) {
            float pulse = 0.5f + 0.5f * sinf(g.totalTime * 5.8f);
            for (int bx : { 18, 68, 188, 238 }) {
                int by = (bx == 18 || bx == 238) ? 54 : 52;
                DrawCircleGradient(bx + (int)sx, by + (int)sy, 14.0f + pulse * 4.0f,
                                   Fade(Color{ 255, 192, 92, 255 }, 0.22f + pulse * 0.08f), BLANK);
            }
        }
    } else {
        float scale = std::max(((float)g.vw + 12.0f) / (float)tex.width,
                               ((float)stageH + 10.0f) / (float)tex.height);
        float dw = roundf((float)tex.width * scale);
        float dh = roundf((float)tex.height * scale);
        DrawTexturePro(tex, { 0, 0, (float)tex.width, (float)tex.height },
                       { floorf(((float)g.vw - dw) * 0.5f + sx), floorf(((float)stageH - dh) * 0.35f + sy), dw, dh },
                       { 0, 0 }, 0.0f, WHITE);
    }
    // Very gentle top edge vignette solely to keep action banners readable without dulling the sky
    DrawRectangleGradientV(0, 0, g.vw, 24, Color{ 6, 10, 24, 86 }, BLANK);
    DrawRectangleGradientV(0, stageH - 12, g.vw, 12, BLANK, Color{ 6, 8, 18, 72 });
}

static std::string weaknessTag(int weakMask) {
    if (!weakMask) return "";
    std::string out = "WK:";
    bool first = true;
    auto add = [&](int bit, const char* lbl) {
        if (weakMask & (1 << bit)) {
            if (!first) out += "/";
            out += lbl;
            first = false;
        }
    };
    add(SCH_FIRE,  "FIR");
    add(SCH_STORM, "STM");
    add(SCH_HOLY,  "HLY");
    add(SCH_PHYS,  "PHY");
    return first ? "" : out;
}

void battleDraw() {
    float trayY = btTrayY();
    float sx = (B.screenShake > 0) ? sinf(g.totalTime * 70.0f) * 3.0f : 0.0f;
    float sy = (B.screenShake > 0) ? cosf(g.totalTime * 57.0f) * 2.0f : 0.0f;

    drawBattleBackdrop(sx, sy);

    // 1. Enemies (left side, depth-sorted back-to-front by foot Y)
    std::vector<int> foeOrder;
    foeOrder.reserve(B.foes.size());
    for (int i = 0; i < (int)B.foes.size(); i++)
        if (B.foes[i].alive || (B.foes[i].collapsing && B.foes[i].fade > 0.01f)) foeOrder.push_back(i);
    std::sort(foeOrder.begin(), foeOrder.end(), [](int a, int b) {
        return B.foes[a].y < B.foes[b].y;
    });
    for (int i : foeOrder) {
        const BattleEnemy& f = B.foes[i];
        const bool flying = enemyIsFlying(f.kind);
        const float sc = enemyBattleScale(f.kind, f.boss);
        float lunge = (f.lungeT > 0) ? sinf(f.lungeT / 0.24f * 3.14159f) * 14.0f : 0.0f;
        float bob = flying ? (-3.0f + sinf(g.totalTime * 3.4f + i * 1.3f) * 1.5f) : 0.0f;
        float ex = foeScreenX(f) + lunge + sx;
        float ey = foeScreenY(f) + sy;
        float drawW = 0.0f, drawH = 0.0f;
        foeDrawSize(f, drawW, drawH);
        bool targeted = (B.phase == BP_TARGET_FOE && B.targetCursor == i);
        // Grounded two-tier oval shadow scaled cleanly to the OpenRTP sprite footprint
        float shR = std::max(7.0f, drawW * 0.36f);
        float shH = f.boss ? 4.5f : (sc > 1.2f ? 3.8f : 3.0f);
        float shAlpha = flying ? 0.26f : 0.38f;
        DrawEllipse((int)ex, (int)ey - 1, shR, shH, Fade(BLACK, shAlpha));
        DrawEllipse((int)ex, (int)ey - 1, shR * 0.65f, shH * 0.62f, Fade(BLACK, shAlpha * 0.78f));
        if (targeted) {
            float p = 0.55f + 0.35f * sinf(g.totalTime * 9.0f);
            DrawEllipseLines((int)ex, (int)ey - 1, shR + 2.0f, shH + 1.0f, Fade(Color{ 255, 232, 118, 255 }, p));
        }
        Color tint = WHITE;
        if (f.hitFlash > 0) {
            tint = Color{ 255, 255, 255, 255 };
        } else if (f.hitT > 0 && ((int)(f.hitT * 30) & 1)) {
            tint = Color{ 255, 130, 130, 255 };
        } else if (f.charged) {
            float glow = 0.5f + 0.5f * sinf(g.totalTime * 11.0f);
            tint = Color{ 255, (unsigned char)(230 + glow * 25), (unsigned char)(150 + glow * 55), 255 };
        }
        // Live OpenRTP 3-frame ping-pong animation facing right (row 1) toward heroes!
        float animHz = (f.lungeT > 0) ? 10.0f : (flying ? 5.2f : 3.2f);
        int animStep = (int)floorf(g.totalTime * animHz + f.animPhase);
        if (f.collapsing) {
            // Dissolve: shrink into the ground, wash out to white, then vanish.
            float k = std::max(0.0f, std::min(1.0f, f.fade));
            float shrink = 0.35f + 0.65f * k;
            unsigned char a = (unsigned char)(255.0f * k);
            tint = Color{ tint.r, tint.g, tint.b, a };
            drawMonsterSprite(f.kind, 1, animStep, ex, ey + bob, sc * shrink, tint);
        } else {
            drawMonsterSprite(f.kind, 1, animStep, ex, ey + bob, sc, tint);
        }
        if (f.defending) {
            float rr = std::max(11.0f, drawW * 0.44f);
            DrawRing({ ex, ey - drawH * 0.45f }, rr - 1.5f, rr, 0, 360, 18,
                     Fade(Color{ 130, 200, 255, 255 }, 0.52f));
        }
        if (f.collapsing) continue;
        float bw = f.boss ? 46.0f : std::max(22.0f, std::min(34.0f, drawW));
        float hpPct = (float)f.hp / std::max(1, f.maxHp);
        Color barCol = f.boss ? Color{ 255, 192, 68, 255 }
                              : (hpPct > 0.35f ? Color{ 232, 88, 88, 255 } : Color{ 255, 148, 64, 255 });
        DrawRectangle((int)floorf(ex - bw * 0.5f) - 1, (int)floorf(ey + 2.0f), (int)bw + 2, 5, Color{ 8, 10, 20, 210 });
        drawBar(floorf(ex - bw * 0.5f), floorf(ey + 3.0f), bw, 3, hpPct, barCol, Color{ 32, 20, 28, 240 });
    }

    // 2. Heroes (right side, facing left)
    for (int i = 0; i < 3; i++) {
        if (!heroJoined(i)) continue;
        const Hero& h = g.party[i];
        float lunge = (B.heroLungeT[i] > 0) ? -sinf(B.heroLungeT[i] / 0.22f * 3.14159f) * 16.0f : 0.0f;
        float hx = heroX(i) + lunge + sx;
        float hy = heroY(i) + sy;
        DrawEllipse((int)hx, (int)hy - 1, 7.0f, 3.0f, Fade(BLACK, 0.30f));

        int frame = (B.activeHero == i) ? (1 + ((int)(g.totalTime * 5.0f) & 1)) : 0;
        Color tint = WHITE;
        if (h.ko) tint = Color{ 130, 120, 150, 210 };
        else if (B.heroHitT[i] > 0 && ((int)(B.heroHitT[i] * 30) & 1)) tint = Color{ 255, 130, 130, 255 };
        else if (h.poisoned) tint = Color{ 215, 175, 255, 255 };

        if (h.ko) {
            drawHeroWalkSprite(h, 2, frame, { floorf(hx), floorf(hy - 6.0f), 24, 32 },
                               true, tint, 90.0f, { 12, 16 });
        } else {
            drawHeroWalkSprite(h, 2, frame, { floorf(hx - 12.0f), floorf(hy - 30.0f), 24, 32 },
                               true, tint, 0.0f, { 0, 0 });
        }

        if (B.defending[i] && !h.ko)
            DrawRing({ hx, hy - 14 }, 13, 15, 0, 360, 18, Fade(Color{ 130, 200, 255, 255 }, 0.55f));
    }

    // 3. Effects. Beats first (glow, then the sheet itself), legacy pops on top.
    auto paintFx = [&](const BattleFx& e, float age) {
        float a = 1.0f;
        float fadeIn = std::min(1.0f, age / 0.045f);
        if (e.legacy) {
            a = std::max(0.0f, e.life / std::max(0.01f, e.maxLife));
        } else {
            // Sheets end on their own bright frame; hold, then bow out quickly.
            float left = (e.t0 + e.maxLife) - age;
            a = std::min(fadeIn, std::max(0.0f, std::min(1.0f, left / 0.16f + 0.35f)));
        }
        if (a <= 0.01f) return;
        if (e.glow.a > 0 && !e.legacy) {
            Texture2D& gtex = g.assets.fxPvfx[e.pvfx];
            if (gtex.id) {
                float rad = 14.0f + 10.0f * (e.sx > 1.0f ? e.sx : 1.0f);
                float pulse = 0.55f + 0.45f * sinf(age * 22.0f);
                DrawCircleGradient((int)e.x, (int)e.y, rad,
                                   Fade(e.glow, 0.20f * a * pulse), BLANK);
            }
        }
        if (e.legacy) {
            Texture2D* t = fxTex(e.kind);
            if (!t || t->id == 0) return;
            float sc = 1.0f + (1.0f - a) * 0.45f;
            DrawTexturePro(*t, { 0, 0, (float)t->width, (float)t->height },
                           { e.x - t->width * sc * 0.5f, e.y - t->height * sc * 0.5f,
                             t->width * sc, t->height * sc },
                           { 0, 0 }, 0.0f, Fade(e.tint, a));
        } else {
            drawPvfxSheet(e, e.x, e.y, age, e.tint, a);
        }
    };
    for (const auto& e : B.beat.items) {
        float age = B.beat.t - e.t0;
        if (age < 0.0f) continue;
        if (!e.legacy && age > e.maxLife) continue;
        paintFx(e, age);
    }
    for (const auto& e : B.fx) {        // legacy pops live out their own life
        paintFx(e, std::max(0.0f, e.maxLife - e.life));
    }

    // 3b. Screen flash for the big spells.
    if (B.flash > 0.01f) {
        DrawRectangle(0, 0, g.vw, g.vh, Fade(B.flashCol, std::min(0.55f, B.flash * 0.55f)));
    }

    // 4. Top action banner & targeting hint
    float minMarkerY = 4.0f;
    if (B.bannerT > 0 && !B.banner.empty()) {
        Vector2 bs = measureText(B.banner.c_str(), 8);
        if (bs.x <= (float)g.vw - 26.0f) {
            float bw = bs.x + 22.0f;
            drawWindow({ floorf(g.vw * 0.5f - bw * 0.5f), 3.0f, bw, 19.0f });
            drawTextCentered(B.banner.c_str(), g.vw * 0.5f, 9.0f, UiCol::CREAM_HI, 8);
            minMarkerY = 24.0f;
        } else {
            drawWindow({ 3.0f, 3.0f, (float)g.vw - 6.0f, 30.0f });
            drawTextWrapped(B.banner.c_str(), 10.0f, 8.0f, (float)g.vw - 20.0f, 10.0f,
                            UiCol::CREAM_HI, 8);
            minMarkerY = 35.0f;
        }
    }
    if (B.phase == BP_TARGET_FOE || B.phase == BP_TARGET_ALLY) {
        const char* hint = (B.phase == BP_TARGET_FOE)
            ? "CHOOSE TARGET"
            : "CHOOSE ALLY";
        float hw = std::min((float)g.vw - 8.0f, measureText(hint, 8).x + 22.0f);
        float hy = minMarkerY;
        drawWindowBlue({ floorf(g.vw * 0.5f - hw * 0.5f), hy, hw, 17.0f });
        drawTextCentered(hint, g.vw * 0.5f, hy + 5.0f, UiCol::GILD_LT, 8);
        minMarkerY = hy + 20.0f;
    }

    // 5. Post-sprite target pointers, active markers & damage floaters (never occluded or overlapping banners!)
    if (B.phase == BP_TARGET_FOE && B.targetCursor >= 0 && B.targetCursor < (int)B.foes.size()) {
        const BattleEnemy& f = B.foes[B.targetCursor];
        if (f.alive) {
            float dw = 0.0f, dh = 0.0f;
            foeDrawSize(f, dw, dh);
            float ex = foeScreenX(f) + sx;
            float ey = foeScreenY(f) + sy;
            float ptrBob = sinf(g.totalTime * 8.0f) * 2.0f;
            std::string wk = weaknessTag(f.weak);
            char foeTag[96];
            if (!wk.empty())
                snprintf(foeTag, sizeof(foeTag), "%s Lv.%d %s", enemyDef(f.kind).name, B.zoneLevel, wk.c_str());
            else
                snprintf(foeTag, sizeof(foeTag), "%s Lv.%d", enemyDef(f.kind).name, B.zoneLevel);
            // Clamp tag center horizontally inside screen bounds so edge enemies never clip
            float tw = measureText(foeTag, 8).x + 10.0f;
            float labelCx = std::max(tw * 0.5f + 2.0f, std::min((float)g.vw - tw * 0.5f - 2.0f, ex));
            float labelY = std::max(minMarkerY + 2.0f, ey - dh - 18.0f + ptrBob);
            drawWorldLabel(foeTag, labelCx, labelY, Color{ 255, 240, 180, 255 }, 8);
            float ax = floorf(ex);
            float ay = labelY + 13.0f;
            DrawTriangle({ ax - 4.0f, ay }, { ax + 4.0f, ay }, { ax, ay + 5.0f }, Color{ 255, 232, 110, 255 });
        }
    }
    for (int i = 0; i < 3; i++) {
        if (!heroJoined(i)) continue;
        const Hero& h = g.party[i];
        if (h.ko && B.phase != BP_TARGET_ALLY) continue;
        float hx = heroX(i) + sx;
        float hy = heroY(i) + sy;
        if (B.activeHero == i && !h.ko) {
            float bob = sinf(g.totalTime * 7.0f) * 1.5f;
            drawCursor(hx - 21.0f + bob, hy - 19.0f, Color{ 255, 234, 122, 255 });
        }
        if (B.phase == BP_TARGET_ALLY && B.targetCursor == i) {
            float ptrBob = sinf(g.totalTime * 8.0f) * 2.0f;
            float labelY = std::max(minMarkerY + 2.0f, hy - 46.0f + ptrBob);
            drawWorldLabel(heroDisplayName(h), hx, labelY, Color{ 150, 255, 180, 255 }, 8);
            float ax = floorf(hx);
            float ay = labelY + 13.0f;
            DrawTriangle({ ax - 4.0f, ay }, { ax + 4.0f, ay }, { ax, ay + 5.0f }, Color{ 130, 255, 170, 255 });
        }
    }
    for (const auto& fl : B.floaters) {
        if (fl.delay > 0) continue;
        float a = std::min(1.0f, fl.life * 2.0f);
        drawWorldLabel(fl.text.c_str(), fl.x, fl.y, Fade(fl.col, a), 8);
    }

    // 6. Bottom combat tray: dark-espresso gutter, ornate gilded-leather command & party windows.
    DrawRectangle(0, (int)trayY - 2, g.vw, g.vh - ((int)trayY - 2), UiCol::GUTTER);
    DrawLine(0, (int)trayY - 2, g.vw, (int)trayY - 2, Color{ 178, 132, 62, 230 });
    DrawLine(0, (int)trayY - 1, g.vw, (int)trayY - 1, UiCol::MAHOGANY);

    drawWindow({ 2, trayY + 1, 78, 74 }, false);
    const char* cmds[5] = { "Attack", "Skill", "Item", "Defend", "Flee" };
    const IconId cmdIcons[5] = { ICON_SWORD1, ICON_STAR, ICON_POTION, ICON_SHIELD, ICON_BOOTS };
    for (int i = 0; i < 5; i++) {
        Rectangle r = cmdRect(i);
        bool sel = (B.phase == BP_COMMAND && B.cmdCursor == i);
        bool dis = (i == 4 && B.isBoss);
        if (sel) {
            drawPixelPanel(r, UiCol::SADDLE, UiCol::GILD);
        }
        Color c = dis ? UiCol::DISABLED
                : (B.phase == BP_COMMAND ? (sel ? UiCol::CREAM_HI : UiCol::CREAM)
                                         : UiCol::MUTED);
        if (sel) drawCursor(r.x + 2, r.y + 2, UiCol::GILD_LT);
        Texture2D& ic = g.assets.icon[cmdIcons[i]];
        if (ic.id) {
            Color icTint = dis ? Color{ 130, 118, 108, 150 } : (B.phase == BP_COMMAND ? WHITE : Color{ 196, 178, 158, 195 });
            DrawTexturePro(ic, { 0, 0, (float)ic.width, (float)ic.height },
                           { r.x + 11.0f, r.y + 2.0f, 8.0f, 8.0f }, { 0, 0 }, 0.0f, icTint);
        }
        drawText(cmds[i], r.x + 21, r.y + 2, c, 8);
    }

    // Skill / item sub-list pops above the tray, SNES style.
    if (B.phase == BP_MAGIC && B.activeHero >= 0) {
        drawWindow({ 2, trayY - 92, 178, 88 }, true);
        SpellList sl = spellsFor(g.party[B.activeHero].klass, g.party[B.activeHero].level);
        for (int i = 0; i < sl.count && i < 5; i++) {
            Rectangle r = subListRect(i);
            bool sel = (B.subCursor == i);
            if (sel) drawPixelPanel(r, UiCol::SADDLE, UiCol::GILD);
            const SpellDef& sp = sl.spells[i];
            bool ok = g.party[B.activeHero].mp >= sp.cost;
            if (sel) drawCursor(r.x + 2, r.y + 4);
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
    } else if (B.phase == BP_ITEM) {
        drawWindow({ 2, trayY - 92, 178, 88 }, true);
        auto items = usableBattleItems();
        int n = (int)items.size();
        int scroll = std::max(0, std::min(B.subCursor - 4, n - 5));
        for (int row = 0; row < 5 && scroll + row < n; row++) {
            int i = scroll + row;
            Rectangle r = subListRect(row);
            bool sel = (B.subCursor == i);
            if (sel) drawPixelPanel(r, UiCol::SADDLE, UiCol::GILD);
            if (sel) drawCursor(r.x + 2, r.y + 4);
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
            char sc[24]; snprintf(sc, sizeof(sc), "%d/%d", B.subCursor + 1, n);
            float sw = measureText(sc, 8).x;
            drawText(sc, 172.0f - sw, trayY - 12.0f, UiCol::GILD_LT, 8);
        }
    }

    // Party status: warm espresso gilded window, active hero saddle-leather glow, HP/MP/ATB gauges.
    const Rectangle trayWin{ 81, trayY + 1, 173, 74 };
    drawWindow(trayWin, true);
    const int joinedTotal = partyCount();
    for (int i = 0; i < 3; i++) {
        if (!heroJoined(i)) continue;
        const Hero& h = g.party[i];
        int vs = heroVisualSlot(i);
        float y = trayY + 8.0f + vs * 20.0f;
        bool act = (B.activeHero == i);
        bool allySel = (B.phase == BP_TARGET_ALLY && B.targetCursor == i);
        if (act || allySel) {
            float glow = 0.72f + 0.28f * sinf(g.totalTime * 6.0f);
            Color border = allySel ? UiCol::POSITIVE
                                   : Color{ 244, (unsigned char)(192 + 30 * glow), 108, 255 };
            drawPixelPanel({ 86, y, 163, 19 },
                           allySel ? Color{ 44, 78, 48, 240 } : UiCol::SADDLE,
                           border);
        } else if (vs < joinedTotal - 1) {
            DrawLine(87, (int)(y + 19), 247, (int)(y + 19), Color{ 82, 52, 32, 185 });
        }
        Color nc = h.ko ? UiCol::DANGER
                 : (h.poisoned ? UiCol::POISON
                               : (act ? UiCol::GILD_LT : UiCol::CREAM));
        drawText(fitText(heroDisplayName(h), 41.0f).c_str(), 89, y + 2, nc, 8);

        // Status tag pill (KO / PSN / DEF) or clean MP counter
        if (h.ko) {
            drawText("KO", 132, y + 2, UiCol::DANGER, 8);
        } else if (h.poisoned) {
            drawText("PSN", 132, y + 2, UiCol::POISON, 8);
        } else if (B.defending[i]) {
            drawText("DEF", 132, y + 2, UiCol::MP_TEXT, 8);
        }
        if (!h.ko) {
            char mp[24]; snprintf(mp, sizeof(mp), "MP%d", h.mp);
            drawText(mp, 160, y + 2, UiCol::MP_TEXT, 8);
        }

        char hp[32]; snprintf(hp, sizeof(hp), "%d/%d", h.hp, h.maxHp);
        Vector2 hsz = measureText(hp, 8);
        float hpPct = (float)h.hp / std::max(1, h.maxHp);
        Color hpTxt = h.ko ? UiCol::DANGER
                    : (hpPct <= 0.25f ? UiCol::DANGER : UiCol::CREAM);
        drawText(hp, 246.0f - hsz.x, y + 2, hpTxt, 8);

        // Crisp dark-rimmed HP bar + mini MP bar + antique-gold ATB bar
        Color hpCol = h.poisoned ? UiCol::POISON
                    : (hpPct <= 0.25f ? UiCol::HP_CRIT
                    : (hpPct <= 0.50f ? UiCol::HP_WARN
                                      : UiCol::HP_GREEN));
        drawBar(89, y + 12, 86, 4, hpPct, hpCol, UiCol::BAR_BACK);
        drawBar(178, y + 12, 28, 4, (float)h.mp / std::max(1, h.maxMp),
                UiCol::MP_BLUE, UiCol::BAR_BACK);
        bool ready = (!h.ko && B.atb[i] >= 1.0f);
        drawBar(209, y + 12, 36, 4, h.ko ? 0.0f : B.atb[i],
                ready ? UiCol::GILD_LT : Color{ 192, 146, 70, 255 },
                UiCol::BAR_BACK);
    }

    // ------------------------------------------------------------------ results
    // Nothing overlays the arena until the killing blow has finished playing.
    if (B.phase == BP_VICTORY || B.phase == BP_FLED) {
        const bool victory = (B.phase == BP_VICTORY);
        const bool curtain = (B.victoryHold > 0.0f) || (B.resStage == RES_NONE);
        if (!curtain) {
            // Dim in once, fast, and stay dim: the scrim must never re-run.
            DrawRectangle(0, 0, g.vw, g.vh, Fade(UiCol::GUTTER, 0.60f * B.resTransition));

            if (victory) {
                const int rewardRows = std::min(6, (int)B.rewards.size());
                const bool showLevels = (B.levelCount > 0);
                float mh = 74.0f + (float)rewardRows * 11.0f + (showLevels ? 22.0f : 0.0f);
                float mw = 226.0f;
                float mx = floorf(g.vw * 0.5f - mw * 0.5f);
                float my = floorf(g.vh * 0.5f - mh * 0.5f - 8.0f);
                // The window eases in a beat after the scrim, off the same clock.
                float pop = std::max(0.0f, std::min(1.0f, (B.resTransition * RES_FADE_IN - 0.06f) / 0.16f));
                drawWindowLaced({ mx, my + (1.0f - pop) * 6.0f, mw, mh }, false);

                // title beat
                if (B.resStage >= RES_TITLE) {
                    const char* title = B.kingKilled ? "CROWN RECLAIMED!"
                                      : B.isBoss     ? "BOSS DEFEATED!"
                                                     : "VICTORY!";
                    drawTextCentered(title, g.vw * 0.5f, my + 13, UiCol::GILD_LT, 8);
                    DrawLine((int)(mx + 30), (int)(my + 25), (int)(mx + mw - 30), (int)(my + 25),
                             Color{ 150, 112, 58, 160 });
                }
                // reward beat: counters roll, lines stamp in one by one
                if (B.resStage >= RES_REWARDS) {
                    char rew[96];
                    if (victory) {
                        snprintf(rew, sizeof(rew), "+%d XP", (int)B.xpShown);
                        drawText(rew, mx + 16, my + 32, UiCol::POSITIVE, 8);
                        snprintf(rew, sizeof(rew), "+%d Gil", (int)B.gilShown);
                        Vector2 gsz = measureText(rew, 8);
                        drawText(rew, mx + mw - 16 - gsz.x, my + 32, UiCol::GILD_LT, 8);
                    }
                    for (int i = 0; i < rewardRows; i++) {
                        float rowT = B.resT - 0.10f - 0.16f * (float)i;
                        if (B.resStage == RES_REWARDS && rowT < 0.0f) continue;
                        drawTextCentered(fitText(B.rewards[i], mw - 22.0f).c_str(), g.vw * 0.5f,
                                         my + 48 + i * 11, UiCol::CREAM, 8);
                    }
                }
                // level beat: a proper flourish, not a buried line of text
                if (B.resStage >= RES_LEVELS && showLevels) {
                    float ly = my + 52 + rewardRows * 11;
                    DrawLine((int)(mx + 30), (int)(ly - 3), (int)(mx + mw - 30), (int)(ly - 3),
                             Color{ 150, 112, 58, 160 });
                    const int joined = partyCount();
                    int shown = (B.resStage > RES_LEVELS) ? B.levelCount : std::max(1, B.resLevelShown);
                    if (B.resRushed) shown = B.levelCount;
                    for (int i = 0; i < joined && i < shown; ++i) {
                        const Hero& h = g.party[i];
                        char line[64];
                        snprintf(line, sizeof(line), "%s  Lv.%d!", heroDisplayName(h), h.level);
                        drawTextCentered(line, g.vw * 0.5f, ly + 4 + i * 11,
                                         i == 0 ? UiCol::GILD_LT : UiCol::CREAM, 8);
                    }
                }
                if (B.resReady) {
                    float blink = 0.55f + 0.45f * sinf(g.totalTime * 6.0f);
                    drawTextCentered("PRESS SPACE", g.vw * 0.5f, my + mh - 14,
                                     Fade(UiCol::GILD_LT, blink), 8);
                }
            } else {
                float mw = 160.0f, mh = 54.0f;
                float mx = floorf(g.vw * 0.5f - mw * 0.5f);
                float my = floorf(g.vh * 0.5f - mh * 0.5f - 8.0f);
                drawWindowLaced({ mx, my, mw, mh }, false);
                drawTextCentered("ESCAPED!", g.vw * 0.5f, my + 18, UiCol::CREAM_HI, 8);
                if (B.resReady) {
                    float blink = 0.55f + 0.45f * sinf(g.totalTime * 6.0f);
                    drawTextCentered("PRESS SPACE", g.vw * 0.5f, my + mh - 14,
                                     Fade(UiCol::GILD_LT, blink), 8);
                }
            }
        }
    }
    // Departure curtain: black over the arena before the mode changes.
    if (B.exitState != EXIT_NONE) {
        DrawRectangle(0, 0, g.vw, g.vh, Fade(BLACK, std::min(1.0f, g.fade)));
    }
    drawToast();
}
