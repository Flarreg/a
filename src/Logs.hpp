#pragma once
#include <Geode/Geode.hpp>
#include <string>

// The CSV files in the mod's save folder (geode/mods/memleak.logger/):
//   memleak_<time>.csv            Log only: one row per physics step around the planets
//   memleak_<time>_follow.csv     Log only: the planets before and after every Advanced Follow step
//   memleak_<time>_moves.csv      Log only: every time the game moves a planet, and by how much
//   memleak_<time>_triggers.csv   Log only: the settings of the level's Advanced Follow triggers
//   results.csv                   one line per tested seed, and one per finished level
//   traj_<index>_<seed>.csv       Seed sweep: that seed's full planet path
//   force_results.csv, force_<index>.csv   Force test
//   assist_log.csv                portal assist: which portals were found and taken
namespace memleak {
    extern std::string g_tickLog, g_followLog, g_moveLog;

    asp::fs::Path saveFile(std::string const& name);

    void startLogs();  // new files for a newly opened level
    void flushLogs();
    void clearLogs();

    // One row with everything about this step. The tag says why the row is there.
    std::string tickHeader();
    void writeTickRow(GJBaseGameLayer* l, std::string& out, char const* tag, float dt, int flags);

    void logTick(GJBaseGameLayer* l, float dt, int flags);
    void logRestart(GJBaseGameLayer* l);  // also logs the next 12 steps, wherever the player is
    void logFollowStep(GJBaseGameLayer* l, AdvancedFollowInstance& instance, long long call, char const* phase, bool started, float dt);
    void logFollowTrigger(AdvancedFollowInstance& instance);  // once per trigger

    // Adds a line to results.csv.
    void appendResult(std::string const& line);
}
