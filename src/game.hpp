// game.hpp — shared state and types for "A Place for Agents"
//
// An endless SNES-style JRPG.  The hero starts in a village, the world keeps
// generating around them, and everything is drawn with adapted OpenRTP art.
#pragma once

#include "raylib.h"
#include <functional>
#include <string>
#include <vector>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <climits>
#include <cstdio>
#include <unordered_set>
#include <unordered_map>
#include <algorithm>
#include "battle_fx.hpp"

constexpr int RENDER_VW = 256;  // native SNES framebuffer width
constexpr int RENDER_VH = 224;  // native SNES framebuffer height (shown 4:3)
constexpr int BASE_VW = 256;    // UI layout reference == the framebuffer
constexpr int BASE_VH = 224;
constexpr int VRES_W = 256;     // UI layout width
constexpr int VRES_H = 224;     // UI layout height
constexpr int TILE = 16;

// Antique dark-leather & gilded-bronze UI palette
namespace UiCol {
    constexpr Color GUTTER     { 24,  16,  13, 255 }; // outer dark seam / menu void
    constexpr Color ESPRESSO   { 25,  17,  14, 255 }; // recessed channel & card gutter
    constexpr Color CARD       { 38,  24,  18, 255 }; // dark roasted espresso compartment fill
    constexpr Color CARD_SEL   { 54,  34,  23, 255 }; // highlighted compartment fill
    constexpr Color WALNUT     { 66,  41,  27, 255 }; // warm toasted walnut sidebar/panel fill
    constexpr Color SADDLE     { 92,  56,  36, 255 }; // active leather button / selected row
    constexpr Color SADDLE_HI  { 112, 70,  44, 255 }; // hovered leather button fill
    constexpr Color MAHOGANY   { 76,  46,  29, 255 }; // raised outer molding / subtle dividers
    constexpr Color BRONZE     { 124, 84,  38, 255 }; // unselected panel hairline
    constexpr Color GILD       { 222, 176, 98, 255 }; // active highlight / gilded trim
    constexpr Color GILD_LT    { 246, 222, 160, 255 }; // bright specular gold
    constexpr Color CREAM      { 235, 210, 172, 255 }; // primary parchment-cream text
    constexpr Color CREAM_HI   { 246, 228, 194, 255 }; // focused/active text
    constexpr Color MUTED      { 184, 152, 118, 255 }; // secondary hint / label ink
    constexpr Color DISABLED   { 126, 100, 78, 220 }; // unavailable entry ink
    constexpr Color HP_GREEN   { 68,  192, 89, 255 }; // vibrant green HP gauge
    constexpr Color HP_WARN    { 222, 168, 62, 255 }; // amber low-HP gauge
    constexpr Color HP_CRIT    { 216, 78,  68, 255 }; // crimson critical-HP gauge
    constexpr Color MP_BLUE    { 52,  136, 221, 255 }; // vibrant blue MP gauge
    constexpr Color BAR_BACK   { 26,  17,  13, 255 }; // recessed dark gauge trough
    constexpr Color POSITIVE   { 122, 226, 138, 255 }; // stat delta / heal / ok
    constexpr Color MP_TEXT    { 132, 190, 240, 255 }; // MP numeric accent
    constexpr Color DANGER     { 236, 118, 102, 255 }; // KO / quit / unaffordable
    constexpr Color POISON     { 206, 146, 232, 255 }; // PSN status tag
}

// ============================================================== items
// klassMask: bit0..5 = Knight..Ranger; 0 = any class may equip.
enum KlassMask {
    KM_ANY     = 0,
    KM_KNIGHT  = 1 << 0,
    KM_MAGE    = 1 << 1,
    KM_CLERIC  = 1 << 2,
    KM_ROGUE   = 1 << 3,
    KM_PALADIN = 1 << 4,
    KM_RANGER  = 1 << 5,
};
enum ItemId {
    // consumables
    IT_POTION = 0, IT_HIPOTION, IT_MEGAPOTION,
    IT_ETHER, IT_HIETHER, IT_ELIXIR,
    IT_ANTIDOTE, IT_REMEDY,
    IT_PHOENIX, IT_SMOKE_BOMB,
    // weapons — knightly steel
    IT_SWORD_BRONZE, IT_SWORD_IRON, IT_SWORD_STEEL,
    IT_SWORD_MYTHRIL, IT_SWORD_DRAGON,
    IT_WAR_AXE, IT_HALBERD,
    // weapons — arcane
    IT_STAFF_OAK, IT_ROD_IRON, IT_STAFF_SAGE,
    // weapons — devotional
    IT_MACE_BRASS, IT_MACE_HOLY,
    // weapons — light & ranged (any class)
    IT_DAGGER, IT_HUNTER_BOW,
    // armour
    IT_ARMOR_LEATHER, IT_ARMOR_CHAIN, IT_ARMOR_PLATE,
    IT_ARMOR_MYTHRIL, IT_ARMOR_DRAGON,
    IT_ROBE_SILK, IT_ROBE_ARCHMAGE,
    // shields & accessories
    IT_SHIELD_WOOD, IT_SHIELD_IRON, IT_SHIELD_KITE,
    IT_RING_POWER, IT_AMULET_MANA,
    IT_RING_WAR, IT_RING_SAGE, IT_AMULET_GUARD, IT_BOOTS_SWIFT,
    // key items
    IT_RUSTY_KEY, IT_LOCKET, IT_CROWN, IT_STAR_METAL,
    // --- Phase 3 expanded catalog (IDs 44..73; keeps V9 save indices 0..43 stable!) ---
    // consumables (+4)
    IT_HERB_TEA, IT_MAGIC_DROP, IT_TURBO_TONIC, IT_STAR_ELIXIR,
    // weapons (+12: heavy, elemental swords, arcane staves, devotional maces, light/ranged)
    IT_BATTLE_AXE, IT_GREAT_SPEAR, IT_FLAME_BLADE, IT_FROST_BRAND, IT_RUNE_BLADE, IT_SOLAR_BLADE,
    IT_CRYSTAL_ROD, IT_ASTRAL_STAFF, IT_SILVER_MACE, IT_SERAPH_MACE,
    IT_THIEF_DAGGER, IT_ELVEN_BOW,
    // armors (+6: light ranger, mid/heavy plate, vestments & endgame robes)
    IT_HIDE_COAT, IT_SCALE_MAIL, IT_KNIGHT_CUIRASS, IT_AEGIS_PLATE,
    IT_CLERIC_VESTMENT, IT_STAR_ROBE,
    // shields (+4, dedicated IK_SHIELD equipment slot!)
    IT_SHIELD_BUCKLER, IT_SHIELD_SILVER, IT_SHIELD_MYTHRIL, IT_SHIELD_DRAGON,
    // accessories (+4)
    IT_FEATHER_CHARM, IT_RUBY_PENDANT, IT_SAPPHIRE_BROOCH, IT_HERO_CREST,
    IT_BASE_COUNT,
    // Consumables and key items never have gear variants, so the first variant
    // ids (Potion's block) are unused. The harbor items live there, which
    // leaves IT_COUNT, every save struct and existing saves unchanged.
    IT_SUSHI = IT_BASE_COUNT, IT_FISHING_ROD,
    // Lore-layer consumables (Alderich & Erathor), claimed from the unused
    // variant slots of consumable bases exactly like the harbor items above:
    // consumables never roll gear variants, so these ids are free in every
    // save ever written. IT_COUNT and the v11 save layout stay unchanged.
    IT_HEARTH_COAL = IT_BASE_COUNT + IT_POTION * 9 + 2,
    IT_LANTERN_OIL = IT_BASE_COUNT + IT_ETHER * 9 + 0,
    IT_FAR_LANTERN_WICK = IT_BASE_COUNT + IT_ELIXIR * 9 + 0,
    IT_COUNT = IT_BASE_COUNT + IT_BASE_COUNT * 9
};
enum ItemKind { IK_CONSUMABLE, IK_WEAPON, IK_SHIELD, IK_ARMOR, IK_ACCESSORY, IK_KEY };
struct ItemDef {
    const char* name;
    const char* desc;
    int price;
    ItemKind kind;
    int power;          // primary heal/effect power or headline bonus
    int icon;           // index into the loaded icon atlas
    bool sells;
    uint8_t klassMask;  // KM_* bits; 0 = any class
    int atk = 0;        // equipment ATK bonus
    int def = 0;        // equipment DEF bonus
    int mag = 0;        // equipment MAG bonus
    int spd = 0;        // equipment SPD bonus
};

