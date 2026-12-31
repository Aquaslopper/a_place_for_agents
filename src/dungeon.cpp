// dungeon.cpp — procedurally generated cavern dungeons
//
// A stable BSP backbone holds stairs, encounters and treasure. Natural caverns
// grow an irregular, connected rock envelope around it after placement; crypts
// retain their masonry. Both layers are deterministic for (seed, site, floor).
#include "game.hpp"
#include "dungeon_combat.hpp"
#include "world.hpp"
#include "overworld_gen.hpp"
#include "battle.hpp"
#include "battle_fx.hpp"
#include <algorithm>
#include <cstdio>

namespace {

// ================================================================ types
enum DunTile : uint8_t { DT_WALL = 0, DT_FLOOR = 1 };

// Visual surface enrichment layered deterministically after BSP/chests/runes
// (never alters chest/mob/rune save IDs or breaks floor reachability!)
enum DunSurf : uint8_t {
    DS_NONE = 0,
    DS_MOSS = 1,     // 47-mask verdant cave moss bed (walkable)
    DS_CARPET = 2,   // 9-slice gold-trimmed crimson shrine carpet (walkable)
    DS_BRIDGE = 3,   // wooden plank bridge spanning an underground channel (walkable)
    DS_HAZARD = 4,   // recessed subterranean pool (water / lava / abyss chasm in wall bay)
    DS_ICE = 5,      // glossy blue ice sheet on floor (walkable, frost biome)
    DS_WALL_U = 6,   // upper row of 2-row perspective north wall face
    DS_WALL_L = 7,   // lower row of 2-row perspective north wall face
    DS_RAIL_H = 8,   // horizontal CC0 steel-and-tie minecart track (walkable, mine theme)
    DS_RAIL_V = 9,   // vertical CC0 steel-and-tie minecart track (walkable, mine theme)
    DS_CHECKER = 10  // Lufia II marble/slate checkerboard floor inlay (walkable, towers & sanctums)
};

// 8 distinct deterministic architectural dungeon floor layouts (tight classic SNES room scale!)
enum DunLayout : uint8_t {
    DL_BSP_CLASSIC = 0,
    DL_GRAND_HALL = 1,
    DL_CAVERN_ORGANIC = 2,
    DL_RING_CATACOMB = 3,
    DL_MINE_GALLERY = 4,
    DL_SUITE_WARREN = 5,     // Lufia II castle tight chamber suite (12-16 packed rooms + crimson nave)
    DL_TOWER_TIERS = 6,      // Lufia II checkered tower floor + recessed sapphire/abyss basins
    DL_SHRINE_GROTTO = 7,    // Lufia II mossy cave grottoes + underground stream + upper stone shrine
    DL_COUNT
};

// dungeon prop texture ids (mapped onto the shared asset sheet) — diversified per theme
enum DunPropTex {
    DP_BARREL = 0, DP_CRATE, DP_PILLAR, DP_STATUE, DP_URN, DP_TORCH,
    DP_CANDLE, DP_LANTERN, DP_TABLE, DP_LONGTABLE, DP_STOOL, DP_KEG,
    DP_SHELF, DP_PLANT, DP_CRYSTAL, DP_MUSHROOM,
    DP_BOULDER, DP_REEDS, DP_BUSH, DP_STUMP,
    DP_CAVE_FORM0, DP_CAVE_FORM1, DP_CAVE_FORM2, DP_CAVE_FORM3,
    DP_CAVE_FORM4, DP_CAVE_FORM5, DP_COUNT
};

struct DunChest { int tx, ty; int item; int amount; int gil; uint64_t id; };
struct DunMob   { uint64_t id; EnemyKind kind; float x, y, ax, ay, phase; uint8_t dir = 2; bool moving = false; };
struct DunProp  { int tex; float x, y; bool solid; float w, h; };
struct Room     { int x, y, w, h; };

struct DunFloor {
    int w = 0, h = 0;
    std::vector<uint8_t> tiles;
    std::vector<uint8_t> surf;      // DunSurf layer for SNES 2-row walls, water, bridges & carpets
    int entryTx = 0, entryTy = 0;
    int downTx = -1, downTy = -1;
    int vaultTx = -1, vaultTy = -1;
    uint64_t vaultId = 0, guardianId = 0;
    std::vector<std::pair<int, int>> runes;
    std::vector<DunChest> chests;
    std::vector<DunMob>   mobs;
    // Includes defeated spawn sites so weathering never follows the kill log.
    std::vector<std::pair<int, int>> mobAnchors;
    std::vector<DunProp>  props;
    std::vector<std::pair<int, int>> sconces;   // wall cells holding a torch
};

struct Dungeon {
    bool active = false;
    int siteTx = 0, siteTy = 0;
    uint32_t seed = 0;
    bool startCavern = false;
    bool graveyard = false;
    bool hotSpring = false;
    float bathTime = 0.0f;
    uint64_t wave = 0, waiting = 0;
    float spawnDelay = 2.0f, spawnPoll = 0.0f;
    int spawnCursor = 0, lastAlive = 0;
    bool frontierCavern = false;
    EnemyKind guardian = EN_WOLF;
    int runeMask = 0;               // resets only when leaving the cavern
    int floor = 0, floors = 3;
    int zoneBase = 1;
    int theme = TH_MOSSY;
    std::string name;
    std::string themeName;
    DunFloor F;
    std::unordered_map<int, std::vector<uint8_t>> explored;
    float px = 0, py = 0;               // tile units
    int facing = 0; bool sideFlip = false;
    float animT = 0; bool moving = false;
    float stepDist = 0; int stepCounter = 0;
    float camX = 0, camY = 0;
    std::vector<std::pair<int, int>> path;
    bool pendingInteract = false;
    uint64_t pendingChestId = 0;
    int pendingKind = 0;            // 0 = any, 2 = rune, 3 = stairs, 4 = spring
    float clickFlashT = 0, clickFlashX = 0, clickFlashY = 0;
};
Dungeon D;

// ================================================================ rng
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 0x9e3779b9u) {}
    uint32_t next() {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return s;
    }
    int range(int lo, int hi) {                 // inclusive
        if (hi <= lo) return lo;
        return lo + (int)(next() % (uint32_t)(hi - lo + 1));
    }
    float f() { return (next() & 0xffffff) / 16777216.0f; }
    bool chance(int percent) { return (int)(next() % 100u) < percent; }
};

// ================================================================ small helpers
inline int dIdx(int x, int y, int w) { return y * w + x; }
bool inBounds(int tx, int ty) { return tx >= 0 && ty >= 0 && tx < D.F.w && ty < D.F.h; }
bool cellOpen(int tx, int ty) { return inBounds(tx, ty) && D.F.tiles[dIdx(tx, ty, D.F.w)] == DT_FLOOR; }

// The dungeon's own answer to the combat grid. Shared by the steady-state sync
// below and by dialogue-started fights, so both get the same floor.
// (Re)build the combat grid for the floor currently being played.
static void dungeonSyncCombatField() {
    if (!D.active) { duncombatLeave(); return; }
    int tx = (int)floorf(D.px), ty = (int)floorf(D.py);
    // The chain trails behind the direction the party last walked.
    duncombatEnter(dungeonCombatField(), tx, ty, D.zoneBase + D.floor,
                   D.facing == 2 ? (D.sideFlip ? 1 : -1) : 0,
                   D.facing == 0 ? -1 : (D.facing == 1 ? 1 : 0), true);
    dungeonFeedCombatFoes(D.zoneBase + D.floor);
}

bool cellOpenIn(const DunFloor& f, int tx, int ty) {
    return tx >= 0 && ty >= 0 && tx < f.w && ty < f.h &&
           f.tiles[dIdx(tx, ty, f.w)] == DT_FLOOR;
}

void texFootLocal(Texture2D t, float cx, float footY, Color tint = WHITE, float scale = 1.0f) {
    float w = t.width * scale, h = t.height * scale;
    DrawTexturePro(t, { 0, 0, (float)t.width, (float)t.height },
                   { floorf(cx - w * 0.5f), floorf(footY - h), w, h },
                   { 0, 0 }, 0.0f, tint);
}

Texture2D* dunPropTexture(int tex) {
    if (tex >= DP_CAVE_FORM0 && tex <= DP_CAVE_FORM5)
        return &g.assets.caveFormation[tex - DP_CAVE_FORM0];
    switch (tex) {
        case DP_BARREL:    return &g.assets.barrel;
        case DP_CRATE:     return &g.assets.crate;
        case DP_PILLAR:    return &g.assets.pillar;
        case DP_STATUE:    return &g.assets.statue;
        case DP_URN:       return &g.assets.urn;
        case DP_TORCH:     return &g.assets.torch;
        case DP_CANDLE:    return &g.assets.candle;
        case DP_LANTERN:   return &g.assets.lantern;
        case DP_TABLE:     return &g.assets.table;
        case DP_LONGTABLE: return g.assets.longtable.id ? &g.assets.longtable : &g.assets.table;
        case DP_STOOL:     return &g.assets.stoolTex;
        case DP_KEG:       return g.assets.keg.id ? &g.assets.keg : &g.assets.barrel;
        case DP_SHELF:     return g.assets.shelf.id ? &g.assets.shelf : &g.assets.counter;
        case DP_PLANT:     return &g.assets.plant;
        case DP_CRYSTAL:   return &g.assets.crystal;
        case DP_MUSHROOM:  return &g.assets.mushroom;
        case DP_BOULDER:   return &g.assets.boulder;
        case DP_REEDS:     return &g.assets.reeds;
        case DP_BUSH:      return &g.assets.bush[0];
        case DP_STUMP:     return g.assets.stump.id ? &g.assets.stump : &g.assets.bush[1];
        default:           return &g.assets.barrel;
    }
}
bool dunPropSolid(int tex) {
    switch (tex) {
        case DP_TORCH: case DP_CANDLE: case DP_LANTERN: case DP_MUSHROOM:
        case DP_REEDS: case DP_BUSH:
        case DP_CAVE_FORM0: case DP_CAVE_FORM1: case DP_CAVE_FORM2:
        case DP_CAVE_FORM3: case DP_CAVE_FORM4: case DP_CAVE_FORM5:
            return false;
        default:
            return true;
    }
}

// per-theme visuals: background, fog, torch glow and wall tints
struct ThemeVis {
    Color clear;
    Color fog;
    Color torchGlow;
    Color wallLight;
    Color wallDark;
    Color sconceTint;
};
ThemeVis themeVisual(int th) {
    switch (th) {
        case TH_MOSSY:     return { {  8, 12, 14, 255}, {  4, 10, 10, 255}, {255,170, 60,255}, {168,176,156,255}, { 58, 62, 48,255}, WHITE };
        case TH_ROOTED:    return { { 10,  9, 14, 255}, {  8,  8, 14, 255}, {255,180, 70,255}, {158,146,132,255}, { 52, 42, 38,255}, Color{255,210,140,255} };
        case TH_AMBER:     return { { 14, 12,  8, 255}, { 16, 12,  6, 255}, {255,200, 90,255}, {192,178,142,255}, { 70, 58, 42,255}, Color{255,220,160,255} };
        case TH_MIRE:      return { {  6, 10, 12, 255}, {  6, 16, 14, 255}, {150,255,130,255}, {120,148,132,255}, { 36, 52, 44,255}, Color{170,255,150,255} };
        case TH_HEATH:     return { { 12, 12, 16, 255}, { 14, 14, 20, 255}, {255,190, 80,255}, {172,168,160,255}, { 58, 54, 62,255}, WHITE };
        case TH_FROST:     return { {  8, 12, 22, 255}, { 10, 14, 26, 255}, {120,180,255,255}, {160,180,210,255}, { 38, 48, 72,255}, Color{180,220,255,255} };
        case TH_SUNSCORCH: return { { 18, 14, 10, 255}, { 22, 16, 10, 255}, {255,160, 60,255}, {188,172,144,255}, { 64, 52, 38,255}, Color{255,180, 80,255} };
        case TH_CRYPT:     return { { 10,  8, 14, 255}, { 12,  8, 16, 255}, {200,140,255,255}, {148,138,168,255}, { 42, 38, 52,255}, Color{210,180,255,255} };
        case TH_CRYSTAL:   return { {  8,  9, 20, 255}, { 12, 10, 28, 255}, {140,185,255,255}, {154,158,218,255}, { 40, 38, 76,255}, Color{175,210,255,255} };
        case TH_SANCTUM:   return { { 14, 12, 10, 255}, { 18, 14, 10, 255}, {255,216,120,255}, {214,202,172,255}, { 78, 68, 52,255}, Color{255,232,168,255} };
        case TH_VOLCANO:   return { { 18,  8,  8, 255}, { 24,  9,  8, 255}, {255,112, 42,255}, {162,110,102,255}, { 52, 30, 32,255}, Color{255,148, 76,255} };
        case TH_MINE:      return { { 12, 10,  8, 255}, { 14, 11,  8, 255}, {255,194, 92,255}, {178,154,122,255}, { 60, 48, 36,255}, Color{255,212,130,255} };
        default:           return { {  8,  8, 14, 255}, {  4,  4, 10, 255}, {255,170, 60,255}, {168,156,176,255}, { 58, 52, 72,255}, WHITE };
    }
}
int themeForSite(int siteTx, int siteTy, uint32_t seed) {
    Biome b = worldSurveyTerrain(siteTx, siteTy).biome;
    int th = TH_CRYPT;
    switch (b) {
        case BI_MEADOW: th = (seed % 4u == 0u) ? TH_MINE : TH_MOSSY; break;
        case BI_FOREST: th = (seed % 4u == 0u) ? TH_SANCTUM : TH_ROOTED; break;
        case BI_AMBER:  th = (seed % 4u == 0u) ? TH_MINE : TH_AMBER; break;
        case BI_FEN:    th = (seed % 4u == 0u) ? TH_SANCTUM : TH_MIRE; break;
        case BI_HEATH:  th = (seed % 3u == 0u) ? TH_CRYSTAL : ((seed % 3u == 1u) ? TH_MINE : TH_HEATH); break;
        case BI_FROST:  th = (seed % 3u == 0u) ? TH_CRYSTAL : TH_FROST; break;
        case BI_DUNES:  th = (seed % 3u == 0u) ? TH_VOLCANO : TH_SUNSCORCH; break;
        default: break;
    }
    int zl = zoneLevelAt((float)siteTx + 0.5f, (float)siteTy + 1.5f);
    if (zl >= 9 && (seed % 5u) == 0u) th = TH_CRYPT;
    if (zl >= 12 && (seed % 4u) == 1u) th = TH_VOLCANO;
    if (zl >= 14 && (seed % 4u) == 2u) th = TH_CRYSTAL;
    return th;
}

bool dunBlocked(float x, float y, float r) {
    const float off[4][2] = { { -r, -r }, { r, -r }, { -r, r }, { r, r } };
    for (auto& o : off) {
        int tx = (int)floorf(x + o[0]), ty = (int)floorf(y + o[1]);
        if (!cellOpen(tx, ty)) return true;
    }
    for (const auto& p : D.F.props) {
        if (!p.solid) continue;
        if (fabsf(p.x - x) < p.w * 0.45f + r && fabsf(p.y - y) < p.h * 0.42f + r)
            return true;
    }
    return false;
}

// ================================================================ content tables
const char* cavernNameFor(uint32_t seed) {
    // theme-tinted naming: each theme has its own 8-name table, seeded deterministically
    static const char* kMossy[] = {"Whispering Warren","Mould Hollow","Rootbreak Delve","Green Gloam","Bramble Maw","Mossvault","Thorn Warren","Fern Hollow"};
    static const char* kRooted[] = {"Hollow Tunnel","Rooted Bore","Briar Tunnel","Timber Underpass","Granite Bore","Deepwood Cut","Eastbound Gallery","The Undergrove"};
    static const char* kAmber[] = {"Amber Vault","Emberdeep Hollow","Sunleaf Delve","Golden Warren","Amber Grotto","The Gilded Cut","Leafvault","Hollow of Amber"};
    static const char* kMire[] = {"Murkfall Shaft","The Sunken Vault","Bilge Hollow","Fen Grotto","Mire Warren","Drowned Vault","Silt Hollow","The Reed Cut"};
    static const char* kHeath[] = {"Stonevault","The Stone Cut","Heath Barrow","Windcut Hollow","Grit Warren","Stone Maw","Heathvault","Rook's Hollow"};
    static const char* kFrost[] = {"Frostvault","Rime Hollow","Ice Maw","Snowcut Warren","Hoarfrost Delve","The White Vault","Chill Warren","Glacier Hollow"};
    static const char* kSun[] = {"Cinder Delve","Sunscorch Cut","Dustvault","Ember Maw","Sand Warren","Sun Hollow","Scorchvault","The Dry Cut"};
    static const char* kCrypt[] = {"The Bone Gallery","Gloam Warrens","Emberdeep","Whispering Cavern","Murkfall Shaft","The Sunken Vault","Rook's Hollow","Ashen Crypt"};
    static const char* kCrystal[] = {"Sapphire Grotto","Prism Cavern","Amethyst Deep","Starshard Hollow","Glittervault","Quartz Maw","Arcane Seam","Azure Geode"};
    static const char* kSanctum[] = {"Sunken Sanctum","Hall of Pillars","Gilded Reliquary","Elder Nave","Marble Cloister","Shrine of Dawn","Pillared Vault","Temple Underhall"};
    static const char* kVolcano[] = {"Obsidian Caldera","Magma Rift","Slag Furnace","Brimstone Maw","Pyre Cavern","Basalt Vent","Dragon's Hearth","Cinder Abyss"};
    static const char* kMine[] = {"Ironvein Drift","Old Pickaxe Cut","Timber Shaft","Deep Ore Gallery","Lantern Adit","Copper Tunnel","Star-Seam Mine","The Rail Bore"};
    int th = D.theme;
    const char** tab = kCrypt;
    if (th==TH_MOSSY) tab=kMossy; else if (th==TH_ROOTED) tab=kRooted; else if (th==TH_AMBER) tab=kAmber;
    else if (th==TH_MIRE) tab=kMire; else if (th==TH_HEATH) tab=kHeath; else if (th==TH_FROST) tab=kFrost;
    else if (th==TH_SUNSCORCH) tab=kSun; else if (th==TH_CRYSTAL) tab=kCrystal;
    else if (th==TH_SANCTUM) tab=kSanctum; else if (th==TH_VOLCANO) tab=kVolcano;
    else if (th==TH_MINE) tab=kMine;
    return tab[(seed >> 8) % 8];
}

EnemyKind pickDungeonEnemy(Rng& rng, int zl) {
    // Theme-weighted pools across all 62 unified OpenRTP monsters (tier-filtered by depth)
    static const EnemyKind kMossy[]   = {
        EN_SLIME, EN_PIXIE, EN_HOUND, EN_RAM, EN_GOBLIN, EN_WOLF, EN_BANDIT, EN_AUROCHS,
        EN_OAK_MIMIC, EN_LION, EN_ORC, EN_BAMBOO_RONIN, EN_COBALT_KNIGHT, EN_WYVERN
    };
    static const EnemyKind kRooted[]  = {
        EN_PIXIE, EN_SLIME, EN_LYNX, EN_HOUND, EN_GOBLIN, EN_FAERIE, EN_WOLF, EN_MONK,
        EN_SHADOW_WOLF, EN_TIGER, EN_KUNOICHI, EN_WYVERN, EN_RED_MIMIC, EN_DRAKE
    };
    static const EnemyKind kAmber[]   = {
        EN_IMP, EN_PIXIE, EN_LYNX, EN_COCKATRICE, EN_FAERIE, EN_RONIN, EN_MUSTANG,
        EN_LION, EN_HARPY, EN_TIGER, EN_BAMBOO_RONIN, EN_SAMURAI, EN_WYVERN, EN_DRAKE
    };
    static const EnemyKind kMire[]    = {
        EN_SLIME, EN_BOG_SLIME, EN_CULTIST, EN_WISP, EN_ZOMBIE, EN_OAK_MIMIC,
        EN_GHOST, EN_BLOOD_OOZE, EN_WARLOCK, EN_SHADE, EN_SERPENT, EN_NAGA, EN_BLOOD_FIEND
    };
    static const EnemyKind kHeath[]   = {
        EN_HOUND, EN_RAM, EN_CULTIST, EN_BANDIT, EN_RONIN, EN_SKELETON, EN_AUROCHS,
        EN_BURROWER, EN_ORC, EN_KUNOICHI, EN_REAPER, EN_GOLEM, EN_BONE_KNIGHT, EN_SHINOBI
    };
    static const EnemyKind kFrost[]   = {
        EN_FROST_SLIME, EN_RAM, EN_LYNX, EN_WISP, EN_WOLF, EN_MONK,
        EN_SHADOW_WOLF, EN_TIGER, EN_SHADE, EN_COBALT_KNIGHT, EN_DRAKE, EN_FROST_GOLEM, EN_NIGHTMARE
    };
    static const EnemyKind kSun[]     = {
        EN_IMP, EN_HOUND, EN_COCKATRICE, EN_CINDER_IMP, EN_MUSTANG, EN_RONIN,
        EN_LION, EN_BURROWER, EN_ORC, EN_CHIEFTAIN, EN_SERPENT, EN_SAMURAI, EN_DRAKE, EN_MAGMA_GOLEM
    };
    static const EnemyKind kCrypt[]   = {
        EN_CULTIST, EN_BOG_SLIME, EN_ZOMBIE, EN_SKELETON, EN_JESTER, EN_OAK_MIMIC,
        EN_GHOST, EN_WARLOCK, EN_SHADE, EN_REAPER, EN_BONE_KNIGHT, EN_RED_MIMIC,
        EN_DREAD_KNIGHT, EN_VAMPIRE, EN_DEATH_FIEND, EN_BLOOD_FIEND, EN_ARCHFIEND
    };
    static const EnemyKind kCrystal[] = {
        EN_FROST_SLIME, EN_PIXIE, EN_WISP, EN_FAERIE, EN_JESTER, EN_OAK_MIMIC,
        EN_HARPY, EN_WARLOCK, EN_SHADE, EN_NAGA, EN_GOLEM, EN_COBALT_KNIGHT,
        EN_RED_MIMIC, EN_DRAKE, EN_FROST_GOLEM, EN_SERAPH, EN_VAMPIRE
    };
    static const EnemyKind kSanctum[] = {
        EN_CULTIST, EN_WISP, EN_SKELETON, EN_MONK, EN_JESTER, EN_GHOST, EN_HARPY,
        EN_BAMBOO_RONIN, EN_BONE_KNIGHT, EN_NIGHT_RIDER, EN_COBALT_KNIGHT, EN_SAMURAI,
        EN_RED_MIMIC, EN_DREAD_KNIGHT, EN_SERAPH, EN_VAMPIRE, EN_ARCHFIEND, EN_DEMON_LORD
    };
    static const EnemyKind kVolcano[] = {
        EN_IMP, EN_CINDER_IMP, EN_COCKATRICE, EN_BLOOD_OOZE, EN_ORC, EN_BURROWER,
        EN_CHIEFTAIN, EN_SERPENT, EN_SHINOBI, EN_SAMURAI, EN_MAGMA_GOLEM,
        EN_BLOOD_FIEND, EN_NIGHTMARE, EN_FLAME_DRAGON, EN_DEMON_LORD
    };
    static const EnemyKind kMine[]    = {
        EN_SLIME, EN_BOG_SLIME, EN_GOBLIN, EN_BANDIT, EN_OAK_MIMIC, EN_MONK,
        EN_BURROWER, EN_ORC, EN_BLOOD_OOZE, EN_KUNOICHI, EN_GOLEM, EN_NIGHT_RIDER,
        EN_SHINOBI, EN_RED_MIMIC
    };
    static const EnemyKind kGeneric[] = {
        EN_SLIME, EN_IMP, EN_PIXIE, EN_GOBLIN, EN_FROST_SLIME, EN_HOUND, EN_LYNX, EN_RAM, EN_CULTIST, EN_BOG_SLIME,
        EN_COCKATRICE, EN_WISP, EN_WOLF, EN_SKELETON, EN_BANDIT, EN_FAERIE, EN_ZOMBIE, EN_CINDER_IMP,
        EN_AUROCHS, EN_MUSTANG, EN_JESTER, EN_RONIN, EN_MONK, EN_OAK_MIMIC,
        EN_GHOST, EN_ORC, EN_TIGER, EN_LION, EN_BLOOD_OOZE, EN_BURROWER, EN_HARPY, EN_SHADOW_WOLF,
        EN_KUNOICHI, EN_WARLOCK, EN_BAMBOO_RONIN, EN_CHIEFTAIN,
        EN_SERPENT, EN_GOLEM, EN_NIGHT_RIDER, EN_REAPER, EN_NAGA, EN_SHADE, EN_WYVERN, EN_BONE_KNIGHT,
        EN_COBALT_KNIGHT, EN_SHINOBI, EN_SAMURAI, EN_RED_MIMIC,
        EN_DRAKE, EN_DREAD_KNIGHT, EN_ARCHFIEND, EN_VAMPIRE, EN_DEATH_FIEND, EN_FLAME_DRAGON,
        EN_DEMON_LORD, EN_FROST_GOLEM, EN_MAGMA_GOLEM, EN_SERAPH, EN_BLOOD_FIEND, EN_NIGHTMARE
    };
    // Rare sparkling Gilded Slime sighting on B2+ / mid-tier depths!
    if (zl >= 5 && (rng.next() % 48u) == 0u) return EN_GOLD_SLIME;

    const EnemyKind* pool = kGeneric; int n = (int)(sizeof(kGeneric) / sizeof(kGeneric[0]));
    switch (D.theme) {
        case TH_MOSSY:     pool=kMossy;   n=(int)(sizeof(kMossy)/sizeof(kMossy[0])); break;
        case TH_ROOTED:    pool=kRooted;  n=(int)(sizeof(kRooted)/sizeof(kRooted[0])); break;
        case TH_AMBER:     pool=kAmber;   n=(int)(sizeof(kAmber)/sizeof(kAmber[0])); break;
        case TH_MIRE:      pool=kMire;    n=(int)(sizeof(kMire)/sizeof(kMire[0])); break;
        case TH_HEATH:     pool=kHeath;   n=(int)(sizeof(kHeath)/sizeof(kHeath[0])); break;
        case TH_FROST:     pool=kFrost;   n=(int)(sizeof(kFrost)/sizeof(kFrost[0])); break;
        case TH_SUNSCORCH: pool=kSun;     n=(int)(sizeof(kSun)/sizeof(kSun[0])); break;
        case TH_CRYPT:     pool=kCrypt;   n=(int)(sizeof(kCrypt)/sizeof(kCrypt[0])); break;
        case TH_CRYSTAL:   pool=kCrystal; n=(int)(sizeof(kCrystal)/sizeof(kCrystal[0])); break;
        case TH_SANCTUM:   pool=kSanctum; n=(int)(sizeof(kSanctum)/sizeof(kSanctum[0])); break;
        case TH_VOLCANO:   pool=kVolcano; n=(int)(sizeof(kVolcano)/sizeof(kVolcano[0])); break;
        case TH_MINE:      pool=kMine;    n=(int)(sizeof(kMine)/sizeof(kMine[0])); break;
        default: break;
    }
    int maxTier = std::max(1, std::min(5, 1 + zl / 3));
    int minTier = std::max(1, maxTier - 1);
    int candidates[EN_COUNT], c = 0;
    for (int i = 0; i < n; i++) {
        int t = enemyDef(pool[i]).tier;
        if (t >= minTier && t <= maxTier) candidates[c++] = i;
    }
    if (c == 0) {
        minTier = std::max(1, maxTier - 2);
        for (int i = 0; i < n; i++) {
            int t = enemyDef(pool[i]).tier;
            if (t >= minTier && t <= maxTier) candidates[c++] = i;
        }
    }
    if (c == 0) {
        pool = kGeneric; n = (int)(sizeof(kGeneric) / sizeof(kGeneric[0]));
        for (int i = 0; i < n; i++) {
            int t = enemyDef(pool[i]).tier;
            if (t >= minTier && t <= maxTier) candidates[c++] = i;
        }
    }
    if (c == 0) return EN_PIXIE;
    {
        EnemyKind kind = pool[candidates[(int)(rng.next() % (uint32_t)c)]];
        // Canon residents by theme: Thornwolves in rooted halls, Mire
        // Lurkers (naga) in black water, Ember Imps in the mines, Ruin
        // Golems on sanctum patrol when the depth allows.
        if (D.theme == TH_ROOTED && (kind == EN_WOLF || kind == EN_HOUND || kind == EN_LYNX)) kind = EN_SHADOW_WOLF;
        else if (D.theme == TH_MIRE && (kind == EN_BOG_SLIME || kind == EN_SLIME)) kind = EN_NAGA;
        else if ((D.theme == TH_MINE || D.theme == TH_VOLCANO) && kind == EN_IMP) kind = EN_CINDER_IMP;
        else if (D.theme == TH_SANCTUM && zl >= 7 && (kind == EN_SKELETON || kind == EN_GHOST)) kind = EN_GOLEM;
        return kind;
    }
}

