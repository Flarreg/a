#pragma once
#include <Geode/Geode.hpp>

// Seed sweep and Verify: every attempt sets the next seed from the list just before the planets start,
// follows them to the gate and writes down how far from the markers they were.
namespace memleak {
    extern int g_runIndex;  // which seed of the list this attempt tests, -1 = none
    extern int g_runSeed;

    void resetSeedTest();
    void seedTestStep(GJBaseGameLayer* l, float dt, int flags);
    void clearSeedLog();
}
