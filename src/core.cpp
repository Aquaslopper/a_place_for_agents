// core.cpp — tables, assets, UI drawing, save/load, quests
#include "game.hpp"
#include "world.hpp"
#include "overworld_gen.hpp"
#include "town.hpp"
#include "atlas.hpp"
#include "save_ids.hpp"
#include "save_log.hpp"
#include "cinema.hpp"
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <cstddef>
#if defined(PLATFORM_WEB)
#include <emscripten/emscripten.h>
#endif

Game g;
float gAnimTime = 0.0f;

// ================================================================ items (74 total)
static const ItemDef ITEMS[IT_BASE_COUNT] = {
    // consumables (0..9)
    { "Potion",       "Restores 60 HP.",                       15,  IK_CONSUMABLE, 60,   ICON_POTION,   true,  KM_ANY },
    { "Hi-Potion",    "Restores 180 HP.",                      60,  IK_CONSUMABLE, 180,  ICON_HIPOTION, true,  KM_ANY },
    { "Mega Potion",  "Restores 400 HP.",                      180, IK_CONSUMABLE, 400,  ICON_HIPOTION, true,  KM_ANY },
    { "Ether",        "Restores 30 MP.",                       40,  IK_CONSUMABLE, 30,   ICON_ETHER,    true,  KM_ANY },
    { "Hi-Ether",     "Restores 90 MP.",                       120, IK_CONSUMABLE, 90,   ICON_ETHER,    true,  KM_ANY },
    { "Elixir",       "Fully restores HP, MP, and cures all.", 400, IK_CONSUMABLE, 9999, ICON_ELIXIR,   true,  KM_ANY },
    { "Antidote",     "Cures poison (or restores 20 HP).",     20,  IK_CONSUMABLE, 20,   ICON_FOOD,     true,  KM_ANY },
    { "Remedy",       "Cures poison and restores 40 HP.",      70,  IK_CONSUMABLE, 40,   ICON_REMEDY,   true,  KM_ANY },
    { "Phoenix Down", "Revives a fallen hero at half HP.",     80,  IK_CONSUMABLE, 1,    ICON_FEATHER,  true,  KM_ANY },
    { "Bomb",         "Blast enemies near a target. 20 damage.",80, IK_CONSUMABLE, 20,    ICON_BOMB,     true,  KM_ANY },

    // weapons — knightly steel (10..16)
    { "Bronze Sword", "A serviceable blade. ATK +5",          140,  IK_WEAPON,  5, ICON_SWORD0, true,  KM_ANY,    5, 0, 0, 0 },
    { "Iron Sword",   "Honest steel. ATK +11",                380,  IK_WEAPON, 11, ICON_SWORD1, true,  KM_ANY,   11, 0, 0, 0 },
    { "Steel Sword",  "Tempered in Elmswick's forge. ATK +16",620,  IK_WEAPON, 16, ICON_SWORD1, true,  KM_KNIGHT | KM_PALADIN, 16, 0, 0, 0 },
    { "Mythril Sword","Light as a whisper. ATK +19, SPD +1",  900,  IK_WEAPON, 19, ICON_SWORD2, true,  KM_ANY,   19, 0, 0, 1 },
    { "Dragon Fang",  "Hums when monsters near. ATK +30",    2400,  IK_WEAPON, 30, ICON_SWORD2, false, KM_ANY,   30, 0, 2, 1 },
    { "War Axe",      "Heavy iron that bites shields. ATK +22",1100,IK_WEAPON, 22, ICON_AXE,    true,  KM_KNIGHT,22, 0, 0, 0 },
    { "Halberd",      "Reach and ruin. ATK +26, DEF +1",     1600,  IK_WEAPON, 26, ICON_SPEAR,  true,  KM_KNIGHT | KM_PALADIN, 26, 1, 0, 0 },

    // weapons — arcane (17..19)
    { "Oak Staff",    "Knotted heartwood. ATK +6, MAG +3",    160,  IK_WEAPON,  6, ICON_STAFF,  true,  KM_MAGE,   6, 0, 3, 0 },
    { "Iron Rod",     "Cold to the touch. ATK +9, MAG +7",    460,  IK_WEAPON,  9, ICON_STAFF,  true,  KM_MAGE,   9, 0, 7, 0 },
    { "Sage Staff",   "Whispers back. ATK +14, MAG +15",     1250,  IK_WEAPON, 14, ICON_STAFF,  true,  KM_MAGE,  14, 0,15, 0 },

    // weapons — devotional (20..21)
    { "Brass Mace",   "Blessed weight. ATK +8, MAG +2",       240,  IK_WEAPON,  8, ICON_MACE,   true,  KM_CLERIC | KM_PALADIN, 8, 0, 2, 0 },
    { "Holy Mace",    "Strikes the dark. ATK +17, MAG +9",   1400,  IK_WEAPON, 17, ICON_MACE,   true,  KM_CLERIC | KM_PALADIN,17, 0, 9, 0 },

    // weapons — light & ranged (22..23)
    { "Dagger",       "Quick and quiet. ATK +7, SPD +1",      120,  IK_WEAPON,  7, ICON_SWORD0, true,  KM_ANY,    7, 0, 0, 1 },
    { "Hunter Bow",   "Pulled from a yew stave. ATK +13, SPD +1",540,IK_WEAPON,13, ICON_BOW,    true,  KM_ANY,   13, 0, 0, 1 },

    // armour (24..30)
    { "Leather Vest", "Boiled leather. DEF +4",               110,  IK_ARMOR,   4, ICON_ARMOR0, true,  KM_ANY,              0, 4, 0, 0 },
    { "Chain Mail",   "Heavy but honest. DEF +9",             340,  IK_ARMOR,   9, ICON_ARMOR1, true,  KM_ANY,              0, 9, 0, 0 },
    { "Plate Mail",   "A walking wall. DEF +13",              700,  IK_ARMOR,  13, ICON_ARMOR1, true,  KM_KNIGHT | KM_PALADIN, 0,13, 0, 0 },
    { "Mythril Mail", "Rings like a bell. DEF +15, MAG +2",   820,  IK_ARMOR,  15, ICON_ARMOR2, true,  KM_ANY,              0,15, 2, 0 },
    { "Dragon Scale", "Scaled like its namesake. DEF +24",   2100,  IK_ARMOR,  24, ICON_ARMOR3, false, KM_ANY,              2,24, 0, 0 },
    { "Silk Robe",    "Spellwoven silk. DEF +6, MAG +4",      480,  IK_ARMOR,   6, ICON_ROBE,   true,  KM_MAGE | KM_CLERIC, 0, 6, 4, 0 },
    { "Archmage Robe","Threads of old power. DEF +14, MAG +10",1750,IK_ARMOR,  14, ICON_ROBE,   true,  KM_MAGE | KM_CLERIC, 0,14,10, 0 },

    // shields (31..33, now dedicated IK_SHIELD slot!)
    { "Wooden Shield","A round of oak. DEF +2",                70,  IK_SHIELD,  2, ICON_SHIELD, true,  KM_ANY,              0, 2, 0, 0 },
    { "Iron Shield",  "Banded and true. DEF +5",              260,  IK_SHIELD,  5, ICON_SHIELD, true,  KM_KNIGHT | KM_CLERIC | KM_PALADIN, 0, 5, 0, 0 },
    { "Kite Shield",  "Heraldic and hard. DEF +8",            640,  IK_SHIELD,  8, ICON_SHIELD, true,  KM_KNIGHT | KM_PALADIN, 0, 8, 0, 0 },

    // accessories (34..39)
    { "Power Ring",   "Strength hums in the band. ATK +6",    600,  IK_ACCESSORY, 6, ICON_RING,  true, KM_ANY,  6, 0, 0, 0 },
    { "Mana Amulet",  "Thoughts flow easier. MAG +6",         600,  IK_ACCESSORY, 6, ICON_RING,  true, KM_ANY,  0, 0, 6, 0 },
    { "War Ring",     "A soldier's oath. ATK +10",           1300,  IK_ACCESSORY,10, ICON_RING,  true, KM_ANY, 10, 0, 0, 0 },
    { "Sage Ring",    "A scholar's focus. MAG +10",          1300,  IK_ACCESSORY,10, ICON_RING,  true, KM_ANY,  0, 0,10, 0 },
    { "Guard Amulet", "Steady as stone. DEF +8",              900,  IK_ACCESSORY, 8, ICON_RING,  true, KM_ANY,  0, 8, 0, 0 },
    { "Swift Boots",  "The road blurs. SPD +5",              1100,  IK_ACCESSORY, 5, ICON_BOOTS, true, KM_ANY,  0, 0, 0, 5 },

    // key items (40..43)
    { "Rusty Key",    "Opens the locked Ridge Overlook supply chest.",0,  IK_KEY, 0, ICON_KEY,  false, KM_ANY },
    { "Lost Locket",  "A silver paddock locket found at the Last Corner.",0,IK_KEY, 0, ICON_RING, false, KM_ANY },
    { "Crown of Elm", "The works trophy from Elm Works Garage.",    0,  IK_KEY, 0, ICON_CROWN,false, KM_ANY },
    { "Star Metal",   "Ore from the deep vault. The forge wants it.",0, IK_KEY, 0, ICON_STAR, false, KM_ANY },

    // --- Phase 3 expanded catalog (44..73) ---
    // consumables (+4)
    { "Herb Tea",     "Warm brew. Restores 110 HP.",           32,  IK_CONSUMABLE, 110,  ICON_FOOD,     true, KM_ANY },
    { "Magic Drop",   "Crystallized mana. Restores 60 MP.",    75,  IK_CONSUMABLE, 60,   ICON_GEM,      true, KM_ANY },
    { "Turbo Tonic",  "Heals HP/MP; grants 1 free action in combat.", 145,  IK_CONSUMABLE, 140,  ICON_POTION,   true, KM_ANY },
    { "Star Elixir",  "Revives an ally with full HP & MP.",   520,  IK_CONSUMABLE, 9999, ICON_STAR,     true, KM_ANY },

    // weapons (+12)
    { "Battle Axe",   "Cleaves oak and hide alike. ATK +14",  480,  IK_WEAPON, 14, ICON_AXE,    true,  KM_KNIGHT,           14, 0, 0, 0 },
    { "Great Spear",  "Balanced ash shaft. ATK +18, SPD +2",  760,  IK_WEAPON, 18, ICON_SPEAR,  true,  KM_KNIGHT | KM_PALADIN, 18, 0, 0, 2 },
    { "Flame Blade",  "Tempered in desert fire. ATK+21 MAG+3",1180, IK_WEAPON, 21, ICON_SWORD2, true,  KM_KNIGHT | KM_PALADIN, 21, 0, 3, 0 },
    { "Frost Brand",  "Chilled northern edge. ATK+24 DEF+2",  1480, IK_WEAPON, 24, ICON_SWORD2, true,  KM_KNIGHT | KM_PALADIN, 24, 2, 0, 0 },
    { "Rune Blade",   "Etched with elder glyphs. ATK+27 MAG+8",1950,IK_WEAPON, 27, ICON_SWORD2, true,  KM_ANY,              27, 0, 8, 1 },
    { "Solar Blade",  "Blazing relic sword. ATK+35 DEF+4 MAG+5",3400,IK_WEAPON,35, ICON_SWORD2, false, KM_KNIGHT | KM_PALADIN, 35, 4, 5, 2 },
    { "Crystal Rod",  "Refracts raw ether. ATK +11, MAG +11", 820,  IK_WEAPON, 11, ICON_STAFF,  true,  KM_MAGE,             11, 0,11, 0 },
    { "Astral Staff", "Woven with starlight. ATK+17 MAG+21",  2600, IK_WEAPON, 17, ICON_STAFF,  false, KM_MAGE,             17, 0,21, 2 },
    { "Silver Mace",  "Bane of the restless. ATK +12, MAG +6",620,  IK_WEAPON, 12, ICON_MACE,   true,  KM_CLERIC | KM_PALADIN, 12, 0, 6, 0 },
    { "Seraph Mace",  "Radiant sanctum hammer. ATK+22 MAG+15",2450, IK_WEAPON, 22, ICON_MACE,   false, KM_CLERIC | KM_PALADIN, 22, 3,15, 0 },
    { "Thief Dagger", "Feather-light dirk. ATK +12, SPD +4",  440,  IK_WEAPON, 12, ICON_SWORD0, true,  KM_ANY,              12, 0, 0, 4 },
    { "Elven Bow",    "Silken-strung longbow. ATK +20, SPD +3",1120,IK_WEAPON, 20, ICON_BOW,    true,  KM_ANY,              20, 0, 0, 3 },

    // armour (+6)
    { "Hide Coat",    "Fur-lined ranger gear. DEF+6 ATK+1 SPD+1",210,IK_ARMOR,  6, ICON_ARMOR0, true,  KM_ANY,               1, 6, 0, 1 },
    { "Scale Mail",   "Overlapping bronze plates. DEF +11",   520,  IK_ARMOR,  11, ICON_ARMOR1, true,  KM_ANY,               0,11, 0, 0 },
    { "Knight Cuirass","Fluted war plate. DEF +18, ATK +2",  1280,  IK_ARMOR,  18, ICON_ARMOR2, true,  KM_KNIGHT | KM_PALADIN, 2,18, 0, 0 },
    { "Aegis Plate",  "Sanctum bastion mail. DEF +28, MAG +4",2900, IK_ARMOR,  28, ICON_ARMOR3, false, KM_KNIGHT | KM_PALADIN, 0,28, 4, 0 },
    { "Vestment",     "Embroidered choir robe. DEF+9 MAG+6",  840,  IK_ARMOR,   9, ICON_ROBE,   true,  KM_MAGE | KM_CLERIC,  0, 9, 6, 0 },
    { "Star Robe",    "Midnight astral silk. DEF+18 MAG+16",  2750, IK_ARMOR,  18, ICON_ROBE,   false, KM_MAGE | KM_CLERIC,  0,18,16, 2 },

    // shields (+4, dedicated IK_SHIELD slot!)
    { "Buckler",      "Nimble parrying disc. DEF +3, SPD +2", 160,  IK_SHIELD,  3, ICON_SHIELD, true,  KM_ANY,               0, 3, 0, 2 },
    { "Silver Shield","Warded against curses. DEF +7, MAG +3",580,  IK_SHIELD,  7, ICON_SHIELD, true,  KM_KNIGHT | KM_CLERIC | KM_PALADIN, 0, 7, 3, 0 },
    { "Mythril Shield","Featherweight bulwark. DEF+11 MAG+2",1160,  IK_SHIELD, 11, ICON_SHIELD, true,  KM_KNIGHT | KM_CLERIC | KM_PALADIN, 0,11, 2, 1 },
    { "Dragon Shield","Forged from wyrm scale. DEF+16 ATK+2",2350,  IK_SHIELD, 16, ICON_SHIELD, false, KM_KNIGHT | KM_PALADIN, 2,16, 0, 0 },

    // accessories (+4)
    { "Feather Charm","Lightens every stride. SPD +3, DEF +2",320,  IK_ACCESSORY, 3, ICON_FEATHER,true, KM_ANY,              0, 2, 0, 3 },
    { "Ruby Pendant", "Warm warrior's gem. ATK +4, DEF +3",   540,  IK_ACCESSORY, 4, ICON_GEM,    true, KM_ANY,              4, 3, 0, 0 },
    { "Sapphire Brooch","Clear mystic focus. MAG +8, DEF +3", 980,  IK_ACCESSORY, 8, ICON_GEM,    true, KM_ANY,              0, 3, 8, 0 },
    { "Hero Crest",   "Ancient champion seal. ALL STATS +!", 2800,  IK_ACCESSORY, 8, ICON_CROWN,  false,KM_ANY,              8, 6, 6, 3 },
};
int itemBaseId(int id) {
    if (id < 0 || id >= IT_COUNT) return -1;
    return id < IT_BASE_COUNT ? id : (id - IT_BASE_COUNT) / 9;
}

int itemVariantId(int baseId, int bonus) {
    if (baseId < 0 || baseId >= IT_BASE_COUNT || bonus < 2 || bonus > 10) return baseId;
    ItemKind kind = ITEMS[baseId].kind;
    if (kind != IK_WEAPON && kind != IK_SHIELD && kind != IK_ARMOR && kind != IK_ACCESSORY)
        return baseId;
    return IT_BASE_COUNT + baseId * 9 + bonus - 2;
}

int rollLootVariant(int itemId) {
    if (itemVariantId(itemId, 2) == itemId || GetRandomValue(0, 3) != 0) return itemId;
    return itemVariantId(itemId, GetRandomValue(2, 10));
}

const ItemDef& itemDef(int id) {
    static const ItemDef none{ "Nothing", "", 0, IK_KEY, 0, ICON_GEM, false, KM_ANY };
    if (id < 0 || id >= IT_COUNT) return none;
    if (id < IT_BASE_COUNT) return ITEMS[id];
    if (id == IT_SUSHI || id == IT_FISHING_ROD) {
        static const ItemDef harborItems[2] = {
            { "Sushi",       "Fresh off the pier. Restores 20 HP.", 6,  IK_CONSUMABLE, 20, ICON_FOOD,  true,  KM_ANY },
            { "Fishing Rod", "Click the water from a harbor pier.", 30, IK_KEY,        0,  ICON_STAFF, false, KM_ANY },
        };
        return harborItems[id - IT_SUSHI];
    }
    if (id == IT_HEARTH_COAL || id == IT_LANTERN_OIL || id == IT_FAR_LANTERN_WICK) {
        // Lore-layer consumables (Alderich & Erathor) in free variant slots;
        // same pattern as the harbor items above - see game.hpp.
        static const ItemDef loreItems[3] = {
            { "Hearth Coal", "A coal from Hesta's hearth. Restores 90 HP.", 25, IK_CONSUMABLE, 90, ICON_CANDLE, true, KM_ANY },
            { "Lantern Oil", "Fen-pressed lamp oil. Restores 45 MP.", 70, IK_CONSUMABLE, 45, ICON_ETHER, true, KM_ANY },
            { "Far Lantern Wick", "A wick that burns without oil. Restores 40 HP and 40 MP.", 150, IK_CONSUMABLE, 40, ICON_ELIXIR, true, KM_ANY },
        };
        return loreItems[id == IT_HEARTH_COAL ? 0 : (id == IT_LANTERN_OIL ? 1 : 2)];
    }

    struct VariantEntry {
        ItemDef def{};
        std::string name, description;
        bool ready = false;
    };
    static VariantEntry variants[IT_BASE_COUNT * 9];
    int base = itemBaseId(id), bonus = (id - IT_BASE_COUNT) % 9 + 2;
    if (itemVariantId(base, bonus) != id) return none;
    VariantEntry& entry = variants[id - IT_BASE_COUNT];
    if (!entry.ready) {
        static const char* tiers[9] = {
            "Fine", "Keen", "Sturdy", "Veteran", "Superior",
            "Masterwork", "Royal", "Mythic", "Dragon"
        };
        const ItemDef& original = ITEMS[base];
        entry.def = original;
        int* stat = &entry.def.atk;
        const char* label = "ATK";
        if (original.kind == IK_SHIELD || original.kind == IK_ARMOR) {
            stat = &entry.def.def; label = "DEF";
        } else if (original.kind == IK_ACCESSORY) {
            if (original.def > *stat) { stat = &entry.def.def; label = "DEF"; }
            if (original.mag > *stat) { stat = &entry.def.mag; label = "MAG"; }
            if (original.spd > *stat) { stat = &entry.def.spd; label = "SPD"; }
        }
        *stat += bonus;
        entry.def.power += bonus;
        entry.def.price = (original.price * (4 + bonus) + 3) / 4;
        entry.name = "+" + std::to_string(bonus) + " " + tiers[bonus - 2] + " " + original.name;
        entry.description = entry.name + ":";
        if (entry.def.atk) entry.description += " ATK+" + std::to_string(entry.def.atk);
        if (entry.def.def) entry.description += " DEF+" + std::to_string(entry.def.def);
        if (entry.def.mag) entry.description += " MAG+" + std::to_string(entry.def.mag);
        if (entry.def.spd) entry.description += " SPD+" + std::to_string(entry.def.spd);
        entry.description += " (" + std::string(label) + " +" + std::to_string(bonus) + " bonus).";
        entry.def.name = entry.name.c_str();
        entry.def.desc = entry.description.c_str();
        entry.ready = true;
    }
    return entry.def;
}

// ================================================================ heroes
static inline int sumGearStat(const Hero& h, int ItemDef::*field) {
    int total = 0;
    const int slots[4] = { h.weapon, h.shield, h.armor, h.accessory };
    for (int id : slots) {
        if (id >= 0 && id < IT_COUNT) total += itemDef(id).*field;
    }
    return total;
}
int heroAtk(const Hero& h) { return h.atk + sumGearStat(h, &ItemDef::atk); }
int heroDef(const Hero& h) { return h.def + sumGearStat(h, &ItemDef::def); }
int heroMag(const Hero& h) { return h.mag + sumGearStat(h, &ItemDef::mag); }
int heroSpd(const Hero& h) { return h.spd + sumGearStat(h, &ItemDef::spd); }
bool heroCanEquip(const Hero& h, int itemId) {
    if (itemId < 0 || itemId >= IT_COUNT) return false;
    const ItemDef& d = itemDef(itemId);
    if (d.kind != IK_WEAPON && d.kind != IK_SHIELD && d.kind != IK_ARMOR && d.kind != IK_ACCESSORY)
        return false;
    if (d.klassMask == KM_ANY) return true;
    return (d.klassMask & (1 << h.klass)) != 0;
}
int xpToNext(const Hero& h) {
    // Classic SNES JRPG leveling curve (Lufia II / FFVI pacing):
    // Lv1->2: 205, Lv2->3: 436, Lv3->4: 781, Lv5->6: 1778, Lv10->11: 5834
    return (int)roundf(110.0f + 95.0f * powf((float)std::max(1, h.level), 1.78f));
}
static const KlassSpec KLASS_SPECS[KLASS_COUNT] = {
    // name       roleTag     weaponTag  icon         row  hp  mp atk def spd mag  weapon           shield           armor  app
    { "Warrior",  "ATK +HP",  "Sword",   ICON_AXE,    0,   42,  8,  7,  8,  8,  2, IT_SWORD_BRONZE, -1,              -1,     2 },
    { "Mage",     "MAG +MP",  "Staff",   ICON_STAFF,  1,   26, 20,  4,  4,  7,  9, IT_STAFF_OAK,    -1,              -1,     5 },
    { "Cleric",   "HEAL+MP",  "Mace",    ICON_MACE,   1,   32, 16,  5,  6,  8,  7, IT_MACE_BRASS,   -1,              -1,     0 },
    { "Rogue",    "SPD +ATK", "Dagger",  ICON_SWORD0, 0,   31, 10,  6,  5, 12,  3, IT_DAGGER,       -1,              -1,    18 },
    { "Paladin",  "DEF+HOLY", "Shield",  ICON_SHIELD, 0,   44, 12,  5, 10,  6,  5, IT_SWORD_BRONZE, IT_SHIELD_WOOD,  -1,     3 },
    { "Ranger",   "BOW +SPD", "Bow",     ICON_BOW,    1,   34, 12,  6,  6, 10,  4, IT_DAGGER,       -1,              -1,    14 },
};

