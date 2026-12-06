// town.hpp — runtime bounded Lufia II-style town mode (MODE_TOWN).
#pragma once

#include "overworld_gen.hpp"
#include "town_gen.hpp"

void townEnter(const apfa::OwSiteInfo& site, int enterDir = 2);
const apfa::TownDef* townCurrent();

// Read-only live NPC snapshot for renderers (e.g. the 3D town prototype).
struct TownNpcSnapshot {
    float x = 0.0f, y = 0.0f;   // tile units (tile centre)
    int facing = 0;             // 0=down, 1=up, 2=side
    bool flip = false;
    bool moving = false;
    float animT = 0.0f;
    int sprite = 0;             // index into g.assets.npc[]
    int heroKlass = -1;         // >=0 draws heroWalk[heroKlass] instead
};
// Copies up to `capacity` live NPC snapshots into `out`; returns the count written.
int townNpcSnapshots(TownNpcSnapshot* out, int capacity);
