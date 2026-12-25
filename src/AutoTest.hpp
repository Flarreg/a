#pragma once
#include <Geode/Geode.hpp>

// Plays through the level by itself in practice mode, placing checkpoints and dying where Auto steps says.
// Macro mode uses it to enter a code, then restarts for the player's macro.
namespace memleak {
    extern bool g_allowDeath;  // a death the Auto test wants, which noclip must let through

    void startAutoTest();                      // a level was opened
    void restartAutoTest(GJBaseGameLayer* l);  // start the steps over if this is a full restart
    void autoTestStep(GJBaseGameLayer* l, float dt, int flags);
    void macroStep(GJBaseGameLayer* l);
}
