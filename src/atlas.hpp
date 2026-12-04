// atlas.hpp — Survey journal map drawn inside the Quests menu.
#pragma once

#include "game.hpp"

// Reset the region banner when starting or loading an adventure.
void atlasResetRegion();

// Draw the Survey map of the active overworld around the party inside the menu frame.
void atlasJournalDraw(float ox, float oy);