const KlassSpec& klassSpec(int klass) {
    int k = std::max(0, std::min((int)KLASS_COUNT - 1, klass));
    return KLASS_SPECS[k];
}
int defaultHeroAppearance(int klass) {
    return klassSpec(klass).defaultAppearance;
}
void setHeroName(Hero& h, const char* name) {
    memset(h.name, 0, sizeof(h.name));
    if (!name) return;
    int len = 0;
    for (int i = 0; name[i] != '\0' && len < HERO_NAME_MAX; ++i) {
        unsigned char ch = (unsigned char)name[i];
        if (ch >= 32 && ch <= 126) h.name[len++] = (char)ch;
    }
    while (len > 0 && h.name[len - 1] == ' ') h.name[--len] = '\0';
}
const char* heroDisplayName(const Hero& h) {
    return (h.name[0] != '\0') ? h.name : heroName(h.klass);
}
Hero makeStarterHero(int klass, const char* name, int portrait, int sprite) {
    int k = std::max(0, std::min((int)KLASS_COUNT - 1, klass));
    const KlassSpec& sp = KLASS_SPECS[k];
    Hero h{};
    h.klass = k;
    h.level = 1;
    h.xp = 0;
    h.maxHp = sp.maxHp; h.hp = sp.maxHp;
    h.maxMp = sp.maxMp; h.mp = sp.maxMp;
    h.atk = sp.atk; h.def = sp.def; h.spd = sp.spd; h.mag = sp.mag;
    h.weapon = sp.startWeapon;
    h.shield = sp.startShield;
    h.armor = sp.startArmor;
    h.accessory = -1;
    h.ko = false;
    h.row = sp.row;
    h.poisoned = false;
    h.portrait = ((portrait % HERO_PORTRAIT_COUNT) + HERO_PORTRAIT_COUNT) % HERO_PORTRAIT_COUNT;
    h.sprite   = ((sprite   % HERO_SPRITE_COUNT)   + HERO_SPRITE_COUNT)   % HERO_SPRITE_COUNT;
    setHeroName(h, (name && name[0]) ? name : heroName(k));
    return h;
}
static void applyKlassGrowth(Hero& h) {
    switch (h.klass) {
        case KLASS_KNIGHT:
            h.maxHp += 9 + h.level; h.maxMp += 2; h.atk += 3; h.def += 3; h.spd += 1; h.mag += 1;
            break;
        case KLASS_MAGE:
            h.maxHp += 5; h.maxMp += 5 + h.level / 2; h.atk += 1; h.def += 1; h.spd += 1; h.mag += 4;
            break;
        case KLASS_CLERIC:
            h.maxHp += 6; h.maxMp += 4 + h.level / 3; h.atk += 2; h.def += 2; h.spd += 2; h.mag += 3;
            break;
        case KLASS_ROGUE:
            h.maxHp += 6 + h.level / 2; h.maxMp += 2; h.atk += 3; h.def += 1; h.spd += 3; h.mag += 1;
            break;
        case KLASS_PALADIN:
            h.maxHp += 8 + h.level; h.maxMp += 3; h.atk += 2; h.def += 4; h.spd += 1; h.mag += 2;
            break;
        case KLASS_RANGER:
            h.maxHp += 7 + h.level / 2; h.maxMp += 3; h.atk += 3; h.def += 2; h.spd += 2; h.mag += 2;
            break;
        default:
            h.maxHp += 6; h.maxMp += 3; h.atk += 2; h.def += 2; h.spd += 2; h.mag += 2;
            break;
    }
}

const char* klassName(int klass) {
    if (klass >= 0 && klass < KLASS_COUNT) return KLASS_SPECS[klass].name;
    return "Hero";
}
const char* heroName(int klass) {
    switch (klass) {
        case KLASS_KNIGHT:  return "Aldric";
        case KLASS_MAGE:    return "Iris";
        case KLASS_CLERIC:  return "Pip";
        case KLASS_ROGUE:   return "Vex";
        case KLASS_PALADIN: return "Freya";
        case KLASS_RANGER:  return "Rowan";
        default:            return "Hero";
    }
}
bool heroJoined(int idx) {
    if (idx < 0 || idx >= 3) return false;
    return (g.partyMask & (uint8_t)(1u << idx)) != 0;
}
int partyCount() {
    int n = 0;
    for (int i = 0; i < 3; ++i) if (heroJoined(i)) ++n;
    return std::max(1, n);
}
int nextJoinedHero(int cur, int dir) {
    int step = (dir < 0) ? 2 : 1;
    int c = (cur < 0 || cur >= 3) ? 0 : cur;
    for (int k = 0; k < 3; ++k) {
        c = (c + step) % 3;
        if (heroJoined(c)) return c;
    }
    return 0;
}
void recruitHero(int idx) {
    if (idx < 0 || idx >= 3) return;
    g.partyMask |= (uint8_t)(1u << idx) | 0x1u;
    Hero& h = g.party[idx];
    // Catch up newly joined crewmates to leader's level using standard class growth
    // so exploring solo/duo first never leaves them hopelessly underleveled.
    int targetLv = std::max(1, g.party[0].level);
    while (h.level < targetLv) {
        h.level++;
        applyKlassGrowth(h);
    }
    h.xp = std::min(h.xp, std::max(0, xpToNext(h) - 1));
    h.hp = h.maxHp;
    h.mp = h.maxMp;
    h.ko = false;
    h.poisoned = false;
}
int partyLevel() {
    int sum = 0, cnt = 0;
    for (int i = 0; i < 3; ++i) {
        if (!heroJoined(i)) continue;
        sum += g.party[i].level;
        ++cnt;
    }
    return std::max(1, cnt > 0 ? sum / cnt : 1);
}
int levelUpCheck(Hero& h) {
    int gained = 0;
    int guard = 0;
    while (h.xp >= xpToNext(h) && guard++ < 40) {
        h.xp -= xpToNext(h);
        h.level++;
        applyKlassGrowth(h);
        h.hp = h.maxHp; h.mp = h.maxMp;
        h.poisoned = false;
        gained++;
    }
    return gained;
}

static inline ItemKind kindForEquipSlot(int slot) {
    switch (slot) {
        case 0: return IK_WEAPON;
        case 1: return IK_SHIELD;
        case 2: return IK_ARMOR;
        default: return IK_ACCESSORY;
    }
}
static inline int* ptrForEquipSlot(Hero& h, int slot) {
    switch (slot) {
        case 0: return &h.weapon;
        case 1: return &h.shield;
        case 2: return &h.armor;
        default: return &h.accessory;
    }
}

bool equipHeroItem(int heroIdx, int slot, int itemId) {
    if (heroIdx < 0 || heroIdx > 2 || slot < 0 || slot > 3) return false;
    if (itemId < 0 || itemId >= IT_COUNT) return false;
    if (itemDef(itemId).kind != kindForEquipSlot(slot)) return false;
    if (g.inventory[itemId] <= 0) return false;
    Hero& h = g.party[heroIdx];
    if (!heroCanEquip(h, itemId)) return false;
    int* eq = ptrForEquipSlot(h, slot);
    if (*eq == itemId) return false;
    if (*eq >= 0 && *eq < IT_COUNT) g.inventory[*eq]++;
    g.inventory[itemId]--;
    *eq = itemId;
    return true;
}

bool unequipHeroSlot(int heroIdx, int slot) {
    if (heroIdx < 0 || heroIdx > 2 || slot < 0 || slot > 3) return false;
    Hero& h = g.party[heroIdx];
    int* eq = ptrForEquipSlot(h, slot);
    if (*eq < 0 || *eq >= IT_COUNT) return false;
    g.inventory[*eq]++;
    *eq = -1;
    return true;
}

// ================================================================ spells
static const SpellDef SPELLS[KLASS_COUNT][6] = {
    // Knight (SCH_PHYS skills scale with heroAtk; Last Stand heals + guards)
    { { "Power Slash",  6, 24, false, false, SCH_PHYS, 1, 0 },
      { "Shield Bash", 10, 20, false, false, SCH_PHYS, 3, 3 },
      { "Whirlwind",   16, 22, false, true,  SCH_PHYS, 6, 0 },
      { "Last Stand",  18, 45, true,  false, SCH_HOLY, 10, 4 },
      { "", 0, 0, false, false, SCH_NONE, 99, 0 },
      { "", 0, 0, false, false, SCH_NONE, 99, 0 } },
    // Mage
    { { "Fire",         8, 34, false, false, SCH_FIRE,  1, 1 },
      { "Spark",        5, 24, false, false, SCH_STORM, 2, 2 },
      { "Speed",        8,  0, true,  false, SCH_NONE,  3, 4 },
      { "Frost",       12, 46, false, false, SCH_STORM, 4, 2 },
      { "Firaga",      22, 74, false, false, SCH_FIRE,  7, 1 },
      { "Stormcall",   28, 62, false, true,  SCH_STORM, 11, 2 } },
    // Cleric
    { { "Heal",         6, 62, true,  false, SCH_HOLY,  1, 4 },
      { "Cure All",    16, 48, true,  true,  SCH_HOLY,  3, 4 },
      { "Holy Bolt",   10, 38, false, false, SCH_HOLY,  5, 3 },
      { "Revive",      24,  1, true,  false, SCH_HOLY,  8, 4 },
      { "Sanctuary",   36, 120,true,  true,  SCH_HOLY,  12, 4 },
      { "", 0, 0, false, false, SCH_NONE, 99, 0 } },
    // Rogue (fast physical burst & knives)
    { { "Backstab",     6, 26, false, false, SCH_PHYS,  1, 0 },
      { "Quick Cut",    4, 16, false, false, SCH_PHYS,  2, 0 },
      { "Venom Edge",  10, 32, false, false, SCH_PHYS,  4, 0 },
      { "Fan Knives",  14, 20, false, true,  SCH_PHYS,  7, 0 },
      { "Shadow Cut",  22, 48, false, false, SCH_PHYS, 11, 0 },
      { "", 0, 0, false, false, SCH_NONE, 99, 0 } },
    // Paladin (bastion guard & holy support)
    { { "Shield Bash",  8, 20, false, false, SCH_PHYS,  1, 3 },
      { "Heal",         6, 52, true,  false, SCH_HOLY,  2, 4 },
      { "Holy Strike", 12, 38, false, false, SCH_HOLY,  5, 3 },
      { "Last Stand",  16, 52, true,  false, SCH_HOLY,  8, 4 },
      { "Cure All",    18, 46, true,  true,  SCH_HOLY, 11, 4 },
      { "", 0, 0, false, false, SCH_NONE, 99, 0 } },
    // Ranger (precision archery, storm arrows & field aid)
    { { "Power Shot",   6, 24, false, false, SCH_PHYS,  1, 0 },
      { "First Aid",    6, 44, true,  false, SCH_HOLY,  2, 4 },
      { "Storm Arrow", 11, 38, false, false, SCH_STORM, 4, 2 },
      { "Volley",      15, 22, false, true,  SCH_PHYS,  6, 0 },
      { "Gale Arrow",  24, 54, false, true,  SCH_STORM,10, 2 },
      { "", 0, 0, false, false, SCH_NONE, 99, 0 } },
};
SpellList spellsFor(int klass, int level) {
    SpellList out;
    if (klass < 0 || klass >= KLASS_COUNT) { out.spells = nullptr; out.count = 0; return out; }
    out.spells = SPELLS[klass];
    out.count = 0;
    for (int i = 0; i < 6; i++) {
        if (SPELLS[klass][i].name[0] == 0) break;
        if (SPELLS[klass][i].level <= level) out.count++;
    }
    return out;
}

// ================================================================ enemies (62 total)
// Unified OpenRTP / RPG Maker 2000-2003 (EasyRPG liblcf rpg::Enemy) monster database.
// Every species renders directly from the 6 native 288x256 OpenRTP CharSet sheets
// (zero extracted single-frame PNGs, zero agent-drawn sprites, full 4-dir animation).
// Recolor variants use runtime HSV rotation mirroring lcf::rpg::Enemy::battler_hue.
//
// Tier anchor levels: nativeLv = { 1, 4, 7, 10, 14 } (battleStart scales relative to anchor).
// Calibrated against hero stats + gear + xpToNext() (~6-9 fights/level, 2-4 rounds/pack):
//   T1 (Lv  1): HP  22-38,  ATK  7-11, DEF  2-6,  SPI  3-10, XP  22-36,  GIL  14-26
//   T2 (Lv  4): HP  58-96,  ATK 18-24, DEF  8-16, SPI  9-22, XP  70-112, GIL  42-72
//   T3 (Lv  7): HP 115-172, ATK 30-39, DEF 14-26, SPI 15-34, XP 168-248, GIL  98-158
//   T4 (Lv 10): HP 195-290, ATK 42-52, DEF 23-40, SPI 22-44, XP 310-440, GIL 178-270
//   T5 (Lv 14): HP 330-550, ATK 54-69, DEF 32-52, SPI 32-58, XP 560-880, GIL 320-560
//   (Special: EN_SLIME_KING is tuned as the Act 1 climax boss around Lv 6;
//    EN_GOLD_SLIME is a classic high-DEF/high-SPI fleeing treasure slime.)
int enemyNativeLevel(int tier) {
    static const int kNative[5] = { 1, 4, 7, 10, 14 };
    int idx = std::max(0, std::min(4, tier - 1));
    return kNative[idx];
}

// Compact action-row builders matching lcf::rpg::EnemyAction fields.
static constexpr EnemyActionDef EA_NONE = { "", EACT_ATTACK, ECOND_ALWAYS, 0, 0, SCH_NONE, 0, EAF_NONE };
static constexpr EnemyActionDef EA_ATK(uint8_t r, uint8_t fl = EAF_NONE) {
    return { "", EACT_ATTACK, ECOND_ALWAYS, r, 0, SCH_PHYS, 0, fl };
}
static constexpr EnemyActionDef EA_DUAL(const char* nm, uint8_t r, uint8_t sp = 0, EnemyActCond c = ECOND_ALWAYS) {
    return { nm, EACT_DUAL, c, r, sp, SCH_PHYS, 0, EAF_NONE };
}
static constexpr EnemyActionDef EA_DEF(uint8_t r, EnemyActCond c = ECOND_ALWAYS) {
    return { "Guard", EACT_DEFEND, c, r, 0, SCH_NONE, 0, EAF_NONE };
}
static constexpr EnemyActionDef EA_CHG(const char* nm, uint8_t r, EnemyActCond c = ECOND_ALWAYS) {
    return { nm, EACT_CHARGE, c, r, 0, SCH_NONE, 0, EAF_NONE };
}
static constexpr EnemyActionDef EA_FLEE(uint8_t r, EnemyActCond c = ECOND_HP_HALF) {
    return { "Flee", EACT_ESCAPE, c, r, 0, SCH_NONE, 0, EAF_NONE };
}
static constexpr EnemyActionDef EA_SKL(const char* nm, uint8_t r, uint8_t sp, uint8_t sch,
                                       uint8_t pow, uint8_t fl = EAF_NONE, EnemyActCond c = ECOND_ALWAYS) {
    return { nm, EACT_SKILL, c, r, sp, sch, pow, fl };
}
static constexpr EnemyActionDef EA_HEAL(const char* nm, uint8_t r, uint8_t sp, uint8_t pow,
                                        EnemyActCond c = ECOND_HP_HALF) {
    return { nm, EACT_HEAL, c, r, sp, SCH_HOLY, pow, EAF_NONE };
}