const ItemDef& itemDef(int id);
int itemBaseId(int id);
int itemVariantId(int baseId, int bonus);
int rollLootVariant(int itemId);

// ============================================================== heroes
// Keep 0..2 stable for legacy save compatibility.
enum Klass {
    KLASS_KNIGHT  = 0,
    KLASS_MAGE    = 1,
    KLASS_CLERIC  = 2,
    KLASS_ROGUE   = 3,
    KLASS_PALADIN = 4,
    KLASS_RANGER  = 5,
    KLASS_COUNT
};
constexpr int HERO_PORTRAIT_COUNT = 32;
constexpr int HERO_SPRITE_COUNT   = 32;
constexpr int HERO_NAME_MAX       = 10;
constexpr int FACE_HERO_BASE      = 1000; // FACE_HERO_BASE + slot draws g.party[slot]'s custom portrait

struct KlassSpec {
    const char* name;
    const char* roleTag;
    const char* weaponTag;
    int icon;
    int row;                 // 0 front, 1 back
    int maxHp, maxMp;
    int atk, def, spd, mag;
    int startWeapon, startShield, startArmor;
    int defaultAppearance;   // 0..31 index into party_faces.png / party_walks.png
};
struct Hero {
    int klass = 0;
    int level = 1, xp = 0;
    int hp = 1, mp = 0, maxHp = 1, maxMp = 0;
    int atk = 1, def = 1, spd = 1, mag = 1;
    int weapon = -1, shield = -1, armor = -1, accessory = -1;
    bool ko = false;
    int row = 0;                       // 0 front, 1 back
    bool poisoned = false;
    int speedActions = 0;              // temporary Speed buff, not saved
    char name[16]{};                   // custom player name (empty -> default heroName(klass))
    int portrait = 2;                  // 0..31 in party_faces.png
    int sprite = 2;                    // 0..31 in party_walks.png
};
const KlassSpec& klassSpec(int klass);
Hero makeStarterHero(int klass, const char* name, int portrait, int sprite);
void setHeroName(Hero& h, const char* name);
const char* heroDisplayName(const Hero& h);
int  defaultHeroAppearance(int klass);
int  heroAtk(const Hero& h);
int  heroDef(const Hero& h);
int  heroMag(const Hero& h);
int  heroSpd(const Hero& h);
bool heroCanEquip(const Hero& h, int itemId);
int  xpToNext(const Hero& h);
const char* klassName(int klass);
const char* heroName(int klass);
int  levelUpCheck(Hero& h);
int  partyLevel();
bool heroJoined(int idx);
int  partyCount();
int  nextJoinedHero(int cur, int dir);
void recruitHero(int idx);
bool equipHeroItem(int heroIdx, int slot, int itemId);
bool unequipHeroSlot(int heroIdx, int slot);

// ============================================================== spells
enum SpellSchool { SCH_NONE = 0, SCH_FIRE, SCH_STORM, SCH_HOLY, SCH_PHYS };
struct SpellDef {
    const char* name;
    int cost;
    int power;
    bool ally;       // targets the party
    bool aoe;
    int school;
    int level;       // hero level required
    int fx;          // 0 slash, 1 fireball, 2 spark, 3 sparkle, 4 heal
};
struct SpellList { const SpellDef* spells; int count; };
SpellList spellsFor(int klass, int level);

// ============================================================== enemies
// Unified OpenRTP / RPG Maker 2000-2003 (EasyRPG liblcf rpg::Enemy) architecture.
enum MonsterSheet : uint8_t {
    MS_MONSTER1 = 0, // assets/sprites/openrtp_monster1.png (288x256, 4x2 of 72x128)
    MS_MONSTER2,     // assets/sprites/openrtp_monster2.png
    MS_MONSTER3,     // assets/sprites/openrtp_monster3.png
    MS_ANIMAL,       // assets/sprites/openrtp_animal.png
    MS_FOES_A,       // assets/sprites/openrtp_foes_a.png (Actor3 / People2 / People3)
    MS_FOES_B,       // assets/sprites/openrtp_foes_b.png (People5 / People2 / Actor3 / Object1)
    MS_COUNT
};

// How a 72x128 OpenRTP CharSet block (3 cols x 4 rows of 24x32) animates.
enum MonsterAnimMode : uint8_t {
    MANIM_WALK4 = 0, // standard 4-dir (0=U, 1=R, 2=D, 3=L) x 3-frame ping-pong 0-1-2-1
    MANIM_BURROW,    // Monster3 (0,1): emerging earth-mound drake (cols 1-2-2-1)
    MANIM_OOZE,      // Monster3 (2,1) col 1: bubbling crimson mass across rows 1-2
    MANIM_SPAWN,     // Monster3 (2,1) col 2: emerging blood reaper across rows 0-3
    MANIM_SWING,     // Monster3 (3,1): front-facing blade-draw pose 0-1-2-1
    MANIM_MIMIC,     // Object1 (2,1)/(3,1): snapping chest lid (rows 2-1-0-1)
};

