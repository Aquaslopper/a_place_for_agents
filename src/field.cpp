// field.cpp — deterministic hashing, biome & ocean encounter tables, and zone level scaling.
#include "game.hpp"
#include "world.hpp"
#include "overworld_gen.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// ================================================================ hashing
uint32_t hash2i(int x, int y, uint32_t seed) {
    uint32_t h = seed
        ^ (uint32_t)x * 2654435761u
        ^ (uint32_t)y * 2246822519u
        ^ ((uint32_t)x * 374761393u + (uint32_t)y * 668265263u) * 3266489917u;
    h ^= h >> 16; h *= 0x7feb352dU; h ^= h >> 15; h *= 0x846ca68bU; h ^= h >> 16;
    return h;
}

float hashf(int x, int y, uint32_t seed) {
    return (float)hash2i(x, y, seed) / 4294967295.0f;
}

// ================================================================ encounters
static EnemyKind rollEnemyForBiome(Biome biome, int saltX, int saltY, int zoneLevel) {
    // Tiered encounter roster across all unified OpenRTP overworld species:
    //   starter  (Lv 1-3): T1 foes (plus light early variety)
    //   mid      (Lv 4-6): T2 foes
    //   frontier (Lv 7-11): T3-T4 foes
    //   far      (Lv 12+): T4-T5 foes
    // (Mimics are dungeon-only; Slime King is boss-only; Gilded Slime is a rare spawn.)
    static const EnemyKind starter[BI_COUNT][6] = {
        { EN_SLIME, EN_HOUND, EN_RAM, EN_PIXIE, EN_GOBLIN, EN_IMP },            // MEADOW
        { EN_PIXIE, EN_SLIME, EN_LYNX, EN_IMP, EN_GOBLIN, EN_HOUND },           // FOREST
        { EN_SLIME, EN_LYNX, EN_PIXIE, EN_IMP, EN_GOBLIN, EN_RAM },             // AMBER
        { EN_BOG_SLIME, EN_SLIME, EN_CULTIST, EN_PIXIE, EN_FROST_SLIME, EN_GOBLIN }, // FEN
        { EN_IMP, EN_HOUND, EN_RAM, EN_CULTIST, EN_GOBLIN, EN_LYNX },           // HEATH
        { EN_FROST_SLIME, EN_FROST_SLIME, EN_RAM, EN_LYNX, EN_HOUND, EN_CULTIST },   // FROST
        { EN_IMP, EN_HOUND, EN_GOBLIN, EN_LYNX, EN_CULTIST, EN_SLIME },         // DUNES
    };
    static const EnemyKind mid[BI_COUNT][6] = {
        { EN_WOLF, EN_BANDIT, EN_AUROCHS, EN_MUSTANG, EN_RONIN, EN_JESTER },    // MEADOW
        { EN_WOLF, EN_FAERIE, EN_ZOMBIE, EN_COCKATRICE, EN_MONK, EN_BANDIT },   // FOREST
        { EN_COCKATRICE, EN_FAERIE, EN_MUSTANG, EN_RONIN, EN_BANDIT, EN_JESTER }, // AMBER
        { EN_ZOMBIE, EN_WISP, EN_SKELETON, EN_JESTER, EN_COCKATRICE, EN_MONK }, // FEN
        { EN_BANDIT, EN_AUROCHS, EN_SKELETON, EN_RONIN, EN_MONK, EN_WOLF },     // HEATH
        { EN_WOLF, EN_WISP, EN_AUROCHS, EN_MONK, EN_SKELETON, EN_FAERIE },      // FROST
        { EN_CINDER_IMP, EN_COCKATRICE, EN_MUSTANG, EN_RONIN, EN_BANDIT, EN_SKELETON }, // DUNES
    };
    static const EnemyKind frontier[BI_COUNT][6] = {
        { EN_ORC, EN_LION, EN_HARPY, EN_BAMBOO_RONIN, EN_COBALT_KNIGHT, EN_NIGHT_RIDER }, // MEADOW
        { EN_SHADOW_WOLF, EN_TIGER, EN_KUNOICHI, EN_WARLOCK, EN_WYVERN, EN_REAPER },      // FOREST
        { EN_TIGER, EN_LION, EN_HARPY, EN_BAMBOO_RONIN, EN_SAMURAI, EN_WYVERN },          // AMBER
        { EN_GHOST, EN_BLOOD_OOZE, EN_WARLOCK, EN_SHADE, EN_NAGA, EN_SERPENT },           // FEN
        { EN_ORC, EN_BURROWER, EN_KUNOICHI, EN_REAPER, EN_GOLEM, EN_BONE_KNIGHT },        // HEATH
        { EN_SHADOW_WOLF, EN_GHOST, EN_SHADE, EN_COBALT_KNIGHT, EN_GOLEM, EN_REAPER },    // FROST
        { EN_BURROWER, EN_CHIEFTAIN, EN_LION, EN_SHINOBI, EN_SAMURAI, EN_GOLEM },         // DUNES
    };
    static const EnemyKind far[BI_COUNT][5] = {
        { EN_COBALT_KNIGHT, EN_NIGHT_RIDER, EN_DREAD_KNIGHT, EN_SERAPH, EN_VAMPIRE },     // MEADOW
        { EN_WYVERN, EN_SHINOBI, EN_VAMPIRE, EN_DEATH_FIEND, EN_ARCHFIEND },              // FOREST
        { EN_SAMURAI, EN_DRAKE, EN_SERAPH, EN_FLAME_DRAGON, EN_ARCHFIEND },               // AMBER
        { EN_NAGA, EN_BONE_KNIGHT, EN_BLOOD_FIEND, EN_VAMPIRE, EN_DEATH_FIEND },          // FEN
        { EN_DREAD_KNIGHT, EN_NIGHTMARE, EN_BLOOD_FIEND, EN_DEATH_FIEND, EN_DEMON_LORD }, // HEATH
        { EN_DRAKE, EN_FROST_GOLEM, EN_NIGHTMARE, EN_SERAPH, EN_DEMON_LORD },             // FROST
        { EN_DRAKE, EN_MAGMA_GOLEM, EN_NIGHTMARE, EN_FLAME_DRAGON, EN_DEMON_LORD },       // DUNES
    };
    int bi = std::max(0, std::min((int)BI_COUNT - 1, (int)biome));
    uint32_t h = hash2i(saltX, saltY, g.worldSeed ^ 0xbad1ceu);
    // Rare golden treasure slime encounter in mid/high zones!
    if (zoneLevel >= 5 && (h % 64u) == 7u) return EN_GOLD_SLIME;
    EnemyKind kind;
    if (zoneLevel >= 12) kind = (h % 4u == 0u) ? frontier[bi][(h >> 8) % 6] : far[bi][(h >> 8) % 5];
    else if (zoneLevel >= 7) kind = (h % 4u == 0u) ? mid[bi][(h >> 8) % 6] : frontier[bi][(h >> 8) % 6];
    else if (zoneLevel >= 4) kind = (h % 4u == 0u) ? starter[bi][(h >> 8) % 6] : mid[bi][(h >> 8) % 6];
    else kind = starter[bi][(h >> 8) % 6];
    // Canon creatures ride the shore/biome tables above: Thornwolves hold
    // both Thornwoods, Ember Imps leak in the heath/dunes, Mire Lurkers
    // wait in the fen, and Stonebacks rootle the meadow farmland.
    if (saltX < 0) { // Erathor west
        if (biome == BI_FOREST && (kind == EN_WOLF || kind == EN_HOUND)) kind = EN_SHADOW_WOLF;
        else if (biome == BI_FEN && kind == EN_BOG_SLIME && zoneLevel >= 4) kind = EN_NAGA;
        else if (biome == BI_MEADOW && kind == EN_MUSTANG) kind = EN_AUROCHS;
    } else if (saltX >= 30 || saltY >= 30) { // Alderich east/south
        if (biome == BI_FOREST && kind == EN_WOLF) kind = EN_SHADOW_WOLF; // the grey wind's wolves
        else if (biome == BI_FEN && kind == EN_ZOMBIE) kind = EN_GHOST;   // the west-going dead
        else if (biome == BI_HEATH && kind == EN_GOBLIN) kind = EN_ORC;   // grey-crown hobgoblins, twice-weighed spearheads
        else if (biome == BI_FROST && kind == EN_CINDER_IMP) kind = EN_IMP;
    }
    return kind;
}