static const EnemyDef ENEMIES[EN_COUNT] = {
    // 0: EN_SLIME
    { "Meadow Slime", MS_MONSTER1, 0, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      1, false, false, 6,  24,  6,   7,  3,  4,  7,   22,  14, IT_POTION, 28,
      { ER_A, ER_C, ER_C, ER_C },
      { EA_ATK(74, EAF_POISON), EA_SKL("Goo Splash", 26, 3, SCH_PHYS, 3, EAF_POISON), EA_NONE } },
    // 1: EN_IMP
    { "Bramble Imp", MS_MONSTER1, 1, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      1, false, false, 8,  30, 12,  10,  3,  6, 11,   29,  19, IT_POTION, 22,
      { ER_D, ER_C, ER_A, ER_C },
      { EA_ATK(66), EA_SKL("Ember Dart", 34, 4, SCH_FIRE, 5), EA_NONE } },
    // 2: EN_PIXIE (replaces legacy agent-drawn Cave Bat)
    { "Forest Pixie", MS_FOES_A, 2, 1, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      1, true, false, 7,   22, 14,   8,  2,  9, 13,   24,  17, IT_HERB_TEA, 20,
      { ER_A, ER_B, ER_D, ER_C },
      { EA_ATK(58), EA_SKL("Gale Dust", 28, 4, SCH_STORM, 4), EA_HEAL("Dewdrop", 22, 5, 10) } },
    // 3: EN_COCKATRICE (replaces legacy downscaled static Hornet)
    { "Gale Cockatrice", MS_ANIMAL, 2, 0, MANIM_WALK4, ESZ_STD, 102, 22, 4,
      2, false, false, 12, 62, 14,  20,  9, 12, 17,   76,  48, IT_ANTIDOTE, 26,
      { ER_B, ER_D, ER_C, ER_C },
      { EA_ATK(55, EAF_POISON), EA_SKL("Venom Peck", 30, 5, SCH_STORM, 9, EAF_POISON), EA_DUAL("Fury Flurry", 15, 6) } },
    // 4: EN_WISP (replaces legacy agent-drawn Will-o-Wisp; translucent cyan OpenRTP spirit)
    { "Will-o-Wisp", MS_MONSTER1, 3, 0, MANIM_WALK4, ESZ_STD, 196, 40, 16,
      2, true, true, 6,    58, 28,  16, 10, 22, 14,   82,  52, IT_ETHER, 24,
      { ER_D, ER_D, ER_A, ER_D },
      { EA_ATK(36), EA_SKL("Cold Flare", 46, 6, SCH_STORM, 10), EA_SKL("Soul Sip", 18, 8, SCH_HOLY, 8, EAF_DRAIN) } },
    // 5: EN_WOLF (authentic canine Animal.png (0,0), desaturated ash-grey)
    { "Timber Wolf", MS_ANIMAL, 0, 0, MANIM_WALK4, ESZ_STD, 0, -78, -14,
      2, false, false, 12, 72, 10,  22, 10, 10, 16,   80,  46, IT_HERB_TEA, 22,
      { ER_A, ER_C, ER_C, ER_C },
      { EA_ATK(66), EA_DUAL("Twin Fang", 22, 4), EA_CHG("Low Howl", 18, ECOND_HP_HALF) } },
    // 6: EN_SKELETON
    { "Bone Soldier", MS_MONSTER1, 0, 1, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      2, false, false, 9,  76,  8,  21, 14, 10, 11,   84,  52, IT_PHOENIX, 12,
      { ER_C, ER_C, ER_A, ER_C },
      { EA_ATK(70), EA_DEF(16), EA_SKL("Rattle Cleave", 14, 4, SCH_PHYS, 8) } },
    // 7: EN_GHOST
    { "Restless Ghost", MS_MONSTER1, 3, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      3, true, true, 7,   118, 38,  28, 16, 32, 18,  178, 112, IT_ETHER, 22,
      { ER_C, ER_D, ER_A, ER_D },
      { EA_ATK(38), EA_SKL("Wail Bolt", 40, 8, SCH_STORM, 13), EA_SKL("Chill Drain", 22, 10, SCH_HOLY, 11, EAF_DRAIN) } },
    // 8: EN_ORC
    { "Orc Brute", MS_MONSTER1, 3, 1, MANIM_WALK4, ESZ_LARGE, 0, 0, 0,
      3, false, false, 10,164, 14,  37, 22, 15, 13,  218, 136, IT_HIPOTION, 22,
      { ER_B, ER_C, ER_C, ER_C },
      { EA_ATK(62), EA_CHG("War Cry", 20, ECOND_HP_HALF), EA_SKL("Heavy Smash", 24, 6, SCH_PHYS, 12) } },
    // 9: EN_SERPENT
    { "Sea Serpent", MS_MONSTER3, 1, 0, MANIM_WALK4, ESZ_LARGE, 158, 14, 6,
      4, false, false, 10,224, 42,  45, 27, 34, 21,  345, 205, IT_MAGIC_DROP, 20,
      { ER_D, ER_A, ER_C, ER_C },
      { EA_ATK(50, EAF_POISON), EA_SKL("Tidal Fang", 34, 9, SCH_STORM, 16, EAF_POISON), EA_SKL("Brine Surge", 16, 14, SCH_STORM, 11, EAF_AOE) } },
    // 10: EN_GOLEM
    { "Stone Golem", MS_MONSTER2, 0, 1, MANIM_WALK4, ESZ_LARGE, 0, 0, 0,
      4, false, false, 8, 286, 20,  50, 42, 22, 12,  395, 240, IT_ELIXIR, 12,
      { ER_D, ER_A, ER_C, ER_D },
      { EA_ATK(56), EA_DEF(18), EA_SKL("Quake Slam", 26, 10, SCH_PHYS, 12, EAF_AOE) } },
    // 11: EN_NIGHT_RIDER
    { "Night Rider", MS_MONSTER3, 3, 0, MANIM_WALK4, ESZ_LARGE, 0, 0, 0,
      4, false, false, 14,252, 40,  51, 30, 31, 25,  410, 252, IT_HIPOTION, 24,
      { ER_C, ER_C, ER_A, ER_C },
      { EA_ATK(52), EA_SKL("Lance Charge", 28, 8, SCH_PHYS, 15, EAF_PIERCE), EA_SKL("Dread Bolt", 20, 10, SCH_STORM, 16) } },
    // 12: EN_SLIME_KING (Act 1 story boss "The Works Phantom", tuned for Lv 5-7 party; crisp 2x royal hue!)
    { "Slime King", MS_MONSTER1, 0, 0, MANIM_WALK4, ESZ_BOSS, 116, 14, 12,
      3, false, false, 10,460, 90,  32, 18, 20, 13, 1200, 850, IT_CROWN, 100,
      { ER_B, ER_C, ER_C, ER_D },
      { EA_ATK(44, EAF_POISON), EA_SKL("Royal Quake", 34, 12, SCH_STORM, 12, EAF_AOE | EAF_POISON), EA_CHG("Crown Swell", 24, ECOND_HP_HALF) } },
    // 13: EN_BANDIT
    { "Highway Bandit", MS_FOES_A, 0, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      2, false, false, 13, 68, 12,  21, 11, 11, 15,   78,  66, IT_SMOKE_BOMB, 22,
      { ER_B, ER_C, ER_C, ER_C },
      { EA_ATK(64), EA_DUAL("Cheap Shot", 24, 5), EA_SKL("Throwing Dirk", 12, 4, SCH_PHYS, 8, EAF_PIERCE) } },
    // 14: EN_GOBLIN
    { "Goblin Scout", MS_MONSTER1, 2, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      1, false, false, 9,  34,  8,  10,  4,  5, 11,   32,  24, IT_POTION, 24,
      { ER_B, ER_C, ER_C, ER_C },
      { EA_ATK(74), EA_SKL("Jagged Toss", 26, 3, SCH_PHYS, 4, EAF_PIERCE), EA_NONE } },
    // 15: EN_REAPER
    { "Soul Reaper", MS_MONSTER1, 2, 1, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      4, false, false, 14,228, 52,  48, 26, 40, 22,  380, 232, IT_MAGIC_DROP, 20,
      { ER_C, ER_D, ER_A, ER_C },
      { EA_ATK(46), EA_SKL("Reap Arc", 30, 10, SCH_PHYS, 15, EAF_PIERCE), EA_SKL("Soul Harvest", 24, 12, SCH_STORM, 15, EAF_DRAIN) } },
    // 16: EN_FAERIE
    { "Glade Faerie", MS_MONSTER2, 0, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      2, true, false, 8,   60, 28,  17,  8, 21, 17,   76,  54, IT_HERB_TEA, 22,
      { ER_A, ER_D, ER_D, ER_C },
      { EA_ATK(44), EA_SKL("Sparkle Wind", 34, 6, SCH_STORM, 9), EA_HEAL("Sylvan Mend", 28, 8, 24) } },
    // 17: EN_DRAKE
    { "Azure Drake", MS_MONSTER2, 1, 0, MANIM_WALK4, ESZ_LARGE, 0, 0, 0,
      5, true, false, 12, 410, 68,  60, 38, 46, 26,  680, 410, IT_HIETHER, 22,
      { ER_B, ER_E, ER_C, ER_C },
      { EA_ATK(46), EA_SKL("Tempest Breath", 34, 14, SCH_STORM, 18, EAF_AOE), EA_SKL("Bolt Fang", 20, 10, SCH_STORM, 22) } },
    // 18: EN_NAGA
    { "Coral Naga", MS_MONSTER3, 1, 0, MANIM_WALK4, ESZ_LARGE, 0, 0, 0,
      4, false, false, 11,238, 48,  46, 28, 38, 22,  365, 220, IT_TURBO_TONIC, 18,
      { ER_D, ER_A, ER_C, ER_C },
      { EA_ATK(48, EAF_POISON), EA_SKL("Venom Coil", 32, 9, SCH_PHYS, 14, EAF_POISON), EA_HEAL("Tide Balm", 24, 12, 64) } },
    // 19: EN_SHADE
    { "Grave Shade", MS_MONSTER3, 2, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      4, false, true, 12, 202, 54,  44, 24, 42, 26,  340, 212, IT_REMEDY, 20,
      { ER_C, ER_D, ER_A, ER_D },
      { EA_ATK(40), EA_SKL("Umbra Bolt", 38, 10, SCH_STORM, 17), EA_SKL("Night Siphon", 22, 12, SCH_HOLY, 14, EAF_DRAIN) } },
    // 20: EN_DREAD_KNIGHT
    { "Dread Knight", MS_MONSTER2, 3, 0, MANIM_WALK4, ESZ_LARGE, 0, 0, 0,
      5, false, false, 13,425, 44,  62, 46, 36, 21,  690, 425, IT_HIPOTION, 26,
      { ER_D, ER_C, ER_A, ER_D },
      { EA_ATK(50), EA_SKL("Dark Cleave", 30, 10, SCH_PHYS, 20), EA_CHG("Oath of Ruin", 22, ECOND_HP_HALF) } },
    // 21: EN_ARCHFIEND
    { "Archfiend", MS_MONSTER2, 3, 1, MANIM_WALK4, ESZ_BOSS, 0, 0, 0,
      5, false, false, 15,490, 82,  65, 44, 52, 27,  800, 495, IT_ELIXIR, 16,
      { ER_D, ER_D, ER_A, ER_C },
      { EA_ATK(42), EA_SKL("Abyssal Bolt", 32, 12, SCH_STORM, 22), EA_SKL("Hellwave", 26, 18, SCH_FIRE, 18, EAF_AOE) } },
    // 22: EN_TIGER
    { "Striped Tiger", MS_ANIMAL, 2, 1, MANIM_WALK4, ESZ_LARGE, 0, 0, 0,
      3, false, false, 16,148, 16,  38, 18, 17, 22,  212, 126, IT_HIPOTION, 18,
      { ER_A, ER_C, ER_C, ER_C },
      { EA_ATK(56), EA_DUAL("Razor Pounce", 30, 6), EA_CHG("Stalk", 18, ECOND_HP_HALF) } },
    // 23: EN_LION (authentic Animal.png (3,1); replaces misnamed EN_PORCUPINE)
    { "Dire Lion", MS_ANIMAL, 3, 1, MANIM_WALK4, ESZ_LARGE, 0, 0, 0,
      3, false, false, 14,158, 16,  36, 21, 18, 19,  206, 124, IT_HERB_TEA, 22,
      { ER_A, ER_C, ER_C, ER_C },
      { EA_ATK(58), EA_SKL("Mane Roar", 22, 7, SCH_PHYS, 10, EAF_AOE), EA_CHG("Predator Poise", 20, ECOND_HP_HALF) } },
    // 24: EN_ZOMBIE
    { "Risen Zombie", MS_MONSTER1, 1, 1, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      2, false, false, 5,  88,  8,  19, 12,  9,  8,   78,  44, IT_REMEDY, 20,
      { ER_A, ER_C, ER_A, ER_C },
      { EA_ATK(74, EAF_POISON), EA_SKL("Plague Bite", 26, 4, SCH_PHYS, 8, EAF_POISON | EAF_DRAIN), EA_NONE } },
    // 25: EN_BLOOD_OOZE (Monster3 (2,1) col 1 bubbling crimson ooze)
    { "Crimson Ooze", MS_MONSTER3, 2, 1, MANIM_OOZE, ESZ_STD, 0, 0, 0,
      3, false, false, 6, 142, 30,  31, 20, 26, 12,  188, 118, IT_HIPOTION, 22,
      { ER_D, ER_A, ER_B, ER_D },
      { EA_ATK(46), EA_SKL("Blood Siphon", 38, 7, SCH_FIRE, 12, EAF_DRAIN), EA_SKL("Acid Mist", 16, 10, SCH_STORM, 8, EAF_AOE | EAF_POISON) } },
    // 26: EN_BURROWER (Monster3 (0,1) emerging earth-mound drake)
    { "Sand Burrower", MS_MONSTER3, 0, 1, MANIM_BURROW, ESZ_STD, 0, 0, 0,
      3, false, false, 9, 152, 18,  34, 26, 18, 13,  192, 122, IT_TURBO_TONIC, 16,
      { ER_D, ER_A, ER_C, ER_D },
      { EA_ATK(56), EA_DEF(22), EA_SKL("Tremor Burst", 22, 8, SCH_PHYS, 10, EAF_AOE) } },
    // 27: EN_HARPY
    { "Storm Harpy", MS_MONSTER3, 0, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      3, true, false, 13, 132, 32,  35, 16, 27, 23,  204, 130, IT_FEATHER_CHARM, 10,
      { ER_B, ER_D, ER_C, ER_C },
      { EA_ATK(48), EA_SKL("Tempest Shriek", 30, 8, SCH_STORM, 10, EAF_AOE), EA_DUAL("Talon Dive", 22, 6) } },
    // 28: EN_VAMPIRE
    { "Vampire Lord", MS_MONSTER2, 2, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      5, false, false, 14,395, 72,  58, 36, 48, 28,  650, 415, IT_STAR_ELIXIR, 12,
      { ER_B, ER_C, ER_A, ER_C },
      { EA_ATK(38), EA_SKL("Crimson Drain", 40, 12, SCH_HOLY, 20, EAF_DRAIN), EA_SKL("Blood Mist", 22, 16, SCH_STORM, 16, EAF_AOE) } },
    // 29: EN_WYVERN
    { "Green Wyvern", MS_MONSTER2, 1, 1, MANIM_WALK4, ESZ_LARGE, 0, 0, 0,
      4, true, false, 13, 246, 36,  49, 29, 30, 24,  388, 238, IT_HIETHER, 20,
      { ER_C, ER_A, ER_C, ER_C },
      { EA_ATK(50, EAF_POISON), EA_SKL("Gale Wing", 28, 10, SCH_STORM, 13, EAF_AOE), EA_SKL("Sting Tail", 22, 8, SCH_PHYS, 16, EAF_POISON | EAF_PIERCE) } },
    // 30: EN_DEATH_FIEND
    { "Death Fiend", MS_MONSTER2, 2, 1, MANIM_WALK4, ESZ_LARGE, 0, 0, 0,
      5, true, false, 16, 445, 76,  64, 40, 50, 27,  740, 460, IT_ELIXIR, 16,
      { ER_C, ER_D, ER_A, ER_C },
      { EA_ATK(42), EA_SKL("Scythe Doom", 32, 12, SCH_PHYS, 22, EAF_PIERCE), EA_SKL("Void Drain", 26, 14, SCH_STORM, 19, EAF_DRAIN) } },
    // 31: EN_FLAME_DRAGON
    { "Flame Dragon", MS_MONSTER3, 1, 1, MANIM_WALK4, ESZ_BOSS, 0, 0, 0,
      5, true, false, 14, 520, 88,  67, 46, 48, 24,  835, 520, IT_MEGAPOTION, 26,
      { ER_E, ER_A, ER_C, ER_D },
      { EA_ATK(40), EA_SKL("Inferno Breath", 36, 16, SCH_FIRE, 20, EAF_AOE), EA_CHG("Magma Draw", 24, ECOND_HP_HALF) } },
    // 32: EN_DEMON_LORD
    { "Demon Lord", MS_MONSTER3, 3, 1, MANIM_SWING, ESZ_BOSS, 0, 0, 0,
      5, false, false, 17,550, 96,  69, 48, 56, 28,  880, 560, IT_STAR_ELIXIR, 18,
      { ER_D, ER_D, ER_A, ER_C },
      { EA_ATK(38), EA_SKL("Ruin Blade", 34, 14, SCH_PHYS, 24, EAF_PIERCE), EA_SKL("Cataclysm", 28, 20, SCH_FIRE, 21, EAF_AOE) } },
    // 33: EN_FROST_SLIME
    { "Frost Slime", MS_MONSTER1, 0, 0, MANIM_WALK4, ESZ_STD, 78, 4, 18,
      1, false, false, 6,  32, 10,   9,  4,  7,  8,   28,  18, IT_POTION, 28,
      { ER_A, ER_D, ER_C, ER_C },
      { EA_ATK(66), EA_SKL("Rime Glob", 34, 4, SCH_STORM, 4), EA_NONE } },
    // 34: EN_GOLD_SLIME (rare high-DEF/SPI treasure slime — flees when hurt!)
    { "Gilded Slime", MS_MONSTER1, 0, 0, MANIM_WALK4, ESZ_STD, 298, 16, 34,
      3, false, false, 10, 44, 24,  22, 48, 46, 27,  920, 1150, IT_ELIXIR, 38,
      { ER_D, ER_B, ER_B, ER_E },
      { EA_ATK(42), EA_SKL("Gilt Flash", 24, 6, SCH_HOLY, 10), EA_FLEE(46, ECOND_HP_HALF) } },
    // 35: EN_CINDER_IMP
    { "Cinder Imp", MS_MONSTER1, 1, 0, MANIM_WALK4, ESZ_STD, 28, 16, 14,
      2, false, false, 10, 64, 24,  20,  9, 18, 16,   82,  54, IT_MAGIC_DROP, 20,
      { ER_E, ER_A, ER_B, ER_C },
      { EA_ATK(48), EA_SKL("Cinder Flame", 38, 6, SCH_FIRE, 10), EA_SKL("Ash Puff", 14, 9, SCH_FIRE, 6, EAF_AOE) } },
    // 36: EN_SHADOW_WOLF
    { "Shadow Wolf", MS_ANIMAL, 0, 0, MANIM_WALK4, ESZ_STD, 210, -58, -36,
      3, false, false, 15,138, 22,  36, 17, 22, 23,  198, 122, IT_TURBO_TONIC, 18,
      { ER_C, ER_C, ER_A, ER_C },
      { EA_ATK(54), EA_DUAL("Eclipse Bite", 28, 6), EA_SKL("Gloom Howl", 18, 8, SCH_STORM, 10) } },
    // 37: EN_BONE_KNIGHT
    { "Bone Knight", MS_MONSTER2, 3, 0, MANIM_WALK4, ESZ_STD, 35, -68, 22,
      4, false, false, 12,248, 24,  48, 36, 25, 17,  375, 228, IT_REMEDY, 22,
      { ER_C, ER_C, ER_A, ER_D },
      { EA_ATK(56), EA_DEF(18), EA_SKL("Crypt Slash", 26, 8, SCH_PHYS, 16) } },
    // 38: EN_FROST_GOLEM
    { "Frost Golem", MS_MONSTER2, 0, 1, MANIM_WALK4, ESZ_LARGE, 172, 30, 18,
      5, false, false, 8, 430, 44,  57, 50, 38, 14,  665, 395, IT_MEGAPOTION, 20,
      { ER_A, ER_E, ER_C, ER_D },
      { EA_ATK(50), EA_SKL("Glacier Crush", 28, 10, SCH_STORM, 18), EA_SKL("Whiteout", 22, 16, SCH_STORM, 15, EAF_AOE) } },
    // 39: EN_MAGMA_GOLEM
    { "Magma Golem", MS_MONSTER2, 0, 1, MANIM_WALK4, ESZ_LARGE, 342, 42, -4,
      5, false, false, 9, 455, 48,  61, 52, 36, 14,  710, 430, IT_MEGAPOTION, 22,
      { ER_E, ER_A, ER_C, ER_D },
      { EA_ATK(48), EA_SKL("Lava Fist", 30, 10, SCH_FIRE, 20), EA_SKL("Eruption", 22, 16, SCH_FIRE, 17, EAF_AOE) } },

    // ---- Expanded authentic animated OpenRTP roster (40..61) ----
    // 40: EN_HOUND
    { "Wild Hound", MS_ANIMAL, 0, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      1, false, false, 10, 28,  4,   9,  3,  4, 12,   26,  15, IT_HERB_TEA, 18,
      { ER_B, ER_C, ER_C, ER_C },
      { EA_ATK(80), EA_DUAL("Snap Twice", 20, 4), EA_NONE } },
    // 41: EN_LYNX
    { "Feral Lynx", MS_ANIMAL, 1, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      1, false, false, 14, 26,  6,   9,  2,  5, 13,   27,  17, IT_POTION, 20,
      { ER_B, ER_C, ER_C, ER_C },
      { EA_ATK(72), EA_SKL("Claw Swipe", 28, 3, SCH_PHYS, 4), EA_NONE } },
    // 42: EN_RAM
    { "Horned Ram", MS_ANIMAL, 3, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      1, false, false, 8,  38,  4,   9,  6,  4,  8,   31,  18, IT_POTION, 24,
      { ER_B, ER_C, ER_C, ER_D },
      { EA_ATK(66), EA_DEF(18), EA_CHG("Headbutt Wind", 16) } },
    // 43: EN_CULTIST
    { "Dusk Cultist", MS_FOES_B, 0, 1, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      1, false, false, 7,  32, 16,   8,  3, 10,  9,   35,  26, IT_ETHER, 18,
      { ER_C, ER_C, ER_A, ER_C },
      { EA_ATK(50), EA_SKL("Hex Spark", 34, 4, SCH_STORM, 5), EA_HEAL("Dark Chant", 16, 6, 12) } },
    // 44: EN_BOG_SLIME
    { "Venom Slime", MS_MONSTER1, 0, 0, MANIM_WALK4, ESZ_STD, 162, 6, -6,
      1, false, false, 6,  34,  8,   8,  4,  6,  7,   30,  20, IT_ANTIDOTE, 32,
      { ER_A, ER_C, ER_B, ER_C },
      { EA_ATK(62, EAF_POISON), EA_SKL("Mire Spit", 38, 4, SCH_PHYS, 4, EAF_POISON), EA_NONE } },
    // 45: EN_AUROCHS
    { "Wild Aurochs", MS_ANIMAL, 0, 1, MANIM_WALK4, ESZ_LARGE, 0, 0, 0,
      2, false, false, 10, 96, 10,  23, 15,  9, 10,   98,  56, IT_HERB_TEA, 24,
      { ER_B, ER_C, ER_C, ER_D },
      { EA_ATK(60), EA_CHG("Stampede", 24, ECOND_HP_HALF), EA_SKL("Horn Gore", 20, 5, SCH_PHYS, 9) } },
    // 46: EN_MUSTANG
    { "Wild Mustang", MS_ANIMAL, 1, 1, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      2, false, false, 11, 74, 10,  21, 10, 12, 18,   84,  50, IT_FEATHER_CHARM, 6,
      { ER_B, ER_C, ER_C, ER_C },
      { EA_ATK(64), EA_DUAL("Hoof Barrage", 24, 5), EA_SKL("Kick Back", 12, 4, SCH_PHYS, 9, EAF_PIERCE) } },
    // 47: EN_JESTER
    { "Mad Jester", MS_FOES_B, 0, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      2, false, false, 16, 66, 24,  19,  9, 17, 17,   88,  72, IT_SMOKE_BOMB, 22,
      { ER_C, ER_B, ER_C, ER_C },
      { EA_ATK(44), EA_SKL("Spark Juggle", 34, 6, SCH_FIRE, 9), EA_SKL("Mocking Gale", 22, 8, SCH_STORM, 6, EAF_AOE) } },
    // 48: EN_RONIN
    { "Wandering Ronin", MS_FOES_A, 2, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      2, false, false, 15, 82, 14,  24, 13, 12, 15,   96,  68, IT_HIPOTION, 16,
      { ER_C, ER_B, ER_C, ER_C },
      { EA_ATK(58), EA_SKL("Iai Cut", 26, 6, SCH_PHYS, 10, EAF_PIERCE), EA_DEF(16) } },
    // 49: EN_MONK
    { "Iron Monk", MS_FOES_B, 3, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      2, false, false, 12, 86, 20,  22, 14, 18, 14,   94,  62, IT_REMEDY, 20,
      { ER_B, ER_C, ER_D, ER_C },
      { EA_ATK(54), EA_DUAL("Palm Combo", 26, 5), EA_HEAL("Chakra Breath", 24, 8, 28) } },
    // 50: EN_OAK_MIMIC (Object1 (3,1) snapping wood chest!)
    { "Oak Mimic", MS_FOES_B, 3, 1, MANIM_MIMIC, ESZ_STD, 0, 0, 0,
      2, false, false, 12, 92, 12,  24, 16, 14, 11,  112, 118, IT_HIPOTION, 35,
      { ER_A, ER_C, ER_C, ER_D },
      { EA_ATK(58), EA_SKL("Snap Jaws", 28, 5, SCH_PHYS, 11), EA_DEF(14) } },
    // 51: EN_KUNOICHI
    { "Shadow Kunoichi", MS_FOES_A, 3, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      3, false, false, 18,124, 24,  34, 16, 22, 24,  208, 148, IT_SMOKE_BOMB, 24,
      { ER_C, ER_B, ER_C, ER_C },
      { EA_ATK(46, EAF_POISON), EA_DUAL("Kunai Flurry", 32, 6), EA_SKL("Flame Lotus", 22, 8, SCH_FIRE, 12, EAF_PIERCE) } },
    // 52: EN_WARLOCK
    { "Dark Warlock", MS_FOES_A, 0, 1, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      3, false, false, 8, 122, 44,  29, 15, 34, 17,  214, 154, IT_MAGIC_DROP, 24,
      { ER_D, ER_D, ER_A, ER_C },
      { EA_ATK(28), EA_SKL("Cinder Hex", 38, 8, SCH_FIRE, 14), EA_SKL("Arcane Storm", 34, 12, SCH_STORM, 10, EAF_AOE) } },
    // 53: EN_BAMBOO_RONIN
    { "Bamboo Ronin", MS_FOES_B, 2, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      3, false, false, 16,150, 22,  38, 22, 20, 20,  228, 158, IT_TURBO_TONIC, 16,
      { ER_B, ER_D, ER_C, ER_C },
      { EA_ATK(52), EA_SKL("Gale Draw", 30, 8, SCH_STORM, 14, EAF_PIERCE), EA_DEF(18) } },
    // 54: EN_CHIEFTAIN
    { "Dune Chieftain", MS_FOES_B, 1, 1, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      3, false, false, 13,166, 20,  39, 21, 19, 18,  238, 156, IT_RUBY_PENDANT, 8,
      { ER_D, ER_A, ER_C, ER_C },
      { EA_ATK(54), EA_SKL("Sun Cleave", 28, 7, SCH_FIRE, 13), EA_CHG("War Drum", 22, ECOND_HP_HALF) } },
    // 55: EN_COBALT_KNIGHT
    { "Cobalt Knight", MS_FOES_A, 3, 1, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      4, false, false, 11,272, 28,  47, 40, 28, 16,  405, 258, IT_HIPOTION, 28,
      { ER_C, ER_A, ER_D, ER_D },
      { EA_ATK(52), EA_DEF(22), EA_SKL("Shield Crush", 26, 9, SCH_PHYS, 16) } },
    // 56: EN_SHINOBI
    { "Blood Shinobi", MS_FOES_B, 1, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      4, false, false, 20,210, 36,  51, 24, 29, 29,  398, 265, IT_TURBO_TONIC, 20,
      { ER_C, ER_C, ER_B, ER_C },
      { EA_ATK(42, EAF_POISON), EA_DUAL("Shadow Twin", 36, 8), EA_SKL("Crimson Star", 22, 10, SCH_FIRE, 16, EAF_PIERCE) } },
    // 57: EN_SAMURAI
    { "Crimson Samurai", MS_FOES_A, 1, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      4, false, false, 18,264, 34,  52, 34, 30, 23,  432, 270, IT_MEGAPOTION, 18,
      { ER_D, ER_A, ER_C, ER_C },
      { EA_ATK(46), EA_SKL("Blaze Katana", 32, 10, SCH_FIRE, 18, EAF_PIERCE), EA_CHG("Kiai Focus", 22, ECOND_HP_HALF) } },
    // 58: EN_RED_MIMIC (Object1 (2,1) snapping ornate red chest!)
    { "Crimson Mimic", MS_FOES_B, 2, 1, MANIM_MIMIC, ESZ_STD, 0, 0, 0,
      4, false, false, 15,278, 32,  52, 38, 32, 18,  440, 420, IT_ELIXIR, 30,
      { ER_A, ER_C, ER_B, ER_D },
      { EA_ATK(48, EAF_POISON), EA_SKL("Cursed Bite", 32, 9, SCH_PHYS, 18, EAF_DRAIN), EA_SKL("Gold Burst", 20, 12, SCH_FIRE, 12, EAF_AOE) } },
    // 59: EN_SERAPH
    { "Fallen Seraph", MS_FOES_A, 1, 1, MANIM_WALK4, ESZ_STD, 0, 0, 0,
      5, true, false, 12, 385, 86,  55, 36, 58, 27,  705, 445, IT_STAR_ELIXIR, 14,
      { ER_B, ER_B, ER_E, ER_C },
      { EA_ATK(32), EA_SKL("Radiant Lance", 36, 14, SCH_HOLY, 21, EAF_PIERCE), EA_HEAL("Seraph Hymn", 32, 18, 110) } },
    // 60: EN_BLOOD_FIEND (Monster3 (2,1) col 2 emerging blood reaper!)
    { "Blood Fiend", MS_MONSTER3, 2, 1, MANIM_SPAWN, ESZ_LARGE, 0, 0, 0,
      5, false, false, 15,435, 68,  63, 39, 44, 24,  755, 470, IT_ELIXIR, 16,
      { ER_D, ER_B, ER_A, ER_C },
      { EA_ATK(42), EA_SKL("Sanguine Reap", 34, 12, SCH_FIRE, 21, EAF_DRAIN), EA_SKL("Crimson Tide", 24, 16, SCH_FIRE, 17, EAF_AOE) } },
    // 61: EN_NIGHTMARE
    { "Nightmare Steed", MS_ANIMAL, 1, 1, MANIM_WALK4, ESZ_LARGE, 252, -16, -42,
      5, false, false, 15,368, 52,  61, 34, 42, 32,  635, 390, IT_HIETHER, 22,
      { ER_D, ER_C, ER_A, ER_C },
      { EA_ATK(46), EA_DUAL("Hell Hooves", 30, 10), EA_SKL("Dark Gallop", 24, 14, SCH_FIRE, 16, EAF_AOE) } },

    // ---- Lore-layer roster (62..67): Erathor creatures + Alderich Grey Wight ----
    // 62: EN_THORNWOLF (Erathor bestiary: Thornwood & the west; wolf sheet, woodland hue)
    { "Thornwolf", MS_ANIMAL, 0, 0, MANIM_WALK4, ESZ_STD, 92, -34, -8,
      2, false, false, 12, 84, 10,  24, 11, 12, 17,   92, 48, IT_HERB_TEA, 22,
      { ER_A, ER_C, ER_C, ER_C },
      { EA_ATK(64), EA_DUAL("Thorn Bite", 24, 4), EA_CHG("Prowl", 18, ECOND_HP_HALF) } },
    // 63: EN_LANTERN_MOTH (drinks light around lit lanterns; drops fen lamp-oil)
    { "Lantern Moth", MS_FOES_A, 2, 1, MANIM_WALK4, ESZ_STD, 38, 26, 22,
      1, true, false, 7,   26, 16,   9,  3, 10, 14,   28, 16, IT_LANTERN_OIL, 20,
      { ER_A, ER_B, ER_D, ER_C },
      { EA_ATK(52), EA_SKL("Light Sip", 30, 4, SCH_HOLY, 5, EAF_DRAIN), EA_NONE } },
    // 64: EN_MIRE_LURKER (Duskmere channels; bubbling mire ooze sheet)
    { "Mire Lurker", MS_MONSTER3, 2, 1, MANIM_OOZE, ESZ_STD, 118, 10, -10,
      3, false, false, 7, 150, 26,  33, 20, 25, 12,  190, 110, IT_LANTERN_OIL, 16,
      { ER_D, ER_A, ER_B, ER_D },
      { EA_ATK(48, EAF_POISON), EA_SKL("Channel Drag", 30, 7, SCH_PHYS, 11, EAF_POISON), EA_SKL("Mire Breath", 18, 9, SCH_STORM, 9, EAF_AOE) } },
    // 65: EN_STONEBACK (Crownlands farmland; aurochs sheet, stone-grey hide)
    { "Stoneback", MS_ANIMAL, 0, 1, MANIM_WALK4, ESZ_LARGE, 200, -30, -12,
      2, false, false, 8, 104, 8,  23, 18, 9, 10,    96, 44, IT_POTION, 24,
      { ER_B, ER_C, ER_C, ER_C },
      { EA_ATK(58), EA_DEF(22), EA_SKL("Stone Gore", 20, 5, SCH_PHYS, 10) } },
    // 66: EN_EMBER_IMP (where the Below leaks; cinder imp sheet, hotter hue)
    { "Ember Imp", MS_MONSTER1, 1, 0, MANIM_WALK4, ESZ_STD, 318, 22, 18,
      2, false, false, 10, 66, 26,  20, 9, 19, 16,   84, 54, IT_HEARTH_COAL, 18,
      { ER_E, ER_A, ER_B, ER_C },
      { EA_ATK(50), EA_SKL("Contract Flame", 36, 6, SCH_FIRE, 10), EA_SKL("Ash Puff", 16, 9, SCH_FIRE, 7, EAF_AOE) } },
    // 67: EN_GREY_WIGHT (Alderich bestiary: the Mournlands' grey dead; reaper sheet, pale hue)
    { "Grey Wight", MS_MONSTER1, 2, 1, MANIM_WALK4, ESZ_STD, 196, -42, 26,
      4, false, true, 13,232, 48,  47, 25, 38, 22,  372, 226, IT_FAR_LANTERN_WICK, 14,
      { ER_C, ER_D, ER_A, ER_C },
      { EA_ATK(44), EA_SKL("Grey Reap", 30, 10, SCH_PHYS, 15, EAF_PIERCE), EA_SKL("Soul Harvest", 22, 12, SCH_STORM, 14, EAF_DRAIN) } },
};

