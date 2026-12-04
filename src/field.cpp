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
    // Tiered encounter roster spanning all 40 OpenRTP species:
    //   starter  (Lv 1-3): T1-T2 foes
    //   mid      (Lv 4-6): T2-T3 foes
    //   frontier (Lv 7-10): T3-T4 foes
    //   far      (Lv 11+): T4-T5 foes
    static const EnemyKind starter[BI_COUNT][6] = {
        { EN_SLIME, EN_SLIME, EN_BAT, EN_IMP, EN_GOBLIN, EN_WOLF },           // MEADOW
        { EN_BAT, EN_SLIME, EN_IMP, EN_FAERIE, EN_GOBLIN, EN_WOLF },          // FOREST
        { EN_SLIME, EN_HORNET, EN_FAERIE, EN_WOLF, EN_GOBLIN, EN_IMP },       // AMBER
        { EN_SLIME, EN_WISP, EN_BAT, EN_ZOMBIE, EN_FROST_SLIME, EN_GOBLIN },  // FEN
        { EN_IMP, EN_BAT, EN_WOLF, EN_BANDIT, EN_GOBLIN, EN_PORCUPINE },      // HEATH
        { EN_FROST_SLIME, EN_FROST_SLIME, EN_WISP, EN_WOLF, EN_BAT, EN_IMP }, // FROST
        { EN_IMP, EN_HORNET, EN_CINDER_IMP, EN_BAT, EN_GOBLIN, EN_BANDIT },   // DUNES
    };
    static const EnemyKind mid[BI_COUNT][5] = {
        { EN_GOBLIN, EN_BANDIT, EN_WOLF, EN_PORCUPINE, EN_ORC },              // MEADOW
        { EN_WOLF, EN_FAERIE, EN_ZOMBIE, EN_SHADOW_WOLF, EN_TIGER },          // FOREST
        { EN_HORNET, EN_PORCUPINE, EN_HARPY, EN_TIGER, EN_BANDIT },           // AMBER
        { EN_ZOMBIE, EN_WISP, EN_GHOST, EN_BLOOD_OOZE, EN_SKELETON },         // FEN
        { EN_BANDIT, EN_ORC, EN_BURROWER, EN_SKELETON, EN_HARPY },            // HEATH
        { EN_FROST_SLIME, EN_WOLF, EN_SHADOW_WOLF, EN_GHOST, EN_TIGER },      // FROST
        { EN_CINDER_IMP, EN_PORCUPINE, EN_BURROWER, EN_ORC, EN_HARPY },       // DUNES
    };
    static const EnemyKind frontier[BI_COUNT][5] = {
        { EN_ORC, EN_TIGER, EN_HARPY, EN_NIGHT_RIDER, EN_WYVERN },            // MEADOW
        { EN_SHADOW_WOLF, EN_REAPER, EN_SHADE, EN_WYVERN, EN_SERPENT },       // FOREST
        { EN_TIGER, EN_HARPY, EN_SERPENT, EN_WYVERN, EN_DRAKE },              // AMBER
        { EN_BLOOD_OOZE, EN_SHADE, EN_NAGA, EN_SERPENT, EN_BONE_KNIGHT },     // FEN
        { EN_ORC, EN_REAPER, EN_GOLEM, EN_BONE_KNIGHT, EN_DREAD_KNIGHT },     // HEATH
        { EN_SHADOW_WOLF, EN_SHADE, EN_REAPER, EN_GOLEM, EN_DRAKE },          // FROST
        { EN_BURROWER, EN_NAGA, EN_SERPENT, EN_DRAKE, EN_GOLEM },             // DUNES
    };
    static const EnemyKind far[BI_COUNT][4] = {
        { EN_WYVERN, EN_NIGHT_RIDER, EN_DREAD_KNIGHT, EN_VAMPIRE },           // MEADOW
        { EN_WYVERN, EN_VAMPIRE, EN_DEATH_FIEND, EN_ARCHFIEND },              // FOREST
        { EN_DRAKE, EN_WYVERN, EN_FLAME_DRAGON, EN_ARCHFIEND },               // AMBER
        { EN_NAGA, EN_BONE_KNIGHT, EN_VAMPIRE, EN_DEATH_FIEND },              // FEN
        { EN_DREAD_KNIGHT, EN_BONE_KNIGHT, EN_DEATH_FIEND, EN_DEMON_LORD },   // HEATH
        { EN_DRAKE, EN_FROST_GOLEM, EN_VAMPIRE, EN_DEMON_LORD },              // FROST
        { EN_DRAKE, EN_MAGMA_GOLEM, EN_FLAME_DRAGON, EN_DEMON_LORD },         // DUNES
    };
    int bi = std::max(0, std::min((int)BI_COUNT - 1, (int)biome));
    uint32_t h = hash2i(saltX, saltY, g.worldSeed ^ 0xbad1ceu);
    // Rare golden treasure slime encounter in mid/high zones!
    if (zoneLevel >= 5 && (h % 64u) == 7u) return EN_GOLD_SLIME;
    if (zoneLevel >= 12) return (h % 4u == 0u) ? frontier[bi][(h >> 8) % 5] : far[bi][(h >> 8) % 4];
    if (zoneLevel >= 7)  return (h % 4u == 0u) ? mid[bi][(h >> 8) % 5] : frontier[bi][(h >> 8) % 5];
    if (zoneLevel >= 4)  return (h % 4u == 0u) ? starter[bi][(h >> 8) % 6] : mid[bi][(h >> 8) % 5];
    return starter[bi][(h >> 8) % 6];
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
    static const EnemyKind coastal[4] = { EN_FROST_SLIME, EN_WISP, EN_SERPENT, EN_NAGA };
    static const EnemyKind midSea[4]  = { EN_SERPENT, EN_NAGA, EN_SERPENT, EN_WISP };
    static const EnemyKind deepSea[4] = { EN_SERPENT, EN_NAGA, EN_DRAKE, EN_NAGA };
    uint32_t h = hash2i(tx + g.stepCounter * 5, ty - g.defeatedCount * 3, g.worldSeed ^ 0x5ea9u);
    if (zoneLevel >= 6) return deepSea[(h >> 8) & 3u];
    if (zoneLevel >= 3) return midSea[(h >> 8) & 3u];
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