// Proportional crisp pixel scale classes (OpenRTP 24x32 frames already encode body silhouette size).
enum EnemySize : uint8_t {
    ESZ_STD   = 0,   // 1.0x (24x32) dungeon & battle — exact 1:1 texel parity with heroes
    ESZ_LARGE = 1,   // 1.0x (24x32) dungeon, 1.5x (36x48) battle — bruisers/knights/drakes
    ESZ_BOSS  = 2,   // 1.5x (36x48) dungeon, 2.0x (48x64) battle — apex dragons/fiends/bosses
};

// RM2k/2k3 A-E Attribute Ranks (mirrors lcf::rpg::Enemy::attribute_ranks).
enum ElemRank : uint8_t {
    ER_A = 0, // 160% major weakness (WEAK!)
    ER_B = 1, // 130% weakness (WEAK!)
    ER_C = 2, // 100% neutral
    ER_D = 3, //  60% resist (RESIST)
    ER_E = 4, //  25% heavy resist (RESIST)
};

// Mirrors lcf::rpg::EnemyAction (basic/skill, condition, priority rating).
enum EnemyActKind : uint8_t {
    EACT_ATTACK = 0, // basic physical strike
    EACT_DUAL,       // swift double strike (0.68x each)
    EACT_DEFEND,     // guard until next turn (halves damage taken)
    EACT_CHARGE,     // gather power (next offensive action 1.65x)
    EACT_ESCAPE,     // flee attempt (e.g. Gilded Slime)
    EACT_SKILL,      // elemental/status/drain/AoE attack costing MP
    EACT_HEAL,       // self-heal or restore lowest-HP ally
};

enum EnemyActCond : uint8_t {
    ECOND_ALWAYS = 0,
    ECOND_HP_HALF,   // active only when hp <= 50% maxHp
    ECOND_HP_LOW,    // active only when hp <= 30% maxHp
};

enum EnemyActFlag : uint8_t {
    EAF_NONE   = 0,
    EAF_AOE    = 1 << 0, // hits entire living party
    EAF_DRAIN  = 1 << 1, // restores 50% of damage dealt
    EAF_POISON = 1 << 2, // can inflict poison
    EAF_PIERCE = 1 << 3, // ignores back-row mitigation
};

struct EnemyActionDef {
    const char* name;    // "" or nullptr => unused slot (or default basic strike)
    EnemyActKind kind;
    EnemyActCond cond;
    uint8_t rating;      // RM2k priority weight (0 = unused)
    uint8_t spCost;      // MP consumed
    uint8_t school;      // SpellSchool
    uint8_t power;       // base skill power
    uint8_t flags;       // EnemyActFlag bitmask
};

enum EnemyKind {
    // Core 40 slots (unified on authentic OpenRTP sheets; zero agent-drawn PNGs)
    EN_SLIME = 0, EN_IMP, EN_PIXIE, EN_COCKATRICE, EN_WISP, EN_WOLF, EN_SKELETON,
    EN_GHOST, EN_ORC, EN_SERPENT, EN_GOLEM, EN_NIGHT_RIDER, EN_SLIME_KING,
    EN_BANDIT, EN_GOBLIN, EN_REAPER, EN_FAERIE, EN_DRAKE, EN_NAGA, EN_SHADE,
    EN_DREAD_KNIGHT, EN_ARCHFIEND, EN_TIGER, EN_LION,
    EN_ZOMBIE, EN_BLOOD_OOZE, EN_BURROWER, EN_HARPY, EN_VAMPIRE, EN_WYVERN,
    EN_DEATH_FIEND, EN_FLAME_DRAGON, EN_DEMON_LORD,
    EN_FROST_SLIME, EN_GOLD_SLIME, EN_CINDER_IMP, EN_SHADOW_WOLF,
    EN_BONE_KNIGHT, EN_FROST_GOLEM, EN_MAGMA_GOLEM,
    // Expanded unified OpenRTP roster (+22 animated species across all 6 sheets)
    EN_HOUND, EN_LYNX, EN_RAM, EN_CULTIST, EN_BOG_SLIME,
    EN_AUROCHS, EN_MUSTANG, EN_JESTER, EN_RONIN, EN_MONK, EN_OAK_MIMIC,
    EN_KUNOICHI, EN_WARLOCK, EN_BAMBOO_RONIN, EN_CHIEFTAIN,
    EN_COBALT_KNIGHT, EN_SHINOBI, EN_SAMURAI, EN_RED_MIMIC,
    EN_SERAPH, EN_BLOOD_FIEND, EN_NIGHTMARE,
    // Lore-layer roster (appended; existing indices and saves untouched).
    // Erathor creatures + Alderich's Grey Wight, on existing OpenRTP sheets.
    EN_THORNWOLF, EN_LANTERN_MOTH, EN_MIRE_LURKER, EN_STONEBACK,
    EN_EMBER_IMP, EN_GREY_WIGHT,
    EN_COUNT
};

int enemyNativeLevel(int tier);
struct EnemyDef {
    const char* name;
    MonsterSheet sheet;
    uint8_t cellX, cellY;    // 0..3, 0..1 on the 288x256 OpenRTP CharSet
    MonsterAnimMode anim;
    EnemySize size;
    int16_t hueDeg;          // lcf::rpg::Enemy::battler_hue (0..359, 0 = unmodified base sheet)
    int8_t  satShift;        // saturation delta (-100..+60)
    int8_t  valShift;        // value delta (-40..+35)
    uint8_t tier;            // 1..5, native level anchor (1, 4, 7, 10, 14)
    bool levitate;           // lcf::rpg::Enemy::levitate (airborne hover)
    bool transparent;        // lcf::rpg::Enemy::transparent (ghostly alpha)
    uint8_t critChance;      // critical hit percent
    int hp, mp;              // max_hp, max_sp
    int atk, def, spi, spd;  // attack, defense, spirit (MAG/MDEF), agility
    int xp, gil;             // exp, gold
    int drop;                // ItemId or -1
    int dropChance;          // percent
    // Attribute ranks indexed by [SCH_FIRE-1, SCH_STORM-1, SCH_HOLY-1, SCH_PHYS-1]
    ElemRank elemRank[4];
    EnemyActionDef actions[3];
};
const EnemyDef& enemyDef(int kind);
bool enemyIsFlying(int kind);
int enemyPadBotForDir(int kind, int dir); // dir: 0=Up, 1=Right, 2=Down, 3=Left (OpenRTP order)
int enemyVisualHeight(int kind, int dir); // opaque silhouette height in native 1x px
int enemyPadBot(int kind, bool battle);
float enemyBattleScale(int kind, bool isBoss);
float enemyDungeonScale(int kind, bool isGuardian);
float enemyElemMult(int kind, int school);
ElemRank enemyElemRank(int kind, int school);
int enemyWeakMask(int kind);
int enemyResistMask(int kind);
void drawMonsterSprite(int kind, int dir, int animStep, float footX, float footY,
                       float scale, Color tint = WHITE);
