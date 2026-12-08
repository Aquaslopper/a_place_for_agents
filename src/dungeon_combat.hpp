// dungeon_combat.hpp — seamless, on-map, turn-based tile combat.
//
// The party walks the field as a three-hero caterpillar (leader + two locked
// followers) on the same tile grid the dungeon / town / overworld already use.
// Encounters no longer cut to MODE_BATTLE: the same viewport keeps running and
// damage numbers, PVFX sheets, WEAK!/RESIST tags and the combat banner draw
// straight onto the map.
#pragma once

#include "game.hpp"
#include "battle.hpp"
#include <cstdint>
#include <vector>

// Every map answers the combat grid with its own collision calls; the combat
// core only ever asks these two questions (plus the placement bounds). Cell
// callbacks already exclude solid props, so no separate cover hook is needed.
struct DunFieldView {
    bool (*cellFn)(void* ctx, int tx, int ty) = nullptr;                 // true = standable
    bool (*losFn)(void* ctx, int x0, int y0, int x1, int y1) = nullptr;  // optional
    void* ctx = nullptr;
    int minX = 0, minY = 0, maxX = 0, maxY = 0;      // inclusive tile bounds
};

enum DunTurnPhase : uint8_t {
    DUN_TURN_PLAYER = 0,   // input awaited; time is paused
    DUN_TURN_FOLLOWERS,    // slots 2 & 3 execute their queued orders
    DUN_TURN_ENEMIES,      // every awake enemy takes one turn
};

enum DunCmdRow : uint8_t {
    DUN_CMD_ATTACK = 0, DUN_CMD_SKILL, DUN_CMD_ITEM, DUN_CMD_ROTATE, DUN_CMD_ROWS
};

struct ChainTile { int tx = 0, ty = 0; };
struct ChainVisual { float x = 0, y = 0, fromX = 0, fromY = 0, t = 1.0f; };
struct ChainFacing { int row = 0; bool flip = false; };   // 0 down, 1 up, 2 side

struct DunCombatFx {
    int pvfx = -1;                 // FxPvfx sheet, or -1 for a legacy pop
    int legacy = 0;                // 0 slash .. 5 poof
    float x = 0, y = 0;            // foot anchor, field tiles
    float t = 0, maxLife = 0.34f;
    int frames = 1, frameMs = 70;
    float scale = 1.0f;
    bool flip = false;
};

struct DunCombatFloater {
    std::string text;
    float x = 0, y = 0, vy = -26.0f, life = 1.15f;
    Color col = WHITE;
    float scale = 1.0f;
};

struct DunEnemyCombat {
    uint64_t id = 0;
    EnemyKind kind = EN_SLIME;
    int tx = 0, ty = 0;
    int hp = 1, maxHp = 1, mp = 0, maxMp = 0;
    int atk = 1, def = 1, spi = 1, spd = 1;
    float energy = 0.0f;
    int critChance = 8;
    int xp = 1, gil = 1;
    int drop = -1, dropChance = 0;
    bool defending = false;
    bool charged = false;
    bool alive = true;
    bool collapsing = false;
    float fade = 1.0f;
    float hitT = 0;
    float hitFlash = 0;
    uint8_t dir = 2;               // OpenRTP row: 0=Up, 1=Right, 2=Down, 3=Left
    bool moving = false;
    bool boss = false;
    EnemyKind bossKind = EN_SLIME;
    // sprite glide between tiles
    float fromX = 0, fromY = 0, visT = 1.0f;
};

struct DunCombatState {
    bool session = false;
    bool persistent = false;       // dungeons keep the chain alive between fights
    bool spar = false;             // town practice bout: restore HP/MP afterwards
    DunFieldView field;

    DunTurnPhase phase = DUN_TURN_PLAYER;
    int turn = 1;

    int zoneLevel = 1;
    bool isBoss = false;
    GuardianReward guardianReward = GUARDIAN_NONE;
    int bossKind = -1;

    // caterpillar
    ChainTile trail[3];
    ChainVisual vis[3];
    ChainFacing face[3];
    bool leaderMoved = false;
    int lastStepDx = 0, lastStepDy = 1;
    int actingHero = 0;                // hero currently deciding / acting

    // queued orders (followers)
    uint8_t orderCmd[3] = { 0, 0, 0 }; // 0 = none, 1 = attack, 2 = skill, 3 = item
    int orderSpell[3] = { -1, -1, -1 };
    int orderItem[3] = { -1, -1, -1 };
    int orderTarget[3] = { -1, -1, -1 };

    int menuHero = 0;
    int menuRow = 0;                   // command cursor
    int subCursor = 0;                 // skill / item list cursor
    int targetCursor = 0;
    int pendingSpell = -1;
    int pendingItem = -1;
    int menuStage = 0;                 // 0 command, 1 list, 2 target
    bool targetAllies = false;
    bool menuOpen = false;

