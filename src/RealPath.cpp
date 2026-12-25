#include "RealPath.hpp"

#include "Level.hpp"
#include "Logs.hpp"
#include "Run.hpp"
#include "SeedTest.hpp"
#include "Settings.hpp"

#include <cmath>
#include <string>
#include <vector>

using namespace geode::prelude;

namespace memleak {
    namespace {
        struct Portal {
            GameObject* obj;
            bool used;
            bool holding;
        };
        std::vector<Portal> g_portals;
        bool g_portalsFound = false;
        std::string g_portalLog = "event,tick,player_x,portal_x,portal_id,y_or_want,speed,result\n";

        size_t g_speedIdx = 0;
        bool g_freezeDone = false;

        bool isSpeedPortal(int id) {
            return id == 200 || id == 201 || id == 202 || id == 203 || id == 1334;
        }

        float portalSpeed(int id) {
            switch (id) {
                case 200: return 0.7f;
                case 201: return 0.9f;
                case 202: return 1.1f;
                case 203: return 1.3f;
                default: return 1.6f;
            }
        }

        void savePortalLog() {
            (void)geode::utils::file::writeString(saveFile("assist_log.csv"), g_portalLog);
        }

        // The closest speed portal to each x in the setting, at most 25 units away.
        void findPortals(GJBaseGameLayer* l) {
            g_portalsFound = true;
            g_portals.clear();
            if (g_portalXs.empty() || !l->m_objects) return;
            for (float want : g_portalXs) {
                GameObject* best = nullptr;
                double bestDist = 25.0;
                for (auto o : CCArrayExt<GameObject*>(l->m_objects)) {
                    if (!isSpeedPortal(o->m_objectID)) continue;
                    double d = std::fabs(o->m_positionX - want);
                    if (d < bestDist) {
                        bestDist = d;
                        best = o;
                    }
                }
                if (best) g_portals.push_back({best, false, false});
                g_portalLog += fmt::format("bind,{},{:.2f},{},{},{},,\n", g_tick, want, best ? best->m_objectID : -1,
                                           best ? best->m_positionX : 0.0, best ? best->m_positionY : 0.0);
            }
            savePortalLog();
        }
    }

    void startRealPath() {
        g_portals.clear();
        g_portalsFound = false;
        g_speedIdx = 0;
        g_freezeDone = false;
    }

    void restartRealPath(GJBaseGameLayer* l) {
        float const x = playerX(l);
        if (g_freezeX > 0.f && x < g_freezeX) g_freezeDone = false;
        g_speedIdx = 0;
        while (g_speedIdx < g_speedSteps.size() && g_speedSteps[g_speedIdx].x <= x) g_speedIdx++;
        for (auto& p : g_portals) {
            p.used = p.obj && p.obj->m_positionX + 15.0 < x;
            p.holding = false;
        }
    }

    void portalAssistStep(GJBaseGameLayer* l) {
        // The level's objects finish loading after PlayLayer::init, so this waits for the planets.
        if (!g_portalsFound && !g_portalXs.empty() && foundCount() == 6) findPortals(l);

        auto player = l->m_player1;
        if (!player) return;
        for (auto& p : g_portals) {
            if (p.used || !p.obj) continue;
            double px = p.obj->m_positionX, x = playerX(l);
            if (x > px + 15.0) {
                p.used = true;
                int id = p.obj->m_objectID;
                float want = portalSpeed(id);
                bool took = std::fabs(player->m_playerSpeed - want) < 0.01f;
                g_portalLog += fmt::format("pass,{},{:.4f},{:.2f},{},{:.3f},{:.3f},{}\n", g_tick, x, px, id, want,
                                           player->m_playerSpeed, took ? "took" : "MISSED_fallback");
                if (!took) player->updateTimeMod(want, false);  // so the run still has the right speed
                savePortalLog();
                continue;
            }
            if (x >= px - 60.0) {
                float y = (float)p.obj->m_positionY;
                player->m_position.y = y;
                player->setPosition({player->getPositionX(), y});
                player->setYVelocity(0.0, 0);
                if (!p.holding) {
                    p.holding = true;
                    g_portalLog += fmt::format("hold,{},{:.4f},{:.2f},{},{:.2f},{:.3f}\n", g_tick, x, px, p.obj->m_objectID, y,
                                               player->m_playerSpeed);
                }
            }
        }
    }

    void speedOverrideStep(GJBaseGameLayer* l, float dt, int flags) {
        while (g_speedIdx < g_speedSteps.size() && l->m_player1 && playerX(l) >= g_speedSteps[g_speedIdx].x) {
            auto speed = g_speedSteps[g_speedIdx++].speed;
            l->m_player1->updateTimeMod(speed, false);
            writeTickRow(l, g_tickLog, "speed", dt, flags);
            flushLogs();
        }
    }

    void freezeTestStep(GJBaseGameLayer* l, float dt, int flags) {
        // Every other seed sweep attempt fires one step earlier.
        bool const early = g_mode == Mode::Sweep && g_runIndex > 0 && (g_runIndex % 2) == 1;
        float freezeAt = g_freezeX - (early ? 1.046875f : 0.f);
        if (g_freezeX <= 0.f || g_freezeDone || foundCount() != 6 || playerX(l) < freezeAt) return;

        g_freezeDone = true;
        writeTickRow(l, g_tickLog, "freeze", dt, flags);
        l->spawnGroup(151, false, 0.0, {}, 0, 0);  // the group the level's 83.8 s timer spawns: Stop on group 415
        flushLogs();
        Notification::create(fmt::format("Freeze test: orbit Stop fired at x {:.0f}", playerX(l)), NotificationIcon::Info, 2.f)->show();
    }
}