// Loot pick is driven by a PRE-DRAWN roll so every placement consumes the
// same number of rng draws no matter what the party is carrying — layout must
// never shift with inventory.
int rollDungeonLoot(uint32_t pick, bool vault) {
    if (vault) {
        if (D.zoneBase >= 7) {
            static const int kMythicVault[] = {
                IT_SWORD_DRAGON, IT_SOLAR_BLADE, IT_ASTRAL_STAFF, IT_SERAPH_MACE,
                IT_ARMOR_DRAGON, IT_AEGIS_PLATE, IT_STAR_ROBE, IT_SHIELD_DRAGON,
                IT_HERO_CREST, IT_RUNE_BLADE, IT_STAR_ELIXIR, IT_HALBERD
            };
            return kMythicVault[pick % 12u];
        }
        static const int kVault[] = {
            IT_SWORD_MYTHRIL, IT_FLAME_BLADE, IT_FROST_BRAND, IT_ELVEN_BOW,
            IT_ARMOR_MYTHRIL, IT_KNIGHT_CUIRASS, IT_ROBE_ARCHMAGE, IT_SHIELD_MYTHRIL,
            IT_HALBERD, IT_STAFF_SAGE, IT_MACE_HOLY, IT_SAPPHIRE_BROOCH,
            IT_RING_WAR, IT_RING_SAGE, IT_STAR_ELIXIR, IT_ELIXIR
        };
        return kVault[pick % 16u];
    }
    if (D.floor <= 0) {
        static const int kShallow[] = {
            IT_POTION, IT_HERB_TEA, IT_ANTIDOTE, IT_ETHER, IT_PHOENIX,
            IT_DAGGER, IT_SWORD_BRONZE, IT_SHIELD_BUCKLER, IT_HIDE_COAT, IT_FEATHER_CHARM
        };
        return kShallow[pick % 10u];
    }
    if (D.floor == 1) {
        static const int kMid[] = {
            IT_HIPOTION, IT_MAGIC_DROP, IT_TURBO_TONIC, IT_REMEDY, IT_SMOKE_BOMB,
            IT_THIEF_DAGGER, IT_BATTLE_AXE, IT_SWORD_STEEL, IT_SILVER_MACE,
            IT_SCALE_MAIL, IT_SHIELD_SILVER, IT_SHIELD_KITE, IT_ROBE_SILK, IT_RUBY_PENDANT
        };
        return kMid[pick % 14u];
    }
    static const int kDeep[] = {
        IT_MEGAPOTION, IT_HIETHER, IT_TURBO_TONIC, IT_ELIXIR, IT_STAR_ELIXIR,
        IT_GREAT_SPEAR, IT_WAR_AXE, IT_CRYSTAL_ROD, IT_ELVEN_BOW,
        IT_ARMOR_PLATE, IT_CLERIC_VESTMENT, IT_ROBE_ARCHMAGE, IT_SHIELD_MYTHRIL,
        IT_AMULET_GUARD, IT_SAPPHIRE_BROOCH, IT_BOOTS_SWIFT
    };
    return kDeep[pick % 16u];
}

int pickThemeQuietProp(Rng& rng) {
    switch (D.theme) {
        case TH_MOSSY:     return rng.chance(50) ? DP_MUSHROOM : (rng.chance(50) ? DP_BUSH : DP_STUMP);
        case TH_ROOTED:    return rng.chance(40) ? DP_MUSHROOM : (rng.chance(60) ? DP_STUMP : DP_BUSH);
        case TH_AMBER:     return rng.chance(60) ? DP_PLANT : DP_MUSHROOM;
        case TH_MIRE:      return rng.chance(55) ? DP_REEDS : (rng.chance(50) ? DP_MUSHROOM : DP_BUSH);
        case TH_HEATH:     return rng.chance(50) ? DP_BOULDER : DP_CRYSTAL;
        case TH_FROST:     return rng.chance(70) ? DP_CRYSTAL : DP_BOULDER;
        case TH_SUNSCORCH: return rng.chance(60) ? DP_URN : DP_BOULDER;
        case TH_CRYPT:     return rng.chance(60) ? DP_URN : DP_CRYSTAL;
        case TH_CRYSTAL:   return rng.chance(85) ? DP_CRYSTAL : DP_BOULDER;
        case TH_SANCTUM:   return rng.chance(55) ? DP_URN : DP_PILLAR;
        case TH_VOLCANO:   return rng.chance(65) ? DP_BOULDER : DP_TORCH;
        case TH_MINE:      return rng.chance(50) ? DP_CRATE : (rng.chance(50) ? DP_BARREL : DP_BOULDER);
        default:           return rng.chance(50) ? DP_URN : DP_MUSHROOM;
    }
}
int pickThemeFurnProp(Rng& rng) {
    switch (D.theme) {
        case TH_MOSSY:     { static const int k[]={DP_BARREL,DP_CRATE,DP_KEG,DP_TABLE,DP_STOOL,DP_BUSH,DP_STUMP}; return k[rng.next()%7]; }
        case TH_ROOTED:    { static const int k[]={DP_BARREL,DP_CRATE,DP_TABLE,DP_STUMP,DP_MUSHROOM,DP_PLANT,DP_BUSH}; return k[rng.next()%7]; }
        case TH_AMBER:     { static const int k[]={DP_BARREL,DP_CRATE,DP_TABLE,DP_SHELF,DP_PLANT,DP_URN,DP_CRYSTAL}; return k[rng.next()%7]; }
        case TH_MIRE:      { static const int k[]={DP_BARREL,DP_CRATE,DP_KEG,DP_URN,DP_REEDS,DP_MUSHROOM,DP_PLANT}; return k[rng.next()%7]; }
        case TH_HEATH:     { static const int k[]={DP_BARREL,DP_CRATE,DP_TABLE,DP_STOOL,DP_SHELF,DP_BOULDER,DP_STATUE}; return k[rng.next()%7]; }
        case TH_FROST:     { static const int k[]={DP_CRATE,DP_BARREL,DP_CRYSTAL,DP_BOULDER,DP_TABLE,DP_LANTERN,DP_URN}; return k[rng.next()%7]; }
        case TH_SUNSCORCH: { static const int k[]={DP_BARREL,DP_CRATE,DP_URN,DP_KEG,DP_TABLE,DP_BOULDER,DP_PILLAR}; return k[rng.next()%7]; }
        case TH_CRYPT:     { static const int k[]={DP_PILLAR,DP_STATUE,DP_URN,DP_CRATE,DP_TABLE,DP_SHELF,DP_CANDLE}; return k[rng.next()%7]; }
        case TH_CRYSTAL:   { static const int k[]={DP_CRYSTAL,DP_CRYSTAL,DP_PILLAR,DP_STATUE,DP_BOULDER,DP_URN,DP_CRYSTAL}; return k[rng.next()%7]; }
        case TH_SANCTUM:   { static const int k[]={DP_PILLAR,DP_STATUE,DP_URN,DP_TORCH,DP_LONGTABLE,DP_SHELF,DP_STATUE}; return k[rng.next()%7]; }
        case TH_VOLCANO:   { static const int k[]={DP_BOULDER,DP_TORCH,DP_PILLAR,DP_URN,DP_CRATE,DP_STATUE,DP_BOULDER}; return k[rng.next()%7]; }
        case TH_MINE:      { static const int k[]={DP_CRATE,DP_BARREL,DP_KEG,DP_TABLE,DP_STOOL,DP_BOULDER,DP_TORCH}; return k[rng.next()%7]; }
        default:           { static const int k[]={DP_BARREL,DP_CRATE,DP_KEG,DP_TABLE,DP_STOOL,DP_SHELF,DP_PLANT}; return k[rng.next()%7]; }
    }
}
int pickThemeVaultProp(Rng& rng) {
    switch (D.theme) {
        case TH_FROST:
        case TH_CRYSTAL:   return DP_CRYSTAL;
        case TH_MIRE:      return rng.chance(50) ? DP_STATUE : DP_URN;
        case TH_HEATH:
        case TH_SANCTUM:   return rng.chance(60) ? DP_STATUE : DP_PILLAR;
        case TH_SUNSCORCH:
        case TH_VOLCANO:   return rng.chance(50) ? DP_TORCH : DP_URN;
        case TH_MINE:      return rng.chance(50) ? DP_CRATE : DP_BARREL;
        case TH_CRYPT:     return rng.chance(40) ? DP_STATUE : DP_PILLAR;
        default:           return rng.chance(30) ? DP_STATUE : DP_LONGTABLE;
    }
}

// ================================================================ generation
void addProp(DunFloor& f, int tex, int tx, int ty, float w = 0.85f, float h = 0.75f) {
    if (!cellOpenIn(f, tx, ty)) return;
    if ((tx == f.entryTx && ty == f.entryTy) || (tx == f.downTx && ty == f.downTy)) return;
    for (const auto& other : f.props)
        if (fabsf(other.x - (tx + 0.5f)) < 1.0f && fabsf(other.y - (ty + 0.5f)) < 1.0f) return;
    // Keep furniture away from doorways and narrow corridor mouths.
    if (dunPropSolid(tex)) {
        for (int y = ty - 1; y <= ty + 1; ++y)
            for (int x = tx - 1; x <= tx + 1; ++x)
                if (!cellOpenIn(f, x, y)) return;
    }
    DunProp p;
    p.tex = tex;
    p.x = tx + 0.5f; p.y = ty + 0.5f;
    p.solid = dunPropSolid(tex);
    p.w = w; p.h = h;
    f.props.push_back(p);
}

void bspCarve(Rng& rng, std::vector<uint8_t>& grid, int w, int h,
              int x, int y, int rw, int rh, int depth, std::vector<Room>& rooms) {
    // Tight classic Lufia II SNES room packing: crisp 3-tile dividing masonry walls
    // (showing full 2-row 3/4 north perspective walls!) around cozy ~5x4..9x7 rooms!
    bool canSplitH = rh >= 14;
    bool canSplitV = rw >= 16;
    if (depth >= 5 || (!canSplitH && !canSplitV)) {
        int pad = 2;
        int availW = std::max(5, rw - pad * 2);
        int availH = std::max(4, rh - pad * 2);
        int maxW = std::min(9, availW);
        int maxH = std::min(7, availH);
        int roomW = rng.range(5, maxW);
        int roomH = rng.range(4, maxH);
        int rx = x + rng.range(pad, std::max(pad, rw - roomW - pad));
        int ry = y + rng.range(pad, std::max(pad, rh - roomH - pad));
        Room r{ rx, ry, roomW, roomH };
        for (int yy = ry; yy < ry + roomH; yy++)
            for (int xx = rx; xx < rx + roomW; xx++)
                if (xx > 1 && yy > 2 && xx < w - 2 && yy < h - 2)
                    grid[dIdx(xx, yy, w)] = DT_FLOOR;
        rooms.push_back(r);
        return;
    }
    bool horiz;
    if (canSplitH && canSplitV) horiz = rh >= rw ? true : rng.chance(55);
    else horiz = canSplitH;
    if (horiz) {
        int cut = rng.range(7, rh - 7);
        bspCarve(rng, grid, w, h, x, y, rw, cut, depth + 1, rooms);
        bspCarve(rng, grid, w, h, x, y + cut, rw, rh - cut, depth + 1, rooms);
    } else {
        int cut = rng.range(8, rw - 8);
        bspCarve(rng, grid, w, h, x, y, cut, rh, depth + 1, rooms);
        bspCarve(rng, grid, w, h, x + cut, y, rw - cut, rh, depth + 1, rooms);
    }
}

void carveCorridor(std::vector<uint8_t>& grid, int w, int h, int x0, int y0, int x1, int y1) {
    auto stamp = [&](int x, int y) {
        if (x > 0 && y > 0 && x < w - 1 && y < h - 1)
            grid[dIdx(x, y, w)] = DT_FLOOR;
    };
    int sx = (x0 <= x1) ? 1 : -1;
    for (int x = x0; x != x1 + sx; x += sx) { stamp(x, y0); stamp(x, y0 + 1); }
    int sy = (y0 <= y1) ? 1 : -1;
    for (int y = y0; y != y1 + sy; y += sy) { stamp(x1, y); stamp(x1 + 1, y); }
}

void roomCenter(const Room& r, int& cx, int& cy) {
    cx = r.x + r.w / 2;
    cy = r.y + r.h / 2;
}

uint64_t chestIdAt(int tx, int ty, int floor) {
    return (1ull << 62) ^
           ((uint64_t)((uint32_t)D.siteTx & 0x3FFFFFu) << 40) ^
           ((uint64_t)((uint32_t)D.siteTy & 0xFFFFu) << 24) ^
           ((uint64_t)(uint32_t)(floor + 1) << 12) ^
           (uint64_t)hash2i(tx, ty, D.seed ^ 0xC4EAu);
}
uint64_t mobIdAt(int tx, int ty, int floor, int salt) {
    return (1ull << 63) ^
           ((uint64_t)((uint32_t)D.siteTx & 0x3FFFFFu) << 40) ^
           ((uint64_t)((uint32_t)D.siteTy & 0xFFFFu) << 24) ^
           ((uint64_t)(uint32_t)(floor + 1) << 12) ^
           (uint64_t)hash2i(tx + salt * 131, ty - salt * 17, D.seed ^ 0xF00Du);
}

// Weather the old traversable network only after placing its contents. The
// old placement RNG and objective coordinates must remain untouched: saves
// store chest and monster IDs derived from those coordinates, not a version.
void weatherCavern(DunFloor& f) {
    if (D.theme == TH_CRYPT || D.theme == TH_SANCTUM) return;
    const uint32_t salt = D.seed ^ (0x8128d91u * (uint32_t)(D.floor + 1));
    const std::vector<uint8_t> original = f.tiles;
    // Break up the square BSP outlines with shallow notches. Never cut near
    // an objective, creature or existing prop. Reject the entire erosion pass
    // if any formerly walkable cell becomes isolated behind a constriction.
    for (int y = 3; y < f.h - 2; ++y) for (int x = 2; x < f.w - 2; ++x) {
        if (original[dIdx(x,y,f.w)] != DT_FLOOR) continue;
        int open = (original[dIdx(x-1,y,f.w)] == DT_FLOOR) + (original[dIdx(x+1,y,f.w)] == DT_FLOOR) +
                   (original[dIdx(x,y-1,f.w)] == DT_FLOOR) + (original[dIdx(x,y+1,f.w)] == DT_FLOOR);
        if (open != 3 || hash2i(x,y,salt ^ 0x947u) % 100u >= 28u) continue;
        auto close = [x,y](int px,int py) { return abs(x-px) <= 1 && abs(y-py) <= 1; };
        bool reserved = close(f.entryTx,f.entryTy) || (f.downTx >= 0 && close(f.downTx,f.downTy));
        for (const auto& c : f.chests) if (close(c.tx,c.ty)) reserved = true;
        for (const auto& m : f.mobAnchors) if (close(m.first,m.second)) reserved = true;
        for (const auto& p : f.props) if (close((int)p.x,(int)p.y)) reserved = true;
        if (!reserved) f.tiles[dIdx(x,y,f.w)] = DT_WALL;
    }
    auto connected = [&]() {
        std::vector<uint8_t> seen(f.tiles.size(), 0);
        std::vector<int> q{dIdx(f.entryTx, f.entryTy, f.w)};
        seen[q[0]] = 1;
        const int dirs[4][2] = {{1,0}, {-1,0}, {0,1}, {0,-1}};
        for (size_t i = 0; i < q.size(); ++i) for (const auto& dir : dirs) {
            int x = q[i] % f.w + dir[0], y = q[i] / f.w + dir[1];
            if (!cellOpenIn(f,x,y) || dunBlocked(x+0.5f,y+0.5f,0.28f)) continue;
            int idx = dIdx(x,y,f.w);
            if (!seen[idx]) { seen[idx] = 1; q.push_back(idx); }
        }
        for (int y = 0; y < f.h; ++y) for (int x = 0; x < f.w; ++x)
            if (cellOpenIn(f,x,y) && !dunBlocked(x+0.5f,y+0.5f,0.28f) && !seen[dIdx(x,y,f.w)])
                return false;
        return true;
    };
    if (!connected()) f.tiles = original;
    const std::vector<uint8_t> notched = f.tiles;
    // Each added cell touches the previous pass, so the weathered envelope
    // grows into connected alcoves instead of generating isolated islands.
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<uint8_t> next = f.tiles;
        for (int y = 3; y < f.h - 2; ++y) for (int x = 2; x < f.w - 2; ++x) {
            if (cellOpenIn(f, x, y) || (original[dIdx(x,y,f.w)] == DT_FLOOR &&
                                         notched[dIdx(x,y,f.w)] == DT_WALL)) continue;
            int cardinal = cellOpenIn(f,x-1,y) + cellOpenIn(f,x+1,y) +
                           cellOpenIn(f,x,y-1) + cellOpenIn(f,x,y+1);
            if (!cardinal) continue;
            int near = cardinal + cellOpenIn(f,x-1,y-1) + cellOpenIn(f,x+1,y-1) +
                       cellOpenIn(f,x-1,y+1) + cellOpenIn(f,x+1,y+1);
            // The coarse field makes bulges rather than single-pixel noise;
            // a finer field adds small, fractured outlines.
            unsigned coarse = hash2i(x / 3, y / 3, salt + pass * 97u) % 100u;
            unsigned fine = hash2i(x, y, salt + pass * 337u) % 100u;
            int threshold = (pass == 0 ? 52 : 24) + (near >= 4 ? 18 : 0);
            if ((int)((coarse * 2 + fine) / 3) < threshold)
                next[dIdx(x, y, f.w)] = DT_FLOOR;
        }
        f.tiles.swap(next);
    }

    // An old solid prop may stand at the mouth of a newly opened pocket.
    // Keep only new cells reachable with the same clearance as movement.
    std::vector<uint8_t> seen(f.tiles.size(), 0);
    std::vector<int> q{dIdx(f.entryTx, f.entryTy, f.w)};
    seen[q[0]] = 1;
    const int dirs[4][2] = {{1,0}, {-1,0}, {0,1}, {0,-1}};
    for (size_t i = 0; i < q.size(); ++i) {
        int x = q[i] % f.w, y = q[i] / f.w;
        for (const auto& dir : dirs) {
            int nx = x + dir[0], ny = y + dir[1];
            if (!cellOpenIn(f, nx, ny) || dunBlocked(nx + 0.5f, ny + 0.5f, 0.28f)) continue;
            int idx = dIdx(nx, ny, f.w);
            if (!seen[idx]) { seen[idx] = 1; q.push_back(idx); }
        }
    }
    for (size_t i = 0; i < f.tiles.size(); ++i)
        if (original[i] == DT_WALL && !seen[i]) f.tiles[i] = DT_WALL;

    // Natural caves may have traces of visitors, but not a room full of
    // tables and shelves. Removing these after placement does not alter IDs.
    f.props.erase(std::remove_if(f.props.begin(), f.props.end(), [](const DunProp& p) {
        return p.tex == DP_TABLE || p.tex == DP_LONGTABLE || p.tex == DP_STOOL ||
               p.tex == DP_SHELF || p.tex == DP_PLANT || p.tex == DP_PILLAR;
    }), f.props.end());

    // Rebuild wall lights against the expanded boundary, not the buried BSP
    // edges. Natural caverns are sparsely lit; the party carries a lantern.
    f.sconces.clear();
    for (int y = 1; y < f.h - 1; ++y) for (int x = 1; x < f.w - 1; ++x) {
        if (cellOpenIn(f, x, y) || !cellOpenIn(f, x, y + 1)) continue;
        if (hash2i(x, y, salt ^ 0x731u) % 37u == 0u)
            f.sconces.push_back({x, y});
    }

    // Lumps and dripstone sit at rock margins, where they frame passages
    // rather than block them. They are visual dressing, never collision.
    for (int y = 2; y < f.h - 2; ++y) for (int x = 2; x < f.w - 2; ++x) {
        if (!cellOpenIn(f, x, y)) continue;
        if (cellOpenIn(f,x-1,y) && cellOpenIn(f,x+1,y) &&
            cellOpenIn(f,x,y-1) && cellOpenIn(f,x,y+1)) continue;
        uint32_t h = hash2i(x, y, salt ^ 0xa121u);
        if (h % 13u != 0u) continue;
        auto close = [x,y](int px, int py) { return abs(x-px) <= 1 && abs(y-py) <= 1; };
        if (close(f.entryTx, f.entryTy) || (f.downTx >= 0 && close(f.downTx, f.downTy))) continue;
        bool reserved = false;
        for (const auto& c : f.chests) if (close(c.tx, c.ty)) { reserved = true; break; }
        for (const auto& m : f.mobAnchors) if (close(m.first, m.second)) { reserved = true; break; }
        if (reserved) continue;
        // Temperate caves favour dripstone and fallen rock; wet and icy
        // galleries also expose crystals. Large boulders are rarer.
        static const int dry[] = {0, 1, 4, 0, 1, 5};
        static const int wet[] = {0, 1, 2, 3, 2, 5};
        static const int crys[] = {2, 3, 2, 3, 0, 2};
        int choice = (int)((h >> 8) % 6u);
        int form = (D.theme == TH_CRYSTAL) ? crys[choice]
                 : (D.theme == TH_FROST || D.theme == TH_MIRE) ? wet[choice] : dry[choice];
        addProp(f, DP_CAVE_FORM0 + form, x, y, 0.5f, 0.5f);
    }
}