    // foes / fx
    std::vector<DunEnemyCombat> foes;
    std::vector<DunCombatFx> fx;
    std::vector<DunCombatFloater> floaters;
    std::string banner;
    float bannerT = 0.0f;
    float flash = 0.0f;
    Color flashCol = WHITE;
    float bumpCd = 0.0f;               // cooldown between bump attacks
    float defeatT = -1.0f;             // party-wipe curtain (< 0 = not dying)

    // combat log line shown on the map HUD
    std::string logLine;
    float logT = 0.0f;

    // The map owns the camera; it hands its own value over each frame so that
    // mouse-to-tile maths matches exactly what was drawn.
    float camX = 0, camY = 0;
};

// ---- lifecycle -------------------------------------------------------------
void duncombatEnter(const DunFieldView& field, int leadTx, int leadTy, int zoneLevel,
                    int leadDx = 0, int leadDy = 0, bool persistent = false);
void duncombatLeave();
bool duncombatSession();            // a map session is live (dungeon always)
bool duncombatMenuOpen();           // the old battle command menu is open
void duncombatSelectHero(int heroIdx);   // clicking a hero opens their menu
// Real-time float leader (D.px/D.py): syncs the chain head and fires one
// round — followers then every DunMob — each time the leader crosses a tile.
void duncombatSyncLeader(float px, float py, bool moving);
// Walking into a tile held by a live foe: Basic Attack, no menu; blocks entry.
bool duncombatTryBump(int tx, int ty);
// Which caterpillar slot stands on (tx, ty), or -1.
int  duncombatPartySlotAt(int tx, int ty);

// ---- map entities -----------------------------------------------------------
void duncombatSpawnFoe(uint64_t id, EnemyKind kind, int tx, int ty, int zoneLevel = 1);
// Roster lookups by id for field feeds (overworld roamers reuse dungeon combat).
bool duncombatFoeInfo(uint64_t id, bool* alive, int* tx, int* ty);
void duncombatRemoveFoe(uint64_t id);
bool duncombatBeginEncounter(const std::vector<EnemyKind>& kinds, int zoneLevel,
                             bool isBoss, GuardianReward reward, uint64_t fieldMonsterId,
                             int spawnTx, int spawnTy, bool spar = false);
bool duncombatBeginBoss(EnemyKind kind, int zoneLevel, GuardianReward reward,
                        uint64_t guardianId, int spawnTx, int spawnTy);

// Snapshot live graveyard occupancy and discard finished skeleton corpses.
int duncombatGraveyardOccupancy(int width, int height, std::vector<uint8_t>& occupied);

// ---- per-frame -------------------------------------------------------------
void duncombatSetCam(float camX, float camY);
void duncombatUpdate(float dt);
void duncombatHandleInput(float dt);   // menu keys or movement keys + map clicks

// ---- draw hooks (maps keep their own Y-sorted draw lists) -------------------
float duncombatHeroSortY(int slot);
void  duncombatDrawHero(int slot, float camX, float camY);
int   duncombatFoeCount();
float duncombatFoeSortY(int idx);
void  duncombatDrawFoe(int idx, float camX, float camY);
void  duncombatDrawOverlay(float camX, float camY);  // fx + floaters (after actors)
void  duncombatDrawHud();                            // banner, menu, log

// ---- queries ----------------------------------------------------------------
int  duncombatLeaderTx();
int  duncombatLeaderTy();
bool duncombatBossOnField();         // the vault guardian is fighting on the grid

// ---- whole-map encounter entry (dialogs, story beats) ----------------------
// Builds the right field view for the current mode and starts the fight on it.
bool duncombatStartFieldEncounter(const std::vector<EnemyKind>& kinds, int zoneLevel,
                                  bool isBoss, GuardianReward reward, uint64_t fieldMonsterId,
                                  bool spar);
DunFieldView townCombatField();
DunFieldView overworldCombatField();
DunFieldView dungeonCombatField();      // supplied by dungeon.cpp
void dungeonFeedCombatFoes(int zoneLevel);   // pushes the floor's DunMobs in

// ---- field adapters (dungeon.cpp / town.cpp / overworld.cpp supply maps) ---
bool dunFieldDunCell(void* ctx, int tx, int ty);
bool dunFieldDunLos(void* ctx, int x0, int y0, int x1, int y1);
bool dunFieldTownCell(void* ctx, int tx, int ty);
bool dunFieldOwCell(void* ctx, int tx, int ty);
bool dunFieldOwLos(void* ctx, int x0, int y0, int x1, int y1);