const EnemyDef& enemyDef(int kind) {
    static const EnemyDef none{
        "???", MS_MONSTER1, 0, 0, MANIM_WALK4, ESZ_STD, 0, 0, 0,
        1, false, false, 5, 1, 0, 1, 1, 1, 1, 0, 0, -1, 0,
        { ER_C, ER_C, ER_C, ER_C }, { EA_ATK(100), EA_NONE, EA_NONE }
    };
    if (kind < 0 || kind >= EN_COUNT) return none;
    return ENEMIES[kind];
}

bool enemyIsFlying(int kind) {
    return enemyDef(kind).levitate;
}

ElemRank enemyElemRank(int kind, int school) {
    if (school < SCH_FIRE || school > SCH_PHYS) return ER_C;
    return enemyDef(kind).elemRank[school - SCH_FIRE];
}

float enemyElemMult(int kind, int school) {
    static const float kMult[5] = { 1.60f, 1.30f, 1.00f, 0.60f, 0.25f };
    int r = (int)enemyElemRank(kind, school);
    return kMult[std::max(0, std::min(4, r))];
}

int enemyWeakMask(int kind) {
    int mask = 0;
    for (int s = SCH_FIRE; s <= SCH_PHYS; ++s) {
        ElemRank r = enemyElemRank(kind, s);
        if (r == ER_A || r == ER_B) mask |= (1 << s);
    }
    return mask;
}

int enemyResistMask(int kind) {
    int mask = 0;
    for (int s = SCH_FIRE; s <= SCH_PHYS; ++s) {
        ElemRank r = enemyElemRank(kind, s);
        if (r == ER_D || r == ER_E) mask |= (1 << s);
    }
    return mask;
}

float enemyBattleScale(int kind, bool isBoss) {
    const EnemyDef& d = enemyDef(kind);
    // OpenRTP's Slime sits in only the bottom ~10px of its 24x32 frame, so the
    // Slime King boss gets a crisp integer 3.0x (~42x30px body) for true boss presence.
    if (kind == EN_SLIME_KING) return 3.0f;
    int sz = (int)d.size;
    // Promote non-apex dungeon vault guardians up one crisp step for clear boss presence.
    if (isBoss && sz < ESZ_BOSS) sz++;
    if (sz == ESZ_BOSS)  return 2.0f; // 48x64 crisp integer 2x
    if (sz == ESZ_LARGE) return 1.5f; // 36x48
    return 1.0f;                      // 24x32 exact 1:1 texel parity with heroes
}

float enemyDungeonScale(int kind, bool isGuardian) {
    const EnemyDef& d = enemyDef(kind);
    if (isGuardian || d.size == ESZ_BOSS) return 1.5f; // 36x48 menacing vault guardian
    return 1.0f;                                       // 24x32 exact 1:1 texel parity with heroes
}

int enemyPadBotForDir(int kind, int dir) {
    const EnemyDef& d = enemyDef(kind);
    int s = std::max(0, std::min((int)MS_COUNT - 1, (int)d.sheet));
    int cell = (int)d.cellY * 4 + (int)d.cellX;
    int r = ((dir % 4) + 4) % 4;
    if (d.anim == MANIM_MIMIC) r = 2;
    else if (d.anim == MANIM_OOZE) return 1;
    else if (d.anim == MANIM_SPAWN) return 1;
    else if (d.anim == MANIM_SWING) r = 2;
    return (int)g.assets.monsterPadBot[s][cell][r];
}

int enemyVisualHeight(int kind, int dir) {
    const EnemyDef& d = enemyDef(kind);
    int s = std::max(0, std::min((int)MS_COUNT - 1, (int)d.sheet));
    int cell = (int)d.cellY * 4 + (int)d.cellX;
    int r = ((dir % 4) + 4) % 4;
    int vh = (int)g.assets.monsterVisH[s][cell][r];
    return (vh > 0) ? vh : 24;
}

int enemyPadBot(int kind, bool battle) {
    return enemyPadBotForDir(kind, battle ? 1 : 2);
}

void drawMonsterSprite(int kind, int dir, int animStep, float footX, float footY,
                       float scale, Color tint) {
    const EnemyDef& d = enemyDef(kind);
    int s = std::max(0, std::min((int)MS_COUNT - 1, (int)d.sheet));
    const bool hasHue = (kind >= 0 && kind < EN_COUNT && g.assets.monsterHueTex[kind].id != 0);
    const Texture2D& tex = hasHue ? g.assets.monsterHueTex[kind] : g.assets.monsterSheet[s];
    if (tex.id == 0) return;

    int step = ((animStep % 4) + 4) % 4;
    static const int kPingPong[4] = { 0, 1, 2, 1 };
    int col = kPingPong[step];
    int row = ((dir % 4) + 4) % 4;
    bool flipX = false;

    switch (d.anim) {
        case MANIM_WALK4:
            break;
        case MANIM_BURROW: {
            static const int kBurrowCol[4] = { 1, 2, 2, 1 };
            col = kBurrowCol[step];
            break;
        }
        case MANIM_OOZE: {
            static const int kOozeRow[4] = { 1, 2, 1, 2 };
            col = 1;
            row = kOozeRow[step];
            break;
        }
        case MANIM_SPAWN: {
            col = 2;
            row = step;
            break;
        }
        case MANIM_SWING: {
            // Monster3 (3,1) is a front-facing blade-draw sequence across cols 0..2.
            row = (dir == 0) ? 0 : 2;
            if (dir == 1) flipX = true; // angle drawn blade toward right-side party
            break;
        }
        case MANIM_MIMIC: {
            // Object1 (2,1)/(3,1): row 2 shut, row 1 cracking, row 0/3 jaws open.
            static const int kMimicRow[4] = { 2, 1, 3, 1 };
            col = 1;
            row = kMimicRow[step];
            break;
        }
    }

    int baseX = hasHue ? 0 : ((int)d.cellX * 72);
    int baseY = hasHue ? 0 : ((int)d.cellY * 128);
    Rectangle src{
        (float)(baseX + col * 24),
        (float)(baseY + row * 32),
        flipX ? -24.0f : 24.0f,
        32.0f
    };
    float drawW = roundf(24.0f * scale);
    float drawH = roundf(32.0f * scale);
    float padPx = (float)enemyPadBotForDir(kind, dir) * scale;
    Rectangle dst{
        floorf(footX - drawW * 0.5f),
        floorf(footY - drawH + padPx),
        drawW,
        drawH
    };
    Color outTint = tint;
    if (d.transparent) {
        outTint.a = (unsigned char)((int)outTint.a * 212 / 255);
    }
    DrawTexturePro(tex, src, dst, { 0.0f, 0.0f }, 0.0f, outTint);
}

// Runtime HSV hue/sat/val transform mirroring EasyRPG Player's Bitmap::HueChange
// (lcf::rpg::Enemy::battler_hue). Preserves dark pixel-art outlines and white glints.
static void applyOpenRtpHueShift(Image& img, int hueDeg, int satShift, int valShift) {
    if (!img.data || img.width <= 0 || img.height <= 0) return;
    Color* px = (Color*)img.data;
    int total = img.width * img.height;
    float dh = fmodf((float)hueDeg, 360.0f);
    if (dh < 0.0f) dh += 360.0f;
    float ds = (float)satShift * 0.01f;
    float dv = (float)valShift * 0.01f;
    for (int i = 0; i < total; ++i) {
        Color c = px[i];
        if (c.a == 0) continue;
        float r = c.r / 255.0f, gC = c.g / 255.0f, b = c.b / 255.0f;
        float mx = std::max(r, std::max(gC, b));
        float mn = std::min(r, std::min(gC, b));
        float d = mx - mn;
        // Preserve crisp dark pixel-art outlines untouched.
        if (mx < 0.14f) continue;
        float h = 0.0f;
        float s = (mx > 0.0001f) ? (d / mx) : 0.0f;
        float v = mx;
        // Preserve pure white eye highlights unless heavily tinting a spectral spirit (e.g. Will-o-Wisp).
        if (s < 0.08f && v > 0.88f && satShift < 35) continue;
        if (d > 0.0001f) {
            if (mx == r)      h = 60.0f * fmodf((gC - b) / d + 6.0f, 6.0f);
            else if (mx == gC) h = 60.0f * ((b - r) / d + 2.0f);
            else              h = 60.0f * ((r - gC) / d + 4.0f);
            h = fmodf(h + dh, 360.0f);
            s = std::max(0.0f, std::min(1.0f, s + ds));
        } else if (satShift >= 35) {
            // Colorize neutral grey/white ghostly cloth toward the requested spectral hue.
            h = dh;
            s = std::max(0.0f, std::min(1.0f, (satShift - 10) * 0.01f));
        }
        // Also gently tint pale cloth on spirits (low-sat non-white) when satShift >= 35.
        if (satShift >= 35 && d <= 0.18f && mx >= 0.25f) {
            h = dh;
            s = std::max(s, std::min(0.65f, 0.30f + (1.0f - v) * 0.40f));
        }
        v = std::max(0.10f, std::min(1.0f, v + dv * v));
        float cH = v * s;
        float xH = cH * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
        float mH = v - cH;
        float nr = 0, ng = 0, nb = 0;
        if      (h < 60.0f)  { nr = cH; ng = xH; nb = 0; }
        else if (h < 120.0f) { nr = xH; ng = cH; nb = 0; }
        else if (h < 180.0f) { nr = 0;  ng = cH; nb = xH; }
        else if (h < 240.0f) { nr = 0;  ng = xH; nb = cH; }
        else if (h < 300.0f) { nr = xH; ng = 0;  nb = cH; }
        else                 { nr = cH; ng = 0;  nb = xH; }
        px[i] = Color{
            (unsigned char)std::max(0, std::min(255, (int)roundf((nr + mH) * 255.0f))),
            (unsigned char)std::max(0, std::min(255, (int)roundf((ng + mH) * 255.0f))),
            (unsigned char)std::max(0, std::min(255, (int)roundf((nb + mH) * 255.0f))),
            c.a
        };
    }
}

// ================================================================ quests
static const char* QUEST_TITLES[QUEST_COUNT] = {
    "Track Sweep",
    "Last Corner Token",
    "Crown of the Works",
    "Boost Alloy",
    "Harbor Sprint",
};
static const char* QUEST_GOALS[QUEST_COUNT] = {
    "Clear 6 street hazards off the paddock shoulder for Tech Hale in Elmswick.",
    "Recover Tamsin's split-time token at the Last Corner near Elmswick for Maren.",
    "Clear Hollow Tunnel, then beat the Works Phantom at Elm Works Garage to reclaim the Crown.",
    "Recover Star Metal from Hollow Tunnel's deepest vault for Nell & Bram's Works Garage.",
    "Hire Skipper Bel's harbor launch, tag the three island Tidewells, and return to Elmswick.",
};
const char* questTitle(int id) {
    if (id < 0 || id >= QUEST_COUNT) return "";
    return QUEST_TITLES[id];
}
const char* questGoalText(int id) {
    if (id < 0 || id >= QUEST_COUNT) return "";
    return QUEST_GOALS[id];
}

void questSetState(int id, int state) {
    if (id < 0 || id >= QUEST_COUNT) return;
    g.quests[id].state = state;
}
bool questActive(int id) {
    if (id < 0 || id >= QUEST_COUNT) return false;
    return g.quests[id].state == QS_ACTIVE;
}
void questAdvance(int id, int amount) {
    if (id < 0 || id >= QUEST_COUNT) return;
    Quest& q = g.quests[id];
    if (q.state != QS_ACTIVE) return;
    q.progress += amount;
}

const char* dunThemeName(int theme) {
    switch (theme) {
        case TH_MOSSY:     return "Mossy Warren";
        case TH_ROOTED:    return "Rooted Hollow";
        case TH_AMBER:     return "Amber Vault";
        case TH_MIRE:      return "Mire Grotto";
        case TH_HEATH:     return "Stonevault";
        case TH_FROST:     return "Frostvault";
        case TH_SUNSCORCH: return "Sunscorch Delve";
        case TH_CRYPT:     return "Deep Crypt";
        case TH_CRYSTAL:   return "Crystal Cavern";
        case TH_SANCTUM:   return "Sunken Sanctum";
        case TH_VOLCANO:   return "Obsidian Caldera";
        case TH_MINE:      return "Abandoned Mine";
        default:           return "Cavern";
    }
}
MusicCue dunThemeMusic(int theme) {
    switch (theme) {
        case TH_MOSSY:     return MUS_WOOD;
        case TH_ROOTED:    return MUS_WOOD;
        case TH_AMBER:     return MUS_WOOD;
        case TH_MIRE:      return MUS_FEN;
        case TH_HEATH:     return MUS_PASS;
        case TH_FROST:     return MUS_PASS;
        case TH_SUNSCORCH: return MUS_DUNES;
        case TH_CRYPT:     return MUS_FEN;
        case TH_CRYSTAL:   return MUS_PASS;
        case TH_SANCTUM:   return MUS_CHAPEL;
        case TH_VOLCANO:   return MUS_DUNES;
        case TH_MINE:      return MUS_WOOD;
        default:           return MUS_FEN;
    }
}

// ================================================================ audio helpers
void playSoundIf(Sound& s) {
    if (s.frameCount > 0) PlaySound(s);
}


void returnToTitle() {
    g.mode = MODE_TITLE;
    g.menuPage = 0;
    g.titleIndex = 0;
    g.fade = 1.0f;
    g.fadeDir = -1;
    cinemaClear();
    refreshSaveExists();
}

// ================================================================ assets
static std::string resolveAssetsDir() {
    const char* env = getenv("APFA_ASSETS_DIR");
    if (env && env[0]) { std::string d = env; if (d.back() != '/') d += '/'; return d; }
#if defined(PLATFORM_WEB)
    // --preload-file mounts the tree at /assets inside the virtual FS.
    return "/assets/";
#endif
    if (FileExists("assets/tiles/landscape.png")) return "assets/";
    if (FileExists("../assets/tiles/landscape.png")) return "../assets/";
    return std::string(GetApplicationDirectory()) + "assets/";
}

