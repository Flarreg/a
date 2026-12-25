#pragma once
#include <Geode/Geode.hpp>

// Makes a noclip run behave like the level's real path, where the player goes 3x speed into the planets:
// - Portal assist holds the player at a speed portal's height, so the game takes the portal by itself.
// - Speed override sets the speed directly at a chosen x.
// - Freeze test fires the level's own "stop the orbit" group at a chosen x.
namespace memleak {
    void startRealPath();                      // a level was opened
    void restartRealPath(GJBaseGameLayer* l);  // back to where the player respawned
    void portalAssistStep(GJBaseGameLayer* l);
    void speedOverrideStep(GJBaseGameLayer* l, float dt, int flags);
    void freezeTestStep(GJBaseGameLayer* l, float dt, int flags);
}
