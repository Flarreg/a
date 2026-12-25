#pragma once
#include <Geode/Geode.hpp>

// Force test: at the gate, puts the planets on their markers (plus the test's offset) and holds them there,
// then records whether the game runs the fake crash (FAIL) or not (PASS).
namespace memleak {
    void resetForceTest();
    void forceTestStep(GJBaseGameLayer* l);

    // True while the test holds the planets, so the level's own orbit has to leave them alone.
    bool forceTestHolds(int group);
}