static Texture2D loadTex(const std::string& dir, const char* rel, bool required = true) {
    std::string path = dir + rel;
    Texture2D t = LoadTexture(path.c_str());
    if (t.id == 0) {
        if (!required) return Texture2D{};
        TraceLog(LOG_ERROR, "missing texture: %s", path.c_str());
        t = LoadTexture((dir + "sprites/rock_0.png").c_str());
        if (t.id == 0) return t;
    }
    SetTextureFilter(t, TEXTURE_FILTER_POINT);
    SetTextureWrap(t, TEXTURE_WRAP_CLAMP);
    return t;
}
static Sound loadSnd(const std::string& dir, const char* rel) {
    return IsAudioDeviceReady() ? LoadSound((dir + rel).c_str()) : Sound{};
}
bool loadAllAssets() {
    std::string d = resolveAssetsDir();
    Assets& a = g.assets;
#if defined(PLATFORM_WEB)
    // WebGL 1 cannot compile the desktop shader's GLSL 330; web/shaders/ holds
    // the same program in GLSL ES 1.00 (see tools/sync_web_shaders.py).
    const std::string crtPath = "/assets/shaders/crt-geom-deluxe-ntsc-adaptive.fs";
#else
    const std::string crtPath = d + "shaders/crt-geom-deluxe-ntsc-adaptive.fs";
#endif
    a.crtShader = LoadShader(nullptr, crtPath.c_str());
    if (a.crtShader.id != 0) {
        a.crtSourceSizeLoc = GetShaderLocation(a.crtShader, "sourceSize");
        a.crtOutputSizeLoc = GetShaderLocation(a.crtShader, "outputSize");
        a.crtStrengthLoc = GetShaderLocation(a.crtShader, "crtStrength");
    } else {
        TraceLog(LOG_WARNING, "could not load CRT shader: %s", crtPath.c_str());
    }

    // --- terrain
    a.landscape = loadTex(d,"tiles/landscape.png");
    a.bridge = loadTex(d,"tiles/bridge.png");
    a.turnips = loadTex(d,"tiles/turnips.png");
    for (int i = 0; i < 3; i++) {
        char buf[64];
        snprintf(buf, sizeof(buf), "tiles/tuft_%d.png", i);
        a.tuft[i] = loadTex(d, buf, false);
    }
    for (int i = 0; i < 2; i++) {
        char buf[64];
        snprintf(buf, sizeof(buf), "tiles/flower_%d.png", i); a.flowers[i] = loadTex(d, buf, false);
    }
    a.brickFloor[0] = loadTex(d, "tiles/brick.png", false);
    a.brickFloor[1] = loadTex(d, "tiles/brick_dark.png", false);
    a.tileFloor = loadTex(d, "tiles/tile_floor.png", false);
    a.stoneFloor = loadTex(d, "tiles/stone_floor.png", false);
    a.carpet = loadTex(d, "tiles/carpet.png", false);
    // dungeon theme floors
    a.dungeonFloor = loadTex(d, "tiles/dungeon_floor.png", false);
    a.flagstoneFloor = loadTex(d, "tiles/flagstone.png", false);
    a.cobbleFloor = loadTex(d, "tiles/cobble.png", false);
    a.sandFloor = loadTex(d, "tiles/sand.png", false);
    a.tundraFloor = loadTex(d, "tiles/tundra.png", false);
    a.iceFloor = loadTex(d, "tiles/ice.png", false);
    a.snowFloor = loadTex(d, "tiles/snow.png", false);
    a.swampFloor = loadTex(d, "tiles/swamp.png", false);
    a.dirtFloor = loadTex(d, "tiles/dirt.png", false);
    const char* caveFloors[] = {"tiles/cave_floor_0.png", "tiles/cave_floor_1.png",
                                "tiles/cave_floor_2.png", "tiles/cave_floor_3.png"};
    const char* caveRocks[] = {"tiles/cave_rock_0.png", "tiles/cave_rock_1.png",
                               "tiles/cave_rock_2.png", "tiles/cave_rock_3.png"};
    const char* caveForms[] = {"sprites/cave_stalagmite.png", "sprites/cave_stalagmite_small.png",
                               "sprites/cave_crystal_blue.png", "sprites/cave_crystal_cluster.png",
                               "sprites/cave_rock_pile.png", "sprites/cave_boulder.png"};
    for (int i = 0; i < 4; ++i) {
        a.caveFloor[i] = loadTex(d, caveFloors[i], false);
        a.caveRock[i] = loadTex(d, caveRocks[i], false);
    }
    for (int i = 0; i < 6; ++i) a.caveFormation[i] = loadTex(d, caveForms[i], false);
    // per-theme floor atlas (each theme picks a distinct base tile; tint adds mood)
    a.dunFloor[TH_MOSSY]     = a.stoneFloor.id ? a.stoneFloor : a.dungeonFloor;
    a.dunFloor[TH_ROOTED]    = a.dirtFloor.id ? a.dirtFloor : a.stoneFloor;
    a.dunFloor[TH_AMBER]     = a.tileFloor.id ? a.tileFloor : a.stoneFloor;
    a.dunFloor[TH_MIRE]      = a.swampFloor.id ? a.swampFloor : a.dungeonFloor;
    a.dunFloor[TH_HEATH]     = a.cobbleFloor.id ? a.cobbleFloor : a.brickFloor[0];
    a.dunFloor[TH_FROST]     = a.iceFloor.id ? a.iceFloor : a.snowFloor;
    a.dunFloor[TH_SUNSCORCH] = a.sandFloor.id ? a.sandFloor : a.dungeonFloor;
    a.dunFloor[TH_CRYPT]     = a.flagstoneFloor.id ? a.flagstoneFloor : a.dungeonFloor;
    a.dunFloor[TH_CRYSTAL]   = a.iceFloor.id ? a.iceFloor : a.dungeonFloor;
    a.dunFloor[TH_SANCTUM]   = a.flagstoneFloor.id ? a.flagstoneFloor : a.tileFloor;
    a.dunFloor[TH_VOLCANO]   = a.dungeonFloor;
    a.dunFloor[TH_MINE]      = a.dirtFloor.id ? a.dirtFloor : a.stoneFloor;
    // per-theme wall tints reuse the brick atlas with theme colour; keep distinct warm/cold
    a.dunWall[TH_MOSSY]      = a.brickFloor[1];
    a.dunWall[TH_ROOTED]     = a.brickFloor[0];
    a.dunWall[TH_AMBER]      = a.brickFloor[0];
    a.dunWall[TH_MIRE]       = a.brickFloor[1];
    a.dunWall[TH_HEATH]      = a.brickFloor[0];
    a.dunWall[TH_FROST]      = a.brickFloor[1];
    a.dunWall[TH_SUNSCORCH]  = a.brickFloor[0];
    a.dunWall[TH_CRYPT]      = a.brickFloor[1];
    a.dunWall[TH_CRYSTAL]    = a.brickFloor[1];
    a.dunWall[TH_SANCTUM]    = a.brickFloor[0];
    a.dunWall[TH_VOLCANO]    = a.brickFloor[1];
    a.dunWall[TH_MINE]       = a.brickFloor[0];

    const char* scenes[BI_COUNT] = {"meadow", "forest", "amber", "fen", "heath", "frost", "dunes"};
    for (int i=0; i<BI_COUNT; ++i)
        a.battlefield[i] = loadTex(d,(std::string("backdrops/")+scenes[i]+".png").c_str());
    a.castleBattlefield = loadTex(d,"backdrops/castle_field.png");
    // Static baked dungeon/sea backdrops (optional: battle falls back to the
    // biome/castle backdrops above if a file is absent from an old asset pack).
    a.seaBattlefield = loadTex(d,"backdrops/sea.png", false);
    a.townBattlefield = loadTex(d,"backdrops/town.png", false);
    const char* dunScenes[TH_COUNT] = {"mossy", "rooted", "amber", "mire", "heath", "frost",
                                       "sunscorch", "crypt", "crystal", "sanctum", "volcano", "mine"};
    for (int i = 0; i < TH_COUNT; ++i)
        a.dungeonBattlefield[i] = loadTex(d,(std::string("backdrops/dungeon_")+dunScenes[i]+".png").c_str(), false);

    // --- props
    a.reeds = loadTex(d,"sprites/reeds.png");
    a.crate = loadTex(d,"sprites/crate.png");
    for (int i = 0; i < 3; i++) {
        char buf[64];
        snprintf(buf, sizeof(buf), "sprites/tree_%d.png", i); a.tree[i] = loadTex(d, buf);
        snprintf(buf, sizeof(buf), "sprites/pine_%d.png", i); a.pine[i] = loadTex(d, buf);
        snprintf(buf, sizeof(buf), "sprites/rock_%d.png", i); a.rock[i] = loadTex(d, buf);
        snprintf(buf, sizeof(buf), "sprites/house_%d.png", i); a.house[i] = loadTex(d, buf);
    }
    for (int i = 3; i < 5; i++) {
        char buf[64];
        snprintf(buf, sizeof(buf), "sprites/house_%d.png", i); a.house[i] = loadTex(d, buf);
    }
    a.treeSnow = loadTex(d, "sprites/tree_snow.png");
    a.boulder = loadTex(d, "sprites/boulder.png");
    a.crystal = loadTex(d, "sprites/crystal.png");
    a.bush[0] = loadTex(d, "sprites/bush.png");
    a.bush[1] = loadTex(d, "sprites/bush_plain.png");
    a.mushroom = loadTex(d, "sprites/mushroom.png");
    a.plant = loadTex(d, "sprites/potted_plant.png");
    a.urn = loadTex(d, "sprites/urn.png");
    a.stump = loadTex(d, "sprites/stump.png", false);
    a.well = loadTex(d, "sprites/well.png");
    a.bench = loadTex(d, "sprites/bench.png");
    a.torch = loadTex(d, "sprites/torch.png");
    a.campfire = loadTex(d, "sprites/campfire.png");
    a.bucket = loadTex(d, "sprites/basin.png", false);
    a.flowerbed = loadTex(d, "sprites/flowerbed.png", false);
    a.fence = loadTex(d, "sprites/fence.png");
    a.fencePost = loadTex(d, "sprites/fence_post.png");
    a.statue = loadTex(d, "sprites/statue.png");
    a.pillar = loadTex(d, "sprites/pillar.png");
    a.ruinArch = loadTex(d, "sprites/ruin_arch.png");
    a.barrel = loadTex(d, "sprites/barrel.png");
    a.table = loadTex(d, "sprites/table.png");
    a.longtable = loadTex(d, "sprites/longtable.png", false);
    a.counter = loadTex(d, "sprites/counter.png");
    a.lantern = loadTex(d, "sprites/lantern.png");
    a.candle = loadTex(d, "sprites/candle.png");
    a.keg = loadTex(d, "sprites/keg.png");
    a.plate = loadTex(d, "sprites/plate.png");
    a.shelf = loadTex(d, "sprites/shelf.png", false);
    a.noticeboard = loadTex(d, "sprites/noticeboard.png", false);
    a.chestClosed = loadTex(d, "sprites/chest_closed.png");
    a.chestOpen = loadTex(d, "sprites/chest_open.png");
    a.bed = loadTex(d, "sprites/bed.png", false);
    a.stoolTex = loadTex(d, "sprites/stool.png", false);

    // --- buildings
    a.shop = loadTex(d, "sprites/shop.png");
    a.inn = loadTex(d, "sprites/inn.png");
    a.temple = loadTex(d, "sprites/temple.png");
    a.manor = loadTex(d, "sprites/manor.png");
    a.castle = loadTex(d, "sprites/castle.png");
    a.castleRoyal = loadTex(d, "sprites/castle_royal.png");
    a.tower = loadTex(d, "sprites/tower.png");
    a.gate = loadTex(d, "sprites/gate.png");
    a.smithy = loadTex(d, "sprites/smithy.png");
    a.forgeAnvil = loadTex(d, "sprites/forge_anvil.png");
    a.crystalCluster = loadTex(d, "sprites/cave_crystal_cluster.png");
    a.stairDown = loadTex(d, "sprites/stair_down.png");
    a.stairUp = loadTex(d, "sprites/stair_up.png");
    a.tidewell = loadTex(d, "sprites/tidewell.png");

    // --- overworld tileset & miniature site icons
    a.owAtlas      = loadTex(d, "tiles/ow_atlas.png");
    a.owHamlet     = loadTex(d, "sprites/ow_hamlet.png");
    a.owTown       = loadTex(d, "sprites/ow_town.png");
    a.owTownRed    = loadTex(d, "sprites/ow_town_red.png");
    a.owTownSnow   = loadTex(d, "sprites/ow_town_snow.png");
    a.owCastleGrey = loadTex(d, "sprites/ow_castle_grey.png");
    a.owCastleBlue = loadTex(d, "sprites/ow_castle_blue.png");
    a.owCaveGrass  = loadTex(d, "sprites/ow_cave_grass.png");
    a.owCaveSand   = loadTex(d, "sprites/ow_cave_sand.png");
    a.owCaveSnow   = loadTex(d, "sprites/ow_cave_snow.png");
    a.owTower      = loadTex(d, "sprites/ow_tower.png");
    a.owTemple     = loadTex(d, "sprites/ow_temple.png");
    a.owRuins      = loadTex(d, "sprites/ow_ruins.png");
    a.owCamp       = loadTex(d, "sprites/ow_camp.png");

    // --- town ground & autotiles + interior/dungeon atlases
    for (int i = 0; i < 4; ++i) {
        char buf[64];
        snprintf(buf, sizeof(buf), "tiles/grass_%d.png", i);
        a.grassTile[i] = loadTex(d, buf);
    }
    a.grassDarkTile         = loadTex(d, "tiles/grass_dark.png");
    a.soilTile              = loadTex(d, "tiles/soil.png");
    a.waterTile             = loadTex(d, "tiles/water_0.png");
    a.autoCobble            = loadTex(d, "tiles/auto_cobble.png", false);
    a.autoFlagstone         = loadTex(d, "tiles/auto_flagstone.png", false);
    a.autoDirt              = loadTex(d, "tiles/auto_dirt.png", false);
    a.autoTallgrass         = loadTex(d, "tiles/auto_tallgrass.png", false);
    a.snesInterior          = loadTex(d, "tiles/snes_interior.png", false);
    a.snesDungeon           = loadTex(d, "tiles/snes_dungeon.png", false);
    a.townSignGoods         = loadTex(d, "sprites/town_sign_goods.png");
    a.townSignInn           = loadTex(d, "sprites/town_sign_inn.png");
    a.townSignWeapon        = loadTex(d, "sprites/town_sign_weapon.png");
    a.townBannerVert        = loadTex(d, "sprites/town_banner_vert.png");
    a.townBannerShort       = loadTex(d, "sprites/town_banner_short.png");
    a.townMarketRed         = loadTex(d, "sprites/town_market_flowers_red.png");
    a.townMarketOrange      = loadTex(d, "sprites/town_market_flowers_orange.png");
    a.townMarketSacks       = loadTex(d, "sprites/town_market_sacks.png");
    a.townRoundTurret       = loadTex(d, "sprites/town_round_turret.png");
    a.townSpireTurret       = loadTex(d, "sprites/town_spire_turret.png");
    a.townGateDouble        = loadTex(d, "sprites/town_gate_double.png");
    a.townWallIvy           = loadTex(d, "sprites/town_wall_ivy.png");
    a.fountain              = loadTex(d, "sprites/fountain.png");
    a.hedge                 = loadTex(d, "sprites/hedge.png");
    a.hedgeFlower           = loadTex(d, "sprites/hedge_flower.png");
    a.gatePost              = loadTex(d, "sprites/gate_post.png");

    // --- heroes
    const char* heroes[3] = { "sprites/hero_knight.png", "sprites/hero_mage.png", "sprites/hero_cleric.png" };
    for (int i = 0; i < 3; i++) a.heroWalk[i] = loadTex(d, heroes[i]);
    a.partyFaces = loadTex(d, "sprites/party_faces.png", false);
    if (a.partyFaces.id) SetTextureFilter(a.partyFaces, TEXTURE_FILTER_POINT);
    a.partyWalks = loadTex(d, "sprites/party_walks.png", false);
    if (a.partyWalks.id) SetTextureFilter(a.partyWalks, TEXTURE_FILTER_POINT);
    a.boat = loadTex(d, "sprites/boat.png");
    for (int i = 0; i < 6; i++) {
        char buf[64];
        snprintf(buf, sizeof(buf), "sprites/car_%d.png", i);
        a.car[i] = loadTex(d, buf, false);
    }
    a.titleCar[0]  = loadTex(d, "sprites/title_car_red.png", false);
    a.titleCar[1]  = loadTex(d, "sprites/title_car_yellow.png", false);
    a.titleCar[2]  = loadTex(d, "sprites/title_car_race.png", false);
    a.titleCar[3]  = loadTex(d, "sprites/title_car_formula.png", false);
    a.titleGantry  = loadTex(d, "sprites/title_gantry.png", false);
    a.titleBarrier = loadTex(d, "sprites/title_barrier.png", false);
    a.titleLamp    = loadTex(d, "sprites/title_lamp.png", false);
    a.cone = loadTex(d, "sprites/cone.png", false);
    a.barrier = loadTex(d, "sprites/barrier.png", false);
    a.barrierWhite = loadTex(d, "sprites/barrier_white.png", false);
    a.tires = loadTex(d, "sprites/tires.png", false);
    a.pitbarrelRed = loadTex(d, "sprites/pitbarrel_red.png", false);
    a.pitbarrelBlue = loadTex(d, "sprites/pitbarrel_blue.png", false);
    a.arrowSign = loadTex(d, "sprites/arrow_sign.png", false);
    const char* npcs[NS_KIND_COUNT] = {
        "sprites/npc_villager0.png", "sprites/npc_villager1.png", "sprites/npc_villager2.png",
        "sprites/npc_villager3.png", "sprites/npc_elder.png", "sprites/npc_mayor.png",
        "sprites/npc_woman.png", "sprites/npc_child.png", "sprites/npc_guard.png",
        "sprites/npc_soldier.png", "sprites/npc_knight.png", "sprites/npc_merchant.png",
        "sprites/npc_smith.png", "sprites/npc_priest.png", "sprites/npc_farmer.png",
        "sprites/npc_dog.png", "sprites/npc_cat.png", "sprites/npc_chicken.png",
        "sprites/npc_sheep.png",
        "sprites/npc_villager4.png", "sprites/npc_villager5.png", "sprites/npc_villager6.png",
        "sprites/npc_villager7.png", "sprites/npc_villager8.png", "sprites/npc_villager9.png",
        "sprites/npc_ranger.png", "sprites/npc_cow.png", "sprites/npc_horse.png",
        "sprites/npc_ferryman.png",
    };
    for (int i = 0; i < NS_KIND_COUNT; i++) a.npc[i] = loadTex(d, npcs[i]);

    // --- faces, in FACE_* order
    const char* faces[FACE_COUNT] = {
        "sprites/face_knight.png", "sprites/face_mage.png", "sprites/face_cleric.png",
        "sprites/face_knight_big.png",
        "sprites/face_villager0.png", "sprites/face_villager1.png", "sprites/face_villager2.png",
        "sprites/face_villager3.png",
        "sprites/face_elder.png", "sprites/face_mayor.png", "sprites/face_woman.png",
        "sprites/face_child.png",
        "sprites/face_smith.png", "sprites/face_bard.png", "sprites/face_shopkeeper.png",
        "sprites/face_innkeeper.png", "sprites/face_guard.png", "sprites/face_ranger.png",
        "sprites/face_slime.png", "sprites/face_ghost.png", "sprites/face_skeleton.png",
        "sprites/face_demon.png", "sprites/face_dog.png",
        "sprites/face_villager4.png", "sprites/face_villager5.png", "sprites/face_villager6.png",
        "sprites/face_villager7.png", "sprites/face_villager8.png", "sprites/face_villager9.png",
    };
    for (int i = 0; i < FACE_COUNT; i++) a.face[i] = loadTex(d, faces[i]);

    // --- enemies: 6 unified native 288x256 RGBA OpenRTP CharSet sheets (point-filtered)
    //     plus runtime HSV-shifted 72x128 blocks mirroring lcf::rpg::Enemy::battler_hue.
    const char* sheetFiles[MS_COUNT] = {
        "sprites/openrtp_monster1.png",
        "sprites/openrtp_monster2.png",
        "sprites/openrtp_monster3.png",
        "sprites/openrtp_animal.png",
        "sprites/openrtp_foes_a.png",
        "sprites/openrtp_foes_b.png",
    };
    Image sheetImgs[MS_COUNT]{};
    for (int s = 0; s < MS_COUNT; ++s) {
        std::string full = d + "/" + sheetFiles[s];
        if (!FileExists(full.c_str())) continue;
        Image img = LoadImage(full.c_str());
        if (!img.data) continue;
        ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        sheetImgs[s] = img;

        // Auto-measure exact bottom transparent padding and visual height per (cell, dir)
        // from the center frame (col 1) so every species plants flush on its shadow.
        const Color* px = (const Color*)img.data;
        if (img.width >= 288 && img.height >= 256) {
            for (int cell = 0; cell < 8; ++cell) {
                int cx = cell % 4, cy = cell / 4;
                for (int dir = 0; dir < 4; ++dir) {
                    int fx0 = cx * 72 + 24;
                    int fy0 = cy * 128 + dir * 32;
                    int minY = 32, maxY = -1;
                    for (int y = 0; y < 32; ++y) {
                        for (int x = 0; x < 24; ++x) {
                            if (px[(fy0 + y) * img.width + (fx0 + x)].a > 16) {
                                if (y < minY) minY = y;
                                if (y > maxY) maxY = y;
                            }
                        }
                    }
                    a.monsterPadBot[s][cell][dir] = (maxY >= 0) ? (uint8_t)(31 - maxY) : 0;
                    a.monsterVisH[s][cell][dir]   = (maxY >= minY) ? (uint8_t)(maxY - minY + 1) : 24;
                }
            }
        }
        a.monsterSheet[s] = LoadTextureFromImage(img);
        if (a.monsterSheet[s].id) {
            SetTextureFilter(a.monsterSheet[s], TEXTURE_FILTER_POINT);
            SetTextureWrap(a.monsterSheet[s], TEXTURE_WRAP_CLAMP);
        }
    }
    for (int i = 0; i < EN_COUNT; ++i) {
        const EnemyDef& ed = ENEMIES[i];
        if (ed.hueDeg == 0 && ed.satShift == 0 && ed.valShift == 0) continue;
        const Image& base = sheetImgs[ed.sheet];
        if (!base.data || base.width < 288 || base.height < 256) continue;
        Rectangle sub{ (float)(ed.cellX * 72), (float)(ed.cellY * 128), 72.0f, 128.0f };
        Image block = ImageFromImage(base, sub);
        if (!block.data) continue;
        ImageFormat(&block, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        applyOpenRtpHueShift(block, ed.hueDeg, ed.satShift, ed.valShift);
        a.monsterHueTex[i] = LoadTextureFromImage(block);
        if (a.monsterHueTex[i].id) {
            SetTextureFilter(a.monsterHueTex[i], TEXTURE_FILTER_POINT);
            SetTextureWrap(a.monsterHueTex[i], TEXTURE_WRAP_CLAMP);
        }
        UnloadImage(block);
    }
    for (int s = 0; s < MS_COUNT; ++s) {
        if (sheetImgs[s].data) UnloadImage(sheetImgs[s]);
    }

    // --- icons, in ICON_* order
    const char* icons[ICON_COUNT] = {
        "icons/potion.png", "icons/hi_potion.png", "icons/ether.png", "icons/elixir.png",
        "icons/feather.png", "icons/food.png", "icons/book.png", "icons/icon_candle.png",
        "icons/gem.png", "icons/coin.png",
        "icons/sword_0.png", "icons/sword_1.png", "icons/sword_2.png",
        "icons/armor_0.png", "icons/armor_1.png", "icons/armor_2.png", "icons/armor_3.png",
        "icons/shield.png", "icons/ring.png", "icons/key.png", "icons/crown.png",
        "icons/staff.png", "icons/axe.png", "icons/spear.png", "icons/bow.png",
        "icons/mace.png", "icons/boots.png", "icons/robe.png", "icons/remedy.png",
        "icons/bomb.png", "icons/star_metal.png",
    };
    for (int i = 0; i < ICON_COUNT; i++) a.icon[i] = loadTex(d, icons[i], false);

    // --- ui + backdrops
    a.window = loadTex(d, "ui/window_frame.png", false);
    if (a.window.id) {
        SetTextureFilter(a.window, TEXTURE_FILTER_POINT);
        SetTextureWrap(a.window, TEXTURE_WRAP_CLAMP);
    }
    a.gameoverPlate = loadTex(d, "ui/gameover_plate.png", false);
    a.night = loadTex(d, "ui/night.png", false);
    // Lore-layer paintings (optional files; title/battle fall back gracefully)
    a.loreTitle = loadTex(d, "lore/alderhelm-gate.jpg", false);
    a.loreBattlefield = loadTex(d, "lore/emberwatch.jpg", false);
    a.ridgeSky = loadTex(d, "ui/ridge_sky.png", false);

    // --- fx
    a.fxSlash = loadTex(d, "fx/slash.png");
    a.fxSpark = loadTex(d, "fx/spark.png");
    a.fxSparkle = loadTex(d, "fx/sparkle.png");
    a.fxImpact = loadTex(d, "fx/impact.png");
    a.fxPoof = loadTex(d, "fx/poof.png");
    a.fxFireball = loadTex(d, "fx/fireball.png");

    // PVFX Foundry battle effects (CC0). Optional at runtime: a missing sheet
    // simply means that effect falls back to the legacy fx sprites.
    for (int i = 0; i < FXPV_COUNT; ++i)
        a.fxPvfx[i] = loadTex(d, FX_PVFX[i].path, false);

    // --- fonts (1:1 pixel-snapped Departure Mono v1.500 bitmap atlas, rebuilt via fontTools)
    a.fontAtlas = loadTex(d, "fonts/departure_mono_snes.png", false);
    if (a.fontAtlas.id) {
        SetTextureFilter(a.fontAtlas, TEXTURE_FILTER_POINT);
    }
    a.fontFallback = GetFontDefault();

    // --- audio
    a.cursor    = loadSnd(d, "audio/cursor.ogg");
    a.confirm   = loadSnd(d, "audio/confirm.ogg");
    a.cancel    = loadSnd(d, "audio/cancel.ogg");
    a.sword     = loadSnd(d, "audio/sword.ogg");
    a.hit       = loadSnd(d, "audio/hit.ogg");
    a.spell     = loadSnd(d, "audio/spell.ogg");
    a.heal      = loadSnd(d, "audio/heal.ogg");
    a.coin      = loadSnd(d, "audio/coin.ogg");
    a.potion    = loadSnd(d, "audio/potion.ogg");
    a.door      = loadSnd(d, "audio/door.ogg");
    a.encounter = loadSnd(d, "audio/encounter.ogg");
    a.levelup   = loadSnd(d, "audio/levelup.ogg");
    a.flee      = loadSnd(d, "audio/flee.ogg");
    a.chime     = loadSnd(d, "audio/confirm.ogg");
    a.treasure  = loadSnd(d, "audio/coin.ogg");

    loadScore(d);

    a.ok = true;
    return true;
}

// ================================================================ ui helpers
static void blitUiTile(Texture2D& t, int sx, int sy, int sw, int sh,
                       int dx, int dy, bool flipX = false, bool flipY = false,
                       Color tint = WHITE) {
    Rectangle src{ (float)sx, (float)sy, (float)(flipX ? -sw : sw), (float)(flipY ? -sh : sh) };
    Rectangle dst{ (float)dx, (float)dy, (float)sw, (float)sh };
    DrawTexturePro(t, src, dst, { 0.0f, 0.0f }, 0.0f, tint);
}

static void drawOrnateFrame(Rectangle r, Color fill, bool withLace, bool forceCompact, Color borderTint = WHITE) {
    int x = (int)floorf(r.x);
    int y = (int)floorf(r.y);
    int w = (int)roundf(r.width);
    int h = (int)roundf(r.height);
    if (w <= 0 || h <= 0) return;

    Texture2D& tex = g.assets.window;
    if (tex.id == 0 || tex.width < 48 || tex.height < 32) {
        DrawRectangle(x, y, w, h, fill);
        DrawRectangleLines(x, y, w, h, UiCol::GUTTER);
        if (w > 2 && h > 2) DrawRectangleLines(x + 1, y + 1, w - 2, h - 2, UiCol::MAHOGANY);
        if (w > 4 && h > 4) DrawRectangleLines(x + 2, y + 2, w - 4, h - 4, UiCol::GILD);
        return;
    }

    if (w > 2 && h > 2) {
        DrawRectangle(x + 1, y + 1, w - 2, h - 2, fill);
    }

    bool compact = forceCompact || (w < 24 || h < 24);
    if (compact) {
        // Native 1:1 4px slim gilded chain border with 5x5 gold corner studs
        int cs = std::min(5, std::min(w / 2, h / 2));
        for (int ox = cs; ox < w - cs; ox += 12) {
            int seg = std::min(12, (w - cs) - ox);
            blitUiTile(tex, 28, 0, seg, 4, x + ox, y, false, false, borderTint);
            blitUiTile(tex, 28, 0, seg, 4, x + ox, y + h - 4, false, true, borderTint);
        }
        for (int oy = cs; oy < h - cs; oy += 12) {
            int seg = std::min(12, (h - cs) - oy);
            blitUiTile(tex, 22, 6, 4, seg, x, y + oy, false, false, borderTint);
            blitUiTile(tex, 22, 6, 4, seg, x + w - 4, y + oy, true, false, borderTint);
        }
        blitUiTile(tex, 22, 0, cs, cs, x, y, false, false, borderTint);
        blitUiTile(tex, 22, 0, cs, cs, x + w - cs, y, true, false, borderTint);
        blitUiTile(tex, 22, 0, cs, cs, x, y + h - cs, false, true, borderTint);
        blitUiTile(tex, 22, 0, cs, cs, x + w - cs, y + h - cs, true, true, borderTint);
        return;
    }

    // Native 1:1 5px mahogany + diagonal antique-gold rope braid with 7x7 corner rosettes
    const int cs = 7;
    const int edgeH = withLace ? 6 : 5;
    for (int ox = cs; ox < w - cs; ox += 12) {
        int seg = std::min(12, (w - cs) - ox);
        blitUiTile(tex, 8, 0, seg, edgeH, x + ox, y, false, false, borderTint);
        blitUiTile(tex, 8, 0, seg, edgeH, x + ox, y + h - edgeH, false, true, borderTint);
    }
    for (int oy = cs; oy < h - cs; oy += 12) {
        int seg = std::min(12, (h - cs) - oy);
        blitUiTile(tex, 0, 8, edgeH, seg, x, y + oy, false, false, borderTint);
        blitUiTile(tex, 0, 8, edgeH, seg, x + w - edgeH, y + oy, true, false, borderTint);
    }
    blitUiTile(tex, 0, 0, cs, cs, x, y, false, false, borderTint);
    blitUiTile(tex, 0, 0, cs, cs, x + w - cs, y, true, false, borderTint);
    blitUiTile(tex, 0, 0, cs, cs, x, y + h - cs, false, true, borderTint);
    blitUiTile(tex, 0, 0, cs, cs, x + w - cs, y + h - cs, true, true, borderTint);
}

void drawLeatherBackdrop(float alpha) {
    unsigned char a = (unsigned char)std::max(0, std::min(255, (int)roundf(alpha * 255.0f)));
    DrawRectangle(0, 0, g.vw, g.vh, Color{ 22, 15, 12, a });
    unsigned char la = (unsigned char)(a / 6);
    for (int y = 0; y < g.vh; y += 8) {
        DrawRectangle(0, y, g.vw, 1, Color{ 56, 36, 24, la });
    }
}

void drawWindow(Rectangle r, bool dimInside) {
    drawOrnateFrame(r, dimInside ? UiCol::CARD : UiCol::WALNUT, false, false);
}

void drawWindowLaced(Rectangle r, bool warmWalnut) {
    drawOrnateFrame(r, warmWalnut ? UiCol::WALNUT : UiCol::CARD, true, false);
}

void drawWindowBlue(Rectangle r) {
    drawOrnateFrame(r, Color{ 62, 38, 25, 255 }, false, true);
}

void drawWindowCompartment(Rectangle r, bool selected) {
    int x = (int)floorf(r.x);
    int y = (int)floorf(r.y);
    int w = (int)roundf(r.width);
    int h = (int)roundf(r.height);
    if (w <= 6 || h <= 6) return;

    Color body = selected ? UiCol::CARD_SEL : UiCol::CARD;
    Color rim  = selected ? UiCol::BRONZE   : UiCol::MAHOGANY;
    Color bead = selected ? Color{ 106, 68, 40, 255 } : Color{ 62, 37, 23, 255 };

    // Rounded 1:1 pixel chamfered mahogany compartment with subtle inner scallop notches
    DrawRectangle(x + 2, y, w - 4, h, rim);
    DrawRectangle(x, y + 2, w, h - 4, rim);
    DrawRectangle(x + 1, y + 1, w - 2, h - 2, rim);

    DrawRectangle(x + 2, y + 1, w - 4, h - 2, body);
    DrawRectangle(x + 1, y + 2, w - 2, h - 4, body);

    for (int ox = 4; ox < w - 4; ox += 3) {
        DrawPixel(x + ox, y + 1, bead);
        DrawPixel(x + ox, y + h - 2, bead);
    }
    for (int oy = 4; oy < h - 4; oy += 3) {
        DrawPixel(x + 1, y + oy, bead);
        DrawPixel(x + w - 2, y + oy, bead);
    }
    if (selected) {
        DrawRectangle(x + 4, y, w - 8, 1, Color{ 186, 138, 70, 255 });
        DrawRectangle(x + 4, y + h - 1, w - 8, 1, Color{ 148, 106, 52, 255 });
    }
}

void drawWindowDividerStuds(Rectangle outerWin, float divY) {
    int x = (int)floorf(outerWin.x);
    int w = (int)roundf(outerWin.width);
    int sy = (int)roundf(divY);
    DrawRectangle(x + 5, sy - 1, w - 10, 2, UiCol::ESPRESSO);
    Texture2D& tex = g.assets.window;
    if (tex.id != 0 && tex.width >= 48 && tex.height >= 32) {
        blitUiTile(tex, 28, 6, 5, 5, x, sy - 2);
        blitUiTile(tex, 28, 6, 5, 5, x + w - 5, sy - 2);
    }
}

void drawLeatherButton(Rectangle r, bool active, bool hover) {
    int x = (int)floorf(r.x);
    int y = (int)floorf(r.y);
    int w = (int)roundf(r.width);
    int h = (int)roundf(r.height);
    if (w < 6 || h < 6) return;

    bool bright = active || hover;
    Color rimHi = active ? UiCol::GILD : (hover ? Color{ 156, 106, 68, 255 } : Color{ 126, 80, 50, 255 });
    Color rimLo = Color{ 50, 30, 18, 255 };
    Color body  = active ? Color{ 96, 58, 36, 255 }
                : (hover ? Color{ 106, 66, 42, 255 } : Color{ 84, 51, 32, 255 });
    Color rivet = bright ? UiCol::GILD_LT : UiCol::GILD;

    // 1px dark drop shadow beneath chamfered button
    DrawRectangle(x + 2, y + h, w - 4, 1, Color{ 12, 7, 5, 175 });

    // Clean 1:1 native octagonal chamfered dark-leather outline
    int ch = (h >= 14) ? 2 : 1;
    DrawRectangle(x + ch, y, w - ch * 2, h, UiCol::GUTTER);
    DrawRectangle(x, y + ch, w, h - ch * 2, UiCol::GUTTER);
    if (ch == 2) DrawRectangle(x + 1, y + 1, w - 2, h - 2, UiCol::GUTTER);

    // Inner beveled leather face
    DrawRectangle(x + ch, y + 1, w - ch * 2, h - 2, body);
    DrawRectangle(x + 1, y + ch, w - 2, h - ch * 2, body);
    DrawRectangle(x + ch, y + 1, w - ch * 2, 1, rimHi);
    DrawRectangle(x + ch, y + h - 2, w - ch * 2, 1, rimLo);
    DrawRectangle(x + 1, y + ch, 1, h - ch * 2, Color{ 110, 68, 42, 255 });
    DrawRectangle(x + w - 2, y + ch, 1, h - ch * 2, rimLo);

    // Centered antique-gold side rivet pixels
    if (w >= 24 && h >= 12) {
        int cy = y + h / 2;
        DrawPixel(x + 1, cy, rivet);
        DrawPixel(x + w - 2, cy, rivet);
        if (w >= 40) {
            DrawPixel(x + 2, cy, UiCol::GILD);
            DrawPixel(x + w - 3, cy, UiCol::GILD);
        }
    }
}

void drawPortraitFrame(Rectangle r, Texture2D& face, Color tint) {
    int x = (int)floorf(r.x), y = (int)floorf(r.y), w = (int)roundf(r.width), h = (int)roundf(r.height);
    DrawRectangle(x - 2, y - 2, w + 4, h + 4, UiCol::GUTTER);
    DrawRectangle(x - 1, y - 1, w + 2, h + 2, Color{ 118, 78, 46, 255 });
    DrawRectangle(x, y, w, h, Color{ 44, 30, 22, 255 });
    if (face.id) {
        DrawTexturePro(face, { 0, 0, (float)face.width, (float)face.height },
                       { (float)x, (float)y, (float)w, (float)h }, { 0, 0 }, 0.0f, tint);
    }
}

void drawHeroPortraitIdx(Rectangle r, int portraitIdx, Color tint) {
    int x = (int)floorf(r.x), y = (int)floorf(r.y), w = (int)roundf(r.width), h = (int)roundf(r.height);
    DrawRectangle(x - 2, y - 2, w + 4, h + 4, UiCol::GUTTER);
    DrawRectangle(x - 1, y - 1, w + 2, h + 2, Color{ 118, 78, 46, 255 });
    DrawRectangle(x, y, w, h, Color{ 44, 30, 22, 255 });
    int idx = ((portraitIdx % HERO_PORTRAIT_COUNT) + HERO_PORTRAIT_COUNT) % HERO_PORTRAIT_COUNT;
    if (g.assets.partyFaces.id) {
        int col = idx % 4;
        int row = idx / 4;
        Rectangle src{ (float)(col * 48), (float)(row * 48), 48.0f, 48.0f };
        DrawTexturePro(g.assets.partyFaces, src,
                       { (float)x, (float)y, (float)w, (float)h }, { 0, 0 }, 0.0f, tint);
    } else {
        int fb = (idx == 5) ? FACE_MAGE : (idx == 0 ? FACE_CLERIC : FACE_KNIGHT);
        if (g.assets.face[fb].id) {
            DrawTexturePro(g.assets.face[fb], { 0, 0, 48.0f, 48.0f },
                           { (float)x, (float)y, (float)w, (float)h }, { 0, 0 }, 0.0f, tint);
        }
    }
}

void drawHeroPortrait(Rectangle r, const Hero& h, Color tint) {
    drawHeroPortraitIdx(r, h.portrait, tint);
}

void drawHeroWalkIdx(int spriteIdx, int facing, int frame, Rectangle dst,
                     bool flipX, Color tint, float rotDeg, Vector2 origin) {
    int idx = ((spriteIdx % HERO_SPRITE_COUNT) + HERO_SPRITE_COUNT) % HERO_SPRITE_COUNT;
    int row = (facing == 0) ? 0 : (facing == 1 ? 1 : 2);
    int col = std::max(0, std::min(2, frame));
    if (g.assets.partyWalks.id) {
        int sc = idx % 8;
        int sr = idx / 8;
        Rectangle src{ (float)(sc * 72 + col * 24), (float)(sr * 96 + row * 32),
                       flipX ? -24.0f : 24.0f, 32.0f };
        DrawTexturePro(g.assets.partyWalks, src, dst, origin, rotDeg, tint);
    } else {
        int fb = (idx == 5) ? 1 : (idx == 0 ? 2 : 0);
        Texture2D& sheet = g.assets.heroWalk[fb];
        if (sheet.id) {
            Rectangle src{ (float)(col * 24), (float)(row * 32),
                           flipX ? -24.0f : 24.0f, 32.0f };
            DrawTexturePro(sheet, src, dst, origin, rotDeg, tint);
        }
    }
}

void drawHeroWalkSprite(const Hero& h, int facing, int frame, Rectangle dst,
                        bool flipX, Color tint, float rotDeg, Vector2 origin) {
    drawHeroWalkIdx(h.sprite, facing, frame, dst, flipX, tint, rotDeg, origin);
}

void drawPixelPanel(Rectangle r, Color fill, Color border) {
    int rx = (int)floorf(r.x), ry = (int)floorf(r.y);
    int rw = (int)roundf(r.width), rh = (int)roundf(r.height);
    if (rw <= 0 || rh <= 0) return;
    DrawRectangle(rx, ry, rw, rh, fill);
    if (rh <= 13 || rw <= 13) {
        // Compact native rows (e.g. battle 10px command row, inline BUY chip):
        // single 1px crisp rim preserves vertical breathing room for glyphs.
        DrawRectangleLines(rx, ry, rw, rh, border);
    } else {
        DrawRectangleLines(rx, ry, rw, rh, UiCol::GUTTER);
        DrawRectangleLines(rx + 1, ry + 1, rw - 2, rh - 2, border);
    }
}

void drawPixelPanel(Rectangle r, bool selected) {
    drawPixelPanel(r,
                   selected ? UiCol::SADDLE : Color{ 46, 29, 20, 240 },
                   selected ? UiCol::GILD   : UiCol::BRONZE);
}

Vector2 getVirtualMouse() {
    Rectangle dst = getPresentationRect();
    Vector2 m = GetMousePosition();
    if (dst.width <= 0.0f || dst.height <= 0.0f) return { 0.0f, 0.0f };
    return { (m.x - dst.x) * (float)g.vw / dst.width,
             (m.y - dst.y) * (float)g.vh / dst.height };
}

// ================================================================ mouse-assisted traversal
void clearInteractionTargets() {
    g.walkDoorBuilding = -1;
    g.walkTargetNpc = -1;
    g.walkTargetChest = 0;
    g.walkTargetInteract = false;
    g.walkTargetProp = -1;
}

void clearWalkTargets() {
    g.walkQueue.clear();
    g.hasMoveTarget = false;
    clearInteractionTargets();
}

bool gridFindPath(int sx, int sy, int tx, int ty, int maxExpand,
                  const std::function<bool(int, int)>& walkable,
                  std::vector<std::pair<int, int>>& outPath) {
    outPath.clear();
    if (sx == tx && sy == ty) return true;
    auto key = [](int x, int y) {
        return ((int64_t)(int32_t)x << 32) ^ (uint64_t)(uint32_t)y;
    };
    const uint64_t goal = key(tx, ty);
    std::unordered_set<uint64_t> visited;
    std::unordered_map<uint64_t, uint64_t> parent;
    std::vector<int64_t> qx, qy;   // BFS frontier as parallel coordinate arrays
    visited.reserve(4096);
    qx.push_back(sx); qy.push_back(sy);
    visited.insert(key(sx, sy));
    static const int dx4[4] = { 0, -1, 1, 0 };
    static const int dy4[4] = { -1, 0, 0, 1 };
    size_t head = 0;
    int expanded = 0;
    bool found = false;
    // Hard bound on sanity checks so a misbehaving walkable() cannot hang us.
    const int expandCap = std::max(1, maxExpand);
    while (head < qx.size() && expanded < expandCap) {
        int x = (int)qx[head], y = (int)qy[head];
        head++;
        expanded++;
        for (int d = 0; d < 4; ++d) {
            int nx = x + dx4[d], ny = y + dy4[d];
            uint64_t k = key(nx, ny);
            if (visited.find(k) != visited.end()) continue;
            if (k != goal && !walkable(nx, ny)) continue;
            visited.insert(k);
            parent.emplace(k, key(x, y));
            if (k == goal) { found = true; head = qx.size(); break; }
            qx.push_back(nx); qy.push_back(ny);
        }
    }
    if (!found) { outPath.clear(); return false; }
    std::vector<std::pair<int, int>> rev;
    uint64_t cur = goal;
    const uint64_t startKey = key(sx, sy);
    while (cur != startKey) {
        int cx = (int)(int32_t)(cur >> 32);
        int cy = (int)(int32_t)(uint32_t)(cur & 0xffffffffu);
        rev.emplace_back(cx, cy);
        auto it = parent.find(cur);
        if (it == parent.end()) { outPath.clear(); return false; }
        cur = it->second;
    }
    outPath.assign(rev.rbegin(), rev.rend());
    return true;
}

void openPauseMenu(Mode returnTo) {
    g.menuReturn = returnTo;
    g.menuPage = 0;
    g.menuIndex = 0;
    g.menuItem = -1;
    g.equipIndex = -1;
    g.journalTab = 0;
    g.mode = MODE_MENU;
    playSoundIf(g.assets.confirm);
}

// Departure Mono v1.500 exact native pixel cell metrics (unit=50, UPM=550 -> 11px em)
static constexpr int DM_CELL_W    = 7;   // 350/50 = 7px monospace advance
static constexpr int DM_CELL_H    = 11;  // y in [-100, +450] / 50 = 11px total height
static constexpr int DM_CAP_TOP   = 1;   // row 1 = cap top (A-Z occupies exact 8px: rows 1..8)
static constexpr int DM_GRID_COLS = 16;

static int fontScaleForSize(int size) {
    if (size >= 29) return 4;
    if (size >= 21) return 3;
    if (size >= 13) return 2;
    return 1;
}

static unsigned int nextUtf8Codepoint(const char*& p) {
    unsigned char b0 = (unsigned char)*p++;
    if (b0 < 0x80) return b0;
    if ((b0 & 0xE0) == 0xC0 && p[0]) {
        unsigned char b1 = (unsigned char)*p++;
        return ((b0 & 0x1Fu) << 6) | (b1 & 0x3Fu);
    }
    if ((b0 & 0xF0) == 0xE0 && p[0] && p[1]) {
        unsigned char b1 = (unsigned char)*p++;
        unsigned char b2 = (unsigned char)*p++;
        return ((b0 & 0x0Fu) << 12) | ((b1 & 0x3Fu) << 6) | (b2 & 0x3Fu);
    }
    if ((b0 & 0xF8) == 0xF0 && p[0] && p[1] && p[2]) {
        unsigned char b1 = (unsigned char)*p++;
        unsigned char b2 = (unsigned char)*p++;
        unsigned char b3 = (unsigned char)*p++;
        return ((b0 & 0x07u) << 18) | ((b1 & 0x3Fu) << 12) | ((b2 & 0x3Fu) << 6) | (b3 & 0x3Fu);
    }
    return '?';
}

static int departureSlotForCodepoint(unsigned int cp) {
    if (cp >= 32 && cp <= 126) return (int)(cp - 32);
    switch (cp) {
        case 0x2014: return 95;  // —
        case 0x2013: return 96;  // –
        case 0x00D7: return 97;  // ×
        case 0x00B1: return 98;  // ±
        case 0x2192: return 99;  // →
        case 0x2190: return 100; // ←
        case 0x2191: return 101; // ↑
        case 0x2193: return 102; // ↓
        case 0x2022: return 103; // •
        case 0x2026: return 104; // …
        case 0x2605: return 105; // ★
        case 0x2665: return 106; // ♥
        case 0x25C6: return 107; // ◆
        case 0x25B2: return 108; // ▲
        case 0x25BC: return 109; // ▼
        case 0x00B0: return 110; // °
        case 0x00E9: return 111; // é
        default:     return (int)('?' - 32);
    }
}

Vector2 measureText(const char* text, int size) {
    if (!text || !text[0]) return { 0.0f, (float)size };
    if (!g.assets.fontAtlas.id) {
        return MeasureTextEx(g.assets.fontFallback, text, (float)size, 1.0f);
    }
    int sc = fontScaleForSize(size);
    int maxChars = 0, curChars = 0, lines = 1;
    const char* p = text;
    while (*p) {
        unsigned int cp = nextUtf8Codepoint(p);
        if (cp == '\n') {
            if (curChars > maxChars) maxChars = curChars;
            curChars = 0;
            lines++;
        } else {
            curChars++;
        }
    }
    if (curChars > maxChars) maxChars = curChars;
    // Trim 1px trailing sidebearing for tight optical centering
    float w = (maxChars > 0) ? (float)(maxChars * DM_CELL_W * sc - sc) : 0.0f;
    float h = (float)(lines * 8 * sc);
    return { w, h };
}

std::string fitText(const std::string& text, float maxW) {
    if (text.empty()) return text;
    if (measureText(text.c_str(), 8).x <= maxW) return text;
    std::string t = text;
    while (!t.empty() && measureText((t + "...").c_str(), 8).x > maxW) {
        // Pop full UTF-8 character safely
        t.pop_back();
        while (!t.empty() && ((unsigned char)t.back() & 0xC0) == 0x80) t.pop_back();
    }
    return t + "...";
}

static void drawLine(const char* s, float x, float y, Color c, int size) {
    if (!s || !s[0]) return;
    int px = (int)floorf(x);
    int py = (int)floorf(y);
    bool shadow = ((int)c.r + (int)c.g + (int)c.b >= 45 && c.a > 24);
    unsigned char sa = (unsigned char)((int)c.a * 230 / 255);
    Color scCol{ 6, 8, 18, sa };

    if (!g.assets.fontAtlas.id) {
        if (shadow) DrawTextEx(g.assets.fontFallback, s, { (float)(px + 1), (float)(py + 1) }, (float)size, 1.0f, scCol);
        DrawTextEx(g.assets.fontFallback, s, { (float)px, (float)py }, (float)size, 1.0f, c);
        return;
    }

    int sc = fontScaleForSize(size);
    float dw = (float)(DM_CELL_W * sc);
    float dh = (float)(DM_CELL_H * sc);
    int adv = DM_CELL_W * sc;
    int topOff = DM_CAP_TOP * sc;
    int lineStep = 10 * sc;

    auto drawPass = [&](int ox, int oy, Color tint) {
        int cx = ox;
        int cy = oy - topOff;
        const char* p = s;
        while (*p) {
            unsigned int cp = nextUtf8Codepoint(p);
            if (cp == '\n') {
                cx = ox;
                cy += lineStep;
                continue;
            }
            if (cp != ' ') {
                int slot = departureSlotForCodepoint(cp);
                Rectangle src{
                    (float)((slot % DM_GRID_COLS) * DM_CELL_W),
                    (float)((slot / DM_GRID_COLS) * DM_CELL_H),
                    (float)DM_CELL_W,
                    (float)DM_CELL_H
                };
                Rectangle dst{ (float)cx, (float)cy, dw, dh };
                DrawTexturePro(g.assets.fontAtlas, src, dst, { 0.0f, 0.0f }, 0.0f, tint);
            }
            cx += adv;
        }
    };

    if (shadow) drawPass(px + 1, py + 1, scCol);
    drawPass(px, py, c);
}

void drawText(const char* text, float x, float y, Color c, int size) {
    drawLine(text, x, y, c, size);
}
void drawTextCentered(const char* text, float cx, float y, Color c, int size) {
    Vector2 s = measureText(text, size);
    drawLine(text, floorf(cx - s.x * 0.5f), floorf(y), c, size);
}
void drawWorldLabel(const char* text, float cx, float y, Color c, int size) {
    if (!text || !text[0]) return;
    Vector2 s = measureText(text, size);
    int tx = (int)floorf(cx - s.x * 0.5f);
    int ty = (int)floorf(y);
    int pw = (int)ceilf(s.x) + 6;
    int ph = size + 4;
    unsigned char ba = (unsigned char)((int)c.a * 228 / 255);
    unsigned char la = (unsigned char)((int)c.a * 195 / 255);
    DrawRectangle(tx - 3, ty - 2, pw, ph, Color{ 28, 18, 13, ba });
    DrawRectangleLines(tx - 3, ty - 2, pw, ph, Color{ 178, 132, 62, la });
    drawLine(text, (float)tx, (float)ty, c, size);
}

void drawTextWrapped(const char* text, float x, float y, float maxW, float lineH, Color c, int size) {
    if (!text || !text[0]) return;
    std::string line;
    float cy = y;
    const char* p = text;
    while (*p) {
        if (*p == '\n') {
            if (!line.empty()) { drawText(line.c_str(), x, cy, c, size); line.clear(); }
            cy += lineH;
            p++;
            continue;
        }
        std::string word;
        while (*p == ' ') { word += *p++; }
        while (*p && *p != ' ' && *p != '\n') { word += *p++; }
        if (line.empty()) {
            // trim leading spaces on fresh line
            size_t first = word.find_first_not_of(' ');
            if (first != std::string::npos) word = word.substr(first);
            else continue;
            // if a single word is wider than maxW, split by UTF-8 codepoint (never mid-sequence)
            if (measureText(word.c_str(), size).x > maxW) {
                std::string chunk;
                size_t wi = 0;
                while (wi < word.size()) {
                    unsigned char lead = (unsigned char)word[wi];
                    size_t clen = 1;
                    if ((lead & 0xE0) == 0xC0) clen = 2;
                    else if ((lead & 0xF0) == 0xE0) clen = 3;
                    else if ((lead & 0xF8) == 0xF0) clen = 4;
                    if (wi + clen > word.size()) clen = word.size() - wi;
                    std::string cp = word.substr(wi, clen);
                    std::string cand = chunk + cp;
                    if (!chunk.empty() && measureText(cand.c_str(), size).x > maxW) {
                        drawText(chunk.c_str(), x, cy, c, size);
                        cy += lineH;
                        chunk.clear();
                    }
                    chunk += cp;
                    wi += clen;
                }
                line = chunk;
            } else {
                line = word;
            }
        } else {
            std::string cand = line + word;
            if (measureText(cand.c_str(), size).x > maxW) {
                drawText(line.c_str(), x, cy, c, size);
                cy += lineH;
                size_t first = word.find_first_not_of(' ');
                line = (first != std::string::npos) ? word.substr(first) : "";
            } else {
                line = cand;
            }
        }
    }
    if (!line.empty()) drawText(line.c_str(), x, cy, c, size);
}

void drawBar(float x, float y, float w, float h, float frac, Color fill, Color back) {
    int bx = (int)floorf(x), by = (int)floorf(y), bw = (int)roundf(w), bh = (int)roundf(h);
    if (bw <= 0 || bh <= 0) return;
    DrawRectangle(bx - 1, by - 1, bw + 2, bh + 2, UiCol::GUTTER);
    DrawRectangle(bx, by, bw, bh, back);
    float f = std::max(0.0f, std::min(1.0f, frac));
    int fw = (int)roundf((float)bw * f);
    if (fw > 0) {
        DrawRectangle(bx, by, fw, bh, fill);
        if (bh >= 3) {
            Color hi{
                (unsigned char)std::min(255, (int)fill.r + 36),
                (unsigned char)std::min(255, (int)fill.g + 36),
                (unsigned char)std::min(255, (int)fill.b + 36),
                fill.a
            };
            DrawRectangle(bx, by, fw, 1, hi);
        }
        if (bh >= 4) {
            Color lo{
                (unsigned char)((int)fill.r * 78 / 100),
                (unsigned char)((int)fill.g * 78 / 100),
                (unsigned char)((int)fill.b * 78 / 100),
                fill.a
            };
            DrawRectangle(bx, by + bh - 1, fw, 1, lo);
        }
    }
}

void drawItemIcon(int itemId, float x, float y, float size) {
    const ItemDef& d = itemDef(itemId);
    int ic = (d.icon >= 0 && d.icon < ICON_COUNT) ? d.icon : ICON_GEM;
    Texture2D& t = g.assets.icon[ic];
    if (t.id == 0) return;
    DrawTexturePro(t, { 0, 0, (float)t.width, (float)t.height }, { x, y, size, size }, { 0, 0 },
                   0.0f, WHITE);
}

std::string formatGil(int gil) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%d", gil);
    return buf;
}