EnemyKind rollBiomeEnemy(int tx, int ty, int zoneLevel);
EnemyKind rollSeaEnemy(int tx, int ty, int zoneLevel);
std::vector<EnemyKind> buildEncounterGroup(EnemyKind primary, int tx, int ty, int zoneLevel);
std::vector<EnemyKind> buildSeaEncounterGroup(EnemyKind primary, int tx, int ty, int zoneLevel);

// ============================================================== assets
enum IconId {
    ICON_POTION = 0, ICON_HIPOTION, ICON_ETHER, ICON_ELIXIR, ICON_FEATHER, ICON_FOOD,
    ICON_BOOK, ICON_CANDLE, ICON_GEM, ICON_COIN,
    ICON_SWORD0, ICON_SWORD1, ICON_SWORD2,
    ICON_ARMOR0, ICON_ARMOR1, ICON_ARMOR2, ICON_ARMOR3,
    ICON_SHIELD, ICON_RING, ICON_KEY, ICON_CROWN,
    // dungeon & equipment expansion
    ICON_STAFF, ICON_AXE, ICON_SPEAR, ICON_BOW, ICON_MACE,
    ICON_BOOTS, ICON_ROBE, ICON_REMEDY, ICON_BOMB, ICON_STAR,
    ICON_COUNT
};

enum Biome : uint8_t { BI_MEADOW, BI_FOREST, BI_AMBER, BI_FEN, BI_HEATH, BI_FROST, BI_DUNES, BI_COUNT };
enum MusicCue { MUS_NONE = -1, MUS_TITLE, MUS_VILLAGE, MUS_FIELD, MUS_WOOD, MUS_FEN,
    MUS_PASS, MUS_DUNES, MUS_HEARTH, MUS_CHAPEL, MUS_BATTLE, MUS_BOSS, MUS_VICTORY,
    MUS_GAMEOVER, MUS_COUNT };

enum DunTheme : uint8_t {
    TH_MOSSY = 0, TH_ROOTED, TH_AMBER, TH_MIRE, TH_HEATH, TH_FROST, TH_SUNSCORCH, TH_CRYPT,
    TH_CRYSTAL, TH_SANCTUM, TH_VOLCANO, TH_MINE,
    TH_COUNT
};
const char* dunThemeName(int theme);
MusicCue dunThemeMusic(int theme);

enum NpcSprite { NS_VILLAGER0, NS_VILLAGER1, NS_VILLAGER2, NS_VILLAGER3, NS_ELDER, NS_MAYOR,
    NS_WOMAN, NS_CHILD, NS_GUARD, NS_SOLDIER, NS_KNIGHT, NS_MERCHANT, NS_SMITH,
    NS_PRIEST, NS_FARMER, NS_DOG, NS_CAT, NS_CHICKEN, NS_SHEEP,
    NS_VILLAGER4, NS_VILLAGER5, NS_VILLAGER6, NS_VILLAGER7, NS_VILLAGER8, NS_VILLAGER9,
    NS_RANGER, NS_COW, NS_HORSE, NS_FERRYMAN, NS_KIND_COUNT };

struct Assets {
    Texture2D landscape{}, bridge{}, turnips{};
    // terrain
    Texture2D brickFloor[2]{};
    Texture2D tileFloor{}, stoneFloor{}, carpet{}, stoolTex{};
    Texture2D tuft[3]{}, flowers[2]{};
    // dungeon floors — one per theme plus shared overlays
    Texture2D caveFloor[4]{}, caveRock[4]{}, caveFormation[6]{};
    Texture2D dunFloor[TH_COUNT]{};
    Texture2D dunWall[TH_COUNT]{};
    Texture2D dungeonFloor{}, flagstoneFloor{}, cobbleFloor{}, sandFloor{}, tundraFloor{}, iceFloor{}, snowFloor{}, swampFloor{}, dirtFloor{};
    // objects
    Texture2D tree[3]{}, treeSnow{}, pine[3]{}, reeds{}, crate{};
    Texture2D rock[3]{}, boulder{}, crystal{}, crystalCluster{};
    Texture2D bush[2]{}, mushroom{}, plant{}, urn{};
    Texture2D well{}, fountain{}, hedge{}, hedgeFlower{}, gatePost{};
    Texture2D bench{}, torch{}, campfire{}, bucket{}, flowerbed{};
    Texture2D fence{}, fencePost{};
    Texture2D statue{}, pillar{}, ruinArch{};
    Texture2D barrel{}, table{}, longtable{}, counter{}, lantern{}, candle{}, keg{}, plate{}, shelf{};
    Texture2D forgeAnvil{};
    // the Tidewell Isles: stone basin
    Texture2D tidewell{};
    Texture2D noticeboard{};
    Texture2D chestClosed{}, chestOpen{}, stump{}, bed{};
    // buildings
    Texture2D house[5]{}, shop{}, inn{}, temple{}, manor{}, castle{}, tower{}, gate{}, smithy{};
    // overworld tileset & miniature site icons
    Texture2D owAtlas{};
    Texture2D owHamlet{}, owTown{}, owTownRed{}, owTownSnow{}, owCastleGrey{}, owCastleBlue{};
    Texture2D owCaveGrass{}, owCaveSand{}, owCaveSnow{}, owTower{}, owTemple{}, owRuins{}, owCamp{};
    // town fortification & signage tiles/sprites + interior/dungeon atlases
    Texture2D grassTile[4]{}, grassDarkTile{}, soilTile{}, waterTile{};
    Texture2D autoCobble{}, autoFlagstone{}, autoDirt{}, autoTallgrass{};
    Texture2D snesInterior{}, snesDungeon{};
    Texture2D townSignGoods{}, townSignInn{}, townSignWeapon{}, townBannerVert{}, townBannerShort{};
    Texture2D townMarketRed{}, townMarketOrange{}, townMarketSacks{}, townRoundTurret{}, townSpireTurret{}, townGateDouble{}, townWallIvy{}, castleRoyal{};
    // dungeon stairs
    Texture2D stairDown{}, stairUp{};
    // boat sprite sheet (72x96, 3 directional rows)
    Texture2D boat{};
    // Ridge Racer machines & highway props + night mountain horizon
    Texture2D car[6]{};
    Texture2D titleCar[4]{}, titleGantry{}, titleBarrier{}, titleLamp{};
    Texture2D cone{}, barrier{}, barrierWhite{}, tires{}, pitbarrelRed{}, pitbarrelBlue{};
    Texture2D arrowSign{}, ridgeSky{};
    // characters
    Texture2D heroWalk[3]{};
    Texture2D partyFaces{};        // 192x384: 4x8 grid of 48x48 OpenRTP hero portraits (32)
    Texture2D partyWalks{};        // 576x384: 8x4 grid of 72x96 OpenRTP hero walk sheets (32)
    Texture2D npc[NS_KIND_COUNT]{};
    Texture2D face[32]{};          // portraits addressed by index
    Texture2D battlefield[BI_COUNT]{}, castleBattlefield{};
    // Static baked battle backdrops (tools/gen_battle_backdrops.py); plain
    // 272x168 images blitted once per frame -- never redrawn procedurally.
    Texture2D seaBattlefield{}, townBattlefield{};
    Texture2D dungeonBattlefield[TH_COUNT]{};
    Texture2D monsterSheet[MS_COUNT]{};      // 6 native 288x256 RGBA OpenRTP CharSet sheets
    Texture2D monsterHueTex[EN_COUNT]{};     // runtime 72x128 HSV-shifted caches (only when hue/sat/val != 0)
    uint8_t   monsterPadBot[MS_COUNT][8][4]{}; // auto-measured transparent bottom px per (sheet, cell, dir)
    uint8_t   monsterVisH[MS_COUNT][8][4]{};   // auto-measured opaque visual height px per (sheet, cell, dir)
    Texture2D icon[ICON_COUNT]{};
    Shader crtShader{};
    int crtSourceSizeLoc = -1;
    int crtOutputSizeLoc = -1;
    int crtStrengthLoc = -1;
    // lore-layer paintings (assets/lore/*.jpg, upstream Alderich/Erathor art)
    Texture2D loreTitle{};        // Alderhelm gate at dawn - alternate title painting
    Texture2D loreBattlefield{};  // Emberwatch - backdrop for lore-roster battles
    // ui
    Texture2D window{};
    Texture2D gameoverPlate{}, night{};
    // fx
    Texture2D fxSlash{}, fxSpark{}, fxSparkle{}, fxImpact{}, fxPoof{}, fxFireball{};
    // PVFX Foundry battle sheets (CC0) — indexed by FxPvfx in battle_fx.hpp
    Texture2D fxPvfx[FXPV_COUNT]{};
    // Native 1:1 disassembled Departure Mono bitmap atlas (16x8 grid of 7x11px cells, SIL OFL 1.1)
    Texture2D fontAtlas{};
    Font fontFallback{};
    Sound cursor{}, confirm{}, cancel{}, sword{}, hit{}, spell{}, heal{}, coin{},
          potion{}, door{}, encounter{}, levelup{}, flee{}, chime{}, treasure{};
    Music score[MUS_COUNT]{};
    bool ok = false;
};
bool loadAllAssets();

