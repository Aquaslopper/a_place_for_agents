#include "combat_math.hpp"
#include <cassert>

int main() {
    int turns = 2;
    assert(advanceSpeedBuff(2, turns, false));
    assert(turns == 1);
    assert(!advanceSpeedBuff(1, turns, false));
    assert(turns == 0);
    assert(!advanceSpeedBuff(0, turns, false));
    assert(turns == 0);
    turns = 2; // self-refresh while the previous buff is active
    assert(advanceSpeedBuff(2, turns, true));
    assert(turns == 2);
    turns = 2; // newly applied during this action
    assert(!advanceSpeedBuff(0, turns, true));
    assert(turns == 2);
}