void drawButton(const char* text, Rectangle r, int size, bool selected) {
    Vector2 m = getVirtualMouse();
    bool hover = CheckCollisionPointRec(m, r);
    if (hover) g.hotButtons++;
    drawLeatherButton(r, selected, hover);
    drawTextCentered(text, r.x + r.width / 2, r.y + r.height / 2 - size / 2.0f + 1,
                     (selected || hover) ? UiCol::CREAM_HI : UiCol::CREAM, size);
}

bool uiButtonHit(Rectangle r) {
    Vector2 m = getVirtualMouse();
    if (CheckCollisionPointRec(m, r)) {
        g.hotButtons++;
        if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
            playSoundIf(g.assets.confirm);
            return true;
        }
    }
    return false;
}

bool uiButtonAt(const char* text, Rectangle r, int size) {
    drawButton(text, r, size);
    return uiButtonHit(r);
}

void drawCursor(float x, float y, Color c) {
    // Blinks at ~2 Hz like an SNES menu cursor; uses crisp 1:1 gilded pointer from window_frame.png.
    if (fmodf(g.totalTime * 2.0f, 1.0f) > 0.72f) return;
    Texture2D& tex = g.assets.window;
    if (tex.id != 0 && tex.width >= 48 && tex.height >= 32) {
        blitUiTile(tex, 0, 22, 6, 7, (int)floorf(x), (int)floorf(y + 1.0f));
        return;
    }
    DrawTriangle({ x, y }, { x, y + 8 }, { x + 7, y + 4 }, c);
}