// face indices
enum FaceId {
    FACE_KNIGHT = 0, FACE_MAGE, FACE_CLERIC, FACE_KNIGHT_BIG,
    FACE_VILLAGER0, FACE_VILLAGER1, FACE_VILLAGER2, FACE_VILLAGER3,
    FACE_ELDER, FACE_MAYOR, FACE_WOMAN, FACE_CHILD,
    FACE_SMITH, FACE_BARD, FACE_SHOPKEEPER, FACE_INNKEEPER, FACE_GUARD, FACE_RANGER,
    FACE_SLIME, FACE_GHOST, FACE_SKELETON, FACE_DEMON, FACE_DOG,
    FACE_VILLAGER4, FACE_VILLAGER5, FACE_VILLAGER6, FACE_VILLAGER7, FACE_VILLAGER8, FACE_VILLAGER9,
    FACE_COUNT
};

// ============================================================== world
enum GroundKind : uint8_t {
    G_GRASS = 0, G_GRASS_DARK, G_DIRT, G_SAND, G_WATER, G_DEEP, G_ROCK, G_SNOW,
    G_ICE, G_SWAMP, G_COBBLE, G_FLOOR, G_AMBER, G_HEATH, G_BEACH, G_SOIL,
    G_BRIDGE_NS, G_BRIDGE_EW, G_LEAVES, G_RIPPLES, G_COUNT
};
struct GroundTile {
    Biome biome = BI_MEADOW;
    GroundKind kind = G_GRASS;
    uint8_t variant = 0;
    uint8_t deco = 0;      // 0 none, 1 tuft, 2 flowers, 3 pebbles, 4 lilies, 5 crops
    uint8_t decoVariant = 0;
};
GroundTile sampleGround(int tx, int ty);

// props that live on the ground layer, y-sorted with the player
enum PropKind : uint8_t {
    P_NONE = 0, P_TREE0, P_TREE1, P_TREE2, P_PINE0, P_PINE1, P_PINE2, P_DEADTREE,
    P_TREE_SNOW, P_ROCK0, P_ROCK1, P_ROCK2, P_BOULDER, P_CRYSTAL, P_BUSH, P_BUSH_PLAIN,
    P_MUSHROOM, P_PLANT, P_URN, P_STUMP, P_AMBER_OAK, P_COPPER_OAK, P_REEDS, P_YUCCA, P_WILLOW, P_COUNT
};
struct WorldProp { PropKind kind = P_NONE; uint8_t variant = 0; };

struct Village;
struct Building {
    int kind = 0;         // 0..4 house variants, 5 shop, 6 inn, 7 temple, 8 manor,
                          // 9 castle (landmark use), 10 smithy/forge
    int tx = 0, ty = 0;   // anchor tile: footprint bottom-centre, door below
    int w = 4, h = 3;     // footprint in tiles
    int sprite = 0;       // texture selector
};

struct Village {
    bool valid = false;
    int sectorX = 0, sectorY = 0;
    uint32_t seed = 0;
    int cx = 0, cy = 0;                 // plaza centre in tiles
    std::string name;
    std::vector<Building> buildings;
    struct Deco { int kind; float x, y; int variant; };
    std::vector<Deco> decos;
    std::vector<std::pair<int, int>> paths;               // road tiles (dirt)
    std::vector<std::pair<int, int>> plaza;               // cobbled tiles
    std::vector<std::pair<int, int>> court;               // cut-stone flagstones
    std::vector<std::pair<int, int>> grassDark;           // shaded woodland/orchard turf
    std::vector<std::pair<int, int>> soil;                // tilled garden rows (with crops)
    std::vector<std::pair<int, int>> flowers;             // village flower patches
    std::vector<std::pair<int, int>> rocks;               // cliff/escarpment cells framing village
    bool startVillage = false;
};

