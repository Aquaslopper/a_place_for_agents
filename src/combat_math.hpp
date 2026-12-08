// combat_math.hpp — combat formulas shared by the side-view battle and the
// seamless on-map dungeon combat. Extracted from src/battle.cpp so weapon
// stats, elemental A–E ranks, crit chances and poison ticks stay identical.
#pragma once

#include "game.hpp"
#include <string>

// Physical strike. `defenderBackRow` applies the old back-row mitigation;
// the on-map combat passes false because rank replaces Hero::row there.
int physicalDamage(int atk, int def, bool defenderBackRow, bool defending, bool& crit,
                   int critChance = 10, float elemMult = 1.0f);

// RM2k3 spirit-defended magic formula with A-E attribute rank multiplier.
int magicDamage(int mag, int power, int targetSpirit, float elemMult = 1.0f);

// Flat slot bonuses apply to the action, not the hero's permanent stats.
inline int slotPhysicalBonus(int slot, const Hero& h) {
    return (slot == 0 || (slot == 1 &&
            (itemBaseId(h.weapon) == IT_HUNTER_BOW || itemBaseId(h.weapon) == IT_ELVEN_BOW))) ? 3 : 0;
}
inline int slotMagicBonus(int slot) { return slot == 2 ? 3 : 0; }

int heroSpirit(const Hero& h);

// Effect-sheet selection shared by both combat presentations.
int   spellPvfx(const SpellDef& sp);          // FxPvfx, as int to keep this header lean
int   enemyPvfx(const EnemyActionDef& act);   // FxPvfx
Color schoolGlowColor(int school);
std::string weaknessTag(int weakMask);        // "WK:FIR/HLY" style foe tag

// A refreshed buff starts anew after this action; only an already-active buff
// can make the current action free. Call after a successful action.
inline bool advanceSpeedBuff(int before, int& remaining, bool refreshed) {
    if (before > 0 && !refreshed) --remaining;
    return before == 2;
}