EnemyKind rollBiomeEnemy(int tx, int ty, int zoneLevel) {
    Biome biome = worldSurveyTerrain(tx, ty).biome;
    return rollEnemyForBiome(biome, tx, ty, zoneLevel);
}

std::vector<EnemyKind> buildEncounterGroup(EnemyKind primary, int tx, int ty, int zoneLevel) {
    std::vector<EnemyKind> group;
    group.push_back(primary);
    Biome biome = worldSurveyTerrain(tx, ty).biome;
    uint32_t h = hash2i(tx + g.stepCounter, ty + g.defeatedCount, g.worldSeed ^ 0x51a9u);
    int extraChance = (zoneLevel <= 1) ? 35 : (zoneLevel <= 3 ? 55 : 70);
    if ((int)(h % 100) < extraChance) {
        EnemyKind second = ((h >> 8) % 2 == 0) ? primary : rollEnemyForBiome(biome, tx + 3, ty - 2, zoneLevel);
        group.push_back(second);
        if (zoneLevel >= 4 && (int)((h >> 16) % 100) < 35) {
            group.push_back(rollEnemyForBiome(biome, tx - 2, ty + 5, zoneLevel));
        }
    }
    return group;
}

EnemyKind rollSeaEnemy(int tx, int ty, int zoneLevel) {
    static const EnemyKind coastal[4] = { EN_FROST_SLIME, EN_BOG_SLIME, EN_WISP, EN_HARPY };
    static const EnemyKind midSea[4]  = { EN_HARPY, EN_GHOST, EN_NAGA, EN_SERPENT };
    static const EnemyKind deepSea[4] = { EN_SERPENT, EN_NAGA, EN_WYVERN, EN_DRAKE };
    uint32_t h = hash2i(tx + g.stepCounter * 5, ty - g.defeatedCount * 3, g.worldSeed ^ 0x5ea9u);
    // Tide Serpents ask their question rarely, mostly on the western sea.
    if (tx < 0 && zoneLevel >= 4 && (h % 9u) == 0u) return EN_DRAKE;
    if (zoneLevel >= 8) return deepSea[(h >> 8) & 3u];
    if (zoneLevel >= 4) return midSea[(h >> 8) & 3u];
    return coastal[(h >> 8) & 3u];
}

std::vector<EnemyKind> buildSeaEncounterGroup(EnemyKind primary, int tx, int ty, int zoneLevel) {
    std::vector<EnemyKind> group;
    group.push_back(primary);
    uint32_t h = hash2i(tx + g.stepCounter * 7, ty + g.defeatedCount, g.worldSeed ^ 0x5ea7u);
    int extraChance = (zoneLevel <= 2) ? 30 : (zoneLevel <= 5 ? 50 : 65);
    if ((int)(h % 100u) < extraChance) {
        group.push_back(((h >> 8) & 1u) ? primary : rollSeaEnemy(tx + 3, ty - 2, zoneLevel));
    }
    return group;
}

int zoneLevelAt(float x, float y) {
    int tx = (int)floorf(x), ty = (int)floorf(y);
    float dist = sqrtf(x * x + y * y);
    int tier = apfa::owDangerTier(tx, ty);
    int zl = std::max(1 + (int)(dist / 85.0f), tier * 2 - 1);
    int avg = partyLevel();
    int partyNudge = std::min(4, (avg - 1) / 4);
    return std::max(1, std::min(zl + partyNudge, 20));
}