struct WalkPath {
    std::vector<std::pair<int, int>> cells;
    int doorBuilding = -1;
    bool reachable = false;
    void clear() { cells.clear(); doorBuilding = -1; reachable = false; }
};

// npcs
enum NpcRole { NPC_VILLAGER, NPC_ELDER, NPC_CHILD, NPC_GUARD, NPC_SHOPKEEP, NPC_INNKEEP,
               NPC_PRIEST, NPC_ANIMAL, NPC_QUEST };
struct Npc {
    uint64_t id = 0;
    int sprite = 0;         // index into assets.npc
    int face = FACE_VILLAGER0;
    float x = 0, y = 0;     // tile units (tile center)
    float homeX = 0, homeY = 0;
    float dx = 0, dy = 0;
    float thinkT = 0;
    int facing = 0;         // 0 down, 1 up, 2 side
    bool sideFlip = false;
    float animT = 0;
    bool moving = false;
    int role = NPC_VILLAGER;
    int quest = -1;
    std::string name;
    int lineSet = 0;
};

// chests
struct Chest {
    uint64_t id = 0;
    int tx = 0, ty = 0;
    int item = -1, amount = 1, gil = 0;
};

// zone scaling + noise helpers
int  zoneLevelAt(float x, float y);
uint32_t hash2i(int x, int y, uint32_t seed);
float hashf(int x, int y, uint32_t seed);
float smoothNoise(float x, float y, uint32_t seed);
float fbm(float x, float y, uint32_t seed, int octaves);

// ============================================================== quests
enum QuestId { QUEST_SLIMES = 0, QUEST_LOCKET, QUEST_CROWN, QUEST_DEEP, QUEST_TIDE, QUEST_COUNT };
enum QuestState { QS_UNKNOWN = 0, QS_OFFERED, QS_ACTIVE, QS_DONE };
struct Quest {
    int state = QS_UNKNOWN;
    int progress = 0;
    int goal = 0;
};
const char* questTitle(int id);
const char* questGoalText(int id);

// ============================================================== interior
enum RoomKind { ROOM_SHOP = 0, ROOM_INN, ROOM_TEMPLE, ROOM_HOUSE, ROOM_FORGE };
struct RoomProp { int tex; float x, y; bool solid; float w, h; };
struct Room {
    RoomKind kind = ROOM_SHOP;
    int w = 15, h = 11;
    int buildingIndex = -1;
    std::string title;
    std::vector<RoomProp> props;
    float exitX = 7.5f, exitY = 9.0f;
    float npcX = 7.5f, npcY = 3.6f;
};
void roomBuild(Room& room, const Building& b, const Village& v);
int  roomPropNear(const Room& room, float x, float y, float r);
bool roomBlocked(const Room& room, float x, float y, float r);

// ============================================================== modes
enum Mode {
    MODE_TITLE = 0, MODE_OVERWORLD, MODE_TOWN, MODE_BATTLE, MODE_MENU, MODE_DIALOG,
    MODE_ROOM, MODE_GAMEOVER, MODE_INTRO, MODE_DUNGEON, MODE_PARTY_CREATE
};

// ============================================================== dialog
struct DialogLine {
    int face = -1;
    std::string speaker;
    std::string text;
};
enum DialogAction {
    DLG_NONE = 0, DLG_SHOP, DLG_INN, DLG_TEMPLE, DLG_START_QUEST_SLIMES,
    DLG_FINISH_QUEST_SLIMES, DLG_START_QUEST_LOCKET, DLG_FINISH_QUEST_LOCKET,
    DLG_START_QUEST_CROWN, DLG_HEAL, DLG_CROWN_REWARD,
    DLG_BOSS_SLIME_KING, DLG_SAVE_TIP,
    DLG_START_QUEST_DEEP, DLG_FINISH_QUEST_DEEP,
    DLG_BUY_BOAT, DLG_SAIL_TIDE, DLG_BUY_ROD,
    DLG_RECRUIT_PIP, DLG_RECRUIT_IRIS,
    DLG_TUTORIAL_KIT, DLG_TUTORIAL_SPAR, DLG_TUTORIAL_TUNNEL,
    // Lore-layer noticeboard errands (repeatable; state in spare save flags)
    DLG_LORE_ACCEPT_LANTERN, DLG_LORE_FINISH_LANTERN,
    DLG_LORE_ACCEPT_LAMP, DLG_LORE_FINISH_LAMP
};
enum TutorialBit : uint8_t {
    TUT_ARRIVAL   = 1u << 0, // Elmswick arrival roll-call (custom 3-hero crew + controls)
    TUT_MENTOR    = 1u << 1, // Guide Mara build analysis & starter kit in Elmswick square
    TUT_SPAR      = 1u << 2, // Guide Mara optional one-time paddock warm-up spar
    TUT_OVERWORLD = 1u << 3, // First exit onto Route 765 (highway car, [M] map, compass)
    TUT_BATTLE    = 1u << 4, // First combat tip
    TUT_DUNGEON   = 1u << 5, // First Hollow Tunnel briefing (+2 Ether, runes & WEAK! tags)
    TUT_ALL       = 0x3Fu
};
void startDialog(const std::vector<DialogLine>& lines, DialogAction action = DLG_NONE);

// ============================================================== context
struct Game {
    Mode mode = MODE_TITLE;
    Assets assets;
    RenderTexture2D rt{};
    int vw = RENDER_VW;
    int vh = RENDER_VH;
    int winRestoreW = 1024;
    int winRestoreH = 576;
    int winRestoreX = 80;
    int winRestoreY = 60;
    bool borderlessFs = false;

    uint32_t worldSeed = 0;
    float runTime = 0;             // seconds of play this run
    float totalTime = 0;           // monotonic, for animations

    // party & inventory
    Hero party[3];
    uint8_t partyMask = 0x7u;      // bit0 hero1 (always 1), bit1 hero2, bit2 hero3
    bool prologueSeen = false;     // true once Elmswick Act 1 opening beat has fired
    uint8_t tutorialMask = 0;      // TUT_* completion bits for the 3-hero party tutorial
    int gil = 0;
    int inventory[IT_COUNT]{};
    int defeatedCount = 0;
    int slimesSlain = 0;
    Quest quests[QUEST_COUNT];
    // Lore-layer noticeboard errands (active flags; progress = items carried).
    // Saved in the two spare flag bits (6 and 31) - see saveGame/loadGame.
    bool loreErrandLamp = false;     // Alderich: "Grey Lamp Vigil" (flag bit 6)
    bool loreErrandLantern = false;  // Erathor: "Moth-Ledger Errand" (flag bit 31)

