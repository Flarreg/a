#include "Run.hpp"

#include <Geode/Geode.hpp>

using namespace geode::prelude;

namespace memleak {
    bool g_active = false;
    long long g_tick = 0;
    long long g_runTick = 0;
    double g_time = 0.0;
    long long g_warpResets = 0;
    bool g_restartQueued = false;

    void startRun() {
        g_active = Mod::get()->getSettingValue<bool>("enabled");
        g_tick = 0;
        g_time = 0.0;
        g_warpResets = 0;
        restartRun();
    }

    void restartRun() {
        g_restartQueued = false;
        g_runTick = 0;
    }

    void queueRestart() {
        if (g_restartQueued) return;
        g_restartQueued = true;
        Loader::get()->queueInMainThread([] {
            if (auto pl = PlayLayer::get()) pl->resetLevel();
        });
    }
}
