// combat_math.cpp — the damage maths, effect-sheet picks and foe tags used by
// both the side-view battle (battle.cpp) and the seamless dungeon combat.
#include "combat_math.hpp"

int physicalDamage(int atk, int def, bool defenderBackRow, bool defending, bool& crit,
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
int magicDamage(int mag, int power, int targetSpirit, float elemMult) {
    float r = 0.90f + hashf(GetRandomValue(0, 9999), (int)(g.totalTime * 100), 23u) * 0.20f;
    float base = std::max(2.0f, (power + mag * 1.50f) - targetSpirit * 0.72f);
    base *= elemMult;
    return std::max(1, (int)roundf(base * r));
}

int heroSpirit(const Hero& h) {
    return (int)roundf(heroMag(h) * 0.65f + heroDef(h) * 0.35f);
}

int spellPvfx(const SpellDef& sp) {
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
int enemyPvfx(const EnemyActionDef& act) {
    const bool aoe = (act.flags & EAF_AOE) != 0;
    switch (act.school) {
        case SCH_FIRE:  return aoe ? FXPV_EXPLOSIONS_FIRE_NOVA : FXPV_FIRE_FIREBALL_IMPACT;
        case SCH_STORM: return aoe ? FXPV_LIGHTNING_CHAIN_LIGHTNING : FXPV_LIGHTNING_STATIC_BURST;
        case SCH_HOLY:  return FXPV_HOLY_HOLY_SMITE;
        default:        return aoe ? FXPV_WIND_WIND_GUST : FXPV_IMPACTS_HIT_SPARK;
    }
}

Color schoolGlowColor(int school) {
    switch (school) {
        case SCH_FIRE:  return Color{ 255, 148, 64, 255 };
        case SCH_STORM: return Color{ 140, 200, 255, 255 };
        case SCH_HOLY:  return Color{ 255, 236, 150, 255 };
        default:        return Color{ 226, 226, 236, 255 };
    }
}

std::string weaknessTag(int weakMask) {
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