    // player on the field
    float px = 0, py = 0;          // tile units (centre of the hero)
    int facing = 0;                // 0 down, 1 up, 2 side
    bool sideFlip = false;
    bool moving = false;
    float walkAnimT = 0;
    float encounterGrace = 0;
    int stepCounter = 0;
    float stepDist = 0.0f;
    std::vector<std::pair<int, int>> walkQueue;
    int walkDoorBuilding = -1;
    int walkTargetNpc = -1;
    uint64_t walkTargetChest = 0;
    bool walkTargetInteract = false;
    int walkTargetProp = -1;        // town prop index to use on arrival (well/board/stones)
    bool hasMoveTarget = false;
    float clickFlashT = 0, clickFlashX = 0, clickFlashY = 0;
    float blockedFx = 0;
    float interactT = 0;           // brief hop when interacting

    // Lufia II overworld <-> bounded town <-> dungeon return coordinates
    float owReturnX = 0.5f, owReturnY = 0.5f;   // overworld tile pos to restore upon leaving town/dungeon
    int currentTownOwTx = 0, currentTownOwTy = 0;
    bool onShip = false;                        // true while sailing on overworld water
    float owSiteDebounce = 0.0f;                // seconds before stepping on same site auto-re-enters
    int owLastSiteTx = INT_MIN, owLastSiteTy = INT_MIN;

    // village cache
    Village village;
    bool villageLoaded = false;
    uint64_t villageKey = ~0ull;
    bool startVillageSeen = false;

    // npc cache
    uint64_t npcKey = ~0ull;
    std::vector<Npc> npcs;

    // ---- Open Water / Boat (overworld.cpp + world.cpp) -----------------------
    // Once Skipper Bel hands over the launch, walking onto coastal water boards
    // automatically and stepping onto shore disembarks.
    bool hasBoat = false;          // Skipper Bel has sold you the boat (flag bit7)
    int tideFound = 0;             // island Tidewells found, 0..3 (quest progress)
    int tideMask = 0;              // bit i = isle i's Tidewell has been lit (flags bits 14..16)

    // chests & world flags
    std::unordered_set<uint64_t> openedChests;
    std::unordered_set<uint64_t> defeatedMonsters;
    bool bossDefeated = false;
    bool locketFound = false;
    bool towerChestOpened = false;
    // Kept in unused bits of the existing save flags, not in a new save row.
    bool hasWaystone = false;       // Hollow Hill's guardian opened the inner passes
    bool frontierGuardian = false; // the Far Marches' guardian has been beaten
    bool legacyFarPass = false;     // an older save already stood beyond the Crown range
    bool travelMap = false;        // transient miniature view of the same overworld
    int travelContext = -1;        // -1 unset, 0 place close-up, 1 between places

    // interior
    Room room;
    float roomPx = 0, roomPy = 0;
    int roomFacing = 1;
    bool roomSideFlip = false;
    bool roomMoving = false;
    float roomAnimT = 0;
    bool roomHasTarget = false;
    float roomTargetX = 0, roomTargetY = 0;
    bool roomClickTalk = false;
    bool roomClickExit = false;
    int roomNpcSprite = 0;
    int roomNpcFace = FACE_SHOPKEEPER;
    std::string roomNpcName;

    // dialog
    std::vector<DialogLine> dialog;
    int dialogIndex = 0;
    float dialogReveal = 0;
    int dialogLastBlip = -1;
    DialogAction dialogAction = DLG_NONE;
    Mode dialogReturn = MODE_OVERWORLD;

    // shop
    int shopTab = 0;               // 0 buy, 1 sell
    int shopIndex = 0;
    int shopScroll = 0;
    std::string shopTitle;
    std::string innTitle;
    bool shopForge = false;        // true = smithy stock (equipment only)

    // inn
    int innCost = 20;
    int innChoice = 0;             // 0 rest, 1 leave

    // menu
    Mode menuReturn = MODE_OVERWORLD;
    int menuPage = 0;              // 0 party, 1 items, 2 equip, 3 quests, 4 options, 5 shop, 6 inn, 7 sound room, 8 stat
    int menuIndex = 0;
    int menuItem = -1;
    int menuUseHero = 0;
    int equipHero = 0, equipSlot = 0, equipIndex = 0;
    int optionsIndex = 0;
    int journalTab = 0;            // Quests page: 0 = quests, 1 = the Survey, 2 = the Codex (lore_data.hpp)
    int codexIndex = 0;            // Codex page selection into kLoreEntries; never saved
    std::string regionName;        // name of the country underfoot (the Survey names it)
    float regionBannerT = 0;       // seconds left on the region banner
    MusicCue audition = MUS_VILLAGE;  // sound room only; never part of a save
    bool waitBattle = true;        // true = ATB pauses in menus (WAIT), false = ACTIVE
    bool musicOn = true;
    bool crtOn = true;             // native 4:3 CRT shader is on by default

    // title
    int titleIndex = 0;
    float titleT = 0;
    bool saveExists = false;

    // camera & effects
    float camX = 0, camY = 0;
    // The field is framed as map pieces (src/pieces.cpp): the camera sits on the
    // piece the party is in and slides to the next when they cross a seam.
    int camPieceX = INT_MIN, camPieceY = INT_MIN;
    float camSlideT = 0.0f, camSlideDur = 0.0f;
    float camSlideFromX = 0.0f, camSlideFromY = 0.0f;
    Mode battleReturn = MODE_OVERWORLD;   // where a battle sends you on victory
    float shakeT = 0, shakeMag = 0;
    float fade = 0;
    int fadeDir = 0;
    bool quitRequested = false;

    // clouds
    float cloudX[6]{}, cloudY[6]{}, cloudScale[6]{};

    // toast
    struct Toast { std::string text; float time; };
    std::vector<Toast> toasts;
    std::vector<std::string> eventLog;

    // intro
    float introT = 0;

    bool showHelp = true;
    bool debugMode = false;
    int hotButtons = 0;            // reset each frame; >0 suppresses click-to-move
};

extern Game g;
extern float gAnimTime;
Vector2 getVirtualMouse();
Rectangle getPresentationRect();
void toggleFullscreenClean();
void pushToast(const std::string& msg);
void appendEventLog(const std::string& msg);
void shakeScreen(float mag, float t);
void returnToTitle();

// ---- mouse-assisted traversal (shared by overworld / town / sail) ----------
// BFS on the tile grid. `walkable(x, y)` covers intermediate tiles; the goal
// tile is always allowed as the final step (doors/chests/gates can sit on
// tiles that are otherwise solid). Returns the step tiles in order, start excluded.
bool gridFindPath(int sx, int sy, int tx, int ty, int maxExpand,
                  const std::function<bool(int, int)>& walkable,
                  std::vector<std::pair<int, int>>& outPath);