void appendEventLog(const std::string& msg) {
    if (msg.empty()) return;
    g.eventLog.push_back(msg.substr(0, 255));
    if (g.eventLog.size() > 64) g.eventLog.erase(g.eventLog.begin());
}
void pushToast(const std::string& msg) {
    appendEventLog(msg);
    g.toasts.push_back({msg, 2.8f});
    if (g.toasts.size() > 3) g.toasts.erase(g.toasts.begin());
}
void shakeScreen(float mag, float t) {
    (void)mag; (void)t;   // camera shake removed — never shakes again
}

// ================================================================ inventory
int itemCount(int itemId) {
    if (itemId < 0 || itemId >= IT_COUNT) return 0;
    return g.inventory[itemId];
}
void addItem(int itemId, int amount, bool silent) {
    if (itemId < 0 || itemId >= IT_COUNT || amount <= 0) return;
    g.inventory[itemId] += amount;
    if (!silent) {
        pushToast(std::string("Received ") + itemDef(itemId).name +
                  (amount > 1 ? (" x" + std::to_string(amount)) : ""));
    }
}
bool takeItem(int itemId, int amount) {
    if (itemId < 0 || itemId >= IT_COUNT || amount <= 0) return false;
    if (g.inventory[itemId] < amount) return false;
    g.inventory[itemId] -= amount;
    return true;
}

bool applyConsumable(int itemId, int heroIdx) {
    if (heroIdx < 0 || heroIdx > 2) return false;
    Hero& h = g.party[heroIdx];
    const ItemDef& d = itemDef(itemId);
    if (d.kind != IK_CONSUMABLE) return false;
    if (itemCount(itemId) <= 0) return false;
    switch (itemId) {
        case IT_POTION:    if (h.ko || h.hp >= h.maxHp) return false;
                           h.hp = std::min(h.maxHp, h.hp + 60); break;
        case IT_SUSHI:     if (h.ko || h.hp >= h.maxHp) return false;
                           h.hp = std::min(h.maxHp, h.hp + 20); break;
        case IT_HIPOTION:  if (h.ko || h.hp >= h.maxHp) return false;
                           h.hp = std::min(h.maxHp, h.hp + 180); break;
        case IT_MEGAPOTION:if (h.ko || h.hp >= h.maxHp) return false;
                           h.hp = std::min(h.maxHp, h.hp + 400); break;
        case IT_ETHER:     if (h.ko || h.mp >= h.maxMp) return false;
                           h.mp = std::min(h.maxMp, h.mp + 30); break;
        case IT_HIETHER:   if (h.ko || h.mp >= h.maxMp) return false;
                           h.mp = std::min(h.maxMp, h.mp + 90); break;
        case IT_ELIXIR:    if (!h.ko && !h.poisoned && h.hp >= h.maxHp && h.mp >= h.maxMp) return false;
                           h.hp = h.maxHp; h.mp = h.maxMp; h.ko = false; h.poisoned = false; break;
        case IT_PHOENIX:   if (!h.ko) return false;
                           h.ko = false; h.poisoned = false; h.hp = std::max(1, h.maxHp / 2); break;
        case IT_ANTIDOTE:  if (h.ko || (!h.poisoned && h.hp >= h.maxHp)) return false;
                           if (h.poisoned) h.poisoned = false;
                           else h.hp = std::min(h.maxHp, h.hp + 20);
                           break;
        case IT_REMEDY:    if (h.ko || (!h.poisoned && h.hp >= h.maxHp)) return false;
                           h.poisoned = false;
                           h.hp = std::min(h.maxHp, h.hp + 40);
                           break;
        case IT_HERB_TEA:  if (h.ko || h.hp >= h.maxHp) return false;
                           h.hp = std::min(h.maxHp, h.hp + 110); break;
        case IT_MAGIC_DROP:if (h.ko || h.mp >= h.maxMp) return false;
                           h.mp = std::min(h.maxMp, h.mp + 60); break;
        case IT_TURBO_TONIC:
                           if (h.ko || (h.hp >= h.maxHp && h.mp >= h.maxMp)) return false;
                           h.hp = std::min(h.maxHp, h.hp + 140);
                           h.mp = std::min(h.maxMp, h.mp + 40);
                           break;
        case IT_STAR_ELIXIR:
                           if (!h.ko && !h.poisoned && h.hp >= h.maxHp && h.mp >= h.maxMp) return false;
                           h.ko = false; h.poisoned = false;
                           h.hp = h.maxHp; h.mp = h.maxMp;
                           break;
        case IT_HEARTH_COAL:
                           if (h.ko || h.hp >= h.maxHp) return false;
                           h.hp = std::min(h.maxHp, h.hp + 90); break;
        case IT_LANTERN_OIL:
                           if (h.ko || h.mp >= h.maxMp) return false;
                           h.mp = std::min(h.maxMp, h.mp + 45); break;
        case IT_FAR_LANTERN_WICK:
                           if (h.ko || (h.hp >= h.maxHp && h.mp >= h.maxMp)) return false;
                           h.hp = std::min(h.maxHp, h.hp + 40);
                           h.mp = std::min(h.maxMp, h.mp + 40);
                           break;
        case IT_SMOKE_BOMB:
                           // Usable only mid-battle; battle.cpp intercepts this id.
                           return false;
        default: return false;
    }
    g.inventory[itemId]--;
    return true;
}

// ================================================================ save / load
// Inline capacity of the blob's id arrays. Since SAVE_VERSION 9 the
// complete lists live in a trailing variable-length section (save_ids.hpp)
// that grows with the run; the blob keeps its first SAVE_MAX_IDS ids so it
// stays self-consistent for readers that ignore the trailing section.
constexpr int SAVE_MAX_IDS = 256;
// Version 6 layout: adds active map mode (Overworld vs Town), active town
// overworld coordinates, overworld return coords, and ship state.
// Version 9 layout: identical blob; a variable-length id section follows
// the blob (before the map-session bytes) carrying the complete
// opened-chest / defeated-monster lists. Version 8 saves have no section
// and load from the inline arrays exactly as before.
static constexpr int SAVE_V9_ITEM_COUNT = 44;

struct SaveBlob {
    uint32_t magic;
    uint32_t version;
    uint32_t worldSeed;
    float px, py;
    float runTime;
    int32_t gil, defeatedCount, slimesSlain;
    int32_t inventory[IT_BASE_COUNT];
    struct HS {
        int32_t klass, level, xp, hp, mp, maxHp, maxMp, atk, def, spd, mag;
        int32_t weapon, shield, armor, accessory, ko, row, poisoned;
    } heroes[3];
    int32_t questState[QUEST_COUNT], questProgress[QUEST_COUNT], questGoal[QUEST_COUNT];
    uint32_t flags;                // bit0 bossDefeated, bit1 locketFound, bit2 towerChestOpened,
                                   // bit3 startVillageSeen, bit4 musicOn, bit5 waitBattle,
                                   // bit6 legacy bit, bit7 hasBoat (older saves read as no boat),
                                   // bits 8-9 tideFound, bit10 waystone, bit11 frontier guardian,
                                   // bit12 regional-save marker, bit13 grandfathered far passage,
                                   // bits 14-16 tideMask (3 bits), bit17 crtOff, bit18 tideMaskSaved
    int32_t openedChestCount;
    uint64_t openedChests[SAVE_MAX_IDS];
    int32_t defeatedMonsterCount;
    uint64_t defeatedMonsters[SAVE_MAX_IDS];
    int32_t savedMode;             // MODE_OVERWORLD or MODE_TOWN
    int32_t townOwTx, townOwTy;
    float owReturnX, owReturnY;
    int32_t onShip;
    uint32_t checksum;
};
struct SaveBlobV9 {
    uint32_t magic;
    uint32_t version;
    uint32_t worldSeed;
    float px, py;
    float runTime;
    int32_t gil, defeatedCount, slimesSlain;
    int32_t inventory[SAVE_V9_ITEM_COUNT];
    struct HS {
        int32_t klass, level, xp, hp, mp, maxHp, maxMp, atk, def, spd, mag;
        int32_t weapon, armor, accessory, ko, row, poisoned;
    } heroes[3];
    int32_t questState[QUEST_COUNT], questProgress[QUEST_COUNT], questGoal[QUEST_COUNT];
    uint32_t flags;
    int32_t openedChestCount;
    uint64_t openedChests[SAVE_MAX_IDS];
    int32_t defeatedMonsterCount;
    uint64_t defeatedMonsters[SAVE_MAX_IDS];
    int32_t savedMode;
    int32_t townOwTx, townOwTy;
    float owReturnX, owReturnY;
    int32_t onShip;
    uint32_t checksum;
};
struct SaveBlobV5Full {
    uint32_t magic;
    uint32_t version;
    uint32_t worldSeed;
    float px, py;
    float runTime;
    int32_t gil, defeatedCount, slimesSlain;
    int32_t inventory[SAVE_V9_ITEM_COUNT];
    SaveBlobV9::HS heroes[3];
    int32_t questState[QUEST_COUNT], questProgress[QUEST_COUNT], questGoal[QUEST_COUNT];
    uint32_t flags;
    int32_t openedChestCount;
    uint64_t openedChests[SAVE_MAX_IDS];
    int32_t defeatedMonsterCount;
    uint64_t defeatedMonsters[SAVE_MAX_IDS];
    uint32_t checksum;
};
struct SaveBlobV4 {
    uint32_t magic;
    uint32_t version;
    uint32_t worldSeed;
    float px, py;
    float runTime;
    int32_t gil, defeatedCount, slimesSlain;
    int32_t inventory[22];
    struct HS {
        int32_t klass, level, xp, hp, mp, maxHp, maxMp, atk, def, spd, mag;
        int32_t weapon, armor, accessory, ko, row, poisoned;
    } heroes[3];
    int32_t questState[3], questProgress[3], questGoal[3];
    uint32_t flags;
    int32_t openedChestCount;
    uint64_t openedChests[SAVE_MAX_IDS];
    int32_t defeatedMonsterCount;
    uint64_t defeatedMonsters[SAVE_MAX_IDS];
    uint32_t checksum;
};
struct SaveBlobV5 {
    uint32_t magic;
    uint32_t version;
    uint32_t worldSeed;
    float px, py;
    float runTime;
    int32_t gil, defeatedCount, slimesSlain;
    int32_t inventory[SAVE_V9_ITEM_COUNT];
    SaveBlobV9::HS heroes[3];
    int32_t questState[4], questProgress[4], questGoal[4];
    uint32_t flags;
    int32_t openedChestCount;
    uint64_t openedChests[SAVE_MAX_IDS];
    int32_t defeatedMonsterCount;
    uint64_t defeatedMonsters[SAVE_MAX_IDS];
    uint32_t checksum;
};
static_assert(sizeof(SaveBlobV9) != sizeof(SaveBlob), "v9 and v10 saves must not collide");
static_assert(sizeof(SaveBlobV5) != sizeof(SaveBlob), "v5 and v10 saves must not collide");
static_assert(sizeof(SaveBlobV5Full) != sizeof(SaveBlob), "v5full and v10 saves must not collide");
static_assert(sizeof(SaveBlobV5) != sizeof(SaveBlobV9), "v5 and v9 saves must not collide");
static_assert(sizeof(SaveBlobV5Full) != sizeof(SaveBlobV9), "v5full and v9 saves must not collide");

struct VariantInventoryChunk {
    char magic[4];
    uint32_t version;
    int32_t counts[IT_COUNT - IT_BASE_COUNT];
    uint32_t checksum;
};

static const uint32_t SAVE_MAGIC = 0x41504641;
static const uint32_t SAVE_VERSION = 11;
static const uint32_t SAVE_VERSION_V10 = 10;
static const uint32_t SAVE_VERSION_V9 = 9;
static const uint32_t SAVE_VERSION_PRE_IDS = 8;  // last version without the id section

template <typename OldHS>
static void migrateLegacyHeroRow(SaveBlob::HS& d, const OldHS& s, bool mapV4) {
    auto mapId = [&](int id) {
        if (!mapV4) return id;
        static const int kMap[22] = {
            0, 1, 3, 4, 5, 6, 8, 10, 11, 13, 14,
            24, 25, 27, 28, 31, 32, 34, 35, 40, 41, 42
        };
        return (id >= 0 && id < 22) ? kMap[id] : -1;
    };
    d.klass = s.klass; d.level = s.level; d.xp = s.xp;
    d.hp = s.hp; d.mp = s.mp; d.maxHp = s.maxHp; d.maxMp = s.maxMp;
    d.atk = s.atk; d.def = s.def; d.spd = s.spd; d.mag = s.mag;
    d.weapon    = mapId(s.weapon);
    d.armor     = mapId(s.armor);
    int acc     = mapId(s.accessory);
    if (acc >= 0 && acc < IT_COUNT && itemDef(acc).kind == IK_SHIELD) {
        d.shield = acc;
        d.accessory = -1;
    } else {
        d.shield = -1;
        d.accessory = acc;
    }
    d.ko = s.ko; d.row = s.row; d.poisoned = s.poisoned;
}

template <typename T>
static uint32_t blobChecksumOf(const T& b) {
    uint32_t h = 2166136261u;
    const uint8_t* p = (const uint8_t*)&b;
    size_t n = offsetof(T, checksum);
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}
static uint32_t blobChecksum(const SaveBlob& b) { return blobChecksumOf(b); }

// v4 ItemId -> v5 ItemId (old saves keep every item they owned).
static int migrateItemIdV4(int id) {
    static const int kMap[22] = {
        0, 1, 3, 4, 5, 6, 8, 10, 11, 13, 14,
        24, 25, 27, 28, 31, 32, 34, 35, 40, 41, 42
    };
    if (id < 0 || id >= 22) return -1;
    return kMap[id];
}
#if defined(PLATFORM_WEB)
// The save directory, guaranteed to exist. /save is only mounted on IDBFS when
// the browser allows it (private mode, blocked storage), so a direct file
// probe there raises an Emscripten "no such file or directory" exception —
// which is fatal on the web. Create the folder instead of trusting the mount.
static const char* webSaveDir() {
    static bool ready = false;
    static const char* dir = "/save";
    if (!ready) {
        if (EM_ASM_INT({
                if (typeof FS === 'undefined') return 0;
                try {
                    if (!FS.analyzePath('/save').exists) FS.mkdir('/save');
                    return 1;
                } catch (e) {
                    console.error('[save] no writable save directory:', e);
                    return 0;
                }
            })) {
            dir = "/save/";
        } else {
            dir = "/";
        }
        ready = true;
    }
    return dir;
}
#endif

std::string saveFilePath() {
    const char* env = getenv("APFA_SAVE");
    if (env && env[0]) return env;
#if defined(PLATFORM_WEB)
    // A browser save lives in the Emscripten virtual FS; webSaveSync() mirrors
    // it into IndexedDB so the next visit can read it back.
    return std::string(webSaveDir()) + "aplaceforagents_save.sav";
#endif
    return std::string(GetApplicationDirectory()) + "aplaceforagents_save.sav";
}

#if defined(PLATFORM_WEB)
// /save is an IDBFS mount (see web/shell.html's Module.preRun). Writes only
// touch the in-memory tree, so each successful save asks the browser to flush.
static void webSaveSync() {
    // Not mounted on IDBFS? Then there is nothing to flush and syncfs throws.
    if (std::string(webSaveDir()) != "/save/") return;
    EM_ASM({
        try {
            FS.syncfs(false, function (err) {
                if (err) console.error('[save] IndexedDB flush failed', err);
            });
        } catch (e) {
            console.error('[save] IndexedDB flush failed', e);
        }
    });
}
#endif
bool saveExists() { return FileExists(saveFilePath().c_str()); }
void refreshSaveExists() { g.saveExists = saveExists(); }

#if defined(PLATFORM_WEB)
// IndexedDB is mounted asynchronously, so the save file is not on disk when
// main() runs. web/shell.html calls this once the mount has settled, which is
// what turns the title screen's "Load Save (none)" into a real save.
extern "C" EMSCRIPTEN_KEEPALIVE void apfaRefreshSaveExists() {
    refreshSaveExists();
}
#endif

bool saveGame() {
    SaveBlob b{};
    b.magic = SAVE_MAGIC;
    b.version = SAVE_VERSION;
    b.worldSeed = g.worldSeed;
    b.px = g.px; b.py = g.py;
    b.runTime = g.runTime;
    b.gil = g.gil;
    b.defeatedCount = g.defeatedCount;
    b.slimesSlain = g.slimesSlain;
    memcpy(b.inventory, g.inventory, sizeof(b.inventory));
    for (int i = 0; i < 3; i++) {
        const Hero& h = g.party[i];
        b.heroes[i] = { h.klass, h.level, h.xp, h.hp, h.mp, h.maxHp, h.maxMp,
                        h.atk, h.def, h.spd, h.mag, h.weapon, h.shield, h.armor, h.accessory,
                        h.ko ? 1 : 0, h.row, h.poisoned ? 1 : 0 };
    }
    for (int q = 0; q < QUEST_COUNT; q++) {
        b.questState[q] = g.quests[q].state;
        b.questProgress[q] = g.quests[q].progress;
        b.questGoal[q] = g.quests[q].goal;
    }
    b.flags = 0;
    if (g.bossDefeated)     b.flags |= (1u << 0);
    if (g.locketFound)      b.flags |= (1u << 1);
    if (g.towerChestOpened) b.flags |= (1u << 2);
    if (g.startVillageSeen) b.flags |= (1u << 3);
    if (g.musicOn)          b.flags |= (1u << 4);
    if (g.waitBattle)       b.flags |= (1u << 5);
    if (g.hasBoat)          b.flags |= (1u << 7);
    b.flags |= ((uint32_t)std::max(0, std::min(TIDE_ISLANDS, g.tideFound))) << 8;
    if (g.hasWaystone)      b.flags |= (1u << 10);
    if (g.frontierGuardian) b.flags |= (1u << 11);
    b.flags |= (1u << 12);          // distinguishes a new save from a pre-range v5 save
    if (g.legacyFarPass)    b.flags |= (1u << 13);
    b.flags |= ((uint32_t)(g.tideMask & 0x7)) << 14;
    if (!g.crtOn)           b.flags |= (1u << 17);
    b.flags |= (1u << 18);          // tideMask bits 14-16 are authoritative
    b.flags |= ((uint32_t)((g.partyMask | 0x1u) & 0x7u)) << 19;
    b.flags |= (1u << 22);          // partyMask bits 19-21 are authoritative
    if (g.prologueSeen)     b.flags |= (1u << 23);
    b.flags |= ((uint32_t)(g.tutorialMask & TUT_ALL)) << 24;
    b.flags |= (1u << 30);          // tutorialMask bits 24-29 are authoritative
    if (g.loreErrandLamp)     b.flags |= (1u << 6);   // spare legacy bit: lore errand active
    if (g.loreErrandLantern)  b.flags |= (1u << 31);  // spare bit: lore errand active

    int oc = 0;
    for (uint64_t id : g.openedChests) {
        if (oc >= SAVE_MAX_IDS) break;
        b.openedChests[oc++] = id;
    }
    b.openedChestCount = oc;

    int dm = 0;
    for (uint64_t id : g.defeatedMonsters) {
        if (dm >= SAVE_MAX_IDS) break;
        b.defeatedMonsters[dm++] = id;
    }
    b.defeatedMonsterCount = dm;


    Mode curScene = (g.mode == MODE_MENU) ? g.menuReturn
                  : (g.mode == MODE_DIALOG ? g.dialogReturn : g.mode);
    bool savingInTown = (curScene == MODE_TOWN) || (curScene == MODE_ROOM && townActive());
    bool savingInDungeon = !savingInTown && ((curScene == MODE_DUNGEON) || dungeonActive());
    float savedPx = savingInDungeon ? g.owReturnX : g.px;
    float savedPy = savingInDungeon ? g.owReturnY : g.py;
    b.px = savedPx;
    b.py = savedPy;
    b.savedMode = savingInTown ? (int32_t)MODE_TOWN : (int32_t)MODE_OVERWORLD;
    b.townOwTx  = g.currentTownOwTx;
    b.townOwTy  = g.currentTownOwTy;
    b.owReturnX = g.owReturnX;
    b.owReturnY = g.owReturnY;
    b.onShip    = (!savingInTown && !savingInDungeon && g.onShip) ? 1 : 0;

    b.checksum = blobChecksum(b);

    // Complete id lists in the trailing section: the blob's inline arrays hold
    // only the first SAVE_MAX_IDS ids, so append the full opened-chest and
    // defeated-monster sets.
    std::vector<uint8_t> idBytes;
    bool idsTruncated = false;
    apfa::saveIdsSerialize(g.openedChests, g.defeatedMonsters, idBytes, &idsTruncated);
    if (idsTruncated)
        TraceLog(LOG_WARNING, "save: id list hit the %u cap; excess ids were not saved",
                 apfa::SAVE_IDS_MAX);

    // Optional trailing custom-party customization section ('PRTY', v1):
    // appended immediately after the APID id-list section so legacy V10 readers
    // and verify_save_ids keep working unchanged.
    struct PartyChunk {
        char magic[4];
        uint32_t version;
        struct Entry {
            char name[16];
            int16_t portrait;
            int16_t sprite;
        } entries[3];
        uint32_t checksum;
    };
    static_assert(sizeof(PartyChunk) == 72, "PartyChunk layout");
    PartyChunk pc{};
    memcpy(pc.magic, "PRTY", 4);
    pc.version = 1u;
    for (int i = 0; i < 3; i++) {
        const char* nm = heroDisplayName(g.party[i]);
        strncpy(pc.entries[i].name, nm, 15);
        pc.entries[i].name[15] = '\0';
        pc.entries[i].portrait = (int16_t)g.party[i].portrait;
        pc.entries[i].sprite   = (int16_t)g.party[i].sprite;
    }
    pc.checksum = apfa::saveIdsChecksum((const uint8_t*)&pc, offsetof(PartyChunk, checksum));

    apfa::SaveLogChunk lc = apfa::saveLogEncode(g.eventLog);
    VariantInventoryChunk vc{};
    memcpy(vc.magic, "GEAR", 4);
    vc.version = 1;
    memcpy(vc.counts, g.inventory + IT_BASE_COUNT, sizeof(vc.counts));
    vc.checksum = apfa::saveIdsChecksum((const uint8_t*)&vc, offsetof(VariantInventoryChunk, checksum));
    std::vector<uint8_t> out(sizeof(b) + idBytes.size() + sizeof(pc) + sizeof(lc) + sizeof(vc));
    memcpy(out.data(), &b, sizeof(b));
    if (!idBytes.empty()) memcpy(out.data() + sizeof(b), idBytes.data(), idBytes.size());
    memcpy(out.data() + sizeof(b) + idBytes.size(), &pc, sizeof(pc));
    memcpy(out.data() + sizeof(b) + idBytes.size() + sizeof(pc), &lc, sizeof(lc));
    memcpy(out.data() + sizeof(b) + idBytes.size() + sizeof(pc) + sizeof(lc), &vc, sizeof(vc));

    bool ok = SaveFileData(saveFilePath().c_str(), out.data(), (int)out.size());
    if (ok) g.saveExists = true;
#if defined(PLATFORM_WEB)
    if (ok) webSaveSync();
#endif
    return ok;
}