static DunLayout pickFloorLayout(int theme, uint32_t seed, int floor, bool startCavern) {
    if (startCavern) return (floor == 1) ? DL_SHRINE_GROTTO : DL_BSP_CLASSIC;
    uint32_t h = hash2i(floor * 17 + theme, (int)(seed & 0xffffu), seed ^ 0x4A70E7u);
    if (theme == TH_MINE) {
        static const DunLayout kM[4] = { DL_MINE_GALLERY, DL_MINE_GALLERY, DL_SUITE_WARREN, DL_BSP_CLASSIC };
        return kM[h % 4u];
    }
    if (theme == TH_SANCTUM) {
        static const DunLayout kS[5] = { DL_SUITE_WARREN, DL_TOWER_TIERS, DL_GRAND_HALL, DL_RING_CATACOMB, DL_TOWER_TIERS };
        return kS[h % 5u];
    }
    if (theme == TH_CRYPT || theme == TH_HEATH || theme == TH_SUNSCORCH) {
        static const DunLayout kC[5] = { DL_SUITE_WARREN, DL_TOWER_TIERS, DL_RING_CATACOMB, DL_GRAND_HALL, DL_BSP_CLASSIC };
        return kC[h % 5u];
    }
    if (theme == TH_CRYSTAL || theme == TH_VOLCANO || theme == TH_MIRE || theme == TH_FROST) {
        static const DunLayout kN[5] = { DL_SHRINE_GROTTO, DL_CAVERN_ORGANIC, DL_TOWER_TIERS, DL_SHRINE_GROTTO, DL_BSP_CLASSIC };
        return kN[h % 5u];
    }
    if (theme == TH_MOSSY || theme == TH_ROOTED) {
        static const DunLayout kG[4] = { DL_SHRINE_GROTTO, DL_CAVERN_ORGANIC, DL_BSP_CLASSIC, DL_SHRINE_GROTTO };
        return kG[h % 4u];
    }
    if (theme == TH_AMBER) {
        static const DunLayout kA[4] = { DL_SUITE_WARREN, DL_TOWER_TIERS, DL_SHRINE_GROTTO, DL_BSP_CLASSIC };
        return kA[h % 4u];
    }
    static const DunLayout kGen[8] = {
        DL_SUITE_WARREN, DL_TOWER_TIERS, DL_SHRINE_GROTTO, DL_BSP_CLASSIC,
        DL_GRAND_HALL, DL_RING_CATACOMB, DL_CAVERN_ORGANIC, DL_MINE_GALLERY
    };
    return kGen[h % 8u];
}

static void carveRectRoom(std::vector<uint8_t>& tiles, int w, int h, int x, int y, int rw, int rh,
                          std::vector<Room>& rooms) {
    x = std::max(2, std::min(w - 5, x));
    y = std::max(2, std::min(h - 5, y));
    rw = std::max(3, std::min(w - 2 - x, rw));
    rh = std::max(3, std::min(h - 2 - y, rh));
    for (int yy = y; yy < y + rh; ++yy)
        for (int xx = x; xx < x + rw; ++xx)
            tiles[dIdx(xx, yy, w)] = DT_FLOOR;
    rooms.push_back(Room{ x, y, rw, rh });
}

