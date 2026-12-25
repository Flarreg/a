#pragma once

// What the current run is up to. Most of it ends up in the log files.
namespace memleak {
    extern bool g_active;          // a level is open and the mod is switched on
    extern long long g_tick;       // physics steps since the level loaded
    extern long long g_runTick;    // physics steps since the last restart
    extern double g_time;          // seconds of physics since the level loaded
    extern long long g_warpResets; // how often the fake crash's slow motion was undone
    extern bool g_restartQueued;

    void startRun();    // a level was opened
    void restartRun();  // the level restarted, or a checkpoint was used
    void queueRestart();
}
