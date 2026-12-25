#pragma once
#include <string>
#include <vector>

// Everything the player can set, read when a level opens and again on every restart.
// What each setting does is written in mod.json.
namespace memleak {
    enum class Mode {
        Log,     // one run, every step of the planets written down
        Sweep,   // try each seed in the list and save the planets' full path
        Verify,  // try each seed and only record where the planets are at the end check
        Force,   // put the planets on their markers and see if the game accepts it
    };

    struct AutoStep {
        bool die;  // false: place a checkpoint
        float x;
    };

    struct SpeedStep {
        float x, speed;
    };

    // "off X Y": hold every planet on its marker + (X,Y) at the end check.
    // "kick P T": put every planet on its marker, then push planet P 5 units right T ticks after the check.
    struct ForceTest {
        bool kick = false;
        double x = 0, y = 0;
        int planet = 0, tick = 0;
        std::string text;
    };

    extern Mode g_mode;
    extern int g_turbo;
    extern bool g_autoRestart;
    extern bool g_noclip;
    extern bool g_blockCrash;

    extern std::vector<int> g_seeds;
    extern std::vector<ForceTest> g_forceTests;
    extern std::string g_seedKey;  // saved value that remembers which seed or force test is next

    extern bool g_realPath;
    extern std::vector<float> g_portalXs;
    extern std::vector<SpeedStep> g_speedSteps;
    extern float g_freezeX;

    extern bool g_auto;
    extern std::vector<AutoStep> g_autoSteps;
    extern int g_autoBad;  // Auto steps that could not be read

    extern bool g_macro;
    extern long long g_macroCode;
    extern bool g_macroEntered;
    extern bool g_macroDone;

    void readSettings();
}