void generateFloor() {
    Rng rng(D.seed ^ (0x51f15eu * (uint32_t)(D.floor + 1)) ^ (D.startCavern ? 0xa11u : 0u));
    DunFloor f;
    f.w = 56; f.h = 40;
    f.tiles.assign((size_t)f.w * f.h, DT_WALL);

    DunLayout layout = pickFloorLayout(D.theme, D.seed, D.floor, D.startCavern);
    std::vector<Room> rooms;

    if (layout == DL_GRAND_HALL) {
        // Intimate Lufia II pillared crimson throne nave (14x10) ringed by 10-12 compact chambers!
        carveRectRoom(f.tiles, f.w, f.h, 21, 15, 14, 10, rooms);
        // Inner upper & lower ceremonial halls
        carveRectRoom(f.tiles, f.w, f.h, 23, 4,  10, 7,  rooms);
        carveRectRoom(f.tiles, f.w, f.h, 23, 29, 10, 7,  rooms);
        // Tight paired west wing chambers (2x3 packed suite)
        carveRectRoom(f.tiles, f.w, f.h, 4,  4,  8,  7,  rooms);
        carveRectRoom(f.tiles, f.w, f.h, 13, 4,  7,  6,  rooms);
        carveRectRoom(f.tiles, f.w, f.h, 4,  16, 8,  8,  rooms);
        carveRectRoom(f.tiles, f.w, f.h, 4,  29, 8,  7,  rooms);
        carveRectRoom(f.tiles, f.w, f.h, 13, 30, 7,  6,  rooms);
        // Tight paired east wing chambers
        carveRectRoom(f.tiles, f.w, f.h, 44, 4,  8,  7,  rooms);
        carveRectRoom(f.tiles, f.w, f.h, 36, 4,  7,  6,  rooms);
        carveRectRoom(f.tiles, f.w, f.h, 44, 16, 8,  8,  rooms);
        carveRectRoom(f.tiles, f.w, f.h, 44, 29, 8,  7,  rooms);
        carveRectRoom(f.tiles, f.w, f.h, 36, 30, 7,  6,  rooms);
        // Short crisp stone doorways & cross-aisles linking the suite!
        carveCorridor(f.tiles, f.w, f.h, 28, 7, 28, 32);
        carveCorridor(f.tiles, f.w, f.h, 8, 20, 48, 20);
        carveCorridor(f.tiles, f.w, f.h, 8, 7, 48, 7);
        carveCorridor(f.tiles, f.w, f.h, 8, 32, 48, 32);
        carveCorridor(f.tiles, f.w, f.h, 8, 7, 8, 32);
        carveCorridor(f.tiles, f.w, f.h, 48, 7, 48, 32);
        // 4 crisp stone throne piers flanking the central runner carpet
        for (int px : { 24, 31 }) for (int py : { 17, 22 }) {
            f.tiles[dIdx(px, py, f.w)] = DT_WALL;
        }
    } else if (layout == DL_SUITE_WARREN) {
        // Lufia II Castle Suite (Map 4): 13-15 tight rectangular stone rooms separated by CRISP
        // 3-tile thick 2-row perspective walls & clean orthogonal 2-tile doorways + crimson throne nave!
        carveRectRoom(f.tiles, f.w, f.h, 23, 14, 10, 12, rooms); // central runner nave (rooms[0])
        carveRectRoom(f.tiles, f.w, f.h, 23, 3,  10, 7,  rooms); // north throne chamber
        carveRectRoom(f.tiles, f.w, f.h, 23, 30, 10, 7,  rooms); // south entrance foyer
        static const int kColX[4] = { 3, 13, 36, 46 };
        static const int kRowY[4] = { 3, 12, 21, 30 };
        int gridIdx[4][4];
        for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) gridIdx[r][c] = -1;
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                if ((c == 0 || c == 3) && (r == 0 || r == 3) && rng.chance(30)) continue;
                gridIdx[r][c] = (int)rooms.size();
                carveRectRoom(f.tiles, f.w, f.h, kColX[c], kRowY[r], 7, 6, rooms);
            }
        }
        auto doorH = [&](int x0, int x1, int y) {
            for (int x = x0; x <= x1; ++x) {
                f.tiles[dIdx(x, y, f.w)] = DT_FLOOR;
                f.tiles[dIdx(x, y + 1, f.w)] = DT_FLOOR;
            }
        };
        auto doorV = [&](int x, int y0, int y1) {
            for (int y = y0; y <= y1; ++y) {
                f.tiles[dIdx(x, y, f.w)] = DT_FLOOR;
                f.tiles[dIdx(x + 1, y, f.w)] = DT_FLOOR;
            }
        };
        // Central royal runner doorways (north throne <-> nave <-> south foyer)
        doorV(27, 9, 14);
        doorV(27, 25, 30);
        // Clean orthogonal doorways linking wing columns & rows (preserving crisp 3-tile walls!)
        for (int r = 0; r < 4; ++r) {
            int dy = kRowY[r] + 2;
            if (gridIdx[r][0] >= 0 && gridIdx[r][1] >= 0) doorH(9, 13, dy);
            if (gridIdx[r][2] >= 0 && gridIdx[r][3] >= 0) doorH(42, 46, dy);
        }
        for (int c = 0; c < 4; ++c) {
            int dx = kColX[c] + 3;
            for (int r = 0; r < 3; ++r) {
                if (gridIdx[r][c] >= 0 && gridIdx[r + 1][c] >= 0 && (c == 1 || c == 2 || rng.chance(72)))
                    doorV(dx, kRowY[r] + 5, kRowY[r + 1]);
            }
        }
        // Tie inner columns (c=1, c=2) directly into north throne, central nave & south foyer!
        doorH(19, 23, 5);  doorH(32, 36, 5);
        doorH(19, 23, 15); doorH(32, 36, 15);
        doorH(19, 23, 23); doorH(32, 36, 23);
        doorH(19, 23, 32); doorH(32, 36, 32);
    } else if (layout == DL_TOWER_TIERS) {
        // Lufia II Checkered Tower Floor (Map 5): crisp symmetric stone wings separated by
        // 3-tile dark perspective walls, checkerboard boss chambers & recessed sapphire basins!
        carveRectRoom(f.tiles, f.w, f.h, 22, 15, 12, 10, rooms); // central sanctuary (rooms[0])
        carveRectRoom(f.tiles, f.w, f.h, 22, 4,  12, 7,  rooms); // north checkerboard altar dais
        carveRectRoom(f.tiles, f.w, f.h, 22, 29, 12, 7,  rooms); // south foyer
        // Symmetric west & east compact tower wings (clean 3-tile masonry gaps on all sides!)
        carveRectRoom(f.tiles, f.w, f.h, 11, 4,  8,  7,  rooms);
        carveRectRoom(f.tiles, f.w, f.h, 37, 4,  8,  7,  rooms);
        carveRectRoom(f.tiles, f.w, f.h, 3,  14, 9,  5,  rooms);
        carveRectRoom(f.tiles, f.w, f.h, 44, 14, 9,  5,  rooms);
        carveRectRoom(f.tiles, f.w, f.h, 3,  22, 9,  5,  rooms);
        carveRectRoom(f.tiles, f.w, f.h, 44, 22, 9,  5,  rooms);
        carveRectRoom(f.tiles, f.w, f.h, 11, 29, 8,  7,  rooms);
        carveRectRoom(f.tiles, f.w, f.h, 37, 29, 8,  7,  rooms);
        carveRectRoom(f.tiles, f.w, f.h, 14, 15, 5,  10, rooms); // west gallery
        carveRectRoom(f.tiles, f.w, f.h, 37, 15, 5,  10, rooms); // east gallery
        if (rng.chance(85)) {
            carveRectRoom(f.tiles, f.w, f.h, 3,  4,  5,  7, rooms);
            carveRectRoom(f.tiles, f.w, f.h, 48, 4,  5,  7, rooms);
        }
        auto doorH = [&](int x0, int x1, int y) {
            for (int x = x0; x <= x1; ++x) {
                f.tiles[dIdx(x, y, f.w)] = DT_FLOOR;
                f.tiles[dIdx(x, y + 1, f.w)] = DT_FLOOR;
            }
        };
        auto doorV = [&](int x, int y0, int y1) {
            for (int y = y0; y <= y1; ++y) {
                f.tiles[dIdx(x, y, f.w)] = DT_FLOOR;
                f.tiles[dIdx(x + 1, y, f.w)] = DT_FLOOR;
            }
        };
        doorV(27, 10, 15); doorV(27, 24, 29);
        doorH(18, 22, 19); doorH(33, 37, 19);
        doorH(18, 22, 7);  doorH(33, 37, 7);
        doorH(18, 22, 32); doorH(33, 37, 32);
        doorV(15, 10, 15); doorV(39, 10, 15);
        doorV(15, 24, 29); doorV(39, 24, 29);
        doorH(11, 14, 16); doorH(41, 44, 16);
        doorH(11, 14, 24); doorH(41, 44, 24);
        doorV(6,  18, 22); doorV(48, 18, 22);
        if (rooms.size() > 13) { doorH(7, 11, 7); doorH(44, 48, 7); }
    } else if (layout == DL_SHRINE_GROTTO) {
        // Lufia II Mossy Cave & Underground Shrine (Map 6): 11-13 tight interconnected grottoes
        // + a crisp paved northern stone shrine room linked by narrow winding passages!
        carveRectRoom(f.tiles, f.w, f.h, 22, 4, 12, 7, rooms); // carved stone upper shrine (rooms[0])
        int pockets = 10 + (int)(rng.next() % 3u);
        for (int p = 0; p < pockets; ++p) {
            // Distribute pockets evenly across 3 tight horizontal cavern bands so no huge voids form
            int band = p % 3;
            int col  = p / 3;
            int cx = 7 + col * 12 + (int)(rng.next() % 6u);
            if (cx > f.w - 8) cx = f.w - 8 - (int)(rng.next() % 5u);
            int cy = (band == 0 ? 13 : (band == 1 ? 22 : 31)) + (int)(rng.next() % 4u) - 1;
            int rx = 3 + (int)(rng.next() % 3u); // compact 6..10 tile wide grottoes!
            int ry = 2 + (int)(rng.next() % 3u); // compact 4..8 tile tall grottoes!
            for (int y = std::max(3, cy - ry - 1); y <= std::min(f.h - 4, cy + ry + 1); ++y) {
                for (int x = std::max(3, cx - rx - 1); x <= std::min(f.w - 4, cx + rx + 1); ++x) {
                    float nx = (float)(x - cx) / (float)rx;
                    float ny = (float)(y - cy) / (float)ry;
                    float jit = (float)(hash2i(x, y, D.seed ^ (uint32_t)(p * 71 + D.floor)) % 100u) * 0.004f;
                    if (nx * nx + ny * ny <= 1.04f - jit)
                        f.tiles[dIdx(x, y, f.w)] = DT_FLOOR;
                }
            }
            rooms.push_back(Room{ std::max(3, cx - rx + 1), std::max(3, cy - ry + 1),
                                  std::max(4, rx * 2 - 1), std::max(3, ry * 2 - 1) });
        }
        // Connect each grotto to its nearest earlier neighbor + upper stone shrine + 2 extra loop tunnels
        for (size_t i = 1; i < rooms.size(); ++i) {
            int ax, ay; roomCenter(rooms[i], ax, ay);
            size_t best = 0; int bestD = 9999;
            for (size_t j = 0; j < i; ++j) {
                int bx, by; roomCenter(rooms[j], bx, by);
                int d = std::abs(ax - bx) + std::abs(ay - by);
                if (d < bestD) { bestD = d; best = j; }
            }
            int bx, by; roomCenter(rooms[best], bx, by);
            carveCorridor(f.tiles, f.w, f.h, ax, ay, bx, by);
            if (i >= 3 && (i % 3 == 0)) {
                int cx, cy; roomCenter(rooms[i - 2], cx, cy);
                carveCorridor(f.tiles, f.w, f.h, ax, ay, cx, cy);
            }
        }
        // Also ensure direct stairway descent corridor from upper stone shrine
        carveCorridor(f.tiles, f.w, f.h, 27, 8, 27, 16);
    } else if (layout == DL_RING_CATACOMB) {
        // Tight perimeter catacomb ring packed with 11 compact vaults surrounding a fortified inner shrine!
        for (int x = 6; x <= 49; ++x) {
            for (int dy = 0; dy < 2; ++dy) {
                f.tiles[dIdx(x, 6 + dy, f.w)] = DT_FLOOR;
                f.tiles[dIdx(x, 32 + dy, f.w)] = DT_FLOOR;
            }
        }
        for (int y = 6; y <= 33; ++y) {
            for (int dx = 0; dx < 2; ++dx) {
                f.tiles[dIdx(6 + dx, y, f.w)] = DT_FLOOR;
                f.tiles[dIdx(48 + dx, y, f.w)] = DT_FLOOR;
            }
        }
        // Compact corner vaults, flank alcoves & central sanctuary (11 tight interconnected rooms!)
        carveRectRoom(f.tiles, f.w, f.h, 4,  4,  8,  7, rooms);
        carveRectRoom(f.tiles, f.w, f.h, 44, 4,  8,  7, rooms);
        carveRectRoom(f.tiles, f.w, f.h, 4,  29, 8,  7, rooms);
        carveRectRoom(f.tiles, f.w, f.h, 44, 29, 8,  7, rooms);
        carveRectRoom(f.tiles, f.w, f.h, 22, 15, 12, 10, rooms);
        carveRectRoom(f.tiles, f.w, f.h, 15, 4,  7,  6, rooms);
        carveRectRoom(f.tiles, f.w, f.h, 34, 4,  7,  6, rooms);
        carveRectRoom(f.tiles, f.w, f.h, 15, 30, 7,  6, rooms);
        carveRectRoom(f.tiles, f.w, f.h, 34, 30, 7,  6, rooms);
        carveRectRoom(f.tiles, f.w, f.h, 4,  17, 7,  6, rooms);
        carveRectRoom(f.tiles, f.w, f.h, 45, 17, 7,  6, rooms);
        // 4 cardinal causeways into the central shrine
        carveCorridor(f.tiles, f.w, f.h, 27, 7, 27, 32);
        carveCorridor(f.tiles, f.w, f.h, 7, 20, 48, 20);
        carveRectRoom(f.tiles, f.w, f.h, 24, 4,  8,  6, rooms);
        carveRectRoom(f.tiles, f.w, f.h, 24, 30, 8,  6, rooms);
    } else if (layout == DL_CAVERN_ORGANIC) {
        // Compact interconnected subterranean chambers (11-14 tight grottoes instead of giant blobs!)
        int pocketCount = 11 + (int)(rng.next() % 4u);
        for (int p = 0; p < pocketCount; ++p) {
            int cx = 7 + (int)(rng.next() % (uint32_t)(f.w - 14));
            int cy = 6 + (int)(rng.next() % (uint32_t)(f.h - 12));
            int rx = 3 + (int)(rng.next() % 3u);
            int ry = 2 + (int)(rng.next() % 3u);
            for (int y = std::max(3, cy - ry - 1); y <= std::min(f.h - 4, cy + ry + 1); ++y) {
                for (int x = std::max(3, cx - rx - 1); x <= std::min(f.w - 4, cx + rx + 1); ++x) {
                    float nx = (float)(x - cx) / (float)rx;
                    float ny = (float)(y - cy) / (float)ry;
                    float jitter = (float)(hash2i(x, y, D.seed ^ (uint32_t)(p * 97 + D.floor)) % 100u) * 0.0045f;
                    if (nx * nx + ny * ny <= 1.05f - jitter)
                        f.tiles[dIdx(x, y, f.w)] = DT_FLOOR;
                }
            }
            rooms.push_back(Room{ std::max(3, cx - rx / 2), std::max(3, cy - ry / 2),
                                  std::max(3, rx), std::max(3, ry) });
        }
        // Sort softly left-to-right for natural winding flow, then connect with broad tunnels
        std::sort(rooms.begin(), rooms.end(), [](const Room& a, const Room& b) { return a.x < b.x; });
        for (size_t i = 1; i < rooms.size(); ++i) {
            int ax, ay, bx, by;
            roomCenter(rooms[i - 1], ax, ay);
            roomCenter(rooms[i], bx, by);
            carveCorridor(f.tiles, f.w, f.h, ax, ay, bx, by);
            carveCorridor(f.tiles, f.w, f.h, ax, std::min(f.h - 4, ay + 1), bx, std::min(f.h - 4, by + 1));
        }
        if (rooms.size() >= 4) {
            int ax, ay, bx, by;
            roomCenter(rooms.front(), ax, ay);
            roomCenter(rooms[rooms.size() / 2], bx, by);
            carveCorridor(f.tiles, f.w, f.h, ax, ay, bx, by);
        }
    } else if (layout == DL_MINE_GALLERY) {
        // 3 long parallel timber-shored mine haulage drifts joined by staggered cross-cuts & ore bays!
        const int driftY[3] = { 9, 20, 31 };
        for (int d = 0; d < 3; ++d) {
            int y = driftY[d];
            for (int x = 5; x <= 50; ++x)
                for (int dy = -1; dy <= 1; ++dy)
                    f.tiles[dIdx(x, y + dy, f.w)] = DT_FLOOR;
            // Ore-pocket work bays along each drift
            for (int bx : { 8, 22, 36, 46 }) {
                if (d == 1 || rng.chance(78)) {
                    int by = y + ((rng.next() & 1u) ? -4 : 1);
                    carveRectRoom(f.tiles, f.w, f.h, bx - 3, by, 7, 6, rooms);
                }
            }
        }
        // Staggered vertical cross-cut shafts connecting drifts
        for (int cx : { 10, 26, 42 }) {
            int sx = cx + (int)(rng.next() % 5u) - 2;
            for (int y = driftY[0]; y <= driftY[2]; ++y) {
                f.tiles[dIdx(sx, y, f.w)] = DT_FLOOR;
                f.tiles[dIdx(sx + 1, y, f.w)] = DT_FLOOR;
            }
        }
    } else {
        bspCarve(rng, f.tiles, f.w, f.h, 1, 1, f.w - 2, f.h - 2, 0, rooms);
    }

    if (rooms.size() < 2) {                    // degenerate fallback: two halls + link
        rooms = { Room{ 4, 4, 12, 8 }, Room{ 34, 24, 14, 9 } };
        f.tiles.assign((size_t)f.w * f.h, DT_WALL);
        for (auto& r : rooms)
            for (int yy = r.y; yy < r.y + r.h; yy++)
                for (int xx = r.x; xx < r.x + r.w; xx++)
                    f.tiles[dIdx(xx, yy, f.w)] = DT_FLOOR;
        carveCorridor(f.tiles, f.w, f.h, 10, 8, 41, 28);
    }

    if (layout == DL_BSP_CLASSIC) {
        // Connect sibling rooms in BSP order (tree connectivity), then punch loops.
        for (size_t i = 1; i < rooms.size(); i++) {
            int ax, ay, bx, by;
            roomCenter(rooms[i - 1], ax, ay);
            roomCenter(rooms[i], bx, by);
            carveCorridor(f.tiles, f.w, f.h, ax, ay, bx, by);
        }
        int loops = 1 + (int)(rng.next() % 3u);
        if (D.theme == TH_MIRE || D.theme == TH_VOLCANO) loops = 2 + (int)(rng.next() % 2u);
        else if (D.theme == TH_CRYPT) loops = 1 + (int)(rng.next() % 2u);
        else if (D.theme == TH_FROST) loops = std::max(1, loops - (rng.chance(50)?1:0));
        for (int i = 0; i < loops && rooms.size() > 3; i++) {
            int a = (int)(rng.next() % (uint32_t)rooms.size());
            int b = (a + 1 + (int)(rng.next() % (uint32_t)(rooms.size() - 1))) % (int)rooms.size();
            int ax, ay, bx, by;
            roomCenter(rooms[a], ax, ay);
            roomCenter(rooms[b], bx, by);
            if (abs(ax - bx) + abs(ay - by) > 14)
                carveCorridor(f.tiles, f.w, f.h, ax, ay, bx, by);
        }
    }

    // Entry = room nearest the south-west; stairs-down = farthest floor walk
    // from the entry (BFS), so the descent is always a proper journey.
    int entryRoom = 0;
    int bestScore = 1 << 30;
    for (int i = 0; i < (int)rooms.size(); i++) {
        int cx, cy; roomCenter(rooms[i], cx, cy);
        int score = (cx - 6) * (cx - 6) + (cy - (f.h - 6)) * (cy - (f.h - 6));
        if (score < bestScore) { bestScore = score; entryRoom = i; }
    }
    int ex, ey;
    roomCenter(rooms[entryRoom], ex, ey);
    f.entryTx = ex; f.entryTy = ey;

    std::vector<int> dist((size_t)f.w * f.h, -1);
    std::vector<int> queue;
    queue.push_back(dIdx(ex, ey, f.w));
    dist[dIdx(ex, ey, f.w)] = 0;
    int farIdx = dIdx(ex, ey, f.w);
    const int dirs[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    for (size_t qi = 0; qi < queue.size(); qi++) {
        int idx = queue[qi];
        int x = idx % f.w, y = idx / f.w;
        if (dist[idx] > dist[farIdx]) farIdx = idx;
        for (auto& d : dirs) {
            int nx = x + d[0], ny = y + d[1];
            if (!cellOpenIn(f, nx, ny)) continue;
            int nidx = dIdx(nx, ny, f.w);
            if (dist[nidx] >= 0) continue;
            dist[nidx] = dist[idx] + 1;
            queue.push_back(nidx);
        }
    }
    // Unreachable floor (shouldn't happen with BSP) becomes wall.
    for (int i = 0; i < (int)dist.size(); i++)
        if (f.tiles[i] == DT_FLOOR && dist[i] < 0) f.tiles[i] = DT_WALL;

    if (D.floor < D.floors - 1) {
        f.downTx = farIdx % f.w;
        f.downTy = farIdx / f.w;
    }

    D.F = std::move(f);                        // helpers below read D.F
    DunFloor& F = D.F;

    // --- wall sconces: torches on wall cells that face the floor (never block)
    // sconce density is theme-tinted: mire glows more, frost glints, heath is sparser
    int sconceMod = 9;
    if (D.theme == TH_MIRE) sconceMod = 7;
    else if (D.theme == TH_FROST) sconceMod = 8;
    else if (D.theme == TH_HEATH) sconceMod = 10;
    else if (D.theme == TH_SUNSCORCH) sconceMod = 11;
    for (int y = 1; y < F.h - 1; y++) {
        for (int x = 1; x < F.w - 1; x++) {
            if (F.tiles[dIdx(x, y, F.w)] != DT_WALL) continue;
            bool faceFloor = cellOpen(x, y + 1) || cellOpen(x + 1, y) || cellOpen(x - 1, y);
            if (!faceFloor) continue;
            if (hash2i(x, y, D.seed ^ ((uint32_t)D.floor * 131u)) % (uint32_t)sconceMod == 0u)
                F.sconces.push_back({ x, y });
        }
    }
    // theme-specific accent: frost gets crystal shards, mire gets reed tufts along watery seams
    if (D.theme == TH_FROST || D.theme == TH_MIRE || D.theme == TH_SUNSCORCH) {
        for (int y = 1; y < F.h - 1; y++) for (int x = 1; x < F.w - 1; x++) {
            if (!cellOpen(x, y)) continue;
            if ((hash2i(x, y, D.seed ^ 0xA5u) % 64u) != 0u) continue;
            if (D.theme == TH_FROST) addProp(F, DP_CRYSTAL, x, y, 0.6f, 0.55f);
            else if (D.theme == TH_MIRE && rng.chance(60)) addProp(F, DP_REEDS, x, y, 0.7f, 0.45f);
            else if (D.theme == TH_SUNSCORCH && rng.chance(50)) addProp(F, DP_BOULDER, x, y, 0.7f, 0.5f);
        }
    }

    // --- room dressing (some empty, some hoarded, treasure off the main path)
    for (int ri = 0; ri < (int)rooms.size(); ri++) {
        const Room& r = rooms[ri];
        if (ri == entryRoom) continue;
        int roll = (int)(rng.next() % 6u);
        int cx, cy; roomCenter(r, cx, cy);
        if (roll <= 1) {
            if (rng.chance(70)) {              // empty chamber: quiet dressing — theme picks the clutter
                int tex = pickThemeQuietProp(rng);
                int px_ = rng.range(r.x, r.x + r.w - 1);
                int py_ = rng.range(r.y, r.y + r.h - 1);
                if (!(px_ == cx && py_ == cy)) addProp(F, tex, px_, py_);
            }
        } else if (roll <= 3) {
            int count = rng.range(1, 3);       // stores & furniture — theme stock
            for (int i = 0; i < count; i++) {
                int tex = pickThemeFurnProp(rng);
                int px_ = rng.range(r.x, r.x + r.w - 1);
                int py_ = rng.range(r.y, r.y + r.h - 1);
                if (px_ == cx && py_ == cy) continue;
                addProp(F, tex, px_, py_);
            }
        } else {                               // guarded hall
            // Crypt themed halls keep true pillared colonnades; others improvise
            bool pillarTheme = (D.theme == TH_CRYPT || D.theme == TH_HEATH || D.theme == TH_AMBER || D.theme == TH_SANCTUM || D.theme == TH_CRYSTAL);
            if (pillarTheme && r.w >= 7 && r.h >= 5) {
                addProp(F, DP_PILLAR, r.x + 1, r.y + 1);
                addProp(F, DP_PILLAR, r.x + r.w - 2, r.y + 1);
                if (r.h >= 6) {
                    addProp(F, DP_PILLAR, r.x + 1, r.y + r.h - 2);
                    addProp(F, DP_PILLAR, r.x + r.w - 2, r.y + r.h - 2);
                }
            } else if (r.w >= 6 && r.h >= 5) {
                // alternate theme dressing: boulders for heath, crystal for frost, etc.
                if (D.theme == TH_FROST) {
                    addProp(F, DP_CRYSTAL, r.x+1, r.y+1, 0.7f, 0.6f);
                    addProp(F, DP_CRYSTAL, r.x+r.w-2, r.y+1, 0.7f, 0.6f);
                } else if (D.theme == TH_SUNSCORCH) {
                    addProp(F, DP_URN, r.x+1, r.y+1);
                    addProp(F, DP_URN, r.x+r.w-2, r.y+1);
                } else if (D.theme == TH_HEATH) {
                    addProp(F, DP_BOULDER, r.x+1, r.y+1, 0.7f, 0.55f);
                    addProp(F, DP_BOULDER, r.x+r.w-2, r.y+1, 0.7f, 0.55f);
                } else if (r.w >= 7 && r.h >= 5) {
                    addProp(F, DP_PILLAR, r.x + 1, r.y + 1);
                    addProp(F, DP_PILLAR, r.x + r.w - 2, r.y + 1);
                }
            }
            if (rng.chance(55)) {
                int px_ = rng.range(r.x, r.x + r.w - 1);
                int py_ = rng.range(r.y, r.y + r.h - 1);
                if (!(px_ == cx && py_ == cy)) {
                    int vaultTex = pickThemeVaultProp(rng);
                    addProp(F, vaultTex, px_, py_, 1.3f, 0.9f);
                }
            }
        }
    }

    // Validate the dressed floor using the SAME body clearance as movement.
    // If a furnishing cuts a route, remove it; scenery must never gate stairs
    // or the quest vault. The geometry and decisions remain seed-only.
    auto allFloorReachable = [&]() {
        std::vector<uint8_t> seen(F.tiles.size(), 0);
        std::vector<int> q{dIdx(F.entryTx, F.entryTy, F.w)};
        seen[q.front()] = 1;
        for (size_t i = 0; i < q.size(); ++i) {
            int x = q[i] % F.w, y = q[i] / F.w;
            for (const auto& dir : dirs) {
                int nx = x + dir[0], ny = y + dir[1];
                if (!cellOpen(nx, ny) || dunBlocked(nx + 0.5f, ny + 0.5f, 0.28f)) continue;
                int idx = dIdx(nx, ny, F.w);
                if (!seen[idx]) { seen[idx] = 1; q.push_back(idx); }
            }
        }
        for (int y = 0; y < F.h; ++y)
            for (int x = 0; x < F.w; ++x)
                if (cellOpen(x, y) && !dunBlocked(x + 0.5f, y + 0.5f, 0.28f) &&
                    !seen[dIdx(x, y, F.w)]) return false;
        return true;
    };
    while (!allFloorReachable()) {
        auto it = std::find_if(F.props.rbegin(), F.props.rend(),
                               [](const DunProp& p) { return p.solid; });
        if (it == F.props.rend()) break;
        F.props.erase(std::next(it).base());
    }
    // The farthest tile is a reserved objective, even on the vault floor.
    int objectiveX = farIdx % F.w, objectiveY = farIdx / F.w;
    F.props.erase(std::remove_if(F.props.begin(), F.props.end(), [&](const DunProp& p) {
        return p.solid && fabsf(p.x - (objectiveX + 0.5f)) < p.w * 0.45f + 0.28f &&
               fabsf(p.y - (objectiveY + 0.5f)) < p.h * 0.42f + 0.28f;
    }), F.props.end());

    // --- treasure: dead ends first (best rewards off the beaten path)
    std::vector<std::pair<int, int>> deadEnds;
    for (int y = 1; y < F.h - 1; y++) {
        for (int x = 1; x < F.w - 1; x++) {
            if (!cellOpen(x, y)) continue;
            int open = 0;
            if (cellOpen(x + 1, y)) open++;
            if (cellOpen(x - 1, y)) open++;
            if (cellOpen(x, y + 1)) open++;
            if (cellOpen(x, y - 1)) open++;
            if (open == 1) deadEnds.push_back({ x, y });
        }
    }
    int chestTarget = 3 + (D.floor > 0 ? 1 : 0) + (int)(rng.next() % 2u);
    if (D.floor == D.floors - 1) chestTarget += 1;
    auto placeChest = [&](int tx, int ty, bool vault) {
        if (!cellOpen(tx, ty)) return;
        if (tx == F.entryTx && ty == F.entryTy) return;
        if (tx == F.downTx && ty == F.downTy) return;
        for (auto& c : F.chests) if (c.tx == tx && c.ty == ty) return;
        for (auto& p : F.props) if ((int)(p.x - 0.5f) == tx && (int)(p.y - 0.5f) == ty && p.solid) return;
        // Always consume the same three draws — layout never follows inventory.
        bool gilRoll = rng.chance(vault ? 20 : 34);
        bool amtRoll = rng.chance(30);
        uint32_t pick = rng.next() & 0xffu;
        bool starEligible = vault && D.startCavern && D.floor == D.floors - 1 &&
                            itemCount(IT_STAR_METAL) == 0 &&
                            g.quests[QUEST_DEEP].progress == 0;
        DunChest c;
        c.tx = tx; c.ty = ty;
        c.item = -1; c.amount = 1; c.gil = 0;
        if (!starEligible && gilRoll) {
            c.gil = (vault ? 160 : 30) + D.floor * 40 + (int)(pick % 60u);
        } else {
            c.item = starEligible ? IT_STAR_METAL : rollDungeonLoot(pick, vault);
            c.amount = (itemDef(c.item).kind == IK_CONSUMABLE && amtRoll) ? 2 : 1;
        }
        c.id = chestIdAt(tx, ty, D.floor);
        F.chests.push_back(c);
    };

    // The deep vault on the final floor claims the farthest chamber FIRST,
    // so the story treasure can never be crowded out of its own hoard.
    int guard = 0;
    int placedMobs = 0;
    std::unordered_set<uint64_t> mobSites;
    if (D.floor == D.floors - 1) {
        int vx = F.entryTx, vy = F.entryTy;
        int farDist = -1;
        for (int y = 1; y < F.h - 1; y++)
            for (int x = 1; x < F.w - 1; x++) {
                int idx = dIdx(x, y, F.w);
                if (dist[idx] > farDist && cellOpen(x, y) &&
                    !(x == F.entryTx && y == F.entryTy)) {
                    farDist = dist[idx]; vx = x; vy = y;
                }
            }
        placeChest(vx, vy, true);
        if (F.chests.empty()) {
            // A furnished farthest cell can reject the reserved vault. Clear
            // only the conflicting solids and retry; its coordinate and ID do
            // not change, and no new random draws are consumed on rejection.
            F.props.erase(std::remove_if(F.props.begin(), F.props.end(), [&](const DunProp& p) {
                return p.solid && fabsf(p.x - (vx + 0.5f)) < p.w * 0.45f + 0.28f &&
                       fabsf(p.y - (vy + 0.5f)) < p.h * 0.42f + 0.28f;
            }), F.props.end());
            placeChest(vx, vy, true);
        }
        if (!F.chests.empty()) {
            F.vaultTx = vx; F.vaultTy = vy; F.vaultId = F.chests.back().id;
            F.guardianId = mobIdAt(vx, vy, D.floor, 777);
            if (D.startCavern && !g.hasWaystone && g.openedChests.count(F.vaultId)) {
                // A pre-range save may already have opened this very vault.
                g.hasWaystone = true;
                pushToast("Your old Hollow Tunnel clearance opens the passes.");
            }
        }
        for (int k = 0; k < 2; k++) {          // two guards for the hoard
            int gx = vx + (k == 0 ? -1 : 1), gy = vy + 1;
            if (!cellOpen(gx, gy)) { gx = vx; gy = vy - 1; }
            if (!cellOpen(gx, gy) || dunBlocked(gx + 0.5f, gy + 0.5f, 0.28f)) continue;
            // Draw first, then consult the kill log — a dead guard must not
            // shift the rng stream the rest of the floor is built from.
            EnemyKind kind = pickDungeonEnemy(rng, D.zoneBase + D.floor + 1);
            float phase = rng.f() * 6.28f;
            ++placedMobs;
            F.mobAnchors.push_back({gx, gy});
            if (g.defeatedMonsters.count(mobIdAt(gx, gy, D.floor, 90 + k))) continue;
            DunMob m;
            m.id = mobIdAt(gx, gy, D.floor, 90 + k);
            m.kind = kind;
            m.x = m.ax = gx + 0.5f; m.y = m.ay = gy + 0.5f;
            m.phase = phase;
            F.mobs.push_back(m);
        }
    }

    for (auto& de : deadEnds) {                // dead-end hoards
        if ((int)F.chests.size() >= chestTarget) break;
        if (rng.chance(65)) placeChest(de.first, de.second, false);
    }
    while ((int)F.chests.size() < chestTarget && guard++ < 40) {
        const Room& r = rooms[(int)(rng.next() % (uint32_t)rooms.size())];
        placeChest(rng.range(r.x, r.x + r.w - 1), rng.range(r.y, r.y + r.h - 1), false);
    }

    // --- roaming inhabitants — theme nudges density: crypt/frost a touch lonelier, mire busier
    int mobCount = std::min(3 + D.floor, 6);
    if (D.theme == TH_MIRE) mobCount = std::min(4 + D.floor, 7);
    else if (D.theme == TH_FROST) mobCount = std::max(2, std::min(2 + D.floor, 5));
    else if (D.theme == TH_HEATH) mobCount = std::min(4 + D.floor, 7);
    else if (D.theme == TH_CRYPT) mobCount = std::min(3 + D.floor, 6);
    mobCount *= 2;
    guard = 0;
    while (placedMobs < mobCount && guard++ < 180) {
        const Room& r = rooms[(int)(rng.next() % (uint32_t)rooms.size())];
        int mx = rng.range(r.x, r.x + r.w - 1);
        int my = rng.range(r.y, r.y + r.h - 1);
        if (!cellOpen(mx, my) || dunBlocked(mx + 0.5f, my + 0.5f, 0.28f)) continue;
        if (mx == F.entryTx && my == F.entryTy) continue;
        if (mx == F.downTx && my == F.downTy) continue;
        int ddx = mx - F.entryTx, ddy = my - F.entryTy;
        // Never inside the entry screen: the view radius is ~8 tiles, so a
        // resident must sit 10+ tiles out — always seen before it is reached.
        if (ddx * ddx + ddy * ddy < 100) continue;
        bool onChest = false;
        for (auto& c : F.chests) if (c.tx == mx && c.ty == my) onChest = true;
        if (onChest) continue;
        // Full draws before the kill-log check so visits stay aligned.
        EnemyKind kind = pickDungeonEnemy(rng, D.zoneBase + D.floor);
        float phase = rng.f() * 6.28f;
        uint64_t id = mobIdAt(mx, my, D.floor, 0);
        if (!mobSites.insert(id).second) continue;
        ++placedMobs;
        F.mobAnchors.push_back({mx, my});
        if (g.defeatedMonsters.count(id)) continue;
        DunMob m;
        m.id = id;
        m.kind = kind;
        m.x = m.ax = mx + 0.5f; m.y = m.ay = my + 0.5f;
        m.phase = phase;
        F.mobs.push_back(m);
    }

    // Keep architectural castle/tower suites razor-sharp 90-degree masonry (Lufia II Maps 4 & 5);
    // weather caves, grottos, mines & organic catacombs naturally (Map 6)!
    if (layout != DL_SUITE_WARREN && layout != DL_TOWER_TIERS && layout != DL_GRAND_HALL) {
        weatherCavern(F);
    }

    // On the last floor the seed puts two rune stones on reachable branches.
    // This is a separate hash stream: adding a puzzle must not move any old
    // chest, guard, stair or persistent ID. A switch never blocks movement.
    if (F.vaultTx >= 0) {
        for (int rune = 0; rune < 2; ++rune) {
            int bestX = -1, bestY = -1;
            uint32_t bestScore = 0;
            // Prefer separated side branches; on an unusually small floor,
            // relax spacing rather than leave a required switch unplaceable.
            for (int relaxed = 0; relaxed < 2 && bestX < 0; ++relaxed) {
                for (int y = 1; y < F.h - 1; ++y) for (int x = 1; x < F.w - 1; ++x) {
                    int index = dIdx(x, y, F.w);
                    if (dist[index] < (relaxed ? 2 : 7) || !cellOpen(x, y) ||
                        dunBlocked(x + 0.5f, y + 0.5f, 0.28f)) continue;
                    if (abs(x - F.vaultTx) + abs(y - F.vaultTy) < (relaxed ? 3 : 5)) continue;
                    bool reserved = false;
                    for (const auto& c : F.chests)
                        if (abs(x - c.tx) + abs(y - c.ty) < (relaxed ? 2 : 4)) reserved = true;
                    for (const auto& m : F.mobAnchors)
                        if (abs(x - m.first) + abs(y - m.second) < (relaxed ? 1 : 3)) reserved = true;
                    for (const auto& r : F.runes)
                        if (abs(x - r.first) + abs(y - r.second) < (relaxed ? 3 : 10)) reserved = true;
                    if (reserved) continue;
                    uint32_t score = hash2i(x, y, D.seed ^ (0xb719u + (uint32_t)rune * 0x73a1u));
                    if (bestX < 0 || score > bestScore) { bestX = x; bestY = y; bestScore = score; }
                }
            }
            if (bestX >= 0) F.runes.push_back({bestX, bestY});
        }
    }

    // --- SNES visual architecture pass (independent deterministic hash stream):
    //     subterranean water/lava/abyss channels with wooden bridges, lush moss beds,
    //     glossy ice patches, ornate crimson shrine carpets, and 2-row perspective walls!
    F.surf.assign((size_t)F.w * (size_t)F.h, DS_NONE);
    {
        auto sAt = [&](int x, int y) -> uint8_t& { return F.surf[dIdx(x, y, F.w)]; };
        uint32_t vsalt = D.seed ^ ((uint32_t)(D.floor + 1) * 0x9E3779B9u) ^ 0xD046E04u;

        // 1. Subterranean water / lava / abyss chasm stream meandering horizontally or vertically.
        //    Carves dramatic glowing basins into wall bays & spans every crossed floor cell with
        //    a crisp walkable wooden plank bridge (100% preserving reachability & save IDs!).
        bool horizStream = ((vsalt & 1u) == 0u);
        int streamCount = (D.theme == TH_MIRE || D.theme == TH_MOSSY || D.theme == TH_VOLCANO) ? 2 : 1;
        bool isMasonrySuite = (layout == DL_SUITE_WARREN || layout == DL_TOWER_TIERS || layout == DL_GRAND_HALL);
        if (D.theme == TH_MINE || isMasonrySuite) streamCount = 0; // Keep castle/tower masonry crisp & architectural!
        for (int si = 0; si < streamCount; ++si) {
            uint32_t sh = vsalt ^ ((uint32_t)si * 0x517CC1B7u);
            if (horizStream) {
                int baseY = 8 + (int)(sh % (uint32_t)std::max(1, F.h - 16));
                for (int x = 2; x < F.w - 2; ++x) {
                    int wy = baseY + (int)std::round(std::sin((float)x * 0.19f + (float)(sh & 31u)) * 2.4f);
                    for (int dy = 0; dy <= 1; ++dy) {
                        int y = wy + dy;
                        if (y < 3 || y >= F.h - 2) continue;
                        if (F.tiles[dIdx(x, y, F.w)] == DT_FLOOR) {
                            sAt(x, y) = DS_BRIDGE;
                        } else {
                            // Only reveal basin near walkable dungeon areas so void stays clean
                            bool nearFloor = false;
                            for (int ny = -4; ny <= 4 && !nearFloor; ++ny)
                                for (int nx = -4; nx <= 4 && !nearFloor; ++nx)
                                    if (cellOpen(x + nx, y + ny)) nearFloor = true;
                            if (nearFloor) sAt(x, y) = DS_HAZARD;
                        }
                    }
                }
            } else {
                int baseX = 10 + (int)(sh % (uint32_t)std::max(1, F.w - 20));
                for (int y = 3; y < F.h - 2; ++y) {
                    int wx = baseX + (int)std::round(std::sin((float)y * 0.21f + (float)(sh & 31u)) * 2.6f);
                    for (int dx = 0; dx <= 1; ++dx) {
                        int x = wx + dx;
                        if (x < 2 || x >= F.w - 2) continue;
                        if (F.tiles[dIdx(x, y, F.w)] == DT_FLOOR) {
                            sAt(x, y) = DS_BRIDGE;
                        } else {
                            bool nearFloor = false;
                            for (int ny = -4; ny <= 4 && !nearFloor; ++ny)
                                for (int nx = -4; nx <= 4 && !nearFloor; ++nx)
                                    if (cellOpen(x + nx, y + ny)) nearFloor = true;
                            if (nearFloor) sAt(x, y) = DS_HAZARD;
                        }
                    }
                }
            }
            horizStream = !horizStream;
        }

        // 2. Scenic side alcove water/lava pools tucked next to wider chambers (skip on crisp masonry suites!)
        for (const Room& r : rooms) {
            if (isMasonrySuite) break;
            uint32_t rh = hash2i(r.x, r.y, vsalt ^ 0x7711u);
            if ((rh % 3u) != 0u) continue;
            int px = (rh & 4u) ? (r.x - 3) : (r.x + r.w + 1);
            int py = r.y + r.h / 2 - 1;
            for (int dy = 0; dy < 3; ++dy) {
                for (int dx = 0; dx < 3; ++dx) {
                    int x = px + dx, y = py + dy;
                    if (x >= 2 && y >= 3 && x < F.w - 2 && y < F.h - 2 &&
                        F.tiles[dIdx(x, y, F.w)] == DT_WALL) {
                        sAt(x, y) = DS_HAZARD;
                    }
                }
            }
        }

        // 3. Lush 47-mask moss patches (or glossy blue ice sheets in frost caverns)
        //    Keep architectural castle/tower suites crisp stone & marble (Maps 4 & 5)!
        bool wantMoss = !isMasonrySuite && (D.theme == TH_MOSSY || D.theme == TH_ROOTED || D.theme == TH_MIRE || D.theme == TH_HEATH);
        bool wantIce = (D.theme == TH_FROST);
        if (wantMoss || wantIce) {
            for (int y = 2; y < F.h - 2; ++y) {
                for (int x = 2; x < F.w - 2; ++x) {
                    if (F.tiles[dIdx(x, y, F.w)] != DT_FLOOR || sAt(x, y) != DS_NONE) continue;
                    uint32_t mh = hash2i(x / 2, y / 2, vsalt ^ 0x4055u);
                    if ((mh % (D.theme == TH_MIRE ? 3u : 5u)) == 0u) {
                        sAt(x, y) = wantIce ? DS_ICE : DS_MOSS;
                    }
                }
            }
            // Also feather moss near chamber walls for natural dampness
            for (int y = 2; y < F.h - 2; ++y) {
                for (int x = 2; x < F.w - 2; ++x) {
                    if (F.tiles[dIdx(x, y, F.w)] != DT_FLOOR || sAt(x, y) != DS_NONE) continue;
                    bool adjWall = !cellOpen(x, y - 1) || !cellOpen(x - 1, y) || !cellOpen(x + 1, y);
                    if (adjWall && (hash2i(x, y, vsalt ^ 0x33u) % 4u) == 0u) {
                        sAt(x, y) = wantIce ? DS_ICE : DS_MOSS;
                    }
                }
            }
        }

        // 4. Prune dry boardwalks: keep DS_BRIDGE only where it spans close to visible DS_HAZARD!
        std::vector<uint8_t> keepBridge(F.surf.size(), 0);
        for (int y = 1; y < F.h - 1; ++y) {
            for (int x = 1; x < F.w - 1; ++x) {
                if (sAt(x, y) != DS_BRIDGE) continue;
                bool nearHaz = false;
                for (int dy = -3; dy <= 3 && !nearHaz; ++dy)
                    for (int dx = -3; dx <= 3 && !nearHaz; ++dx)
                        if (inBounds(x + dx, y + dy) && sAt(x + dx, y + dy) == DS_HAZARD)
                            nearHaz = true;
                if (nearHaz) keepBridge[dIdx(x, y, F.w)] = 1;
            }
        }
        for (size_t i = 0; i < F.surf.size(); ++i)
            if (F.surf[i] == DS_BRIDGE && !keepBridge[i]) F.surf[i] = DS_NONE;

        // 5. Ornate gold-trimmed crimson shrine carpets around entry, stairs down & guardian vault!
        auto paintCarpet = [&](int cx, int cy, int rx, int ry) {
            for (int y = cy - ry; y <= cy + ry; ++y) {
                for (int x = cx - rx; x <= cx + rx; ++x) {
                    if (x >= 1 && y >= 1 && x < F.w - 1 && y < F.h - 1 &&
                        F.tiles[dIdx(x, y, F.w)] == DT_FLOOR && sAt(x, y) != DS_BRIDGE) {
                        sAt(x, y) = DS_CARPET;
                    }
                }
            }
        };
        if ((D.theme == TH_SANCTUM || D.theme == TH_CRYPT || D.theme == TH_HEATH ||
             layout == DL_SUITE_WARREN || layout == DL_GRAND_HALL) && !rooms.empty()) {
            // Grand Lufia II crimson gold-trimmed runner carpets inside central throne naves!
            const Room& mainR = rooms[0];
            int mcx, mcy; roomCenter(mainR, mcx, mcy);
            paintCarpet(mcx, mcy, std::max(1, std::min(3, mainR.w / 2 - 2)), std::max(2, mainR.h / 2 - 1));
            // Vertical royal runner linking north & south ceremonial halls (Map 4 feel!)
            if (layout == DL_SUITE_WARREN || layout == DL_GRAND_HALL) {
                for (int y = 5; y <= F.h - 6; ++y) {
                    for (int dx = 0; dx <= 1; ++dx) {
                        int x = 27 + dx;
                        if (F.tiles[dIdx(x, y, F.w)] == DT_FLOOR && sAt(x, y) != DS_BRIDGE)
                            sAt(x, y) = DS_CARPET;
                    }
                }
            }
        }
        // Lufia II marble/slate checkerboard inlays (Map 5 tower floors, boss vaults & sanctums!)
        if (layout == DL_TOWER_TIERS || layout == DL_SUITE_WARREN ||
            D.theme == TH_SANCTUM || D.theme == TH_CRYSTAL) {
            auto paintChecker = [&](const Room& r) {
                for (int y = r.y + 1; y < r.y + r.h - 1; ++y)
                    for (int x = r.x + 1; x < r.x + r.w - 1; ++x)
                        if (inBounds(x, y) && F.tiles[dIdx(x, y, F.w)] == DT_FLOOR &&
                            sAt(x, y) == DS_NONE)
                            sAt(x, y) = DS_CHECKER;
            };
            if (layout == DL_TOWER_TIERS) {
                for (size_t ri = 0; ri < rooms.size(); ++ri)
                    if (ri <= 2 || (ri % 3 == 0)) paintChecker(rooms[ri]);
            } else if (!rooms.empty()) {
                paintChecker(rooms[0]);
                if (rooms.size() > 2 && layout == DL_SUITE_WARREN)
                    paintChecker(rooms.back());
            }
        }
        // Compact recessed sapphire/abyss water basins centered inside wider tower/sanctum rooms
        // (Map 5 signature! Strictly preserves >= 2 walkable floor tiles around all 4 sides.)
        if (layout == DL_TOWER_TIERS || (layout == DL_SUITE_WARREN && (D.floor & 1))) {
            auto tileBusy = [&](int x, int y) {
                if ((x == F.entryTx && y == F.entryTy) || (x == F.downTx && y == F.downTy) ||
                    (x == F.vaultTx && y == F.vaultTy)) return true;
                for (const auto& c : F.chests) if (c.tx == x && c.ty == y) return true;
                for (const auto& rn : F.runes) if (rn.first == x && rn.second == y) return true;
                for (const auto& ma : F.mobAnchors) if (ma.first == x && ma.second == y) return true;
                for (const auto& m : F.mobs) if ((int)m.x == x && (int)m.y == y) return true;
                for (const auto& p : F.props) if ((int)p.x == x && (int)p.y == y) return true;
                return false;
            };
            int carvedPools = 0;
            for (size_t ri = 0; ri < rooms.size() && carvedPools < 3; ++ri) {
                const Room& r = rooms[ri];
                if (r.w < 9 || r.h < 7) continue;
                int bx0 = r.x + r.w / 2 - 1;
                int by0 = r.y + r.h / 2 - 1;
                int bx1 = bx0 + ((r.w >= 11) ? 2 : 1);
                int by1 = by0 + 1;
                bool ok = true;
                for (int y = by0 - 2; y <= by1 + 2 && ok; ++y) {
                    for (int x = bx0 - 2; x <= bx1 + 2 && ok; ++x) {
                        if (!inBounds(x, y) || F.tiles[dIdx(x, y, F.w)] != DT_FLOOR) ok = false;
                        if (x >= bx0 - 1 && x <= bx1 + 1 && y >= by0 - 1 && y <= by1 + 1 && tileBusy(x, y))
                            ok = false;
                    }
                }
                if (!ok) continue;
                for (int y = by0; y <= by1; ++y)
                    for (int x = bx0; x <= bx1; ++x) {
                        F.tiles[dIdx(x, y, F.w)] = DT_WALL;
                        sAt(x, y) = DS_HAZARD;
                    }
                ++carvedPools;
            }
        }
        // Scenic winding underground stream + plank bridges inside DL_SHRINE_GROTTO (Map 6!)
        if (layout == DL_SHRINE_GROTTO) {
            int sy = 19 + (int)((D.seed >> 4) % 5u) - 2;
            for (int x = 3; x < F.w - 3; ++x) {
                int wy = sy + (int)std::round(std::sin((float)x * 0.22f + (float)D.floor) * 2.0f);
                for (int dy = 0; dy <= 1; ++dy) {
                    int y = wy + dy;
                    if (!inBounds(x, y)) continue;
                    if (F.tiles[dIdx(x, y, F.w)] == DT_WALL) {
                        sAt(x, y) = DS_HAZARD;
                    } else if (F.tiles[dIdx(x, y, F.w)] == DT_FLOOR &&
                               !(x == F.entryTx && y == F.entryTy) &&
                               !(x == F.downTx && y == F.downTy) &&
                               !(x == F.vaultTx && y == F.vaultTy)) {
                        sAt(x, y) = DS_BRIDGE;
                    }
                }
            }
        }
        if (D.theme == TH_MINE) {
            // Lay genuine CC0 steel-and-tie minecart rails along horizontal haulage drifts!
            for (int ry : { 9, 20, 31 }) {
                for (int x = 5; x <= 50; ++x) {
                    if (F.tiles[dIdx(x, ry, F.w)] == DT_FLOOR && sAt(x, ry) == DS_NONE &&
                        !(x == F.entryTx && ry == F.entryTy) && !(x == F.downTx && ry == F.downTy)) {
                        sAt(x, ry) = DS_RAIL_H;
                    }
                }
            }
            // And vertical connector tracks along wide N-S cross-cuts
            for (int x = 8; x < F.w - 8; ++x) {
                int run = 0;
                for (int y = 9; y <= 31; ++y)
                    if (F.tiles[dIdx(x, y, F.w)] == DT_FLOOR) run++;
                if (run >= 21 && F.tiles[dIdx(x - 1, 14, F.w)] != DT_FLOOR) {
                    for (int y = 10; y <= 30; ++y)
                        if (sAt(x, y) == DS_NONE && !(x == F.entryTx && y == F.entryTy) && !(x == F.downTx && y == F.downTy))
                            sAt(x, y) = DS_RAIL_V;
                }
            }
        }
        paintCarpet(F.entryTx, F.entryTy, 1, 1);
        if (F.downTx >= 0) paintCarpet(F.downTx, F.downTy, 1, 1);
        if (F.vaultTx >= 0) paintCarpet(F.vaultTx, F.vaultTy, 2, 2);

        // 5. Enforce true Lufia II 3/4-perspective wall geometry before promoting faces:
        //    Every south-facing solid column directly north of open floor or a recessed pool
        //    MUST be at least 3 tiles tall so it ALWAYS forms:
        //      0 : ceiling / roof cap  (DS_NONE, >= 1 row)
        //      1 : upper front wall    (DS_WALL_U)
        //      2 : lower front wall    (DS_WALL_L)
        //    No 1-tile walls and no bare walltops without a 2-tile wall beneath them.
        auto isOpenOrPool = [&](int x, int y) {
            if (!inBounds(x, y)) return false;
            return F.tiles[dIdx(x, y, F.w)] == DT_FLOOR || sAt(x, y) == DS_HAZARD;
        };
        auto tileReservedForWall = [&](int x, int y) {
            if (x <= 0 || y <= 0 || x >= F.w - 1 || y >= F.h - 1) return true;
            uint8_t s = sAt(x, y);
            if (s == DS_CARPET || s == DS_BRIDGE || s == DS_RAIL_H ||
                s == DS_RAIL_V || s == DS_CHECKER) return true;
            auto near = [x, y](int px, int py) {
                return px >= 0 && std::abs(x - px) <= 1 && std::abs(y - py) <= 1;
            };
            if (near(F.entryTx, F.entryTy) || near(F.downTx, F.downTy) || near(F.vaultTx, F.vaultTy))
                return true;
            for (const auto& c : F.chests)
                if (c.tx == x && (c.ty == y || c.ty == y - 1)) return true;
            for (const auto& r : F.runes)
                if (r.first == x && r.second == y) return true;
            // Use mobAnchors (not live mobs) so wall geometry never shifts after kills/loads.
            for (const auto& m : F.mobAnchors)
                if (m.first == x && m.second == y) return true;
            for (const auto& p : F.props) {
                float hw = std::max(0.45f, p.w * 0.5f + 0.35f);
                float hh = std::max(0.45f, p.h * 0.5f + 0.35f);
                if (std::abs((x + 0.5f) - p.x) < hw && std::abs((y + 0.5f) - p.y) < hh)
                    return true;
            }
            return false;
        };
        auto allOpenConnected = [&]() {
            if (!cellOpen(F.entryTx, F.entryTy)) return false;
            std::vector<uint8_t> seen(F.tiles.size(), 0);
            std::vector<int> q{ dIdx(F.entryTx, F.entryTy, F.w) };
            seen[q[0]] = 1;
            static const int dirs[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
            for (size_t qi = 0; qi < q.size(); ++qi) {
                int cx = q[qi] % F.w, cy = q[qi] / F.w;
                for (const auto& d : dirs) {
                    int nx = cx + d[0], ny = cy + d[1];
                    if (!cellOpen(nx, ny) || dunBlocked(nx + 0.5f, ny + 0.5f, 0.28f)) continue;
                    int ni = dIdx(nx, ny, F.w);
                    if (!seen[ni]) { seen[ni] = 1; q.push_back(ni); }
                }
            }
            for (int y = 0; y < F.h; ++y)
                for (int x = 0; x < F.w; ++x)
                    if (cellOpen(x, y) && !dunBlocked(x + 0.5f, y + 0.5f, 0.28f) &&
                        !seen[dIdx(x, y, F.w)])
                        return false;
            return true;
        };
        auto tryFillSpan = [&](int x, int y0, int y1) {
            if (y0 < 1 || y1 >= F.h - 1 || y0 > y1) return false;
            for (int yy = y0; yy <= y1; ++yy) {
                if (!isOpenOrPool(x, yy)) continue;
                if (F.tiles[dIdx(x, yy, F.w)] == DT_FLOOR && tileReservedForWall(x, yy))
                    return false;
            }
            std::vector<std::pair<int, uint8_t>> prevTile;
            std::vector<std::pair<int, uint8_t>> prevSurf;
            bool touchedFloor = false;
            for (int yy = y0; yy <= y1; ++yy) {
                int id = dIdx(x, yy, F.w);
                prevTile.push_back({ id, F.tiles[id] });
                prevSurf.push_back({ id, F.surf[id] });
                if (F.tiles[id] == DT_FLOOR) touchedFloor = true;
                F.tiles[id] = DT_WALL;
                F.surf[id] = DS_NONE;
            }
            if (touchedFloor && !allOpenConnected()) {
                for (auto& kv : prevTile) F.tiles[kv.first] = kv.second;
                for (auto& kv : prevSurf) F.surf[kv.first] = kv.second;
                return false;
            }
            return true;
        };

        // Keep top outer border >= 3 rows solid (roof cap y=0, WALL_U y=1, WALL_L y=2).
        for (int x = 1; x < F.w - 1; ++x) {
            for (int y = 0; y < 3 && y < F.h - 1; ++y) {
                if (F.tiles[dIdx(x, y, F.w)] == DT_WALL && sAt(x, y) == DS_HAZARD)
                    sAt(x, y) = DS_NONE;
                else if (F.tiles[dIdx(x, y, F.w)] == DT_FLOOR && !tileReservedForWall(x, y))
                    tryFillSpan(x, y, y);
            }
        }

        bool hazChanged = false;
        for (int iter = 0; iter < 8; ++iter) {
            bool changed = false;
            for (int x = 1; x < F.w - 1; ++x) {
                int y = 0;
                while (y < F.h - 1) {
                    if (isOpenOrPool(x, y)) { ++y; continue; }
                    int yTop = y;
                    while (y < F.h && !isOpenOrPool(x, y)) ++y;
                    int yBot = y - 1;
                    // Bottom map border (south edge of room, nothing open south of it): roof only.
                    if (yBot + 1 >= F.h || !isOpenOrPool(x, yBot + 1)) continue;
                    int run = yBot - yTop + 1;
                    if (run >= 3) continue;

                    changed = true;
                    // 1. Reclaim non-walkable adjacent pool/stream tiles first (zero floor impact).
                    while (run < 3 && yBot + 1 < F.h - 1 &&
                           F.tiles[dIdx(x, yBot + 1, F.w)] == DT_WALL &&
                           sAt(x, yBot + 1) == DS_HAZARD) {
                        sAt(x, yBot + 1) = DS_NONE;
                        ++yBot; ++run; hazChanged = true;
                        while (yBot + 1 < F.h && !isOpenOrPool(x, yBot + 1)) { ++yBot; ++run; }
                    }
                    while (run < 3 && yTop > 0 &&
                           F.tiles[dIdx(x, yTop - 1, F.w)] == DT_WALL &&
                           sAt(x, yTop - 1) == DS_HAZARD) {
                        sAt(x, yTop - 1) = DS_NONE;
                        --yTop; ++run; hazChanged = true;
                        while (yTop > 0 && !isOpenOrPool(x, yTop - 1)) { --yTop; ++run; }
                    }
                    if (run >= 3 || yBot + 1 >= F.h || !isOpenOrPool(x, yBot + 1)) {
                        y = yBot + 1;
                        continue;
                    }

                    // 2. Extend wall downward (preferred, drops the full 2-tile face under the
                    //    existing roof cap) or upward if connected horizontally to another wall,
                    //    leaving walkability & reserved objectives completely intact.
                    bool hasHorizWall = false;
                    for (int yy = yTop; yy <= yBot && !hasHorizWall; ++yy) {
                        if ((x > 1 && !isOpenOrPool(x - 1, yy)) ||
                            (x < F.w - 2 && !isOpenOrPool(x + 1, yy)))
                            hasHorizWall = true;
                    }
                    int need = 3 - run;
                    bool resolved = false;
                    if (hasHorizWall || yTop == 0) {
                        // Prefer extending down by `need` (or fewer if it merges with a wall below).
                        int fillEnd = yBot;
                        int lastFill = yBot;
                        int total = run;
                        while (total < 3 && fillEnd + 1 < F.h - 1) {
                            ++fillEnd; ++total;
                            lastFill = fillEnd;
                            while (fillEnd + 1 < F.h && !isOpenOrPool(x, fillEnd + 1)) {
                                ++fillEnd; ++total;
                            }
                        }
                        if (total >= 3 && lastFill > yBot && tryFillSpan(x, yBot + 1, lastFill)) {
                            resolved = true;
                            hazChanged = true;
                            yBot = fillEnd;
                        } else if (yTop >= need && tryFillSpan(x, yTop - need, yTop - 1)) {
                            resolved = true;
                            hazChanged = true;
                        } else if (need == 2 && yTop >= 1 && yBot + 1 < F.h - 1) {
                            int topId = dIdx(x, yTop - 1, F.w);
                            uint8_t prevT = F.tiles[topId], prevS = F.surf[topId];
                            if (tryFillSpan(x, yTop - 1, yTop - 1)) {
                                if (tryFillSpan(x, yBot + 1, yBot + 1)) {
                                    resolved = true;
                                    hazChanged = true;
                                    ++yBot;
                                    while (yBot + 1 < F.h && !isOpenOrPool(x, yBot + 1)) ++yBot;
                                } else {
                                    F.tiles[topId] = prevT;
                                    F.surf[topId] = prevS;
                                }
                            }
                        }
                    }

                    // 3. Otherwise (isolated 1x1 pillar, or extension blocked by stairs/chest/
                    //    corridor connectivity), carve the thin wall sliver open to walkable floor.
                    if (!resolved && yTop > 0) {
                        for (int yy = yTop; yy <= yBot; ++yy) {
                            F.tiles[dIdx(x, yy, F.w)] = DT_FLOOR;
                            sAt(x, yy) = DS_NONE;
                        }
                    }
                    y = yBot + 1;
                }
            }
            if (!changed) break;
        }

        // Re-prune any dry boardwalk plank whose nearby hazard pool was reclaimed into a wall.
        if (hazChanged) {
            std::vector<uint8_t> keepB(F.surf.size(), 0);
            for (int y = 1; y < F.h - 1; ++y) {
                for (int x = 1; x < F.w - 1; ++x) {
                    if (sAt(x, y) != DS_BRIDGE) continue;
                    bool nearHaz = false;
                    for (int dy = -3; dy <= 3 && !nearHaz; ++dy)
                        for (int dx = -3; dx <= 3 && !nearHaz; ++dx)
                            if (inBounds(x + dx, y + dy) && sAt(x + dx, y + dy) == DS_HAZARD)
                                nearHaz = true;
                    if (nearHaz) keepB[dIdx(x, y, F.w)] = 1;
                }
            }
            for (size_t i = 0; i < F.surf.size(); ++i)
                if (F.surf[i] == DS_BRIDGE && !keepB[i]) F.surf[i] = DS_NONE;
        }

        // Promote every south-facing solid column (now guaranteed >= 3 tiles tall) into
        // ceiling cap (DS_NONE) + upper front wall (DS_WALL_U) + lower front wall (DS_WALL_L).
        for (int x = 1; x < F.w - 1; ++x) {
            int y = 0;
            while (y < F.h - 1) {
                if (isOpenOrPool(x, y)) { ++y; continue; }
                int yTop = y;
                while (y < F.h && !isOpenOrPool(x, y)) ++y;
                int yBot = y - 1;
                if (yBot + 1 >= F.h || !isOpenOrPool(x, yBot + 1)) continue;
                int run = yBot - yTop + 1;
                if (run >= 3) {
                    sAt(x, yBot)     = DS_WALL_L;
                    sAt(x, yBot - 1) = DS_WALL_U;
                }
            }
        }
    }

}

bool guardianCleared() {
    if (D.F.vaultTx < 0) return true;
    // An old save may already have opened this vault. Never reclaim the chest
    // or introduce a new guardian on top of previously earned treasure.
    if (g.openedChests.count(D.F.vaultId)) return true;
    if (D.startCavern && g.hasWaystone) return true;
    if (D.frontierCavern && g.frontierGuardian) return true;
    return g.defeatedMonsters.count(D.F.guardianId) != 0;
}

bool runesLit() {
    int required = (1 << (int)D.F.runes.size()) - 1;
    return (D.runeMask & required) == required;
}

// ================================================================ pathfinding
bool dunFindPath(int sx, int sy, int tx, int ty, std::vector<std::pair<int, int>>& out) {
    out.clear();
    if (!cellOpen(tx, ty) || !cellOpen(sx, sy) || dunBlocked(tx + 0.5f, ty + 0.5f, 0.28f)) return false;
    int w = D.F.w, h = D.F.h;
    std::vector<int> prev((size_t)w * h, -1);
    std::vector<int> queue;
    int start = dIdx(sx, sy, w), goal = dIdx(tx, ty, w);
    queue.push_back(start);
    prev[start] = start;
    const int dirs[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    for (size_t qi = 0; qi < queue.size() && prev[goal] < 0; qi++) {
        int idx = queue[qi];
        int x = idx % w, y = idx / w;
        for (auto& d : dirs) {
            int nx = x + d[0], ny = y + d[1];
            if (!cellOpen(nx, ny) || dunBlocked(nx + 0.5f, ny + 0.5f, 0.28f)) continue;
            int nidx = dIdx(nx, ny, w);
            if (prev[nidx] >= 0) continue;
            prev[nidx] = idx;
            queue.push_back(nidx);
        }
    }
    if (prev[goal] < 0) return false;
    int idx = goal;
    while (idx != start) {
        out.push_back({ idx % w, idx / w });
        idx = prev[idx];
    }
    std::reverse(out.begin(), out.end());
    return !out.empty();
}

// ================================================================ transitions
void revealDungeon() {
    auto& seen = D.explored[D.floor];
    seen.resize(D.F.tiles.size(), 0);
    int px = (int)floorf(D.px), py = (int)floorf(D.py);
    for (int y = py - 6; y <= py + 6; ++y)
        for (int x = px - 6; x <= px + 6; ++x) {
            int dx = x - px, dy = y - py;
            if (!inBounds(x, y) || dx * dx + dy * dy > 36) continue;
            // Reveal only what the lantern can see, not rooms through walls.
            int steps = std::max(abs(dx), abs(dy));
            bool visible = true;
            for (int i = 1; i < steps; ++i) {
                int rx = (int)roundf(px + dx * (float)i / steps);
                int ry = (int)roundf(py + dy * (float)i / steps);
                if (!cellOpen(rx, ry)) { visible = false; break; }
            }
            if (visible) seen[dIdx(x, y, D.F.w)] = 1;
        }
}

// The camera follows the party and is clamped to the cavern floor, exactly like
// the town camera. No page snapping, no screen jumps, no fade between pages.
static void centerDungeonCamera() {
    float mapW = (float)(D.F.w * TILE);
    float mapH = (float)(D.F.h * TILE);
    float targetX = D.px * TILE - (float)g.vw * 0.5f;
    float targetY = D.py * TILE - (float)g.vh * 0.5f + 14.0f;   // headroom above the leader
    if (mapW <= (float)g.vw) D.camX = floorf((mapW - (float)g.vw) * 0.5f);
    else D.camX = std::max(0.0f, std::min(mapW - (float)g.vw, targetX));
    if (mapH <= (float)g.vh) D.camY = floorf((mapH - (float)g.vh) * 0.5f);
    else D.camY = std::max(0.0f, std::min(mapH - (float)g.vh, targetY));
}

void generateAndEnterFloor(bool fromBelow = false) {
    if (D.hotSpring) {
        D.F = DunFloor{};
        D.F.w = 20; D.F.h = 16;
        D.F.tiles.assign((size_t)D.F.w * D.F.h, DT_FLOOR);
        D.F.surf.assign(D.F.tiles.size(), DS_NONE);
        for (int y = 0; y < D.F.h; ++y)
            for (int x = 0; x < D.F.w; ++x)
                if (x == 0 || y == 0 || x == D.F.w - 1 || y == D.F.h - 1 ||
                    (x >= 6 && x <= 13 && y >= 4 && y <= 8))
                    D.F.tiles[dIdx(x, y, D.F.w)] = DT_WALL;
        D.F.entryTx = 10; D.F.entryTy = 14;
    } else if (D.graveyard) {
        D.F = DunFloor{};
        D.F.w = 20; D.F.h = 18;
        D.F.tiles.assign((size_t)D.F.w * D.F.h, DT_WALL);
        D.F.surf.assign(D.F.tiles.size(), DS_NONE);
        for (int y = 1; y < D.F.h - 1; ++y)
            for (int x = 1; x < D.F.w - 1; ++x)
                D.F.tiles[dIdx(x, y, D.F.w)] = DT_FLOOR;
        D.F.entryTx = D.F.w / 2; D.F.entryTy = D.F.h - 2;
        for (int y = 3; y <= 11; y += 4)
            for (int x = 3; x <= 15; x += 4)
                D.F.props.push_back({DP_CAVE_FORM4, x + 0.5f, y + 0.5f, true, 0.6f, 0.6f});
    } else generateFloor();
    D.px = D.F.entryTx + 0.5f;
    D.py = D.F.entryTy + 0.5f;
    if (fromBelow && D.F.downTx >= 0) {
        D.px = D.F.downTx + 0.5f;
        D.py = D.F.downTy + 0.5f;
    }
    revealDungeon();
    D.facing = 0; D.sideFlip = false;
    D.path.clear();
    D.pendingInteract = false; D.pendingKind = 0;
    D.clickFlashT = 0;
    D.stepDist = 0;
    // A new floor restarts the caterpillar on its entry tile (and clears any
    // stale encounter state from the floor above / below).
    dungeonSyncCombatField();
    centerDungeonCamera();
}

} // namespace

// ---- combat-grid hooks handed to dungeon_combat.cpp -------------------------
// The dungeon's own answer to the combat grid. Shared by the steady-state sync
// and by dialogue-started fights, so both get the same floor.
bool dunFieldDunCell(void* ctx, int tx, int ty) {
    (void)ctx;
    if (!D.active) return false;
    if (!cellOpen(tx, ty)) return false;
    for (const auto& p : D.F.props) {
        if (!p.solid) continue;
        if (fabsf(p.x - (tx + 0.5f)) < p.w * 0.45f && fabsf(p.y - (ty + 0.5f)) < p.h * 0.42f)
            return false;
    }
    for (const auto& c : D.F.chests) if (c.tx == tx && c.ty == ty) return false;
    for (const auto& r : D.F.runes) if (r.first == tx && r.second == ty) return false;
    if (D.F.vaultTx >= 0 && tx == D.F.vaultTx && ty == D.F.vaultTy) return false;
    if (tx == D.F.downTx && ty == D.F.downTy) return false;
    return true;
}
bool dunFieldDunLos(void* ctx, int x0, int y0, int x1, int y1) {
    (void)ctx;
    int dx = std::abs(x1 - x0), dy = std::abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx - dy, x = x0, y = y0;
    while (true) {
        if (!cellOpen(x, y)) return false;
        if (x == x1 && y == y1) return true;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x += sx; }
        if (e2 < dx) { err += dx; y += sy; }
    }
}