bool loadGame() {
    int size = 0;
    unsigned char* data = LoadFileData(saveFilePath().c_str(), &size);
    if (!data) return false;

    SaveBlob b{};
    bool fromLegacy = false;
    bool worldRedrawn = false;
    // Complete id lists from the trailing section (v9+). When present and
    // valid they are authoritative; otherwise the blob's inline arrays are
    // used (v8 and older saves, or a damaged section — logged below).
    std::unordered_set<uint64_t> trailingChests, trailingMonsters;
    bool hasTrailingIds = false;
    struct CustomHeroMeta { char name[16]{}; int portrait = -1; int sprite = -1; };
    CustomHeroMeta customMeta[3]{};
    bool hasCustomParty = false;
    std::vector<std::string> loadedLog;
    int32_t variantInventory[IT_COUNT - IT_BASE_COUNT]{};
    bool hasVariantInventory = false;
    auto tryReadPartyChunk = [&](const uint8_t* p, std::size_t rem) {
        struct PartyChunk {
            char magic[4];
            uint32_t version;
            struct Entry {
                char name[16];
                int16_t portrait;
                int16_t sprite;
            } entries[3];
            uint32_t checksum;
        };
        if (!p || rem < sizeof(PartyChunk)) return;
        PartyChunk pc{};
        memcpy(&pc, p, sizeof(pc));
        if (memcmp(pc.magic, "PRTY", 4) != 0 || pc.version != 1u) return;
        if (apfa::saveIdsChecksum((const uint8_t*)&pc, offsetof(PartyChunk, checksum)) != pc.checksum)
            return;
        for (int i = 0; i < 3; i++) {
            pc.entries[i].name[15] = '\0';
            memcpy(customMeta[i].name, pc.entries[i].name, 16);
            customMeta[i].portrait = ((pc.entries[i].portrait % HERO_PORTRAIT_COUNT) + HERO_PORTRAIT_COUNT) % HERO_PORTRAIT_COUNT;
            customMeta[i].sprite   = ((pc.entries[i].sprite   % HERO_SPRITE_COUNT)   + HERO_SPRITE_COUNT)   % HERO_SPRITE_COUNT;
        }
        hasCustomParty = true;
        if (rem > sizeof(PartyChunk))
            apfa::saveLogDecode(p + sizeof(PartyChunk), rem - sizeof(PartyChunk), loadedLog);
        size_t offset = sizeof(PartyChunk) + sizeof(apfa::SaveLogChunk);
        if (rem >= offset + sizeof(VariantInventoryChunk)) {
            VariantInventoryChunk vc{};
            memcpy(&vc, p + offset, sizeof(vc));
            if (memcmp(vc.magic, "GEAR", 4) == 0 && vc.version == 1 &&
                vc.checksum == apfa::saveIdsChecksum((const uint8_t*)&vc, offsetof(VariantInventoryChunk, checksum))) {
                memcpy(variantInventory, vc.counts, sizeof(vc.counts));
                hasVariantInventory = true;
            }
        }
    };
    auto readHeaderVersion = [&]() -> uint32_t {
        if (size < 8) return 0;
        uint32_t m = 0, v = 0;
        memcpy(&m, data, 4);
        memcpy(&v, data + 4, 4);
        return (m == SAVE_MAGIC) ? v : 0;
    };
    uint32_t hdrVer = readHeaderVersion();
    if (size >= (int)sizeof(SaveBlob) && (hdrVer == SAVE_VERSION || hdrVer == SAVE_VERSION_V10)) {
        memcpy(&b, data, sizeof(b));
        const uint8_t* rest = data + sizeof(SaveBlob);
        std::size_t restSize = static_cast<std::size_t>(size) - sizeof(SaveBlob);
        if (restSize > 0) {
            std::size_t consumed = 0;
            if (apfa::saveIdsDeserialize(rest, restSize, trailingChests, trailingMonsters,
                                         &consumed)) {
                hasTrailingIds = true;
                if (restSize > consumed) {
                    tryReadPartyChunk(rest + consumed, restSize - consumed);
                }
            } else {
                TraceLog(LOG_ERROR, "save: id section is damaged; loading the inline "
                                    "id lists (first %d each) instead", SAVE_MAX_IDS);
            }
        }
        UnloadFileData(data);
        if (b.magic != SAVE_MAGIC || (b.version != SAVE_VERSION && b.version != SAVE_VERSION_V10) ||
            blobChecksum(b) != b.checksum || (hdrVer == SAVE_VERSION && !hasVariantInventory))
            return false;
    } else if (size >= (int)sizeof(SaveBlobV9) &&
               (hdrVer == SAVE_VERSION_V9 || hdrVer == SAVE_VERSION_PRE_IDS)) {
        SaveBlobV9 o;
        memcpy(&o, data, sizeof(o));
        const uint8_t* rest = data + sizeof(SaveBlobV9);
        std::size_t restSize = static_cast<std::size_t>(size) - sizeof(SaveBlobV9);
        if (o.version == SAVE_VERSION_V9 && restSize > 0) {
            std::size_t consumed = 0;
            if (apfa::saveIdsDeserialize(rest, restSize, trailingChests, trailingMonsters,
                                         &consumed)) {
                hasTrailingIds = true;
            }
        }
        UnloadFileData(data);
        if (o.magic != SAVE_MAGIC || blobChecksumOf(o) != o.checksum) return false;
        b.magic = SAVE_MAGIC; b.version = SAVE_VERSION;
        b.worldSeed = o.worldSeed; b.px = o.px; b.py = o.py; b.runTime = o.runTime;
        b.gil = o.gil; b.defeatedCount = o.defeatedCount; b.slimesSlain = o.slimesSlain;
        memcpy(b.inventory, o.inventory, sizeof(o.inventory));
        for (int i = 0; i < 3; i++) migrateLegacyHeroRow(b.heroes[i], o.heroes[i], false);
        for (int q = 0; q < QUEST_COUNT; q++) {
            b.questState[q] = o.questState[q];
            b.questProgress[q] = o.questProgress[q];
            b.questGoal[q] = o.questGoal[q];
        }
        b.flags = o.flags;
        b.openedChestCount = o.openedChestCount;
        memcpy(b.openedChests, o.openedChests, sizeof(b.openedChests));
        b.defeatedMonsterCount = o.defeatedMonsterCount;
        memcpy(b.defeatedMonsters, o.defeatedMonsters, sizeof(b.defeatedMonsters));
        b.savedMode = o.savedMode; b.townOwTx = o.townOwTx; b.townOwTy = o.townOwTy;
        b.owReturnX = o.owReturnX; b.owReturnY = o.owReturnY; b.onShip = o.onShip;
        b.checksum = blobChecksum(b);
    } else if (size == (int)sizeof(SaveBlobV5Full)) {
        SaveBlobV5Full o;
        memcpy(&o, data, sizeof(o));
        UnloadFileData(data);
        if (o.magic != SAVE_MAGIC || o.version != 5 || blobChecksumOf(o) != o.checksum)
            return false;
        fromLegacy = true;
        worldRedrawn = true;
        b.magic = SAVE_MAGIC; b.version = SAVE_VERSION;
        b.worldSeed = o.worldSeed; b.px = o.px; b.py = o.py; b.runTime = o.runTime;
        b.gil = o.gil; b.defeatedCount = o.defeatedCount; b.slimesSlain = o.slimesSlain;
        memcpy(b.inventory, o.inventory, sizeof(o.inventory));
        for (int i = 0; i < 3; i++) migrateLegacyHeroRow(b.heroes[i], o.heroes[i], false);
        for (int q = 0; q < QUEST_COUNT; q++) {
            b.questState[q] = o.questState[q];
            b.questProgress[q] = o.questProgress[q];
            b.questGoal[q] = o.questGoal[q];
        }
        b.flags = o.flags;
        b.openedChestCount = o.openedChestCount;
        memcpy(b.openedChests, o.openedChests, sizeof(b.openedChests));
        b.defeatedMonsterCount = o.defeatedMonsterCount;
        memcpy(b.defeatedMonsters, o.defeatedMonsters, sizeof(b.defeatedMonsters));
        b.savedMode = (int32_t)MODE_TOWN;
        b.townOwTx = 0; b.townOwTy = 0;
        b.owReturnX = 0.5f; b.owReturnY = 0.5f;
        b.onShip = 0;
        b.checksum = blobChecksum(b);
    } else if (size == (int)sizeof(SaveBlobV5)) {
        SaveBlobV5 o;
        memcpy(&o, data, sizeof(o));
        UnloadFileData(data);
        if (o.magic != SAVE_MAGIC || o.version != 5 || blobChecksumOf(o) != o.checksum)
            return false;
        fromLegacy = true;
        worldRedrawn = true;
        b.magic = SAVE_MAGIC; b.version = SAVE_VERSION;
        b.worldSeed = o.worldSeed; b.px = o.px; b.py = o.py; b.runTime = o.runTime;
        b.gil = o.gil; b.defeatedCount = o.defeatedCount; b.slimesSlain = o.slimesSlain;
        memcpy(b.inventory, o.inventory, sizeof(o.inventory));
        for (int i = 0; i < 3; i++) migrateLegacyHeroRow(b.heroes[i], o.heroes[i], false);
        for (int q = 0; q < 4; q++) {
            b.questState[q] = o.questState[q];
            b.questProgress[q] = o.questProgress[q];
            b.questGoal[q] = o.questGoal[q];
        }
        b.flags = o.flags;
        b.openedChestCount = o.openedChestCount;
        memcpy(b.openedChests, o.openedChests, sizeof(b.openedChests));
        b.defeatedMonsterCount = o.defeatedMonsterCount;
        memcpy(b.defeatedMonsters, o.defeatedMonsters, sizeof(b.defeatedMonsters));
        b.savedMode = (int32_t)MODE_TOWN;
        b.townOwTx = 0; b.townOwTy = 0;
        b.owReturnX = 0.5f; b.owReturnY = 0.5f;
        b.onShip = 0;
        b.checksum = blobChecksum(b);
    } else if (size == (int)sizeof(SaveBlobV4)) {

        SaveBlobV4 o;
        memcpy(&o, data, sizeof(o));
        UnloadFileData(data);
        if (o.magic != SAVE_MAGIC || o.version != 4 || blobChecksumOf(o) != o.checksum)
            return false;
        fromLegacy = true;
        worldRedrawn = true;
        b.magic = SAVE_MAGIC;
        b.version = SAVE_VERSION;
        b.worldSeed = o.worldSeed;
        b.px = o.px; b.py = o.py; b.runTime = o.runTime;
        b.gil = o.gil; b.defeatedCount = o.defeatedCount; b.slimesSlain = o.slimesSlain;
        for (int i = 0; i < 22; i++) {
            int mapped = migrateItemIdV4(i);
            if (mapped >= 0) b.inventory[mapped] = o.inventory[i];
        }
        for (int i = 0; i < 3; i++) {
            migrateLegacyHeroRow(b.heroes[i], o.heroes[i], true);
        }
        for (int q = 0; q < 3; q++) {
            b.questState[q] = o.questState[q];
            b.questProgress[q] = o.questProgress[q];
            b.questGoal[q] = o.questGoal[q];
        }
        b.questState[QUEST_DEEP] = QS_OFFERED;
        b.questProgress[QUEST_DEEP] = 0;
        b.questGoal[QUEST_DEEP] = 1;
        b.flags = o.flags;
        b.openedChestCount = o.openedChestCount;
        memcpy(b.openedChests, o.openedChests, sizeof(b.openedChests));
        b.defeatedMonsterCount = o.defeatedMonsterCount;
        memcpy(b.defeatedMonsters, o.defeatedMonsters, sizeof(b.defeatedMonsters));
        b.savedMode = (int32_t)MODE_TOWN;
        b.townOwTx = 0; b.townOwTy = 0;
        b.owReturnX = 0.5f; b.owReturnY = 0.5f;
        b.onShip = 0;
        b.checksum = blobChecksum(b);
    } else {
        UnloadFileData(data);
        return false;
    }

    g.eventLog = std::move(loadedLog);
    g.toasts.clear();
    g.worldSeed = b.worldSeed;
    g.px = b.px; g.py = b.py;
    g.runTime = b.runTime;
    g.gil = std::max(0, (int)b.gil);
    g.defeatedCount = std::max(0, (int)b.defeatedCount);
    g.slimesSlain = std::max(0, (int)b.slimesSlain);
    for (int i = 0; i < IT_BASE_COUNT; i++) g.inventory[i] = std::max(0, (int)b.inventory[i]);
    for (int i = IT_BASE_COUNT; i < IT_COUNT; i++) g.inventory[i] = std::max(0, (int)variantInventory[i - IT_BASE_COUNT]);
    for (int i = 0; i < 3; i++) {
        Hero& h = g.party[i];
        h.klass = std::max(0, std::min(KLASS_COUNT - 1, (int)b.heroes[i].klass));
        h.level = std::max(1, (int)b.heroes[i].level);
        h.xp = std::max(0, (int)b.heroes[i].xp);
        h.maxHp = std::max(1, (int)b.heroes[i].maxHp);
        h.maxMp = std::max(0, (int)b.heroes[i].maxMp);
        h.hp = std::max(0, std::min(h.maxHp, (int)b.heroes[i].hp));
        h.mp = std::max(0, std::min(h.maxMp, (int)b.heroes[i].mp));
        h.atk = std::max(1, (int)b.heroes[i].atk);
        h.def = std::max(1, (int)b.heroes[i].def);
        h.spd = std::max(1, (int)b.heroes[i].spd);
        h.mag = std::max(1, (int)b.heroes[i].mag);
        h.weapon = (b.heroes[i].weapon >= -1 && b.heroes[i].weapon < IT_COUNT) ? b.heroes[i].weapon : -1;
        h.shield = (b.heroes[i].shield >= -1 && b.heroes[i].shield < IT_COUNT) ? b.heroes[i].shield : -1;
        h.armor = (b.heroes[i].armor >= -1 && b.heroes[i].armor < IT_COUNT) ? b.heroes[i].armor : -1;
        h.accessory = (b.heroes[i].accessory >= -1 && b.heroes[i].accessory < IT_COUNT) ? b.heroes[i].accessory : -1;
        h.ko = b.heroes[i].ko != 0 || h.hp == 0;
        h.row = (b.heroes[i].row != 0) ? 1 : 0;
        h.poisoned = b.heroes[i].poisoned != 0;
        h.speedActions = 0;
        if (hasCustomParty) {
            setHeroName(h, customMeta[i].name[0] ? customMeta[i].name : heroName(h.klass));
            h.portrait = customMeta[i].portrait;
            h.sprite   = customMeta[i].sprite;
        } else {
            setHeroName(h, heroName(h.klass));
            int defApp = defaultHeroAppearance(h.klass);
            h.portrait = defApp;
            h.sprite   = defApp;
        }
    }
    for (int q = 0; q < QUEST_COUNT; q++) {
        g.quests[q].state = std::max(0, std::min((int)QS_DONE, (int)b.questState[q]));
        g.quests[q].progress = std::max(0, (int)b.questProgress[q]);
        g.quests[q].goal = std::max(0, (int)b.questGoal[q]);
    }
    g.quests[QUEST_SLIMES].goal = 6;
    g.quests[QUEST_LOCKET].goal = 1;
    g.quests[QUEST_CROWN].goal = 1;
    g.quests[QUEST_DEEP].goal = 1;
    g.quests[QUEST_TIDE].goal = TIDE_ISLANDS;
    if (g.quests[QUEST_TIDE].state == QS_UNKNOWN) {   // a save older than the water
        g.quests[QUEST_TIDE].state = QS_OFFERED;
        g.quests[QUEST_TIDE].progress = std::min(g.tideFound, TIDE_ISLANDS);
    }

    g.bossDefeated     = (b.flags & (1u << 0)) != 0;
    g.locketFound      = (b.flags & (1u << 1)) != 0;
    g.towerChestOpened = (b.flags & (1u << 2)) != 0;
    g.startVillageSeen = (b.flags & (1u << 3)) != 0;
    g.musicOn          = (b.flags & (1u << 4)) != 0;
    g.waitBattle       = (b.flags & (1u << 5)) != 0;
    g.crtOn            = (b.flags & (1u << 17)) == 0;
    g.hasBoat          = (b.flags & (1u << 7)) != 0;
    g.tideFound        = std::max(0, std::min(TIDE_ISLANDS, (int)((b.flags >> 8) & 3u)));
    if (b.flags & (1u << 18)) {
        g.tideMask = (int)((b.flags >> 14) & 0x7u);
    } else {
        g.tideMask = (1 << g.tideFound) - 1;
    }
    if (b.flags & (1u << 22)) {
        g.partyMask    = (uint8_t)(((b.flags >> 19) & 0x7u) | 0x1u);
        g.prologueSeen = (b.flags & (1u << 23)) != 0;
    } else {
        // Older saves predate Act 1 crew recruitment: keep all 3 heroes active.
        g.partyMask    = 0x7u;
        g.prologueSeen = true;
    }
    if (b.flags & (1u << 30)) {
        g.tutorialMask = (uint8_t)((b.flags >> 24) & TUT_ALL);
    } else {
        // Saves predating the custom-party tutorial treat one-time tips as seen.
        g.tutorialMask = g.prologueSeen ? (uint8_t)TUT_ALL : 0u;
    }
    g.travelMap        = false;
    g.travelContext    = -1;
    g.hasWaystone      = (b.flags & (1u << 10)) != 0;
    g.frontierGuardian = (b.flags & (1u << 11)) != 0;
    g.legacyFarPass    = (b.flags & (1u << 13)) != 0;
    g.loreErrandLamp    = (b.flags & (1u << 6)) != 0;
    g.loreErrandLantern = (b.flags & (1u << 31)) != 0;
    if (!(b.flags & (1u << 12))) {
        float oldDist = hypotf(g.px, g.py);
        int oldCountry = (oldDist > 320.0f) ? 2 : (oldDist > 140.0f ? 1 : 0);
        if (oldCountry >= 1 || g.bossDefeated || itemCount(IT_STAR_METAL) > 0 ||
            g.quests[QUEST_DEEP].progress > 0 || g.quests[QUEST_DEEP].state == QS_DONE)
            g.hasWaystone = true;
        if (oldCountry >= 2 && !g.bossDefeated) g.legacyFarPass = true;
    }

    if (hasTrailingIds) {
        g.openedChests = trailingChests;
        g.defeatedMonsters = trailingMonsters;
    } else {
        g.openedChests.clear();
        int oc = std::max(0, std::min(SAVE_MAX_IDS, (int)b.openedChestCount));
        for (int i = 0; i < oc; i++) g.openedChests.insert(b.openedChests[i]);

        g.defeatedMonsters.clear();
        int dm = std::max(0, std::min(SAVE_MAX_IDS, (int)b.defeatedMonsterCount));
        for (int i = 0; i < dm; i++) g.defeatedMonsters.insert(b.defeatedMonsters[i]);
    }

    townResetRuntime();
    dungeonResetRuntime();
    g.villageLoaded = false;
    g.villageKey = ~0ull;
    g.npcKey = ~0ull;
    g.npcs.clear();
    clearWalkTargets();
    g.encounterGrace = 3.0f;
    g.stepDist = 0.0f;
    worldInit(g.worldSeed);

    g.owReturnX = b.owReturnX;
    g.owReturnY = b.owReturnY;
    g.currentTownOwTx = b.townOwTx;
    g.currentTownOwTy = b.townOwTy;
    g.onShip = (b.onShip != 0) && g.hasBoat;
    g.owSiteDebounce = 0.85f;
    g.owLastSiteTx = (int)floorf(g.px);
    g.owLastSiteTy = (int)floorf(g.py);

    if (worldRedrawn) {
        b.savedMode = (int32_t)MODE_OVERWORLD;
        g.px = 0.5f;
        g.py = 1.5f;
        g.owReturnX = 0.5f;
        g.owReturnY = 0.5f;
        g.currentTownOwTx = 0;
        g.currentTownOwTy = 0;
        g.onShip = false;
        g.owLastSiteTx = INT_MIN;
        g.owLastSiteTy = INT_MIN;
        g.owSiteDebounce = 0.85f;
        pushToast("The world has been redrawn. You wake by Elmswick.");
    }

    if (!worldRedrawn && (fromLegacy || b.savedMode == (int32_t)MODE_TOWN)) {
        townRebuildRuntime(g.currentTownOwTx, g.currentTownOwTy);
        const apfa::TownDef* td = townCurrent();
        if (fromLegacy || !td || !apfa::townCellWalkable(*td, (int)floorf(g.px), (int)floorf(g.py))) {
            if (td) { g.px = (float)td->spawnTx + 0.5f; g.py = (float)td->spawnTy + 0.5f; }
        }
        g.mode = MODE_TOWN;
    } else {
        g.mode = MODE_OVERWORLD;
        auto cell = apfa::owSampleTile(g.worldSeed, (int)floorf(g.px), (int)floorf(g.py));
        bool ok = g.onShip ? apfa::owIsSailable(cell.kind) : apfa::owIsWalkableOnFoot(cell.kind);
        if (!ok) {
            g.px = 0.5f; g.py = 1.5f; g.onShip = false;
        }
        overworldSnapCamera();
    }
    return true;
}

void newGameState(uint32_t seed) {
    g.eventLog.clear();
    g.toasts.clear();
    g.worldSeed = seed;
    townResetRuntime();
    dungeonResetRuntime();
    worldInit(g.worldSeed);
    atlasResetRegion();
    cinemaClear();
    g.px = 0.5f; g.py = 1.5f;
    g.owReturnX = 0.5f; g.owReturnY = 0.5f;
    g.currentTownOwTx = 0; g.currentTownOwTy = 0;
    g.onShip = false;
    g.owSiteDebounce = 0.0f;
    g.owLastSiteTx = INT_MIN; g.owLastSiteTy = INT_MIN;
    g.facing = 0;
    g.sideFlip = false;
    g.runTime = 0;
    g.gil = 80;
    g.defeatedCount = 0;
    g.slimesSlain = 0;
    memset(g.inventory, 0, sizeof(g.inventory));
    g.inventory[IT_POTION] = 4;
    g.inventory[IT_ETHER] = 1;
    g.inventory[IT_ANTIDOTE] = 1;
    g.inventory[IT_PHOENIX] = 1;
    g.party[0] = makeStarterHero(KLASS_KNIGHT, "Aldric", defaultHeroAppearance(KLASS_KNIGHT), defaultHeroAppearance(KLASS_KNIGHT));
    g.party[1] = makeStarterHero(KLASS_MAGE,   "Iris",   defaultHeroAppearance(KLASS_MAGE),   defaultHeroAppearance(KLASS_MAGE));
    g.party[2] = makeStarterHero(KLASS_CLERIC, "Pip",    defaultHeroAppearance(KLASS_CLERIC), defaultHeroAppearance(KLASS_CLERIC));
    g.partyMask = 0x7u;            // Full 3-hero party created Wizardry-style on New Game
    g.prologueSeen = false;
    g.tutorialMask = 0;
    g.loreErrandLamp = false;
    g.loreErrandLantern = false;
    for (int q = 0; q < QUEST_COUNT; q++) { g.quests[q] = Quest{}; }
    g.quests[QUEST_SLIMES] = { QS_OFFERED, 0, 6 };
    g.quests[QUEST_LOCKET] = { QS_OFFERED, 0, 1 };
    g.quests[QUEST_CROWN]  = { QS_OFFERED, 0, 1 };
    g.quests[QUEST_DEEP]   = { QS_OFFERED, 0, 1 };
    g.quests[QUEST_TIDE] = { QS_OFFERED, 0, TIDE_ISLANDS };

    g.defeatedMonsters.clear();
    g.openedChests.clear();
    g.villageLoaded = false;
    g.villageKey = ~0ull;
    g.npcKey = ~0ull;
    g.npcs.clear();
    clearWalkTargets();
    g.encounterGrace = 4.0f;
    g.stepCounter = 0;
    g.stepDist = 0.0f;
    g.bossDefeated = false;
    g.locketFound = false;
    g.towerChestOpened = false;
    g.hasWaystone = false;
    g.frontierGuardian = false;
    g.legacyFarPass = false;
    g.travelMap = false;
    g.travelContext = -1;
    g.startVillageSeen = false;
    g.hasBoat = false;
    g.tideFound = 0;
    g.tideMask = 0;
    g.menuPage = 0;
    g.journalTab = 0;
    g.menuReturn = MODE_OVERWORLD;
    g.battleReturn = MODE_OVERWORLD;
    g.shopForge = false;
    g.introT = 0;
}

void startNewAdventureWithParty(const Hero customParty[3]) {
    uint32_t seed = (uint32_t)time(nullptr) * 2654435761u + (uint32_t)GetRandomValue(1, 99999) + 1u;
    newGameState(seed);
    if (customParty) {
        for (int i = 0; i < 3; ++i) {
            const Hero& src = customParty[i];
            const char* nm = (src.name[0] != '\0') ? src.name : heroName(src.klass);
            g.party[i] = makeStarterHero(src.klass, nm, src.portrait, src.sprite);
        }
    }
    g.partyMask = 0x7u;
    g.mode = MODE_INTRO;
    g.introT = 0;
    g.fade = 1.0f;
    g.fadeDir = -1;
}

void startNewAdventure() {
    startNewAdventureWithParty(nullptr);
}
