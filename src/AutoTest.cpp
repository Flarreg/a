#include "AutoTest.hpp"

#include "Level.hpp"
#include "Logs.hpp"
#include "Run.hpp"
#include "Settings.hpp"

using namespace geode::prelude;

namespace memleak {
    bool g_allowDeath = false;

    namespace {
        size_t g_stepIdx = 0;
        bool g_warned = false;
        bool g_switchedOff = false;  // not MEMORY LEAK

        void die(GJBaseGameLayer* l, PlayLayer* pl, float dt, int flags) {
            writeTickRow(l, g_tickLog, "autodie", dt, flags);
            Notification::create(fmt::format("Auto test: death at x {:.0f}", playerX(l)), NotificationIcon::Info, 1.5f)->show();
            g_allowDeath = true;
            pl->destroyPlayer(pl->m_player1, nullptr);
            g_allowDeath = false;
            writeTickRow(l, g_tickLog, (pl->m_player1 && pl->m_player1->m_isDead) ? "autodie_ok" : "autodie_unconfirmed", dt, flags);
        }

        void placeCheckpoint(GJBaseGameLayer* l, PlayLayer* pl, float dt, int flags) {
            int before = pl->m_checkpointArray ? (int)pl->m_checkpointArray->count() : -1;
            pl->markCheckpoint();
            int after = pl->m_checkpointArray ? (int)pl->m_checkpointArray->count() : -1;
            writeTickRow(l, g_tickLog, after > before ? "autocp" : "autocp_unconfirmed", dt, flags);
            Notification::create(fmt::format("Auto test: checkpoint at x {:.0f}", playerX(l)), NotificationIcon::Info, 1.5f)->show();
        }
    }

    void startAutoTest() {
        g_stepIdx = 0;
        g_warned = false;
        g_switchedOff = false;
    }

    void restartAutoTest(GJBaseGameLayer* l) {
        if (g_auto && !g_autoSteps.empty() && playerX(l) < g_autoSteps[0].x - 5.f) g_stepIdx = 0;
    }

    void autoTestStep(GJBaseGameLayer* l, float dt, int flags) {
        // Only in MEMORY LEAK, never in other levels. If the planets and markers still aren't found when the first
        // step is due, it switches itself off for this attempt instead of doing the steps late in the wrong place.
        if (g_auto && !g_switchedOff && foundCount() < 6 && g_stepIdx == 0 && !g_autoSteps.empty() &&
            playerX(l) >= g_autoSteps[0].x) {
            g_switchedOff = true;
            Notification::create("Auto test: this doesn't look like MEMORY LEAK, so it did nothing", NotificationIcon::Warning, 4.f)->show();
        }
        if (!g_auto || g_switchedOff || foundCount() != 6) return;

        if (!g_warned) {
            g_warned = true;
            if (g_autoBad > 0)
                Notification::create(fmt::format("Auto test: {} step(s) in Auto steps could not be read and were skipped", g_autoBad),
                                     NotificationIcon::Warning, 4.f)->show();
        }
        auto pl = PlayLayer::get();
        if (!pl) return;
        if (!pl->m_isPracticeMode) pl->togglePracticeMode(true);
        if (!pl->m_player1 || pl->m_player1->m_isDead) return;
        if (g_stepIdx >= g_autoSteps.size() || playerX(l) < g_autoSteps[g_stepIdx].x) return;

        auto step = g_autoSteps[g_stepIdx++];
        if (step.die) die(l, pl, dt, flags);
        else placeCheckpoint(l, pl, dt, flags);
        flushLogs();
        if (g_stepIdx == g_autoSteps.size())
            Notification::create("Auto test: all steps done, let it run to the end", NotificationIcon::Success, 4.f)->show();
    }

    void macroStep(GJBaseGameLayer* l) {
        auto pl = PlayLayer::get();
        if (!g_macro || !pl) return;
        float x = playerX(l);
        if (g_macroCode > 0 && !g_macroEntered && pl->m_isPracticeMode && x >= 35800.f && !g_restartQueued) {
            // The gate has just copied the code from item 629 into the seed. Keep it, leave practice and restart.
            Mod::get()->setSavedValue<int64_t>("macro-entered", g_macroCode);
            writeTickRow(l, g_tickLog, "macro_entered", 0.f, 0);
            flushLogs();
            Notification::create(fmt::format("Code {} entered. Restarting for your macro run", g_macroCode), NotificationIcon::Success, 3.f)->show();
            pl->togglePracticeMode(false);
            queueRestart();
        }
        if (g_macroEntered && !pl->m_isPracticeMode && !g_macroDone && x >= 36400.f) {
            g_macroDone = true;
            Mod::get()->setSavedValue<int64_t>("macro-entered", -1);  // this run overwrote the seed at the gate, so enter it again next time
            flushLogs();
            Notification::create("Macro run logged. Send the memleak_*.csv files", NotificationIcon::Success, 6.f)->show();
        }
    }
}