DunFieldView dungeonCombatField() {
    DunFieldView f;
    f.cellFn = dunFieldDunCell;
    f.losFn = dunFieldDunLos;
    f.ctx = nullptr;
    f.minX = 1; f.minY = 1; f.maxX = D.F.w - 2; f.maxY = D.F.h - 2;
    return f;
}

// The floor's roaming residents become the live combat actors, anchored on the
// exact tiles generateFloor() gave them.
void dungeonFeedCombatFoes(int zoneLevel) {
    for (const auto& m : D.F.mobs)
        duncombatSpawnFoe(m.id, m.kind, (int)floorf(m.x), (int)floorf(m.y), zoneLevel);
}

// ================================================================ public API
bool dungeonActive() { return D.active; }

void enterDungeon(int siteTx, int siteTy, bool startCavern) {
    enterDungeonNamed(siteTx, siteTy, startCavern, nullptr, -1);
}

void enterDungeonNamed(int siteTx, int siteTy, bool startCavern, const char* customName, int forcedTheme, bool graveyard, bool hotSpring, int forcedGuardian) {
    D = Dungeon{};
    D.active = true;
    D.siteTx = siteTx; D.siteTy = siteTy;
    D.startCavern = startCavern;
    D.graveyard = graveyard;
    D.hotSpring = hotSpring;
    auto fc = apfa::owFrontierCavern(g.worldSeed);
    D.frontierCavern = (!startCavern && siteTx == fc.tx && siteTy == fc.ty);
    g.onShip = false;
    D.seed = g.worldSeed ^ hash2i(siteTx, siteTy, 0xD0A6Eu) ^ (startCavern ? 0x57ACu : 0u);
    static const EnemyKind nearGuardians[] = { EN_WOLF, EN_BANDIT, EN_AUROCHS, EN_RONIN, EN_ZOMBIE, EN_CINDER_IMP, EN_OAK_MIMIC, EN_MONK };
    static const EnemyKind midGuardians[]  = { EN_ORC, EN_LION, EN_HARPY, EN_BURROWER, EN_WARLOCK, EN_BAMBOO_RONIN, EN_CHIEFTAIN, EN_SHADOW_WOLF };
    static const EnemyKind farGuardians[]  = { EN_GOLEM, EN_COBALT_KNIGHT, EN_SAMURAI, EN_WYVERN, EN_BONE_KNIGHT, EN_NIGHT_RIDER, EN_RED_MIMIC, EN_SHINOBI };
    static const EnemyKind deepGuardians[] = { EN_VAMPIRE, EN_DEATH_FIEND, EN_FROST_GOLEM, EN_MAGMA_GOLEM, EN_SERAPH, EN_BLOOD_FIEND, EN_FLAME_DRAGON, EN_DEMON_LORD };
    int tier = apfa::owDangerTier(siteTx, siteTy);
    const EnemyKind* pool = (startCavern || tier <= 1) ? nearGuardians
                          : (tier <= 3 ? midGuardians : (tier <= 5 ? farGuardians : deepGuardians));
    D.guardian = pool[hash2i(siteTx, siteTy, D.seed ^ 0x609d1u) % 8u];
    if (forcedGuardian >= 0 && forcedGuardian < EN_COUNT) D.guardian = static_cast<EnemyKind>(forcedGuardian);
    if (graveyard) D.theme = TH_CRYPT;
    else if (forcedTheme >= 0 && forcedTheme < TH_COUNT) D.theme = forcedTheme;
    else if (startCavern) D.theme = TH_MOSSY;
    else D.theme = themeForSite(siteTx, siteTy, D.seed);
    D.themeName = hotSpring ? "Hot Spring" : dunThemeName(D.theme);
    // Tight classic SNES scale expanded by MORE dungeon levels instead of empty room sprawl!
    //   startCavern: 3 tight floors | near (tier 1-2): 3-4 | mid (tier 3-4): 4-5 | deep (tier 5+): 5-6
    int baseFloors = startCavern ? 3 : (3 + (tier >= 3 ? 1 : 0) + (tier >= 5 ? 1 : 0) + (int)((D.seed >> 9) & 1u));
    if (!startCavern) {
        if (D.theme == TH_SANCTUM || D.theme == TH_CRYPT || D.theme == TH_VOLCANO || D.theme == TH_HEATH)
            baseFloors = std::min(6, baseFloors + ((D.seed & 1u) ? 1 : 0));
        baseFloors = std::max(3, std::min(6, baseFloors));
    }
    D.floors = (graveyard || hotSpring) ? 1 : baseFloors;
    D.floor = 0;
    clearWalkTargets();   // arriving by auto-walk must not resume inside the cave
    if (customName && customName[0]) D.name = customName;
    else D.name = startCavern ? "Hollow Tunnel" : cavernNameFor(D.seed);
    D.zoneBase = std::max(1, tier * 2 - 1);
    generateAndEnterFloor();
    g.owReturnX = (float)siteTx + 0.5f;
    g.owReturnY = (float)siteTy + 0.5f;
    g.owLastSiteTx = siteTx;
    g.owLastSiteTy = siteTy;
    g.mode = MODE_DUNGEON;
    g.travelMap = false;
    g.travelContext = 0;
    g.fade = 1.0f; g.fadeDir = -1;
    g.encounterGrace = 3.0f;
    playSoundIf(g.assets.door);

    // Act 1 Hollow Tunnel briefing:
    // - Full 3-hero custom party: one-time tactical banter using the player's actual heroes & skills (+2 Ether).
    // - Legacy solo saves (!heroJoined(1)): original recruitment scene.
    if (startCavern && !heroJoined(1)) {
        std::vector<DialogLine> iris;
        const char* h1 = heroDisplayName(g.party[1]);
        char greet[160];
        snprintf(greet, sizeof(greet), "Hey! Watch the apex -- wait, %s?!", heroDisplayName(g.party[0]));
        iris.push_back({ FACE_HERO_BASE + 1, h1, greet });
        iris.push_back({ FACE_HERO_BASE + 1, h1,
            "I chased a transponder ping in here, spun dodging two grumpy slimes, and lost my favorite coffee thermos." });
        if (heroJoined(2)) {
            char withP[220];
            snprintf(withP, sizeof(withP),
                "And you brought %s! Nice! Aim elemental skills at enemy WEAK! tags -- foes fold fast when you hit their weak spot.",
                heroDisplayName(g.party[2]));
            iris.push_back({ FACE_HERO_BASE + 1, h1, withP });
        } else {
            char noP[220];
            snprintf(noP, sizeof(noP),
                "Wait, where's %s? Still in Elmswick square? Swing by too -- meanwhile use skills against enemy weaknesses!",
                heroDisplayName(g.party[2]));
            iris.push_back({ FACE_HERO_BASE + 1, h1, noP });
        }
        iris.push_back({ FACE_HERO_BASE + 1, h1,
            "Consider your turbo-tactician officially back on the crew. Let's roll!" });
        g.tutorialMask |= TUT_DUNGEON;
        g.dialogReturn = MODE_DUNGEON;
        startDialog(iris, DLG_RECRUIT_IRIS);
    } else if (startCavern && !(g.tutorialMask & TUT_DUNGEON)) {
        std::vector<DialogLine> brief;
        SpellList sl1 = spellsFor(g.party[1].klass, g.party[1].level);
        const char* sk1 = (sl1.count > 0 && sl1.spells) ? sl1.spells[0].name : "Attack";
        char line1[220];
        snprintf(line1, sizeof(line1),
            "Hollow Tunnel -- my %s is ready! Watch enemy WEAK! tags: try Fire vs Slimes and Holy vs Imps.",
            sk1);
        brief.push_back({ FACE_HERO_BASE + 1, heroDisplayName(g.party[1]), line1 });
        brief.push_back({ FACE_HERO_BASE + 2, heroDisplayName(g.party[2]),
            "Light every glowing floor rune on deep floors to unseal the vault guardian and claim the Star Metal inside." });
        brief.push_back({ FACE_HERO_BASE + 0, heroDisplayName(g.party[0]),
            "Grabbed a couple spare Ethers by the gate so our skills stay charged. Let's push down the stairs!" });
        g.dialogReturn = MODE_DUNGEON;
        startDialog(brief, DLG_TUTORIAL_TUNNEL);
    }
}

