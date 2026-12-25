// MemLeak Lab: logs and tests the planets of MEMORY LEAK. See README.md for what is where.
#include "AutoTest.hpp"
#include "ForceTest.hpp"
#include "Level.hpp"
#include "Logs.hpp"
#include "RealPath.hpp"
#include "Run.hpp"
#include "SeedTest.hpp"
#include "Settings.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <ctime>

using namespace geode::prelude;
using namespace memleak;

namespace {
    bool g_announced = false;
    long long g_followCall = 0;
    char const* g_phase = "other";  // which part of the game's step is running, for the moves log

    // Says once per level which mode is on and whether the planets were found.
    void announce() {
        int f = foundCount();
        if (g_announced || (f != 6 && g_tick < 1200)) return;
        char const* m = g_mode == Mode::Log ? "Log only" : (g_mode == Mode::Sweep ? "Seed sweep" : (g_mode == Mode::Force ? "Force test" : "Verify"));
        Notification::create(fmt::format("MemLeak Lab ({}): {}/6 objects found", m, f),
                             f == 6 ? NotificationIcon::Success : NotificationIcon::Warning)->show();
        g_announced = true;
    }

    // Undoes the fake crash's slow motion, so the planets keep moving at normal speed after a failed check.
    void blockFakeCrash(GJBaseGameLayer* l) {
        if (!g_blockCrash || g_mode == Mode::Force || !inPlanetArea(l) || l->m_gameState.m_timeWarp == 1.f) return;
        l->m_gameState.m_timeWarp = 1.f;
        g_warpResets++;
    }
}

class $modify(MLPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        readSettings();
        startLogs();
        startRun();
        g_announced = false;
        g_followCall = 0;
        resetSeedTest();
        resetForceTest();
        startAutoTest();
        startRealPath();
        findObjects(this);
        flushLogs();
        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        if (!Mod::get()->getSettingValue<bool>("enabled")) {
            g_active = false;
            return;
        }
        if (!g_active) return;
        readSettings();
        restartRun();
        resetSeedTest();
        resetForceTest();
        findObjects(this);
        restartAutoTest(this);
        restartRealPath(this);
        logRestart(this);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (g_active && g_noclip && !g_allowDeath && object != m_anticheatSpike) return;
        PlayLayer::destroyPlayer(player, object);
    }

    void levelComplete() {
        if (g_active) {
            appendResult(fmt::format("{},{},LEVEL_COMPLETE,{},{},,,,,,,,,,,,,,,,,,,,{}\n", g_runIndex, g_runSeed, g_turbo, g_runTick,
                                     (long long)std::time(nullptr)));
            Notification::create("MemLeak Lab: LEVEL COMPLETE recorded", NotificationIcon::Success, 10.f)->show();
        }
        PlayLayer::levelComplete();
    }

    void onQuit() {
        flushLogs();
        g_active = false;
        clearLogs();
        clearSeedLog();
        PlayLayer::onQuit();
    }
};

class $modify(MLLayer, GJBaseGameLayer) {
    void update(float dt) {
        int k = (g_active && PlayLayer::get() == static_cast<GJBaseGameLayer*>(this)) ? g_turbo : 1;
        for (int i = 0; i < k; i++) {
            GJBaseGameLayer::update(dt);
            if (g_restartQueued) break;  // let the restart happen before running more steps
        }
    }

    // Runs once per physics step.
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        if (!g_active || !PlayLayer::get()) return;
        int const flags = (isHalfTick ? 1 : 0) | (isLastTick ? 2 : 0);
        g_tick++;
        g_runTick++;
        g_time += dt;

        blockFakeCrash(this);
        if (foundCount() < 6 && (g_tick % 60) == 1) findObjects(this);
        announce();
        logTick(this, dt, flags);
        seedTestStep(this, dt, flags);
        forceTestStep(this);
        macroStep(this);
        portalAssistStep(this);
        speedOverrideStep(this, dt, flags);
        freezeTestStep(this, dt, flags);
        autoTestStep(this, dt, flags);
    }

    void processAdvancedFollowAction(AdvancedFollowInstance& instance, bool started, float dt) {
        int const group = instance.m_group;
        if (g_active && forceTestHolds(group)) return;

        bool const log = g_active && g_mode == Mode::Log && PlayLayer::get() &&
                         (group == 397 || group == 400 || group == 403) && inPlanetArea(this);
        long long call = 0;
        if (log) {
            call = ++g_followCall;
            logFollowStep(this, instance, call, "before", started, dt);
            logFollowTrigger(instance);
        }
        auto prevPhase = g_phase;
        g_phase = "advfollow";
        GJBaseGameLayer::processAdvancedFollowAction(instance, started, dt);
        g_phase = prevPhase;
        if (log) logFollowStep(this, instance, call, "after", started, dt);
    }

    void processMoveActionsStep(float dt, bool visibleFrame) {
        auto prevPhase = g_phase;
        g_phase = visibleFrame ? "move_visible" : "move";
        GJBaseGameLayer::processMoveActionsStep(dt, visibleFrame);
        g_phase = prevPhase;
    }

    void moveObjects(CCArray* objects, double dx, double dy, bool lockPlayerY) {
        // Only moves of a planet, or of the middle marker, are logged.
        GameObject* o = nullptr;
        int group = 0;
        if (g_active && g_mode == Mode::Log && objects && PlayLayer::get() && inPlanetArea(this)) {
            for (auto obj : CCArrayExt<GameObject*>(objects)) {
                for (int i = 0; i < 3; i++) {
                    if (obj == g_planet[i]) { o = obj; group = PLANET_GROUPS[i]; }
                }
                if (obj == g_marker[1]) { o = obj; group = MARKER_GROUPS[1]; }
                if (group) break;
            }
        }
        double bx = o ? o->m_positionX : 0, by = o ? o->m_positionY : 0;
        GJBaseGameLayer::moveObjects(objects, dx, dy, lockPlayerY);
        if (o) {
            g_moveLog += fmt::format("{},{},{},{},{},{:.17g},{:.17g},{},{:.17g},{:.17g},{:.17g},{:.17g}\n", g_tick, g_runTick, g_phase,
                group, objects->count(), dx, dy, lockPlayerY ? 1 : 0, bx, by, o->m_positionX, o->m_positionY);
        }
    }
};
