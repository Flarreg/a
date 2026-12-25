#include "ForceTest.hpp"

#include "Level.hpp"
#include "Logs.hpp"
#include "Run.hpp"
#include "Settings.hpp"

#include <ctime>
#include <string>

using namespace geode::prelude;

namespace memleak {
    namespace {
        const int PAIR[3] = {0, 2, 1};  // planet 397 -> marker 421, 400 -> 431, 403 -> 428

        int g_index = -1;               // which test this attempt does
        bool g_started = false, g_holding = false, g_done = false, g_kicked = false;
        long long g_stepsAfterGate = 0;
        float g_minWarp = 1.f;          // slowest the game got
        long long g_warpStep = -1;      // when it started slowing down
        std::string g_log;

        void movePlanet(GJBaseGameLayer* l, int i, double dx, double dy) {
            if (!g_planet[i]) return;
            auto arr = CCArray::create();
            arr->addObject(g_planet[i]);
            l->moveObjects(arr, dx, dy, false);
        }

        void addExactPos(GameObject* o) {
            g_log += o ? fmt::format(",{:.17g},{:.17g}", o->m_positionX, o->m_positionY) : std::string(",,");
        }

        // False if every test has been done.
        bool startNextTest() {
            g_started = true;
            int next = Mod::get()->getSavedValue<int>(g_seedKey, 0);
            if (next >= (int)g_forceTests.size()) {
                Notification::create("MemLeak Lab: all force tests done", NotificationIcon::Success)->show();
                g_done = true;
                return false;
            }
            g_index = next;
            Mod::get()->setSavedValue<int>(g_seedKey, next + 1);
            Notification::create(fmt::format("MemLeak Lab: force test {}/{}: {}", next + 1, (int)g_forceTests.size(),
                                             g_forceTests[next].text), NotificationIcon::Info)->show();
            g_log = "after,player_x,timewarp,x397,y397,x400,y400,x403,y403,mx421,my421,mx428,my428,mx431,my431,gx_a,gy_a,gx_b,gy_b\n";
            return true;
        }

        void finish(char const* result) {
            if (g_done || g_index < 0) return;
            g_done = true;
            auto const& t = g_forceTests[g_index];
            auto path = saveFile("force_results.csv");
            auto old = geode::utils::file::readString(path);
            std::string s = old.isOk() ? old.unwrap() : std::string();
            if (s.empty()) s = "index,test,result,ticks_after_gate,min_timewarp,timewarp_tick,unix_time\n";
            s += fmt::format("{},{},{},{},{:.4g},{},{}\n", g_index, t.text, result, g_stepsAfterGate, g_minWarp, g_warpStep,
                             (long long)std::time(nullptr));
            (void)geode::utils::file::writeString(path, s);
            (void)geode::utils::file::writeString(saveFile(fmt::format("force_{}.csv", g_index)), g_log);
            Notification::create(fmt::format("MemLeak Lab: test '{}' -> {}", t.text, result),
                                 std::string(result) == "PASS" ? NotificationIcon::Success : NotificationIcon::Warning, 4.f)->show();
            if (g_autoRestart) queueRestart();
        }
    }

    void resetForceTest() {
        g_index = -1;
        g_started = g_holding = g_done = g_kicked = false;
        g_stepsAfterGate = 0;
        g_minWarp = 1.f;
        g_warpStep = -1;
        g_log.clear();
    }

    bool forceTestHolds(int group) {
        return g_mode == Mode::Force && g_holding && (group == 397 || group == 400 || group == 403);
    }

    void forceTestStep(GJBaseGameLayer* l) {
        if (g_mode != Mode::Force || g_done) return;
        float px = playerX(l);
        if (!g_started && px >= INJECT_X && px < 32000.f && !startNextTest()) return;
        if (g_index < 0) return;
        auto const& t = g_forceTests[g_index];

        if (!g_holding && px >= GATE_X) {
            g_holding = true;
            for (int i = 0; i < 3; i++) {
                auto m = g_marker[PAIR[i]];
                if (!g_planet[i] || !m) continue;
                double ox = t.kick ? 0 : t.x, oy = t.kick ? 0 : t.y;
                movePlanet(l, i, m->m_positionX + ox - g_planet[i]->m_positionX, m->m_positionY + oy - g_planet[i]->m_positionY);
            }
        }
        if (!g_holding) return;

        g_stepsAfterGate++;
        if (t.kick && !g_kicked && g_stepsAfterGate >= t.tick) {
            g_kicked = true;
            for (int i = 0; i < 3; i++) {
                if (PLANET_GROUPS[i] == t.planet) movePlanet(l, i, 5.0, 0.0);
            }
        }

        float warp = l->m_gameState.m_timeWarp;
        if (warp < g_minWarp - 1e-4f) {
            g_minWarp = warp;
            if (g_warpStep < 0) g_warpStep = g_stepsAfterGate;
        }
        if (g_stepsAfterGate <= 200) {
            g_log += fmt::format("{},{:.9g},{:.4g}", g_stepsAfterGate, px, warp);
            for (auto o : g_planet) addExactPos(o);
            for (auto o : g_marker) addExactPos(o);
            for (auto o : g_gate) addExactPos(o);
            g_log += '\n';
        }

        // The fake crash slows time down. No slowdown well after the last check means it passed.
        if (g_warpStep >= 0 && g_stepsAfterGate >= g_warpStep + 30) finish("FAIL");
        else if (g_warpStep < 0 && g_stepsAfterGate >= 300) finish("PASS");
    }
}