void exitDungeon() {
    if (!D.active) return;
    int sx = D.siteTx, sy = D.siteTy;
    D.active = false;
    D.path.clear();
    g.px = g.owReturnX;
    g.py = g.owReturnY;
    g.owSiteDebounce = 0.85f;
    g.owLastSiteTx = sx;
    g.owLastSiteTy = sy;
    g.mode = MODE_OVERWORLD;
    g.fade = 1.0f; g.fadeDir = -1;
    g.encounterGrace = 3.5f;
    duncombatLeave();
    overworldSnapCamera();
    playSoundIf(g.assets.door);
}

void dungeonResetRuntime() {
    D = Dungeon{};
    duncombatLeave();
}

void dungeonAfterBattle() {
    D.stepDist = 0.0f;
}

void dungeonLeaveToOverworld() { exitDungeon(); }

// ================================================================ interaction
static void giveChestLoot(const DunChest& c) {
    if (c.gil > 0) {
        g.gil += c.gil;
        char buf[64];
        snprintf(buf, sizeof(buf), "Found %d gil!", c.gil);
        pushToast(buf);
    } else if (c.item >= 0) {
        int loot = rollLootVariant(c.item);
        addItem(loot, c.amount);
        const ItemDef& d = itemDef(loot);
        char buf[96];
        if (c.amount > 1) snprintf(buf, sizeof(buf), "Found %s x%d!", d.name, c.amount);
        else snprintf(buf, sizeof(buf), "Found %s!", d.name);
        pushToast(buf);
        if (c.item == IT_STAR_METAL) {
            if (questActive(QUEST_DEEP)) {
                g.quests[QUEST_DEEP].progress = 1;
                playSoundIf(g.assets.levelup);
                std::vector<DialogLine> lines;
                if (heroJoined(1))
                    lines.push_back({ FACE_HERO_BASE + 1, heroDisplayName(g.party[1]), "Cold to the touch — and it hums like a struck bell." });
                if (heroJoined(2))
                    lines.push_back({ FACE_HERO_BASE + 2, heroDisplayName(g.party[2]), "Star Metal! Nell and Bram at the garage will want to see this." });
                else
                    lines.push_back({ FACE_HERO_BASE + 0, heroDisplayName(g.party[0]), "Star Metal. Nell at Bram's Works Garage will want to see this." });
                startDialog(lines);
            } else {
                playSoundIf(g.assets.treasure);
            }
        }
    }
}

static void dungeonInteract(bool silent, uint64_t chestId = 0, int pendingKind = 0) {
    if (D.hotSpring && !chestId && (pendingKind == 0 || pendingKind == 4) &&
        D.px >= 5.0f && D.px <= 15.0f && D.py >= 3.0f && D.py <= 10.0f) {
        D.path.clear();
        D.bathTime = 4.0f;
        return;
    }
    // Rune stones are non-solid, reachable switches. Their positions are made
    // from this dungeon's seed, and both are shown on the discovered map.
    if ((pendingKind == 0 || pendingKind == 2) && !chestId && !guardianCleared()) {
        for (size_t i = 0; i < D.F.runes.size(); ++i) {
            float dx = D.F.runes[i].first + 0.5f - D.px;
            float dy = D.F.runes[i].second + 0.5f - D.py;
            if (dx * dx + dy * dy > 1.4f * 1.4f) continue;
            int bit = 1 << (int)i;
            if (D.runeMask & bit) pushToast("This rune is already awake.");
            else {
                D.runeMask |= bit;
                playSoundIf(g.assets.chime);
                pushToast(runesLit() ? "The vault seal opens. The guardian stirs!"
                                     : "A rune wakes. Find the other stone.");
            }
            return;
        }
    }
    // 1. chests (skipped entirely for rune/stair arrivals)
    const bool scanChests = (pendingKind == 0);
    for (const auto& c : D.F.chests) {
        if (!scanChests) continue;
        if (chestId && c.id != chestId) continue;
        float dx = (c.tx + 0.5f) - D.px, dy = (c.ty + 0.5f) - D.py;
        if (dx * dx + dy * dy > 1.7f * 1.7f) continue;
        if (g.openedChests.count(c.id)) continue;
        if (c.id == D.F.vaultId && !guardianCleared()) {
            if (!runesLit()) {
                pushToast("The vault is sealed. Wake both rune stones on this floor.");
                playSoundIf(g.assets.cancel);
                return;
            }
            GuardianReward reward = D.startCavern ? GUARDIAN_WAYSTONE
                                  : (D.frontierCavern ? GUARDIAN_FRONTIER : GUARDIAN_NONE);
            D.pendingInteract = false; D.pendingKind = 0;
            // The guardian now fights on-map, beside its vault, on the same grid.
            // Reuse the floor's live session so the chain keeps its exact tiles.
            if (!duncombatSession()) dungeonSyncCombatField();
            duncombatBeginBoss(D.guardian, D.zoneBase + D.floor, reward, D.F.guardianId,
                               D.F.vaultTx, D.F.vaultTy);
            g.encounterGrace = 3.5f;
            return;
        }
        g.openedChests.insert(c.id);
        giveChestLoot(c);
        playSoundIf(g.assets.treasure);
        return;
    }
    if (chestId) return; // a targeted click must never activate nearby stairs
    const bool scanStairs = (pendingKind == 0 || pendingKind == 3);
    // 2. stairs down
    if (scanStairs && D.F.downTx >= 0) {
        float dx = (D.F.downTx + 0.5f) - D.px, dy = (D.F.downTy + 0.5f) - D.py;
        if (dx * dx + dy * dy < 1.3f * 1.3f) {
            D.floor++;
            generateAndEnterFloor();
            char buf[64];
            snprintf(buf, sizeof(buf), "%s — B%d", D.name.c_str(), D.floor + 1);
            pushToast(buf);
            playSoundIf(g.assets.door);
            g.fade = 0.6f; g.fadeDir = -1;
            return;
        }
    }
    // 3. stairs up / the way out
    {
        float dx = (D.F.entryTx + 0.5f) - D.px, dy = (D.F.entryTy + 0.5f) - D.py;
        if (scanStairs && dx * dx + dy * dy < 1.3f * 1.3f) {
            if (D.floor == 0) {
                exitDungeon();
            } else {
                int target = D.floor - 1;
                D.floor = target;
                generateAndEnterFloor(true);
                char buf[64];
                snprintf(buf, sizeof(buf), "%s — B%d", D.name.c_str(), D.floor + 1);
                pushToast(buf);
                playSoundIf(g.assets.door);
                g.fade = 0.6f; g.fadeDir = -1;
            }
            return;
        }
    }
    if (!silent && pendingKind == 0 && !D.hotSpring) pushToast("The dark listens.");
}

const char* dungeonPrompt() {
    if (!D.active || g.mode != MODE_DUNGEON) return nullptr;
    static char buf[96];
    if (D.hotSpring) {
        if (D.bathTime > 0.0f) return "";
        if (D.px >= 5.0f && D.px <= 15.0f && D.py >= 3.0f && D.py <= 10.0f)
            return "Bathe in the hot spring";
        float dx = D.F.entryTx + 0.5f - D.px, dy = D.F.entryTy + 0.5f - D.py;
        return dx * dx + dy * dy < 1.3f * 1.3f ? "Leave the hot spring" : "Hot Spring";
    }
    if (!guardianCleared()) {
        for (size_t i = 0; i < D.F.runes.size(); ++i) {
            float dx = D.F.runes[i].first + 0.5f - D.px, dy = D.F.runes[i].second + 0.5f - D.py;
            if (dx * dx + dy * dy < 1.4f * 1.4f)
                return (D.runeMask & (1 << (int)i)) ? "Inspect the lit rune" : "Awaken the rune";
        }
    }
    for (const auto& c : D.F.chests) {
        float dx = (c.tx + 0.5f) - D.px, dy = (c.ty + 0.5f) - D.py;
        if (dx * dx + dy * dy < 1.7f * 1.7f && !g.openedChests.count(c.id)) {
            if (c.id == D.F.vaultId && !guardianCleared())
                return runesLit() ? "Challenge the guardian" : "Inspect the sealed vault";
            return "Open chest";
        }
    }
    if (D.F.downTx >= 0) {
        float dx = (D.F.downTx + 0.5f) - D.px, dy = (D.F.downTy + 0.5f) - D.py;
        if (dx * dx + dy * dy < 1.3f * 1.3f) return "Descend deeper";
    }
    {
        float dx = (D.F.entryTx + 0.5f) - D.px, dy = (D.F.entryTy + 0.5f) - D.py;
        if (dx * dx + dy * dy < 1.3f * 1.3f)
            return D.floor == 0 ? "Climb back to daylight" : "Climb up";
    }
    snprintf(buf, sizeof(buf), "B%d", D.floor + 1);
    return buf;
}

// ================================================================ update
static void updateDungeonCamera(float dt) {
    (void)dt;
    centerDungeonCamera();
}

static void dungeonStepPath(float dt) {
    if (D.path.empty()) { D.moving = false; return; }
    auto [tx, ty] = D.path.front();
    // A live DunMob on the next cell: bump attack instead of stepping in.
    if (duncombatTryBump(tx, ty)) { D.path.clear(); D.moving = false; return; }
    float cx = tx + 0.5f, cy = ty + 0.5f;
    float dx = cx - D.px, dy = cy - D.py;
    float dist = sqrtf(dx * dx + dy * dy);
    float speed = (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) ? 7.2f : 4.4f;
    float stepLen = speed * dt;
    if (fabsf(dx) > fabsf(dy) && dist > 0.01f) {
        D.facing = 2; D.sideFlip = dx < 0;
    } else if (dist > 0.01f) {
        D.facing = dy > 0 ? 0 : 1;
    }
    if ((dist <= stepLen || dist < 0.001f) && !dunBlocked(cx, cy, 0.28f)) {
        D.px = cx; D.py = cy;
        D.path.erase(D.path.begin());
        D.animT += dt; D.moving = true;
        return;
    }
    float nx = D.px + dx / dist * stepLen;
    float ny = D.py + dy / dist * stepLen;
    if (!dunBlocked(nx, ny, 0.28f)) {
        D.px = nx; D.py = ny;
        D.moving = true;
        D.animT += dt;
    } else {
        D.path.clear();
        D.moving = false;
        pulseBlocked();
    }
}

static void dungeonClickMove() {
    if (g.hotButtons > 0) return;
    Vector2 m = getVirtualMouse();
    if (m.x < 0 || m.x >= g.vw || m.y < 0 || m.y >= g.vh) return;
    if (!IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) return;
    float wx = (m.x + D.camX) / TILE;
    float wy = (m.y + D.camY) / TILE;
    int tx = (int)floorf(wx), ty = (int)floorf(wy);
    // Clicking any of the three heroes opens that hero's old battle menu.
    int hslot = duncombatPartySlotAt(tx, ty);
    if (hslot >= 0) { duncombatSelectHero(hslot); return; }
    if (D.hotSpring && tx >= 6 && tx <= 13 && ty >= 4 && ty <= 8) {
        if (D.px >= 5.0f && D.px <= 15.0f && D.py >= 3.0f && D.py <= 10.0f) {
            dungeonInteract(false, 0, 4);
            return;
        }
        const int approaches[4][2] = {{tx, 3}, {tx, 9}, {5, ty}, {14, ty}};
        std::vector<std::pair<int, int>> best;
        for (const auto& approach : approaches) {
            std::vector<std::pair<int, int>> path;
            if (dunFindPath((int)floorf(D.px), (int)floorf(D.py), approach[0], approach[1], path) &&
                !path.empty() && (best.empty() || path.size() < best.size())) best = std::move(path);
        }
        if (!best.empty()) {
            D.path = std::move(best);
            D.pendingInteract = false; D.pendingChestId = 0; D.pendingKind = 4;
        } else pulseBlocked();
        return;
    }
    // Clicking a chest walks up to it, then opens it.
    for (size_t i = 0; i < D.F.chests.size(); i++) {
        const DunChest& c = D.F.chests[i];
        if (c.tx == tx && c.ty == ty) {
            D.path.clear();
            D.pendingInteract = false; D.pendingKind = 0;
            float dx = c.tx + 0.5f - D.px, dy = c.ty + 0.5f - D.py;
            if (dx * dx + dy * dy <= 1.7f * 1.7f) {
                dungeonInteract(true, c.id);
                return;
            }
            // Try every approach and take the shortest reachable one, rather
            // than picking the first floor cell (which may contain furniture).
            const int dirs[4][2] = {{0, 1}, {0, -1}, {1, 0}, {-1, 0}};
            for (const auto& dir : dirs) {
                std::vector<std::pair<int, int>> path;
                if (dunFindPath((int)floorf(D.px), (int)floorf(D.py),
                                c.tx + dir[0], c.ty + dir[1], path) &&
                    (D.path.empty() || path.size() < D.path.size())) D.path = std::move(path);
            }
            if (!D.path.empty()) {
                D.pendingInteract = true;
                D.pendingChestId = c.id;
                D.clickFlashT = 0.35f;
                D.clickFlashX = c.tx + 0.5f; D.clickFlashY = c.ty + 0.5f;
            } else pulseBlocked();
            return;
        }
    }
    // Clicking a rune stone walks over and wakes it (the SPACE action).
    for (size_t i = 0; i < D.F.runes.size(); i++) {
        int rx = D.F.runes[i].first, ry = D.F.runes[i].second;
        if (rx != tx || ry != ty) continue;
        int sx = (int)floorf(D.px), sy = (int)floorf(D.py);
        float dx = rx + 0.5f - D.px, dy = ry + 0.5f - D.py;
        if (dx * dx + dy * dy <= 1.4f * 1.4f) { dungeonInteract(false, 0, 2); return; }
        std::vector<std::pair<int, int>> p;
        bool ok = dunFindPath(sx, sy, rx, ry, p);
        if (!ok) {
            const int dirs[4][2] = {{0, 1}, {0, -1}, {1, 0}, {-1, 0}};
            std::vector<std::pair<int, int>> best;
            for (const auto& dir : dirs) {
                std::vector<std::pair<int, int>> cand;
                if (dunFindPath(sx, sy, rx + dir[0], ry + dir[1], cand) &&
                    (best.empty() || cand.size() < best.size())) best = std::move(cand);
            }
            p = std::move(best);
            ok = !p.empty();
        }
        if (ok) {
            D.path = std::move(p);
            D.pendingInteract = false; D.pendingChestId = 0; D.pendingKind = 2;
            D.clickFlashT = 0.35f;
            D.clickFlashX = rx + 0.5f; D.clickFlashY = ry + 0.5f;
        } else pulseBlocked();
        return;
    }
    // Clicking a staircase walks onto it and takes it.
    bool stairTile = (D.F.downTx >= 0 && tx == D.F.downTx && ty == D.F.downTy) ||
                     (tx == D.F.entryTx && ty == D.F.entryTy);
    if (stairTile) {
        int sx = (int)floorf(D.px), sy = (int)floorf(D.py);
        if (sx == tx && sy == ty) { dungeonInteract(false, 0, 3); return; }   // already on it
        std::vector<std::pair<int, int>> p;
        if (dunFindPath(sx, sy, tx, ty, p) && !p.empty()) {
            D.path = std::move(p);
            D.pendingInteract = false; D.pendingChestId = 0; D.pendingKind = 3;
            D.clickFlashT = 0.4f;
            D.clickFlashX = tx + 0.5f; D.clickFlashY = ty + 0.5f;
        } else pulseBlocked();
        return;
    }
    // Walk to the clicked tile (if walkable and unoccupied — task §2).
    std::vector<std::pair<int, int>> p;
    if (tx == (int)floorf(D.px) && ty == (int)floorf(D.py)) return;   // clicked own cell
    if (dunFindPath((int)floorf(D.px), (int)floorf(D.py), tx, ty, p)) {
        D.path = p;
        D.pendingInteract = false; D.pendingKind = 0;
        D.clickFlashT = 0.4f;
        D.clickFlashX = tx + 0.5f; D.clickFlashY = ty + 0.5f;
    } else {
        pulseBlocked();
    }
}

