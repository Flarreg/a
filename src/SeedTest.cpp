#include "SeedTest.hpp"

#include "Level.hpp"
#include "Logs.hpp"
#include "Run.hpp"
#include "Settings.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <string>

using namespace geode::prelude;

namespace memleak {
    int g_runIndex = -1;
    int g_runSeed = 0;

    namespace {
        bool g_injected = false;  // the seed is set
        bool g_recorded = false;  // the result is in results.csv
        bool g_lastPass = false;
        int g_lfsrState = 0;      // the seed item after the level has scrambled it
        float g_lastPos[3][2];
        int g_frozen[3] = {0, 0, 0};  // steps each planet didn't move
        double g_preGate[12];     // exact planet and marker positions on the last step before the gate
        bool g_havePreGate = false;

        std::string g_path;       // the planets' path so far
        asp::fs::Path g_pathFile;
        bool g_pathSaved = false;

        // Best way to pair the planets with the markers (any of the 6), by the largest distance on either axis.
        void bestMatch(double const* p, double& best, int& bestPerm) {
            static const int perms[6][3] = {{0,1,2},{0,2,1},{1,0,2},{1,2,0},{2,0,1},{2,1,0}};
            best = 1e30;
            bestPerm = -1;
            for (int k = 0; k < 6; k++) {
                double m = 0.0;
                for (int i = 0; i < 3; i++) {
                    int j = perms[k][i];
                    m = std::max(m, std::fabs(p[2*i] - p[6 + 2*j]));
                    m = std::max(m, std::fabs(p[2*i+1] - p[6 + 2*j + 1]));
                }
                if (m < best) {
                    best = m;
                    bestPerm = k;
                }
            }
        }

        // False if the list is finished.
        bool startNextSeed(GJBaseGameLayer* l) {
            g_injected = true;
            int next = Mod::get()->getSavedValue<int>(g_seedKey, 0);
            if (next >= (int)g_seeds.size()) {
                Notification::create("MemLeak Lab: all seeds done", NotificationIcon::Success)->show();
                g_runIndex = -1;
                return false;
            }
            g_runIndex = next;
            g_runSeed = g_seeds[next];
            Mod::get()->setSavedValue<int>(g_seedKey, next + 1);
            setItem(l, ITEM_SEED, g_runSeed);
            Notification::create(fmt::format("MemLeak Lab: seed {} ({}/{})", g_runSeed, next + 1, (int)g_seeds.size()),
                                 NotificationIcon::Info)->show();
            g_pathFile = saveFile(fmt::format("traj_{}_{}.csv", next, g_runSeed));
            g_path = tickHeader();
            return true;
        }

        void trackPlanets(GJBaseGameLayer* l, float px, float dt, int flags) {
            if (px > 32040.f && px < 32100.f && g_lfsrState == 0) g_lfsrState = item(l, ITEM_SEED);
            for (int i = 0; i < 3; i++) {
                if (!g_planet[i]) continue;
                float x = g_planet[i]->getPositionX(), y = g_planet[i]->getPositionY();
                if (x == g_lastPos[i][0] && y == g_lastPos[i][1] && px > 32700.f) g_frozen[i]++;
                g_lastPos[i][0] = x;
                g_lastPos[i][1] = y;
            }
            writeTickRow(l, g_path, "t", dt, flags);
            if (px < GATE_X) {
                for (int i = 0; i < 3; i++) {
                    g_preGate[2*i]     = g_planet[i] ? g_planet[i]->m_positionX : NAN;
                    g_preGate[2*i+1]   = g_planet[i] ? g_planet[i]->m_positionY : NAN;
                    g_preGate[6+2*i]   = g_marker[i] ? g_marker[i]->m_positionX : NAN;
                    g_preGate[6+2*i+1] = g_marker[i] ? g_marker[i]->m_positionY : NAN;
                }
                g_havePreGate = true;
            }
        }

        void recordResult(float px) {
            g_recorded = true;
            double best;
            int perm;
            bestMatch(g_preGate, best, perm);
            bool pass = best < 0.6;
            g_lastPass = pass;
            std::string line = fmt::format("{},{},{},{},{},{:.9g}", g_runIndex, g_runSeed,
                g_mode == Mode::Sweep ? "sweep" : "verify", g_turbo, g_runTick, px);
            for (int k = 0; k < 12; k++) line += fmt::format(",{:.17g}", g_preGate[k]);
            line += fmt::format(",{:.6g},{},{},{},{},{},{},{}\n", best, perm, pass ? 1 : 0,
                                g_frozen[0], g_frozen[1], g_frozen[2], g_lfsrState, (long long)std::time(nullptr));
            appendResult(line);
            if (!g_realPath) {
                if (g_mode == Mode::Sweep || pass) (void)geode::utils::file::writeString(g_pathFile, g_path);
                g_path.clear();
            }
            if (pass) {
                Notification::create(fmt::format("MemLeak Lab: SEED {} LANDS ON THE MARKERS!", g_runSeed),
                                     NotificationIcon::Success, 10.f)->show();
            }
        }
    }

    void resetSeedTest() {
        g_runIndex = -1;
        g_runSeed = 0;
        g_injected = g_recorded = g_lastPass = false;
        g_lfsrState = 0;
        g_havePreGate = false;
        g_pathSaved = false;
        for (int i = 0; i < 3; i++) {
            g_frozen[i] = 0;
            g_lastPos[i][0] = g_lastPos[i][1] = NAN;
        }
    }

    void clearSeedLog() {
        g_path.clear();
    }

    void seedTestStep(GJBaseGameLayer* l, float dt, int flags) {
        if (g_mode == Mode::Log || g_mode == Mode::Force) return;
        float px = playerX(l);

        if (!g_injected && px >= INJECT_X && px < 32000.f && !startNextSeed(l)) return;
        if (g_runIndex < 0) return;

        // On the real path, keep following the planets through the level's checks 30, 53 and 76 steps after the gate.
        float post = g_realPath ? 120.f : 0.f;
        if (g_injected && g_recorded && g_realPath && px < GATE_X + post) writeTickRow(l, g_path, "t", dt, flags);
        if (g_injected && g_recorded && g_realPath && !g_pathSaved && px >= GATE_X + post) {
            g_pathSaved = true;
            (void)geode::utils::file::writeString(g_pathFile, g_path);
            g_path.clear();
        }

        if (g_injected && !g_recorded) trackPlanets(l, px, dt, flags);
        if (g_injected && !g_recorded && px >= GATE_X && g_havePreGate) recordResult(px);

        // A little after the check, restart for the next seed.
        if (g_recorded && g_autoRestart && !g_lastPass && px >= GATE_X + (g_realPath ? post + 10.f : 60.f)) queueRestart();
    }
}