void clearInteractionTargets();   // walkDoorBuilding/walkTargetNpc/etc. back to -1
void clearWalkTargets();          // walkQueue + hasMoveTarget + interaction targets
// Click-to-move click flash + blocked pulse, drawn in the live world renders.
// The flash rings at the clicked world point (g.clickFlashX/Y); the pulse rings
// at (wx, wy) in world-tile coordinates, defaulting to g.px/g.py on foot.
// Uses g.camX/g.camY, which the sea view keeps synced to its own camera.
void drawClickFlash();
void drawBlockedPulse(float wx = -1.0f, float wy = -1.0f);
void openPauseMenu(Mode returnTo);
void loadScore(const std::string& dir);
void updateScore(float dt);
MusicCue playingCue();
const char* cueTitle(MusicCue cue);
void unloadScore();

constexpr int TIDE_ISLANDS = 3;            // islands that carry a Tidewell

// ============================================================== ui helpers
void drawWindow(Rectangle r, bool dimInside = true);
void drawWindowLaced(Rectangle r, bool warmWalnut = false);
void drawWindowCompartment(Rectangle r, bool selected = false);
void drawWindowDividerStuds(Rectangle outerWin, float divY);
void drawLeatherButton(Rectangle r, bool active, bool hover = false);
void drawPortraitFrame(Rectangle r, Texture2D& face, Color tint = WHITE);
void drawHeroPortraitIdx(Rectangle r, int portraitIdx, Color tint = WHITE);
void drawHeroPortrait(Rectangle r, const Hero& h, Color tint = WHITE);
void drawHeroWalkIdx(int spriteIdx, int facing, int frame, Rectangle dst,
                     bool flipX = false, Color tint = WHITE,
                     float rotDeg = 0.0f, Vector2 origin = { 0.0f, 0.0f });
void drawHeroWalkSprite(const Hero& h, int facing, int frame, Rectangle dst,
                        bool flipX = false, Color tint = WHITE,
                        float rotDeg = 0.0f, Vector2 origin = { 0.0f, 0.0f });
void drawLeatherBackdrop(float alpha = 0.90f);
void drawWindowBlue(Rectangle r);
void drawPixelPanel(Rectangle r, Color fill, Color border);
void drawPixelPanel(Rectangle r, bool selected);
void drawText(const char* text, float x, float y, Color c, int size = 8);
void drawTextCentered(const char* text, float cx, float y, Color c, int size = 8);
void drawTextWrapped(const char* text, float x, float y, float maxW, float lineH, Color c, int size = 8);
// Truncate an 8px UI line with "..." so it never bleeds outside its panel.
std::string fitText(const std::string& text, float maxW);
void drawWorldLabel(const char* text, float cx, float y, Color c, int size = 8);
Vector2 measureText(const char* text, int size = 8);
void drawBar(float x, float y, float w, float h, float frac, Color fill, Color back);
void drawItemIcon(int itemId, float x, float y, float size = 16);
std::string formatGil(int gil);
void drawButton(const char* text, Rectangle r, int size = 8, bool selected = false);
bool uiButtonAt(const char* text, Rectangle r, int size = 8);
bool uiButtonHit(Rectangle r);
// SNES menu cursor: a small gilded right-pointing arrow, blinking like the
// originals. Drawn just left of the selected row.
void drawCursor(float x, float y, Color c = Color{ 246, 222, 160, 255 });

// ============================================================== save / load
bool saveGame();
bool loadGame();
bool saveExists();
void refreshSaveExists();
void newGameState(uint32_t seed);
bool applyConsumable(int itemId, int heroIdx);
void addItem(int itemId, int amount, bool silent = false);
bool takeItem(int itemId, int amount = 1);
int  itemCount(int itemId);
void startNewAdventure();
void startNewAdventureWithParty(const Hero customParty[3]);

// ============================================================== quest helpers
void questSetState(int id, int state);
bool questActive(int id);
void questAdvance(int id, int amount = 1);

// ============================================================== module entry points
// overworld.cpp
void overworldUpdate(float dt);
void overworldSnapCamera();
// Roaming overworld mob pool: spawned only outside the player's view/reach as
// dungeon-combat roster entries; enemy turns run through resolveRound().
void overworldMobsUpdate(float dt);
void overworldInteract();
void pulseBlocked();
const char* interactionPrompt();

// render.cpp
void updateClouds(float dt);
void drawWorld();
void drawHUD();
void drawDialogBox();
void drawTitleScreen();
void drawGameOverScreen();
void drawIntroScreen();
void drawMenuScreen();
void drawToast();
void drawTransitionFx();

// dialog.cpp
void dialogUpdate(float dt);
void resolveDialogAction(DialogAction a);
void menuUpdate(float dt);

// party_create.cpp
void openPartyBuilder();
void partyBuilderUpdate(float dt);
void drawPartyBuilderScreen();

// room.cpp
void enterBuilding(int buildingIndex);
void exitRoom();
void roomUpdate(float dt);
void roomDraw();

// town.cpp — real bounded, walled Lufia II-style procedural towns (MODE_TOWN)
void townEnterAtCoords(int owTx, int owTy, int enterDir = 2);
void townExitToOverworld(int exitDir = 2);
void townUpdate(float dt);
void townDraw();
const char* townPrompt();
const char* townCurrentName();
bool townActive();
int  townDangerTier();
int  townClimate();
void townResetRuntime();
void townRebuildRuntime(int owTx, int owTy); // restore town geometry after loadGame()

// dungeon.cpp — procedurally generated cavern dungeons
void enterDungeon(int siteTx, int siteTy, bool startCavern);
void enterDungeonNamed(int siteTx, int siteTy, bool startCavern, const char* customName, int forcedTheme = -1, bool graveyard = false, bool hotSpring = false);
void exitDungeon();
void dungeonUpdate(float dt);
void dungeonDraw();
const char* dungeonPrompt();          // bottom interaction hint, or nullptr
bool dungeonActive();                 // true while MODE_DUNGEON state is live
void dungeonResetRuntime();
void dungeonAfterBattle();            // reset step counters after returning from combat
void dungeonLeaveToOverworld();       // climb out (restores field position)
int dungeonTheme();                   // TH_* or -1 when not in a dungeon
const char* dungeonThemeName();       // e.g. "Mossy Warren" for HUD
const char* dungeonFullName();        // e.g. "Gloam Warrens — Mire Grotto"
MusicCue dungeonMusicCue();            // theme-aware dungeon music

// sound helper
void playSoundIf(Sound& s);