void dungeonUpdate(float dt) {
    g.totalTime += dt;
    g.runTime += dt;
    if (g.clickFlashT > 0) g.clickFlashT = std::max(0.0f, g.clickFlashT - dt);
    if (g.blockedFx > 0) g.blockedFx = std::max(0.0f, g.blockedFx - dt * 2.0f);
    if (g.shakeT > 0) g.shakeT = std::max(0.0f, g.shakeT - dt);
    if (!D.active) { duncombatLeave(); return; }
    if (D.hotSpring && D.bathTime > 0.0f) {
        D.bathTime = std::max(0.0f, D.bathTime - dt);
        if (D.bathTime == 0.0f) {
            for (int i = 0; i < 3; ++i) {
                if (!heroJoined(i)) continue;
                Hero& h = g.party[i];
                h.hp = h.maxHp; h.mp = h.maxMp;
                h.ko = false; h.poisoned = false;
            }
            playSoundIf(g.assets.heal);
            pushToast("The party is fully refreshed!");
        }
        return;
    }
    g.encounterGrace = std::max(0.0f, g.encounterGrace - dt);
    D.clickFlashT = std::max(0.0f, D.clickFlashT - dt);
    D.F.mobs.erase(std::remove_if(D.F.mobs.begin(), D.F.mobs.end(),
        [](const DunMob& m) { return g.defeatedMonsters.count(m.id) != 0; }), D.F.mobs.end());

    // ---- seamless tile combat owns the floor, every frame of every floor
    if (!duncombatSession()) dungeonSyncCombatField();
    duncombatUpdate(dt);

    if (D.graveyard && !duncombatMenuOpen() && g.mode == MODE_DUNGEON) {
        D.spawnDelay = std::max(0.0f, D.spawnDelay - dt);
        D.spawnPoll -= dt;
        if (D.spawnPoll <= 0.0f) {
            D.spawnPoll = 0.25f;
            std::vector<uint8_t> occupied;
            int alive = duncombatGraveyardOccupancy(D.F.w, D.F.h, occupied);
            // Start the delay when a slot actually opens, including the last kill.
            if (alive < D.lastAlive) D.spawnDelay = 2.0f;
            D.lastAlive = alive;
            if (D.spawnDelay <= 0.0f) {
                if (alive == 0 && D.waiting == 0) {
                    ++D.wave;
                    D.waiting = 5 * ((D.wave - 1) / 5 + 1);
                    char message[80];
                    snprintf(message, sizeof(message), "Wave %llu", (unsigned long long)D.wave);
                    pushToast(message);
                }
                // Scan at most one room per tick, and spawn in small batches.
                int spawned = 0;
                const int cells = D.F.w * D.F.h;
                for (int i = 0; i < cells && D.waiting && spawned < 10; ++i) {
                    int pos = (D.spawnCursor + i) % cells;
                    int x = pos % D.F.w, y = pos / D.F.w;
                    int dx = x - (int)floorf(D.px), dy = y - (int)floorf(D.py);
                    if (dx * dx + dy * dy < 16 || occupied[pos] ||
                        (x == D.F.entryTx && y == D.F.entryTy) ||
                        duncombatPartySlotAt(x, y) >= 0 || !dunFieldDunCell(nullptr, x, y)) continue;
                    // Repeatable survival kills do not enter the persistent kill log.
                    duncombatSpawnFoe(0, EN_SKELETON, x, y, D.zoneBase);
                    occupied[pos] = 1;
                    --D.waiting; ++spawned;
                }
                D.lastAlive += spawned;
                D.spawnCursor = (D.spawnCursor + 37) % cells;
                D.spawnDelay = D.waiting ? 2.0f : 0.0f;
            }
        }
    }

    if (!duncombatMenuOpen() &&
        (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_TAB) ||
         IsMouseButtonPressed(MOUSE_RIGHT_BUTTON))) {
        openPauseMenu(MODE_DUNGEON);
        return;
    }

    // ---- real-time float movement (D.px / D.py) — never discrete tile turns
    if (!duncombatMenuOpen()) {
        int kx = 0, ky = 0;
        if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A)) kx -= 1;
        if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) kx += 1;
        if (IsKeyDown(KEY_UP) || IsKeyDown(KEY_W)) ky -= 1;
        if (IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S)) ky += 1;

        D.moving = false;
        if (kx != 0 || ky != 0) {
            D.path.clear();
            D.pendingInteract = false; D.pendingKind = 0;
            if (kx != 0 && ky != 0) kx = 0;              // cardinal only, like the SNES
            if (kx < 0) { D.facing = 2; D.sideFlip = true; }
            else if (kx > 0) { D.facing = 2; D.sideFlip = false; }
            else if (ky < 0) D.facing = 1;
            else D.facing = 0;
            float speed = (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) ? 7.2f : 4.4f;
            float prevX = D.px, prevY = D.py;
            bool wallHit = false;
            if (kx != 0) {
                float nx = D.px + kx * speed * dt;
                if (duncombatTryBump((int)floorf(nx), (int)floorf(D.py))) {
                    // bump attack fired (or on cooldown) — never enter the tile
                } else if (dunBlocked(nx, D.py, 0.28f)) wallHit = true;
                else D.px = nx;
            } else {
                float ny = D.py + ky * speed * dt;
                if (duncombatTryBump((int)floorf(D.px), (int)floorf(ny))) {
                    // bump attack fired (or on cooldown) — never enter the tile
                } else if (dunBlocked(D.px, ny, 0.28f)) wallHit = true;
                else D.py = ny;
            }
            if (fabsf(D.px - prevX) + fabsf(D.py - prevY) > 0.0001f) {
                D.moving = true;
                D.animT += dt;
            } else if (wallHit) {
                pulseBlocked();
            }
        } else if (!D.path.empty()) {
            dungeonStepPath(dt);
            if (D.path.empty() && D.pendingInteract) {
                D.pendingInteract = false; D.pendingKind = 0;
                dungeonInteract(true, D.pendingChestId);
                return; // interaction can replace the floor or enter a dialogue
            }
            if (D.path.empty() && D.pendingKind != 0) {
                int kind = D.pendingKind;
                D.pendingKind = 0;
                dungeonInteract(false, 0, kind);
                return;   // descending stairs loads the next floor
            }
        }
    }

    // Menu keys, hero cards and hero clicks (the dungeon never tile-steps).
    duncombatHandleInput(dt);
    if (g.mode != MODE_DUNGEON) return;   // a menu may have opened
    if (!duncombatMenuOpen()) dungeonClickMove();

    // The leader's float position drives the caterpillar: crossing a tile is
    // one player step — one full enemy step follows, in the same instant.
    duncombatSyncLeader(D.px, D.py, D.moving);
    if (g.mode != MODE_DUNGEON) return;

    updateDungeonCamera(dt);
    duncombatSetCam(D.camX, D.camY);

    if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_E) || IsKeyPressed(KEY_ENTER)) {
        D.path.clear();
        D.pendingInteract = false; D.pendingKind = 0;
        dungeonInteract(false);
        return;
    }
    revealDungeon();
}

// 47-mask RM2K 8x8 quadrant autotile renderer operating on any 48x64 sub-block
static void drawDunRm2k(const Texture2D& tex, float ox, float oy,
                        float sx, float sy,
                        bool hN, bool hE, bool hS, bool hW,
                        bool hNW, bool hNE, bool hSW, bool hSE,
                        Color tint = WHITE) {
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
            DrawTexturePro(tex, { ox + ux, oy + uy, 8.0f, 8.0f },
                           { sx + qx * 8.0f, sy + qy * 8.0f, 8.0f, 8.0f },
                           { 0, 0 }, 0.0f, tint);
        }
    }
}

static uint8_t surfAt(int tx, int ty) {
    if (!inBounds(tx, ty)) return DS_NONE;
    size_t idx = (size_t)dIdx(tx, ty, D.F.w);
    return (idx < D.F.surf.size()) ? D.F.surf[idx] : (uint8_t)DS_NONE;
}

static bool isDunVoid(int tx, int ty) {
    if (!inBounds(tx, ty)) return true;
    if (D.F.tiles[dIdx(tx, ty, D.F.w)] == DT_FLOOR) return false;
    uint8_t s = surfAt(tx, ty);
    return s != DS_HAZARD && s != DS_WALL_U && s != DS_WALL_L;
}

// Biome-matched CC0 snes_dungeon.png atlas palette
struct DunBiomeAtlas {
    int rimCol, rimRow;       // 48x64 ceiling-cap rim autotile
    int wallCol, wallRow;     // 48x32 (3x2 tile) 2-row perspective north wall face
    int flrCol, flrRow;       // primary floor block origin
    int flrW, flrH;           // tile span (1x1 or 3x2 variation)
    int hazardKind;           // 0 = sapphire water, 1 = molten lava, 2 = abyss chasm
    bool vines;               // hanging cave vines on upper north walls
    bool prisonBars;          // dungeon bars on select crypt walls
    Color floorTint;
    Color wallTint;
    Color rimTint;
};

static DunBiomeAtlas biomeAtlasFor(int theme) {
    switch (theme) {
        case TH_MOSSY:
            return { 6, 8, 15, 7, 0, 12, 3, 4, 0, true,  false,
                     Color{226,236,214,255}, Color{226,232,216,255}, Color{215,222,204,255} };
        case TH_ROOTED:
            return { 6, 8, 15, 7, 0, 12, 3, 4, 0, true,  false,
                     Color{242,222,198,255}, Color{234,214,192,255}, Color{220,202,184,255} };
        case TH_AMBER:
            return { 9, 8, 12, 3, 0, 8, 3, 4, 1, false, false,
                     Color{246,214,168,255}, Color{248,208,162,255}, Color{234,200,156,255} };
        case TH_MIRE:
            return { 9, 12, 21, 0, 6, 4, 3, 4, 0, true, false,
                     Color{188,228,208,255}, Color{198,228,214,255}, Color{188,216,208,255} };
        case TH_HEATH:
            return { 6, 8, 15, 7, 6, 4, 3, 4, 0, false, false,
                     Color{224,220,206,255}, Color{216,218,214,255}, Color{208,210,206,255} };
        case TH_FROST:
            return { 6, 12, 12, 12, 6, 0, 3, 4, 0, false, false,
                     Color{226,240,255,255}, Color{228,242,255,255}, Color{210,232,255,255} };
        case TH_SUNSCORCH:
            return { 9, 8, 12, 3, 0, 8, 3, 4, 1, false, false,
                     Color{246,202,168,255}, Color{248,196,158,255}, Color{236,184,148,255} };
        case TH_CRYSTAL:
            return { 6, 12, 12, 12, 6, 4, 3, 4, 0, false, false,
                     Color{188,194,248,255}, Color{198,180,255,255}, Color{196,178,255,255} };
        case TH_SANCTUM:
            return { 9, 12, 21, 0, 18, 3, 1, 1, 0, false, false,
                     Color{246,236,208,255}, Color{246,232,198,255}, Color{234,220,188,255} };
        case TH_VOLCANO:
            return { 9, 8, 12, 3, 0, 8, 3, 4, 1, false, false,
                     Color{174,124,120,255}, Color{196,128,118,255}, Color{154,116,120,255} };
        case TH_MINE:
            return { 9, 8, 15, 7, 0, 12, 3, 4, 0, false, false,
                     Color{228,204,172,255}, Color{226,198,162,255}, Color{212,184,148,255} };
        case TH_CRYPT:
        default:
            return { 9, 12, 21, 0, 6, 4, 3, 4, 2, false, true,
                     Color{214,218,236,255}, Color{222,226,244,255}, Color{206,212,232,255} };
    }
}

static bool drawSnesDungeonProp(const Texture2D& sheet, const DunProp& p, float cx, float fy, int theme) {
    int col = -1, row = -1, cw = 1, ch = 1;
    // Exact bottom transparent-pixel padding in assets/tiles/snes_dungeon.png
    // so every static prop's visible base sits flush on the floor at fy.
    int padBot = 0;
    uint32_t ph = hash2i((int)(p.x * 13.0f), (int)(p.y * 17.0f), D.seed ^ 0x44AAu);
    switch (p.tex) {
        case DP_TORCH:      col = 23; row = 8;  cw = 1; ch = 2; padBot = 4; break; // standing tripod brazier
        case DP_STATUE:     col = (theme == TH_CRYPT || theme == TH_SUNSCORCH) ? 26 : 25;
                            row = 4;  cw = 1; ch = 2; padBot = 1; break;           // goddess / gargoyle statue
        case DP_PILLAR:     col = 26; row = 14; cw = 1; ch = 2; padBot = 1; break; // carved dungeon column
        case DP_CRYSTAL:    if (ph & 1u) { col = 20; row = 10; cw = 2; ch = 2; padBot = 1; }
                            else         { col = 22; row = 8;  cw = 1; ch = 2; padBot = 2; } break;
        case DP_BOULDER:    col = 22; row = 10; cw = 2; ch = 2; padBot = 3; break; // sculpted cavern boulder
        case DP_BARREL:     col = 27; row = 13; cw = 1; ch = 1; break;
        case DP_URN:        col = 28; row = 13; cw = 1; ch = 1; break;
        case DP_KEG:        col = 29; row = 13; cw = 1; ch = 1; padBot = 1; break;
        case DP_CRATE:      col = 29; row = 12; cw = 1; ch = 1; break;
        case DP_TABLE:      col = 26; row = 10; cw = 1; ch = 1; break;
        case DP_LONGTABLE:  col = 25; row = 12; cw = 3; ch = 1; break;
        case DP_STOOL:      col = 26; row = 11; cw = 1; ch = 1; padBot = 2; break;
        case DP_SHELF:      col = 29; row = 10; cw = 1; ch = 2; padBot = 7; break;
        case DP_CAVE_FORM0: col = 21; row = 8;  cw = 1; ch = 2; padBot = 2; break; // tall grey stalagmite
        case DP_CAVE_FORM1: col = 22; row = 12; cw = 1; ch = 1; padBot = 1; break; // grey stone cluster (same sheet, 1x1)
        case DP_CAVE_FORM2: col = 19; row = 9;  cw = 1; ch = 1; break;             // blue crystal spike
        case DP_CAVE_FORM3: col = 22; row = 8;  cw = 1; ch = 2; padBot = 2; break; // tall crystal spire
        case DP_CAVE_FORM4: col = (theme == TH_CRYPT) ? 27 : 29;
                            row = (theme == TH_CRYPT) ? 4  : 9;
                            cw = 1; ch = 1;
                            padBot = (theme == TH_CRYPT) ? 0 : 1; break;           // tombstone / skull & bones
        case DP_CAVE_FORM5: col = 20; row = 9;  cw = 1; ch = 1; break;             // rounded cave rock
        default: return false;
    }
    float sw = cw * 16.0f, sh = ch * 16.0f;
    float dx = floorf(cx - sw * 0.5f);
    float dy = floorf(fy - sh + (float)padBot);
    // OpenRTP dungeon props already have dark pixel-art bases; skip detached oval
    // drop shadows below them so boulders/crystals/shelves stay planted on the floor.
    DrawTexturePro(sheet, { col * 16.0f, row * 16.0f, sw, sh },
                   { dx, dy, sw, sh }, { 0, 0 }, 0.0f, WHITE);
    return true;
}

// ================================================================ draw
void dungeonDraw() {
    float shakeX = 0, shakeY = 0;
    if (g.shakeT > 0) {
        shakeX = sinf(g.totalTime * 60.0f) * g.shakeMag;
        shakeY = cosf(g.totalTime * 47.0f) * g.shakeMag;
    }
    float camX = roundf(D.camX - shakeX);
    float camY = roundf(D.camY - shakeY);
    if (D.hotSpring) {
        ClearBackground(Color{ 45, 89, 48, 255 });
        for (int y = 0; y < D.F.h; ++y) for (int x = 0; x < D.F.w; ++x) {
            float sx = x * TILE - camX, sy = y * TILE - camY;
            if (sx < -TILE || sy < -TILE || sx > g.vw || sy > g.vh) continue;
            Texture2D& grass = g.assets.grassTile[(x + y) & 1];
            if (grass.id) DrawTexturePro(grass, {0, 0, 16, 16}, {sx, sy, 16, 16}, {0, 0}, 0, WHITE);
        }
        // Rounded pool: water tiles x6..13, y4..8 minus the four corner tiles,
        // framed by a one-tile flagstone rim and a short path to the exit.
        int left = (int)(6 * TILE - camX), top = (int)(4 * TILE - camY);
        auto isWater = [](int x, int y) {
            if (x < 6 || x > 13 || y < 4 || y > 8) return false;
            return !((x == 6 || x == 13) && (y == 4 || y == 8));
        };
        auto isStone = [&](int x, int y) {
            if (x == 10 && y >= 10 && y <= D.F.entryTy) return true;
            if (x < 5 || x > 14 || y < 3 || y > 9) return false;
            if ((x == 5 || x == 14) && (y == 3 || y == 9)) return false;
            return !isWater(x, y);
        };
        const Texture2D& stone = g.assets.flagstoneFloor;
        const Color waterEdge = Color{ 38, 52, 74, 255 };
        const Color stoneEdge = Color{ 86, 80, 74, 255 };
        for (int y = 0; y < D.F.h; ++y) for (int x = 0; x < D.F.w; ++x) {
            float sx = x * TILE - camX, sy = y * TILE - camY;
            if (sx < -TILE || sy < -TILE || sx > g.vw || sy > g.vh) continue;
            if (isWater(x, y)) {
                if (g.assets.waterTile.id)
                    DrawTexturePro(g.assets.waterTile, {0, 0, 16, 16}, {sx, sy, 16, 16}, {0, 0}, 0, WHITE);
                else DrawRectangle((int)sx, (int)sy, TILE, TILE, Color{75, 160, 185, 255});
                if (!isWater(x, y - 1)) DrawRectangle((int)sx, (int)sy, TILE, 1, waterEdge);
                if (!isWater(x, y + 1)) DrawRectangle((int)sx, (int)sy + 15, TILE, 1, waterEdge);
                if (!isWater(x - 1, y)) DrawRectangle((int)sx, (int)sy, 1, TILE, waterEdge);
                if (!isWater(x + 1, y)) DrawRectangle((int)sx + 15, (int)sy, 1, TILE, waterEdge);
            } else if (isStone(x, y)) {
                if (stone.id) DrawTexturePro(stone, {0, 0, 16, 16}, {sx, sy, 16, 16}, {0, 0}, 0, WHITE);
                else DrawRectangle((int)sx, (int)sy, TILE, TILE, Color{105, 110, 94, 255});
                if (!isStone(x, y - 1) && !isWater(x, y - 1)) DrawRectangle((int)sx, (int)sy, TILE, 1, stoneEdge);
                if (!isStone(x, y + 1) && !isWater(x, y + 1)) DrawRectangle((int)sx, (int)sy + 15, TILE, 1, stoneEdge);
                if (!isStone(x - 1, y) && !isWater(x - 1, y)) DrawRectangle((int)sx, (int)sy, 1, TILE, stoneEdge);
                if (!isStone(x + 1, y) && !isWater(x + 1, y)) DrawRectangle((int)sx + 15, (int)sy, 1, TILE, stoneEdge);
            } else {
                // Sparse tufts and wildflowers on the surrounding meadow.
                uint32_t h = hash2i(x, y, D.seed ^ 0x40750u);
                if (h % 6u == 0u) {
                    Texture2D& tuft = g.assets.tuft[(h >> 8) % 3u];
                    if (tuft.id) DrawTexture(tuft, (int)sx, (int)sy, WHITE);
                } else if (h % 17u == 1u) {
                    Texture2D& flower = g.assets.flowers[(h >> 8) & 1u];
                    if (flower.id) DrawTexture(flower, (int)sx, (int)sy + 1, WHITE);
                }
            }
        }
        // Native-size props, bottom-aligned at (centre x, feet y) in world pixels,
        // drawn back to front: boulders and rubble hug the rim, reeds stand at the
        // water's edge, stone lanterns flank the pool and the path.
        struct Prop { const Texture2D* t; float cx, feet; };
        Prop props[] = {
            { &g.assets.lantern,  88.0f,  58.0f }, { &g.assets.lantern, 232.0f,  58.0f },
            { &g.assets.rock[1], 112.0f,  59.0f }, { &g.assets.rock[2], 152.0f,  62.0f },
            { &g.assets.rock[0], 200.0f,  61.0f }, { &g.assets.tree[0],   4.0f,  64.0f },
            { &g.assets.tree[1],  4.0f, 112.0f }, { &g.assets.tree[2],   4.0f, 176.0f },
            { &g.assets.tree[1], 316.0f,  88.0f }, { &g.assets.tree[0], 316.0f, 144.0f },
            { &g.assets.tree[2], 316.0f, 208.0f }, { &g.assets.boulder,  64.0f,  80.0f },
            { &g.assets.boulder, 240.0f,  84.0f }, { &g.assets.reeds,    88.0f, 102.0f },
            { &g.assets.reeds,   232.0f, 118.0f }, { &g.assets.reeds,    88.0f, 130.0f },
            { &g.assets.bush[0],  44.0f, 122.0f }, { &g.assets.bush[1], 276.0f, 150.0f },
            { &g.assets.bush[0],  56.0f, 190.0f }, { &g.assets.rock[0],  96.0f, 174.0f },
            { &g.assets.mushroom, 72.0f, 176.0f }, { &g.assets.rock[2], 232.0f, 172.0f },
            { &g.assets.lantern, 156.0f, 192.0f }, { &g.assets.lantern, 180.0f, 192.0f },
            { &g.assets.bench,   216.0f, 184.0f }, { &g.assets.stump,   248.0f, 196.0f },
        };
        std::sort(std::begin(props), std::end(props), [](const Prop& a, const Prop& b) { return a.feet < b.feet; });
        // Tree line along the north edge, irregular in kind and spacing.
        for (int x = 1; x < D.F.w; x += 3) {
            uint32_t h = hash2i(x, 1, D.seed ^ 0x7233u);
            Texture2D& tree = g.assets.tree[h % 3u];
            if (!tree.id) continue;
            float cx = x * TILE + (float)(h >> 8 & 15u) - 8.0f;
            DrawTexture(tree, (int)(cx - tree.width / 2 - camX), (int)(TILE + (float)(h >> 12 & 7u) - tree.height - camY), WHITE);
        }
        for (const Prop& p : props) {
            if (!p.t->id) continue;
            DrawTexture(*p.t, (int)(p.cx - p.t->width / 2 - camX), (int)(p.feet - p.t->height - camY), WHITE);
        }
        // Tree line along the south edge, drawn after the props; the gap keeps the exit path clear.
        for (int x = 1; x < D.F.w; x += 3) {
            if (x == D.F.entryTx) continue;
            uint32_t h = hash2i(x, 15, D.seed ^ 0x7233u);
            Texture2D& tree = g.assets.tree[h % 3u];
            if (!tree.id) continue;
            float cx = x * TILE + (float)(h >> 8 & 15u) - 8.0f;
            DrawTexture(tree, (int)(cx - tree.width / 2 - camX), (int)(15 * TILE + (float)(h >> 12 & 7u) - tree.height - camY), WHITE);
        }
        if (D.bathTime > 0.0f) {
            for (int i = 0; i < 3; ++i) {
                if (!heroJoined(i)) continue;
                float cx = left + 28.0f + i * 36.0f;
                float waterline = top + 45.0f + (float)((int)(g.totalTime * 2 + i) & 1);
                drawHeroWalkSprite(g.party[i], 0, 0,
                                   {floorf(cx - 12), floorf(waterline - 22), 24, 32});
                // Cover the lower sprite with water to show the party soaking.
                DrawTexturePro(g.assets.waterTile, {0, 0, 16, 10}, {cx - 12, waterline, 16, 10}, {0, 0}, 0, WHITE);
                DrawTexturePro(g.assets.waterTile, {0, 0, 8, 10}, {cx + 4, waterline, 8, 10}, {0, 0}, 0, WHITE);
                DrawLine((int)cx - 10, (int)waterline, (int)cx + 10, (int)waterline, Color{174, 225, 224, 255});
            }
        } else {
            for (int i = 0; i < 3; ++i)
                if (heroJoined(i)) duncombatDrawHero(i, camX, camY);
        }
        if (D.bathTime <= 0.0f) {
            if (D.px >= 5.0f && D.px <= 15.0f && D.py >= 3.0f && D.py <= 10.0f)
                drawWorldLabel("E: Bathe", left + 4 * TILE, top - 16.0f, WHITE, 8);
            float dx = D.F.entryTx + 0.5f - D.px, dy = D.F.entryTy + 0.5f - D.py;
            if (dx * dx + dy * dy < 1.3f * 1.3f)
                drawWorldLabel("E: Leave", D.F.entryTx * TILE + 8.0f - camX,
                               D.F.entryTy * TILE - camY - 28.0f, WHITE, 8);
        }
        if (g.mode == MODE_DUNGEON) drawToast();
        return;
    }
    ThemeVis vis = themeVisual(D.theme);
    // Pure crisp SNES void black matching our harmonized 47-mask ceiling rim caps
    ClearBackground(Color{ 8, 9, 13, 255 });

    int x0 = (int)floorf(camX / TILE) - 1;
    int y0 = (int)floorf(camY / TILE) - 2;
    int x1 = x0 + g.vw / TILE + 3;
    int y1 = y0 + g.vh / TILE + 4;

    const Texture2D& sheet = g.assets.snesDungeon;
    const bool useSnes = (sheet.id != 0 && D.F.surf.size() == D.F.tiles.size());
    const DunBiomeAtlas ba = biomeAtlasFor(D.theme);
    const int waterFrame = (int)(g.totalTime * 3.2f) % 3;

    // --- 1. Ground, recessed subterranean water/lava/chasm, 2-row north walls & 47-mask ceiling rims
    for (int ty = y0; ty <= y1; ty++) {
        for (int tx = x0; tx <= x1; tx++) {
            float sx = tx * TILE - camX, sy = ty * TILE - camY;
            if (!useSnes) {
                if (cellOpen(tx, ty))
                    DrawRectangle((int)sx, (int)sy, TILE, TILE, Color{ 84, 76, 92, 255 });
                continue;
            }
            if (!inBounds(tx, ty)) continue;

            uint8_t s = surfAt(tx, ty);
            bool open = cellOpen(tx, ty);
            uint32_t th = hash2i(tx, ty, D.seed ^ (uint32_t)D.floor * 1877u);

            if (open) {
                // Base biome dungeon floor tile (varied organically inside tile span)
                int fc = ba.flrCol + (int)((tx * 3 + ty * 5) % ba.flrW);
                int fr = ba.flrRow + (int)((tx + ty * 2) % ba.flrH);
                // Avoid volcanic crack center tile (13,1) repeating too often; sprinkle naturally
                if (ba.flrCol == 12 && ba.flrRow == 0 && fc == 13 && fr == 1 && (th % 7u) != 0u) fc = 12;
                if (ba.flrCol == 15 && ba.flrRow == 4 && fc == 16 && fr == 5 && (th % 6u) != 0u) fc = 15;
                if (ba.flrCol == 15 && ba.flrRow == 13 && fc == 16 && (th % 5u) != 0u) fc = 15;
                DrawTexturePro(sheet, { fc * 16.0f, fr * 16.0f, 16.0f, 16.0f },
                               { sx, sy, TILE, TILE }, { 0, 0 }, 0.0f, ba.floorTint);

                // Theme-specific subtle hand-tiled SNES floor accents (seamless only!)
                if (s == DS_NONE && D.theme == TH_SANCTUM && ((tx % 4 == 0) && (ty % 4 == 0))) {
                    DrawTexturePro(sheet, { 19 * 16.0f, 3 * 16.0f, 16.0f, 16.0f },
                                   { sx, sy, TILE, TILE }, { 0, 0 }, 0.0f, Fade(ba.floorTint, 0.85f));
                } else if (s == DS_NONE && (th % 19u) == 0u &&
                           (D.theme == TH_MOSSY || D.theme == TH_ROOTED || D.theme == TH_MIRE || D.theme == TH_HEATH || D.theme == TH_CRYPT)) {
                    int dc = (D.theme == TH_CRYPT) ? 19 : (22 + (int)(th & 1u));
                    int dr = 3;
                    DrawTexturePro(sheet, { dc * 16.0f, dr * 16.0f, 16.0f, 16.0f },
                                   { sx, sy, TILE, TILE }, { 0, 0 }, 0.0f, Fade(ba.floorTint, 0.35f));
                }

                // 47-mask verdant moss bed overlay
                if (s == DS_RAIL_H) {
                    DrawTexturePro(sheet, { 26 * 16.0f, 3 * 16.0f, 16.0f, 16.0f },
                                   { sx, sy, TILE, TILE }, { 0, 0 }, 0.0f, Color{ 238, 226, 206, 255 });
                } else if (s == DS_RAIL_V) {
                    DrawTexturePro(sheet, { 24 * 16.0f, 4 * 16.0f, 16.0f, 16.0f },
                                   { sx, sy, TILE, TILE }, { 0, 0 }, 0.0f, Color{ 238, 226, 206, 255 });
                } else if (s == DS_MOSS) {
                    auto isM = [&](int x, int y) { return surfAt(x, y) == DS_MOSS; };
                    drawDunRm2k(sheet, 3 * 16.0f, 12 * 16.0f, sx, sy,
                                isM(tx, ty - 1), isM(tx + 1, ty), isM(tx, ty + 1), isM(tx - 1, ty),
                                isM(tx - 1, ty - 1), isM(tx + 1, ty - 1),
                                isM(tx - 1, ty + 1), isM(tx + 1, ty + 1),
                                Color{ 214, 232, 206, 235 });
                } else if (s == DS_ICE) {
                    auto isI = [&](int x, int y) { return surfAt(x, y) == DS_ICE; };
                    drawDunRm2k(sheet, 9 * 16.0f, 0.0f, sx, sy,
                                isI(tx, ty - 1), isI(tx + 1, ty), isI(tx, ty + 1), isI(tx - 1, ty),
                                isI(tx - 1, ty - 1), isI(tx + 1, ty - 1),
                                isI(tx - 1, ty + 1), isI(tx + 1, ty + 1),
                                ba.floorTint);
                } else if (s == DS_BRIDGE) {
                    // Draw glowing hazard peek right underneath bridge rails, then wooden plank bridge!
                    if (ba.hazardKind == 0) {
                        DrawTexturePro(sheet, { waterFrame * 16.0f, 4 * 16.0f, 16.0f, 16.0f },
                                       { sx, sy, TILE, TILE }, { 0, 0 }, 0.0f, WHITE);
                    } else if (ba.hazardKind == 1) {
                        DrawTexturePro(sheet, { 4 * 16.0f, 10 * 16.0f, 16.0f, 16.0f },
                                       { sx, sy, TILE, TILE }, { 0, 0 }, 0.0f, WHITE);
                    } else {
                        DrawRectangle((int)sx, (int)sy, TILE, TILE, Color{ 10, 11, 18, 255 });
                    }
                    bool hzStream = (surfAt(tx - 1, ty) == DS_HAZARD || surfAt(tx + 1, ty) == DS_HAZARD);
                    if (hzStream) {
                        // Horizontal river -> vertical bridge planks (col 21, rows 5..6)
                        DrawTexturePro(sheet, { 21 * 16.0f, 5 * 16.0f, 16.0f, 16.0f },
                                       { sx, sy, TILE, TILE }, { 0, 0 }, 0.0f, WHITE);
                    } else {
                        // Vertical river -> horizontal bridge planks (cols 22, row 4)
                        DrawTexturePro(sheet, { 22 * 16.0f, 4 * 16.0f, 16.0f, 16.0f },
                                       { sx, sy, TILE, TILE }, { 0, 0 }, 0.0f, WHITE);
                    }
                } else if (s == DS_CARPET) {
                    // 9-slice ornate gold-trimmed crimson shrine carpet (cols 18..20, rows 4..6)!
                    bool cN = surfAt(tx, ty - 1) == DS_CARPET;
                    bool cS = surfAt(tx, ty + 1) == DS_CARPET;
                    bool cW = surfAt(tx - 1, ty) == DS_CARPET;
                    bool cE = surfAt(tx + 1, ty) == DS_CARPET;
                    int cc = !cW ? 18 : (!cE ? 20 : 19);
                    int cr = !cN ? 4  : (!cS ? 6  : 5);
                    if (!cW && !cE) cc = 19;
                    if (!cN && !cS) cr = 5;
                    DrawTexturePro(sheet, { cc * 16.0f, cr * 16.0f, 16.0f, 16.0f },
                                   { sx, sy, TILE, TILE }, { 0, 0 }, 0.0f, WHITE);
                } else if (s == DS_CHECKER) {
                    // Lufia II marble/slate diamond-crisp checkerboard inlay (Map 5 tower & sanctum dais!)
                    bool lightSq = ((tx + ty) & 1) == 0;
                    Color sq = lightSq ? Color{ 218, 224, 232, 92 } : Color{ 20, 32, 48, 108 };
                    DrawRectangle((int)sx, (int)sy, TILE, TILE, sq);
                    DrawRectangleLines((int)sx, (int)sy, TILE, TILE,
                                       lightSq ? Color{ 242, 246, 252, 65 } : Color{ 10, 18, 28, 75 });
                }

                // Tight 1px SNES wall-to-floor contact seam (no thick dark undercut bar
                // that makes vertical north walls look like they hover above the floor).
                if (!cellOpen(tx, ty - 1) && surfAt(tx, ty - 1) != DS_HAZARD)
                    DrawRectangle((int)sx, (int)sy, TILE, 1, Fade(BLACK, 0.14f));
                if (!cellOpen(tx - 1, ty) && surfAt(tx - 1, ty) != DS_HAZARD)
                    DrawRectangle((int)sx, (int)sy, 1, TILE, Fade(BLACK, 0.12f));
                if (!cellOpen(tx + 1, ty) && surfAt(tx + 1, ty) != DS_HAZARD)
                    DrawRectangle((int)sx + TILE - 1, (int)sy, 1, TILE, Fade(BLACK, 0.10f));
            } else if (s == DS_HAZARD) {
                auto isH = [&](int x, int y) {
                    uint8_t k = surfAt(x, y);
                    return k == DS_HAZARD || k == DS_BRIDGE;
                };
                if (ba.hazardKind == 0) {
                    // Deep animated sapphire subterranean water + crisp dark shoreline rim!
                    DrawTexturePro(sheet, { waterFrame * 16.0f, 4 * 16.0f, 16.0f, 16.0f },
                                   { sx, sy, TILE, TILE }, { 0, 0 }, 0.0f, Color{ 222, 236, 255, 255 });
                    if (!isH(tx, ty - 1)) DrawRectangle((int)sx, (int)sy, TILE, 3, Color{ 16, 42, 82, 210 });
                    if (!isH(tx, ty + 1)) DrawRectangle((int)sx, (int)sy + TILE - 2, TILE, 2, Color{ 102, 166, 224, 150 });
                    if (!isH(tx - 1, ty)) DrawRectangle((int)sx, (int)sy, 2, TILE, Color{ 16, 42, 82, 190 });
                    if (!isH(tx + 1, ty)) DrawRectangle((int)sx + TILE - 2, (int)sy, 2, TILE, Color{ 16, 42, 82, 190 });
                } else if (ba.hazardKind == 1) {
                    // 47-mask glowing molten lava autotile (cols 3..5, rows 8..11)!
                    float pulse = 0.92f + 0.08f * sinf(g.totalTime * 3.8f + (float)(tx + ty));
                    Color lt{ 255, (unsigned char)(238 * pulse), (unsigned char)(215 * pulse), 255 };
                    drawDunRm2k(sheet, 3 * 16.0f, 8 * 16.0f, sx, sy,
                                isH(tx, ty - 1), isH(tx + 1, ty), isH(tx, ty + 1), isH(tx - 1, ty),
                                isH(tx - 1, ty - 1), isH(tx + 1, ty - 1),
                                isH(tx - 1, ty + 1), isH(tx + 1, ty + 1), lt);
                } else {
                    // 47-mask deep abyss chasm autotile (cols 9..11, rows 4..7)!
                    drawDunRm2k(sheet, 9 * 16.0f, 4 * 16.0f, sx, sy,
                                isH(tx, ty - 1), isH(tx + 1, ty), isH(tx, ty + 1), isH(tx - 1, ty),
                                isH(tx - 1, ty - 1), isH(tx + 1, ty - 1),
                                isH(tx - 1, ty + 1), isH(tx + 1, ty + 1), WHITE);
                }
            } else if (s == DS_WALL_U || s == DS_WALL_L) {
                // TRUE 2-row (32px) perspective vertical north wall face!
                int wc = ba.wallCol + (std::abs(tx) % 3);
                int wr = ba.wallRow + ((s == DS_WALL_L) ? 1 : 0);
                DrawTexturePro(sheet, { wc * 16.0f, wr * 16.0f, 16.0f, 16.0f },
                               { sx, sy, TILE, TILE }, { 0, 0 }, 0.0f, ba.wallTint);
                if (s == DS_WALL_U) {
                    // Crisp overhanging rim lip shadow right beneath ceiling cap
                    DrawRectangle((int)sx, (int)sy, TILE, 2, Fade(BLACK, 0.38f));
                    if (ba.vines && (th % 7u) == 0u) {
                        int vc = 27 + (int)(th % 3u);
                        DrawTexturePro(sheet, { vc * 16.0f, 5 * 16.0f, 16.0f, 16.0f },
                                       { sx, sy + 2.0f, 16.0f, 16.0f }, { 0, 0 }, 0.0f, WHITE);
                    } else if (ba.prisonBars && (th % 13u) == 0u && surfAt(tx, ty + 1) == DS_WALL_L) {
                        DrawTexturePro(sheet, { 24 * 16.0f, 6 * 16.0f, 16.0f, 32.0f },
                                       { sx, sy, 16.0f, 32.0f }, { 0, 0 }, 0.0f, WHITE);
                    } else if ((th % 19u) == 0u) {
                        DrawTexturePro(sheet, { 27 * 16.0f, 8 * 16.0f, 16.0f, 16.0f },
                                       { sx, sy + 4.0f, 16.0f, 16.0f }, { 0, 0 }, 0.0f, Fade(WHITE, 0.78f));
                    }
                } else {
                    // Subtle 1px grounded bottom edge meeting floor cleanly
                    DrawRectangle((int)sx, (int)sy + TILE - 1, TILE, 1, Fade(BLACK, 0.20f));
                }
            } else {
                // Solid void ceiling cap — draw 47-mask beveled rim ONLY on tiles adjacent to interior!
                bool adj = false;
                for (int dy = -1; dy <= 1 && !adj; ++dy)
                    for (int dx = -1; dx <= 1 && !adj; ++dx)
                        if ((dx || dy) && !isDunVoid(tx + dx, ty + dy)) adj = true;
                if (adj) {
                    drawDunRm2k(sheet, ba.rimCol * 16.0f, ba.rimRow * 16.0f, sx, sy,
                                isDunVoid(tx, ty - 1), isDunVoid(tx + 1, ty),
                                isDunVoid(tx, ty + 1), isDunVoid(tx - 1, ty),
                                isDunVoid(tx - 1, ty - 1), isDunVoid(tx + 1, ty - 1),
                                isDunVoid(tx - 1, ty + 1), isDunVoid(tx + 1, ty + 1),
                                ba.rimTint);
                }
            }
        }
    }

    // --- 2. Wall-mounted torches right on south-facing 2-row north walls
    for (const auto& sc : D.F.sconces) {
        if (!useSnes) break;
        if (!cellOpen(sc.first, sc.second + 1)) continue; // keep torches mounted on clean vertical faces!
        if (surfAt(sc.first, sc.second) != DS_WALL_L || surfAt(sc.first, sc.second - 1) != DS_WALL_U) continue;
        float sx = sc.first * TILE - camX;
        float sy = sc.second * TILE - camY;
        if (sx < -24 || sx > g.vw + 24 || sy < -24 || sy > g.vh + 24) continue;
        if (D.theme == TH_FROST) {
            DrawTexturePro(sheet, { 28 * 16.0f, 3 * 16.0f, 16.0f, 16.0f },
                           { sx, sy - 6.0f, 16.0f, 16.0f }, { 0, 0 }, 0.0f, Color{ 195, 232, 255, 255 });
        } else {
            DrawTexturePro(sheet, { 24 * 16.0f, 8 * 16.0f, 16.0f, 16.0f },
                           { sx, sy - 6.0f, 16.0f, 16.0f }, { 0, 0 }, 0.0f, WHITE);
        }
    }

    // --- 3. Glowing arcane magic circles underneath unawakened/lit rune stones!
    if (useSnes && !guardianCleared()) {
        for (size_t i = 0; i < D.F.runes.size(); ++i) {
            float rx = (D.F.runes[i].first + 0.5f) * TILE - camX;
            float ry = (D.F.runes[i].second + 0.5f) * TILE - camY;
            bool lit = (D.runeMask & (1 << (int)i)) != 0;
            Color rc = lit ? Color{ 255, 224, 128, 215 } : Color{ 138, 194, 255, 185 };
            DrawTexturePro(sheet, { 21 * 16.0f, 14 * 16.0f, 48.0f, 32.0f },
                           { floorf(rx - 24.0f), floorf(ry - 16.0f), 48.0f, 32.0f },
                           { 0, 0 }, 0.0f, rc);
        }
    }

    // --- 4. Stair decals (with carved stone entrance framing)
    if (g.assets.stairUp.id) {
        float sx = D.F.entryTx * TILE - camX, sy = D.F.entryTy * TILE - camY;
        DrawTexturePro(g.assets.stairUp, { 0, 0, (float)g.assets.stairUp.width, (float)g.assets.stairUp.height },
                       { sx, sy, TILE, TILE }, { 0, 0 }, 0.0f, WHITE);
    }
    if (D.F.downTx >= 0 && g.assets.stairDown.id) {
        float sx = D.F.downTx * TILE - camX, sy = D.F.downTy * TILE - camY;
        DrawTexturePro(g.assets.stairDown, { 0, 0, (float)g.assets.stairDown.width, (float)g.assets.stairDown.height },
                       { sx, sy, TILE, TILE }, { 0, 0 }, 0.0f, WHITE);
    }

    // --- click flash
    if (D.clickFlashT > 0) {
        float sx = D.clickFlashX * TILE - camX, sy = D.clickFlashY * TILE - camY;
        DrawRectangleLines((int)(sx - 6), (int)(sy - 6), 12, 12,
                           Fade(Color{ 255, 232, 150, 255 }, D.clickFlashT));
    }

    // --- 5. Y-sorted actors & CC0 SNES props
    struct Item { float footY; int kind; int idx; };
    static std::vector<Item> list;
    list.clear();
    for (int i = 0; i < (int)D.F.props.size(); i++)
        list.push_back({ D.F.props[i].y * TILE, 0, i });
    for (int i = 0; i < (int)D.F.chests.size(); i++)
        list.push_back({ (D.F.chests[i].ty + 1.0f) * TILE, 1, i });
    if (!guardianCleared()) {
        for (int i = 0; i < (int)D.F.runes.size(); ++i)
            list.push_back({ (D.F.runes[i].second + 0.8f) * TILE, 4, i });
        // While the guardian fight is live it is drawn from the combat roster
        // (with its HP pip and hit flashes), not as a static vault sentinel.
        if (!duncombatBossOnField())
            list.push_back({ (D.F.vaultTy + 0.85f) * TILE, 5, 0 });
    }
    // The caterpillar and the floor's monsters are the combat roster's actors.
    for (int slot = 0; slot < 3; ++slot) {
        if (!heroJoined(slot)) continue;
        list.push_back({ duncombatHeroSortY(slot), 6, slot });
    }
    for (int i = 0; i < duncombatFoeCount(); ++i)
        list.push_back({ duncombatFoeSortY(i), 7, i });
    std::stable_sort(list.begin(), list.end(),
                     [](const Item& a, const Item& b) { return a.footY < b.footY; });

    for (const auto& it : list) {
        if (it.kind == 0) {
            const DunProp& p = D.F.props[it.idx];
            float cx = p.x * TILE - camX;
            float fy = (p.y + 0.45f) * TILE - camY;
            if (cx < -48 || cx > g.vw + 48 || fy < -48 || fy > g.vh + 48) continue;
            if (!useSnes || !drawSnesDungeonProp(sheet, p, cx, fy, D.theme)) {
                Texture2D* t = dunPropTexture(p.tex);
                if (!t || t->id == 0) continue;
                texFootLocal(*t, cx, fy);
            }
        } else if (it.kind == 1) {
            const DunChest& c = D.F.chests[it.idx];
            bool opened = g.openedChests.count(c.id) > 0;
            Texture2D& t = opened ? g.assets.chestOpen : g.assets.chestClosed;
            float cx = (c.tx + 0.5f) * TILE - camX;
            float fy = (c.ty + 1.0f) * TILE - camY;
            DrawEllipse((int)cx, (int)fy - 1, 6.0f, 2.5f, Fade(BLACK, 0.28f));
            texFootLocal(t, cx, fy, opened ? WHITE : Color{ 255, 242, 204, 255 });
        } else if (it.kind == 4) {
            const auto& rune = D.F.runes[it.idx];
            float sx = (rune.first + 0.5f) * TILE - camX;
            float sy = (rune.second + 0.85f) * TILE - camY;
            bool lit = (D.runeMask & (1 << it.idx)) != 0;
            if (useSnes) {
                // snes_dungeon.png tile (29,3,1x2) has 6px transparent bottom padding.
                DrawTexturePro(sheet, { 29 * 16.0f, 3 * 16.0f, 16.0f, 32.0f },
                               { floorf(sx - 8.0f), floorf(sy - 32.0f + 6.0f), 16.0f, 32.0f },
                               { 0, 0 }, 0.0f, lit ? Color{ 255, 234, 140, 255 } : Color{ 175, 220, 255, 255 });
            } else {
                texFootLocal(g.assets.crystal, sx, sy, lit ? Color{255, 232, 145, 255} : Color{170, 205, 255, 255});
            }
            float dx = D.px - rune.first - 0.5f, dy = D.py - rune.second - 0.5f;
            if (dx * dx + dy * dy < 16.0f)
                drawWorldLabel(lit ? "AWAKE" : "RUNE", sx, sy - 33, Color{215, 232, 255, 255}, 8);
        } else if (it.kind == 5) {
            const float sc = enemyDungeonScale(D.guardian, true);
            const bool flying = enemyIsFlying(D.guardian);
            float bob = flying ? (-3.0f + sinf(g.totalTime * 3.2f) * 1.4f) : 0.0f;
            float sx = (D.F.vaultTx + 0.5f) * TILE - camX;
            float sy = (D.F.vaultTy + 0.85f) * TILE - camY;
            float dx = D.px - D.F.vaultTx - 0.5f, dy = D.py - D.F.vaultTy - 0.5f;
            int gDir = 2; // default south facing
            if (dx * dx + dy * dy < 36.0f) {
                if (fabsf(dx) > fabsf(dy)) gDir = (dx >= 0.0f) ? 1 : 3;
                else                       gDir = (dy >= 0.0f) ? 2 : 0;
            }
            float shRx = std::max(8.0f, 24.0f * sc * 0.36f);
            DrawEllipse((int)sx, (int)sy - 1, shRx, 3.2f, Fade(BLACK, flying ? 0.28f : 0.42f));
            int animStep = (int)floorf(g.totalTime * (flying ? 4.8f : 2.8f));
            drawMonsterSprite(D.guardian, gDir, animStep, sx, sy + bob, sc, WHITE);
            if (dx * dx + dy * dy < 36.0f) {
                float visH = (float)enemyVisualHeight(D.guardian, gDir) * sc;
                drawWorldLabel(runesLit() ? "GUARDIAN" : "SEALED VAULT", sx,
                               sy - visH + std::min(0.0f, bob) - 14.0f,
                               Color{255, 214, 152, 255}, 8);
            }
        } else if (it.kind == 6) {
            duncombatDrawHero(it.idx, camX, camY);
        } else {
            duncombatDrawFoe(it.idx, camX, camY);
        }
    }

    // --- 6. Seamless combat overlay: PVFX sheets, floaters, then the HUD
    if (duncombatSession()) duncombatDrawOverlay(camX, camY);

    // --- 7. Crisp SNES atmospheric tint (never muddy!)
    DrawRectangle(0, 0, g.vw, g.vh, Fade(vis.fog, 0.11f));

    if (duncombatSession()) duncombatDrawHud();

    // No other HUD furniture on the dungeon screen: only the transient toast.
    if (g.mode == MODE_DUNGEON) drawToast();
}

// -- theme accessors for HUD and music
int dungeonTheme() { return D.active ? D.theme : -1; }
const char* dungeonThemeName() { return D.active ? D.themeName.c_str() : ""; }
const char* dungeonFullName() {
    static char buf[128];
    if (!D.active) return "";
    if (D.hotSpring) return D.name.c_str();
    snprintf(buf, sizeof(buf), "%s — %s", D.name.c_str(), D.themeName.c_str());
    return buf;
}
MusicCue dungeonMusicCue() {
    if (!D.active || D.hotSpring) return MUS_FEN;
    return dunThemeMusic(D.theme);
}
