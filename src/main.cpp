// MemLeak Lab v3.5-verifier (Geode 6.1.0, GD 2.2091) for the level MEMORY LEAK (GDC2 version).
//
// Modes (Geode mod settings):
//   Log only    - one run, full per-tick log + every Advanced Follow step (before/after) of the planets.
//   Seed sweep  - for each seed in the list: set the planet seed (item 574) before the planets start,
//                 save that run's full planet path, record where the planets are at the end check,
//                 then restart automatically.
//   Verify      - like Seed sweep but only records the end-check result for each seed.
//   Force test  - at the end check, puts the planets on their markers (plus a test offset) and holds them there,
//                 then records whether the game runs the fake crash (FAIL) or not (PASS). Tests the end-check model.
//
// Files go to the mod's save folder (geode/mods/memleak.logger/):
//   memleak_<t>.csv, memleak_<t>_follow.csv   (Log only)
//   traj_<index>_<seed>.csv                    (Seed sweep)
//   results.csv                                (Seed sweep and Verify, appended)
#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <ctime>
#include <cmath>
#include <string>
#include <vector>
#include <sstream>
#include <algorithm>
#ifdef GEODE_IS_WINDOWS
#define PSAPI_VERSION 2
#include <windows.h>
#include <psapi.h>
#include <intrin.h>
#include <float.h>
#include <shlobj.h>
#endif
#include <fstream>
#include <filesystem>
#include <set>
#include <cctype>
#include <cstdint>
#include <cstring>

using namespace geode::prelude;

namespace {
    // ---------------------------------------------------------------- settings
    enum class Mode { Log, Sweep, Verify, Force };
    Mode g_mode = Mode::Log;
    int g_turbo = 1;
    bool g_autoRestart = true;
    bool g_noclip = true;
    std::vector<int> g_seeds;
    std::string g_seedKey;
    bool g_restartList = false;
    bool g_blockCrash = false;
    long long g_warpResets = 0;

    std::vector<int> parseSeeds(std::string const& s) {
        std::vector<int> out;
        std::string cur;
        for (char c : s + ",") {
            if (c >= '0' && c <= '9') cur += c;
            else if (!cur.empty()) {
                long long v = std::stoll(cur);
                if (v > 0 && v < (1LL << 25)) out.push_back((int)v);
                cur.clear();
            }
        }
        return out;
    }

    // Force test cases: "off X Y" = put every planet on its marker + (X,Y) at the end check and hold it there;
    // "kick P T" = put every planet exactly on its marker, then push planet P 5 units right T ticks after the gate.
    struct ForceTest { bool kick = false; double x = 0, y = 0; int planet = 0, tick = 0; std::string text; };
    std::vector<ForceTest> g_forceTests;
    std::vector<ForceTest> parseForceTests(std::string const& s) {
        std::vector<ForceTest> out;
        std::stringstream ss(s); std::string part;
        while (std::getline(ss, part, ';')) {
            std::stringstream ps(part); std::string w; ps >> w;
            ForceTest t; t.text = part;
            while (!t.text.empty() && t.text.front() == ' ') t.text.erase(0, 1);
            if (w == "off") { if (ps >> t.x >> t.y) out.push_back(t); }
            else if (w == "kick") { t.kick = true; if (ps >> t.planet >> t.tick) out.push_back(t); }
        }
        return out;
    }

    void readSettings() {
        auto m = Mod::get()->getSettingValue<std::string>("mode");
        g_mode = m == "Seed sweep" ? Mode::Sweep : (m == "Verify" ? Mode::Verify : (m == "Force test" ? Mode::Force : Mode::Log));
        g_turbo = (int)Mod::get()->getSettingValue<int64_t>("turbo");
        if (g_turbo < 1) g_turbo = 1;
        if (g_turbo > 30) g_turbo = 30;
        g_autoRestart = Mod::get()->getSettingValue<bool>("auto-restart");
        g_noclip = Mod::get()->getSettingValue<bool>("noclip");
        g_restartList = Mod::get()->getSettingValue<bool>("restart-list");
        g_blockCrash = Mod::get()->getSettingValue<bool>("block-fake-crash");
        auto s = Mod::get()->getSettingValue<std::string>("seeds");
        if (s == "file") {
            auto path = Mod::get()->getSaveDir(); path /= "seeds.txt";
            auto txt = geode::utils::file::readString(path);
            s = txt.isOk() ? txt.unwrap() : std::string();
        }
        g_seeds = parseSeeds(s);
        g_seedKey = fmt::format("next-{}", std::hash<std::string>{}(s));
        g_forceTests = parseForceTests(Mod::get()->getSettingValue<std::string>("force-tests"));
        if (g_mode == Mode::Force) g_seedKey = fmt::format("force-{}", std::hash<std::string>{}(Mod::get()->getSettingValue<std::string>("force-tests")));
        if (g_restartList) {
            Mod::get()->setSavedValue<int>(g_seedKey, 0);
            (void)Mod::get()->setSettingValue<bool>("restart-list", false);
            g_restartList = false;
        }
    }

    // ---------------------------------------------------------------- objects
    const int PG[3] = {397, 400, 403};   // planet collision blocks (object 1816)
    const int MG[3] = {421, 428, 431};   // hidden markers (object 3807)
    GameObject* g_planet[3] = {nullptr, nullptr, nullptr};
    GameObject* g_marker[3] = {nullptr, nullptr, nullptr};
    GameObject* g_gate[2] = {nullptr, nullptr};

    GameObject* findInGroup(GJBaseGameLayer* l, int group, int objectID) {
        if (auto arr = l->getGroup(group)) {
            for (auto obj : CCArrayExt<GameObject*>(arr))
                if (obj && obj->m_objectID == objectID) return obj;
        }
        if (l->m_objects) {
            for (auto obj : CCArrayExt<GameObject*>(l->m_objects))
                if (obj && obj->m_objectID == objectID && obj->belongsToGroup(group)) return obj;
        }
        return nullptr;
    }
    int foundCount() {
        int n = 0;
        for (int i = 0; i < 3; i++) n += (g_planet[i] ? 1 : 0) + (g_marker[i] ? 1 : 0);
        return n;
    }
    void findObjects(GJBaseGameLayer* l) {
        for (int i = 0; i < 3; i++) {
            g_planet[i] = findInGroup(l, PG[i], 1816);
            g_marker[i] = findInGroup(l, MG[i], 3807);
        }
        g_gate[0] = g_gate[1] = nullptr;
        if (auto arr = l->getGroup(407)) {
            for (auto obj : CCArrayExt<GameObject*>(arr))
                if (obj && obj->m_objectID == 1816) { if (!g_gate[0]) g_gate[0] = obj; else if (!g_gate[1]) g_gate[1] = obj; }
        }
    }

    // Read-only lookup of the Advanced Follow physics entry for planet i.
    GameObjectPhysics const* physicsFor(GJBaseGameLayer* l, int i) {
        for (auto const& [key, ph] : l->m_gameState.m_gameObjectPhysics) {
            if (ph.m_gameObject && (ph.m_gameObject == g_planet[i] || ph.m_gameObject->belongsToGroup(PG[i])))
                return &ph;
        }
        return nullptr;
    }

    // ---------------------------------------------------------------- output
    asp::fs::Path saveFile(std::string const& name) { auto p = Mod::get()->getSaveDir(); p /= name; return p; }

    std::string g_buf, g_fbuf, g_traj, g_mbuf, g_tbuf;
    asp::fs::Path g_path, g_fpath, g_trajPath, g_mpath, g_tpath;
    char const* g_phase = "other";       // which game step is running (for the moves log)
    std::vector<void*> g_dumpedTriggers;
    bool g_active = false, g_announced = false;
    long long g_tick = 0;      // physics steps since level load
    long long g_runTick = 0;   // physics steps since last reset
    double g_time = 0.0;
    size_t g_rows = 0;
    long long g_call = 0;

    void flushLogs() {
        if (!g_active) return;
        if (g_mode == Mode::Log) {
            (void)geode::utils::file::writeString(g_path, g_buf);
            (void)geode::utils::file::writeString(g_fpath, g_fbuf);
            (void)geode::utils::file::writeString(g_mpath, g_mbuf);
            (void)geode::utils::file::writeString(g_tpath, g_tbuf);
        }
        g_rows = 0;
    }

    void appendResult(std::string const& line) {
        auto path = saveFile("results.csv");
        auto old = geode::utils::file::readString(path);
        std::string s = old.isOk() ? old.unwrap() : std::string();
        if (s.empty())
            s = "index,seed,mode,turbo,gate_tick,gate_player_x,"
                "x397,y397,x400,y400,x403,y403,mx421,my421,mx428,my428,mx431,my431,"
                "best_maxabs,best_perm,pass,frozen397,frozen400,frozen403,lfsr_state,unix_time\n";
        s += line;
        (void)geode::utils::file::writeString(path, s);
    }

    void addPos(std::string& b, GameObject* o) {
        if (o) b += fmt::format(",{:.9g},{:.9g}", o->getPositionX(), o->getPositionY());
        else b += ",,";
    }
    void addPlanetState(std::string& b, GJBaseGameLayer* l) {
        for (int i = 0; i < 3; i++) {
            addPos(b, g_planet[i]);
            if (g_planet[i]) b += fmt::format(",{:.17g},{:.17g},{},{},{}", g_planet[i]->m_positionX, g_planet[i]->m_positionY,
                                              g_planet[i]->m_innerSectionIndex, g_planet[i]->m_middleSectionIndex, g_planet[i]->m_outerSectionIndex);
            else b += ",,,,,";
            auto ph = physicsFor(l, i);
            if (ph) b += fmt::format(",{:.9g},{:.9g},{:.9g},{:.9g},{},{},{}",
                                     ph->m_velocity.x, ph->m_velocity.y, ph->m_direction.x, ph->m_direction.y,
                                     ph->m_lastUpdateStep, ph->m_exclusiveStep, ph->m_gameObject ? ph->m_gameObject->m_uniqueID : -1);
            else b += ",,,,,,,";
            if (g_planet[i]) b += fmt::format(",{}{}{}{}", g_planet[i]->m_isDisabled ? 1 : 0, g_planet[i]->m_isDisabled2 ? 1 : 0,
                                              g_planet[i]->m_isActivated ? 1 : 0, g_planet[i]->m_isHide ? 1 : 0);
            else b += ",";
        }
    }
    std::string planetHeader() {
        std::string h;
        for (int g : PG) h += fmt::format(",x{0},y{0},px{0},py{0},sin{0},smid{0},sout{0},vx{0},vy{0},dx{0},dy{0},lus{0},exc{0},uid{0},flags{0}", g);
        return h;
    }

    float playerX(GJBaseGameLayer* l) { return l->m_player1 ? l->m_player1->getPositionX() : 0.f; }
    bool inPlanetArea(GJBaseGameLayer* l) { float px = playerX(l); return px > 31000.f && px < 36500.f; }
    int item(GJBaseGameLayer* l, int id) { return l->m_effectManager ? l->m_effectManager->countForItem(id) : 0; }
    const int WORD_ITEMS[] = {415, 407, 421, 428, 431, 567, 553, 588, 597, 1108, 1110};

    void writeTickRow(GJBaseGameLayer* l, std::string& b, char const* tag, float dt, int flags) {
        float px = playerX(l);
        float py = l->m_player1 ? l->m_player1->getPositionY() : 0.f;
        b += fmt::format("{},{},{},{:.9g},{:.9g},{},{:.9g},{:.9g},{:.9g},{:.9g},{},{},{},{}",
            tag, g_tick, g_runTick, g_time, dt, flags, px, py,
            l->m_gameState.m_cameraPosition.x, l->m_gameState.m_cameraPosition.y,
            item(l, 574), item(l, 629), item(l, 628), item(l, 2003));
        b += fmt::format(",{},{},{},{}", l->m_leftSectionIndex, l->m_rightSectionIndex, l->m_bottomSectionIndex, l->m_topSectionIndex);
        for (int id : WORD_ITEMS) b += fmt::format(",{}", item(l, id));
        b += fmt::format(",{}", l->m_gameState.m_advanceFollowInstances.size());
        addPlanetState(b, l);
        for (int i = 0; i < 3; i++) {
            addPos(b, g_marker[i]);
            if (g_marker[i]) b += fmt::format(",{:.17g},{:.17g}", g_marker[i]->m_positionX, g_marker[i]->m_positionY); else b += ",,";
        }
        for (int i = 0; i < 2; i++) addPos(b, g_gate[i]);
        b += fmt::format(",{:.6g},{}", l->m_gameState.m_timeWarp, g_warpResets);
#ifdef GEODE_IS_WINDOWS
        b += fmt::format(",{:x}", (unsigned)_mm_getcsr());
#else
        b += ",";
#endif
        b += '\n';
    }
    std::string tickHeader() {
        return "tag,tick,run_tick,time,dt,flags,player_x,player_y,cam_x,cam_y,i574,i629,i628,i2003,sec_l,sec_r,sec_b,sec_t,"
               "i415,i407,i421,i428,i431,i567,i553,i588,i597,i1108,i1110,n_follow" + planetHeader() +
               ",mx421,my421,mpx421,mpy421,mx428,my428,mpx428,mpy428,mx431,my431,mpx431,mpy431,gx_a,gy_a,gx_b,gy_b,warp,warp_resets,mxcsr\n";
    }

    // ---------------------------------------------------------------- per-run seed test state
    int g_runIndex = -1;       // index into g_seeds for this run (-1 = none)
    int g_runSeed = 0;
    bool g_injected = false, g_recorded = false, g_restartQueued = false;
    int g_lfsrState = 0;
    float g_lastPos[3][2];
    int g_frozen[3] = {0, 0, 0};
    double g_preGate[12];       // exact planet + marker positions on the last step before the gate
    bool g_havePreGate = false;
    bool g_lastPass = false;
    const float INJECT_X = 31500.f, GATE_X = 35775.5f;

    void resetRunState() {
        g_runIndex = -1; g_runSeed = 0;
        g_injected = g_recorded = g_restartQueued = false;
        g_lfsrState = 0; g_havePreGate = false; g_lastPass = false; g_runTick = 0;
        for (int i = 0; i < 3; i++) { g_frozen[i] = 0; g_lastPos[i][0] = g_lastPos[i][1] = NAN; }
    }

    void setItem(GJBaseGameLayer* l, int id, int value) {
        if (!l->m_effectManager) return;
        l->m_effectManager->updateCountForItem(id, value);
        auto& pm = l->m_effectManager->m_persistentItemCountMap;
        if (pm.find(id) != pm.end()) pm[id] = value;
        l->updateCounters(id, value);
    }

    // Best assignment of planets to markers (any of the 6 permutations), max |offset| over both axes.
    void bestMatch(double const* p, double& best, int& bestPerm) {
        static const int perms[6][3] = {{0,1,2},{0,2,1},{1,0,2},{1,2,0},{2,0,1},{2,1,0}};
        best = 1e30; bestPerm = -1;
        for (int k = 0; k < 6; k++) {
            double m = 0.0;
            for (int i = 0; i < 3; i++) {
                int j = perms[k][i];
                m = std::max(m, std::fabs(p[2*i] - p[6 + 2*j]));
                m = std::max(m, std::fabs(p[2*i+1] - p[6 + 2*j + 1]));
            }
            if (m < best) { best = m; bestPerm = k; }
        }
    }

    void queueRestart() {
        if (g_restartQueued) return;
        g_restartQueued = true;
        Loader::get()->queueInMainThread([] {
            if (auto pl = PlayLayer::get()) pl->resetLevel();
        });
    }

    void seedTestStep(GJBaseGameLayer* l, float dt, int flags) {
        if (g_mode == Mode::Log || g_mode == Mode::Force) return;
        float px = playerX(l);

        // 1. Before the planets start, set the planet seed.
        if (!g_injected && px >= INJECT_X && px < 32000.f) {
            g_injected = true;
            int next = Mod::get()->getSavedValue<int>(g_seedKey, 0);
            if (next >= (int)g_seeds.size()) {
                Notification::create("MemLeak Lab: all seeds done", NotificationIcon::Success)->show();
                g_runIndex = -1;
                return;
            }
            g_runIndex = next;
            g_runSeed = g_seeds[next];
            Mod::get()->setSavedValue<int>(g_seedKey, next + 1);
            setItem(l, 574, g_runSeed);
            Notification::create(fmt::format("MemLeak Lab: seed {} ({}/{})", g_runSeed, next + 1, (int)g_seeds.size()),
                                 NotificationIcon::Info)->show();
            g_trajPath = saveFile(fmt::format("traj_{}_{}.csv", next, g_runSeed));
            g_traj = tickHeader();
        }
        if (g_runIndex < 0) return;

        // 2. Track the run.
        if (g_injected && !g_recorded) {
            if (px > 32040.f && px < 32100.f && g_lfsrState == 0) g_lfsrState = item(l, 574);
            for (int i = 0; i < 3; i++) if (g_planet[i]) {
                float x = g_planet[i]->getPositionX(), y = g_planet[i]->getPositionY();
                if (x == g_lastPos[i][0] && y == g_lastPos[i][1] && px > 32700.f) g_frozen[i]++;
                g_lastPos[i][0] = x; g_lastPos[i][1] = y;
            }
            writeTickRow(l, g_traj, "t", dt, flags);
            if (px < GATE_X) {
                for (int i = 0; i < 3; i++) {
                    g_preGate[2*i]   = g_planet[i] ? g_planet[i]->m_positionX : NAN;
                    g_preGate[2*i+1] = g_planet[i] ? g_planet[i]->m_positionY : NAN;
                    g_preGate[6+2*i]   = g_marker[i] ? g_marker[i]->m_positionX : NAN;
                    g_preGate[6+2*i+1] = g_marker[i] ? g_marker[i]->m_positionY : NAN;
                }
                g_havePreGate = true;
            }
        }

        // 3. At the end check, record the result.
        if (g_injected && !g_recorded && px >= GATE_X && g_havePreGate) {
            g_recorded = true;
            double best; int perm;
            bestMatch(g_preGate, best, perm);
            bool pass = best < 0.6;
            g_lastPass = pass;
            std::string line = fmt::format("{},{},{},{},{},{:.9g}", g_runIndex, g_runSeed,
                g_mode == Mode::Sweep ? "sweep" : "verify", g_turbo, g_runTick, px);
            for (int k = 0; k < 12; k++) line += fmt::format(",{:.17g}", g_preGate[k]);
            line += fmt::format(",{:.6g},{},{},{},{},{},{},{}\n", best, perm, pass ? 1 : 0,
                                g_frozen[0], g_frozen[1], g_frozen[2], g_lfsrState, (long long)std::time(nullptr));
            appendResult(line);
            if (g_mode == Mode::Sweep || pass) (void)geode::utils::file::writeString(g_trajPath, g_traj);
            g_traj.clear();
            if (pass) {
                Notification::create(fmt::format("MemLeak Lab: SEED {} LANDS ON THE MARKERS!", g_runSeed),
                                     NotificationIcon::Success, 10.f)->show();
            }
        }
        // 4. A little after the check, restart for the next seed.
        if (g_recorded && g_autoRestart && !g_lastPass && px >= GATE_X + 60.f) queueRestart();
    }
    // ---------------------------------------------------------------- force test
    const int PAIR[3] = {0, 2, 1};      // planet 397 -> marker 421, 400 -> 431, 403 -> 428
    int g_ftIndex = -1;                  // which test this run is doing
    bool g_ftStarted = false, g_ftHolding = false, g_ftDone = false, g_ftKicked = false;
    long long g_ftAfter = 0;             // physics steps since the gate
    float g_ftMinWarp = 1.f;
    long long g_ftWarpTick = -1;
    std::string g_ftLog;

    void resetForceState() {
        g_ftIndex = -1; g_ftStarted = g_ftHolding = g_ftDone = g_ftKicked = false;
        g_ftAfter = 0; g_ftMinWarp = 1.f; g_ftWarpTick = -1; g_ftLog.clear();
    }

    void movePlanet(GJBaseGameLayer* l, int i, double dx, double dy) {
        if (!g_planet[i]) return;
        auto arr = CCArray::create();
        arr->addObject(g_planet[i]);
        l->moveObjects(arr, dx, dy, false);
    }

    void finishForce(GJBaseGameLayer* l, char const* result) {
        if (g_ftDone || g_ftIndex < 0) return;
        g_ftDone = true;
        auto const& t = g_forceTests[g_ftIndex];
        auto path = saveFile("force_results.csv");
        auto old = geode::utils::file::readString(path);
        std::string s = old.isOk() ? old.unwrap() : std::string();
        if (s.empty()) s = "index,test,result,ticks_after_gate,min_timewarp,timewarp_tick,unix_time\n";
        s += fmt::format("{},{},{},{},{:.4g},{},{}\n", g_ftIndex, t.text, result, g_ftAfter, g_ftMinWarp, g_ftWarpTick,
                         (long long)std::time(nullptr));
        (void)geode::utils::file::writeString(path, s);
        (void)geode::utils::file::writeString(saveFile(fmt::format("force_{}.csv", g_ftIndex)), g_ftLog);
        Notification::create(fmt::format("MemLeak Lab: test '{}' -> {}", t.text, result),
                             std::string(result) == "PASS" ? NotificationIcon::Success : NotificationIcon::Warning, 4.f)->show();
        if (g_autoRestart) queueRestart();
    }

    void forceStep(GJBaseGameLayer* l) {
        if (g_mode != Mode::Force || g_ftDone) return;
        float px = playerX(l);
        if (!g_ftStarted && px >= INJECT_X && px < 32000.f) {
            g_ftStarted = true;
            int next = Mod::get()->getSavedValue<int>(g_seedKey, 0);
            if (next >= (int)g_forceTests.size()) {
                Notification::create("MemLeak Lab: all force tests done", NotificationIcon::Success)->show();
                g_ftDone = true;
                return;
            }
            g_ftIndex = next;
            Mod::get()->setSavedValue<int>(g_seedKey, next + 1);
            Notification::create(fmt::format("MemLeak Lab: force test {}/{}: {}", next + 1, (int)g_forceTests.size(),
                                             g_forceTests[next].text), NotificationIcon::Info)->show();
            g_ftLog = "after,player_x,timewarp,x397,y397,x400,y400,x403,y403,mx421,my421,mx428,my428,mx431,my431,gx_a,gy_a,gx_b,gy_b\n";
        }
        if (g_ftIndex < 0) return;
        auto const& t = g_forceTests[g_ftIndex];
        // At the end check: put each planet on its marker (+ offset) and stop the orbit pull on it.
        if (!g_ftHolding && px >= GATE_X) {
            g_ftHolding = true;
            for (int i = 0; i < 3; i++) {
                auto m = g_marker[PAIR[i]];
                if (!g_planet[i] || !m) continue;
                double ox = t.kick ? 0 : t.x, oy = t.kick ? 0 : t.y;
                movePlanet(l, i, m->m_positionX + ox - g_planet[i]->m_positionX, m->m_positionY + oy - g_planet[i]->m_positionY);
            }
        }
        if (!g_ftHolding) return;
        g_ftAfter++;
        if (t.kick && !g_ftKicked && g_ftAfter >= t.tick) {
            g_ftKicked = true;
            for (int i = 0; i < 3; i++) if (PG[i] == t.planet) movePlanet(l, i, 5.0, 0.0);
        }
        float warp = l->m_gameState.m_timeWarp;
        if (warp < g_ftMinWarp - 1e-4f) { g_ftMinWarp = warp; if (g_ftWarpTick < 0) g_ftWarpTick = g_ftAfter; }
        if (g_ftAfter <= 200) {
            g_ftLog += fmt::format("{},{:.9g},{:.4g}", g_ftAfter, px, warp);
            for (int i = 0; i < 3; i++) g_ftLog += g_planet[i] ? fmt::format(",{:.17g},{:.17g}", g_planet[i]->m_positionX, g_planet[i]->m_positionY) : std::string(",,");
            for (int i = 0; i < 3; i++) g_ftLog += g_marker[i] ? fmt::format(",{:.17g},{:.17g}", g_marker[i]->m_positionX, g_marker[i]->m_positionY) : std::string(",,");
            for (int i = 0; i < 2; i++) g_ftLog += g_gate[i] ? fmt::format(",{:.17g},{:.17g}", g_gate[i]->m_positionX, g_gate[i]->m_positionY) : std::string(",,");
            g_ftLog += '\n';
        }
        // The fake crash slows time down. No slowdown well after the last check = pass.
        if (g_ftWarpTick >= 0 && g_ftAfter >= g_ftWarpTick + 30) finishForce(l, "FAIL");
        else if (g_ftWarpTick < 0 && g_ftAfter >= 300) finishForce(l, "PASS");
    }
}

namespace {
    bool g_setupWritten = false, g_finished = false;
    long long g_stamp = 0;

    void writeSetup(PlayLayer* pl) {
        std::string s = "MemLeak Lab setup report\n";
        s += fmt::format("gd_version={}\ngeode_version={}\n", Loader::get()->getGameVersion(), Loader::get()->getVersion().toVString());
        s += fmt::format("level_name={}\nlevel_id={}\n", std::string(pl->m_level->m_levelName), (int)pl->m_level->m_levelID);
        {
            std::string ls = pl->m_level->m_levelString;
            unsigned long long h = 1469598103934665603ULL;
            for (unsigned char c : ls) { h ^= c; h *= 1099511628211ULL; }
            s += fmt::format("level_version={}\nlevel_game_version={}\nlevel_string_len={}\nlevel_string_fnv64={:016x}\nobjects_loaded={}\n",
                             (int)pl->m_level->m_levelVersion, (int)pl->m_level->m_gameVersion, ls.size(), h,
                             pl->m_objects ? (int)pl->m_objects->count() : -1);
            static bool dumped = false;
            if (!dumped && !ls.empty()) { dumped = true; (void)geode::utils::file::writeString(saveFile(fmt::format("level_{}.txt", g_stamp)), ls); }
        }
        auto ws = CCDirector::get()->getWinSize();
        s += fmt::format("win_size={}x{}\n", ws.width, ws.height);
        if (auto v = CCDirector::get()->getOpenGLView()) { auto fs = v->getFrameSize(); s += fmt::format("frame_size={}x{}\n", fs.width, fs.height); }
        s += fmt::format("animation_interval={} (fps cap {:.1f})\n", CCDirector::get()->getAnimationInterval(), 1.0 / CCDirector::get()->getAnimationInterval());
        s += "game_variables_on=";
        for (int i = 1; i <= 250; i++) { auto key = fmt::format("{:04}", i); if (GameManager::get()->getGameVariable(key.c_str())) s += key + " "; }
        s += "\nmods=\n";
        for (auto m : Loader::get()->getAllMods()) s += fmt::format("  {} {} enabled={}\n", m->getID(), m->getVersion().toVString(), m->isOrWillBeEnabled());
#ifdef GEODE_IS_WINDOWS
        {
            using RtlGetVersionFn = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
            RTL_OSVERSIONINFOW vi{}; vi.dwOSVersionInfoSize = sizeof(vi);
            if (auto f = (RtlGetVersionFn)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion")) f(&vi);
            s += fmt::format("windows={}.{}.{}\n", vi.dwMajorVersion, vi.dwMinorVersion, vi.dwBuildNumber);
            s += fmt::format("wine={}\n", GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") ? "yes" : "no");
            int r[4]; char brand[49] = {0};
            __cpuid(r, 0x80000000);
            if ((unsigned)r[0] >= 0x80000004) { for (int k = 0; k < 3; k++) { __cpuid(r, 0x80000002 + k); memcpy(brand + 16 * k, r, 16); } }
            __cpuid(r, 1); bool fma = (r[2] >> 12) & 1, avx = (r[2] >> 28) & 1;
            __cpuidex(r, 7, 0); bool avx2 = (r[1] >> 5) & 1;
            s += fmt::format("cpu={}\ncpu_fma={} cpu_avx={} cpu_avx2={}\n", brand, fma, avx, avx2);
            s += fmt::format("mxcsr={:x} x87_cw={:x}\n", (unsigned)_mm_getcsr(), (unsigned)_control87(0, 0));
            HMODULE mods[1024]; DWORD need = 0;
            if (EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &need)) {
                s += "loaded_dlls=\n";
                for (DWORD k = 0; k < need / sizeof(HMODULE) && k < 1024; k++) {
                    char name[MAX_PATH] = {0};
                    if (GetModuleBaseNameA(GetCurrentProcess(), mods[k], name, MAX_PATH)) s += fmt::format("  {}\n", name);
                }
            }
        }
#endif
        (void)geode::utils::file::writeString(saveFile(fmt::format("setup_{}.txt", g_stamp)), s);
    }

    uint32_t crc32_of(const unsigned char* d, size_t n) {
        static uint32_t t[256]; static bool init = false;
        if (!init) { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : (c >> 1); t[i] = c; } init = true; }
        uint32_t c = 0xFFFFFFFFu; for (size_t i = 0; i < n; i++) c = t[(c ^ d[i]) & 0xFF] ^ (c >> 8); return c ^ 0xFFFFFFFFu;
    }
    void put16(std::string& b, uint16_t v) { b.push_back((char)(v & 0xFF)); b.push_back((char)((v >> 8) & 0xFF)); }
    void put32(std::string& b, uint32_t v) { for (int i = 0; i < 4; i++) b.push_back((char)((v >> (8 * i)) & 0xFF)); }
    std::string baseName(std::string const& p) { auto i = p.find_last_of("/\\"); return i == std::string::npos ? p : p.substr(i + 1); }

    // Build a (stored, uncompressed) zip from the given full paths. Returns true on success.
    std::filesystem::path fsPath(std::string const& utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); }
    std::string utf8Of(std::filesystem::path const& p) { auto u = p.u8string(); return std::string(u.begin(), u.end()); }
    using ZipEntry = std::pair<std::filesystem::path, std::string>;   // file on disk, name inside the zip

    // Look for Mega Hack's settings (Geode-mod or standalone) and return copies to put in the zip. Read only.
    std::vector<ZipEntry> findMegaHackFiles(std::string& report) {
        namespace fs = std::filesystem;
        std::vector<ZipEntry> found; std::set<std::string> seen; size_t total = 0;
        auto lower = [](std::string x) { for (auto& c : x) c = (char)std::tolower((unsigned char)c); return x; };
        auto isMH = [&](std::string const& n) { auto l = lower(n); return l.find("megahack") != std::string::npos || l.find("mega hack") != std::string::npos ||
                                                    l.find("mega_hack") != std::string::npos || l.find("hackpro") != std::string::npos || l.find("absolllute") != std::string::npos; };
        auto skipExt = [&](fs::path const& p) { auto e = lower(utf8Of(p.extension())); return e == ".dll" || e == ".exe" || e == ".dylib" || e == ".so" || e == ".geode" || e == ".png" || e == ".ogg" || e == ".mp3" || e == ".ttf"; };
        auto add = [&](fs::path const& f, std::string const& tag) {
            std::error_code ec;
            if (!fs::is_regular_file(f, ec) || skipExt(f)) return;
            auto sz = fs::file_size(f, ec); if (ec || sz > 4u * 1024 * 1024 || total + sz > 24u * 1024 * 1024 || found.size() >= 300) return;
            auto key = utf8Of(fs::weakly_canonical(f, ec)); if (!seen.insert(key).second) return;
            std::string name = "megahack/" + tag + "/" + utf8Of(f.filename());
            for (int i = 2; std::any_of(found.begin(), found.end(), [&](ZipEntry const& z) { return z.second == name; }); i++)
                name = fmt::format("megahack/{}/{}_{}", tag, i, utf8Of(f.filename()));
            found.push_back({f, name}); total += sz;
            report += fmt::format("  {}  ({} bytes)\n", utf8Of(f), sz);
        };
        auto addDir = [&](fs::path const& d, std::string const& tag) {
            std::error_code ec;
            for (auto it = fs::recursive_directory_iterator(d, fs::directory_options::skip_permission_denied, ec);
                 !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (it.depth() > 3) { it.disable_recursion_pending(); continue; }
                add(it->path(), tag + "/" + utf8Of(it->path().parent_path().lexically_relative(d)));
            }
        };
        // scan a root: anything Mega-Hack-named up to `depth` levels down
        auto scan = [&](fs::path const& root, std::string const& tag, int depth) {
            std::error_code ec;
            if (root.empty() || !fs::is_directory(root, ec)) return;
            for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
                 !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                auto nm = utf8Of(it->path().filename());
                if (isMH(nm)) {
                    if (it->is_directory(ec)) { addDir(it->path(), tag + "/" + nm); it.disable_recursion_pending(); }
                    else add(it->path(), tag);
                    continue;
                }
                if (it.depth() >= depth) it.disable_recursion_pending();
            }
        };
        report += "megahack_files=\n";
        try {
            scan(fsPath(Mod::get()->getSaveDir().string()).parent_path(), "geode_saves", 0);
            scan(fsPath(dirs::getModConfigDir().string()), "geode_config", 0);
            scan(fsPath(dirs::getGameDir().string()), "gd_folder", 3);
            scan(fsPath(dirs::getSaveDir().string()), "gd_save", 2);
#ifdef GEODE_IS_WINDOWS
            for (auto var : { "LOCALAPPDATA", "APPDATA" }) {
                char buf[MAX_PATH * 2] = {0};
                if (GetEnvironmentVariableA(var, buf, sizeof(buf))) scan(fs::path(buf), lower(var), 0);
            }
#endif
        } catch (...) { report += "  (search error)\n"; }
        if (found.empty()) report += "  none found\n";
        return found;
    }

    bool writeZip(asp::fs::Path const& zipPath, std::vector<ZipEntry> const& entries) {
        std::string out, central; uint32_t count = 0;
        for (auto& [p, name] : entries) {
            std::ifstream in(p, std::ios::binary);
            if (!in) continue;
            std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            uint32_t crc = crc32_of((const unsigned char*)data.data(), data.size());
            uint32_t off = (uint32_t)out.size();
            // local file header
            put32(out, 0x04034b50); put16(out, 20); put16(out, 0); put16(out, 0); put16(out, 0); put16(out, 0);
            put32(out, crc); put32(out, (uint32_t)data.size()); put32(out, (uint32_t)data.size());
            put16(out, (uint16_t)name.size()); put16(out, 0); out += name; out += data;
            // central directory record
            put32(central, 0x02014b50); put16(central, 20); put16(central, 20); put16(central, 0); put16(central, 0);
            put16(central, 0); put16(central, 0); put32(central, crc); put32(central, (uint32_t)data.size()); put32(central, (uint32_t)data.size());
            put16(central, (uint16_t)name.size()); put16(central, 0); put16(central, 0); put16(central, 0); put16(central, 0);
            put32(central, 0); put32(central, off); central += name;
            count++;
        }
        if (!count) return false;
        uint32_t cdOff = (uint32_t)out.size();
        out += central;
        put32(out, 0x06054b50); put16(out, 0); put16(out, 0); put16(out, (uint16_t)count); put16(out, (uint16_t)count);
        put32(out, (uint32_t)central.size()); put32(out, cdOff); put16(out, 0);
        std::ofstream o(zipPath.string(), std::ios::binary); if (!o) return false; o.write(out.data(), out.size()); return (bool)o;
    }

    void copyPathToClipboard(asp::fs::Path const& pathObj) {
#ifdef GEODE_IS_WINDOWS
        std::string utf8Path = pathObj.string();
        int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(), -1, nullptr, 0);
        if (wlen <= 0) return;
        std::vector<wchar_t> w(wlen); MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(), -1, w.data(), wlen);
        size_t bytes = sizeof(DROPFILES) + (size_t)(wlen + 1) * sizeof(wchar_t);
        HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes); if (!h) return;
        auto* df = (DROPFILES*)GlobalLock(h);
        df->pFiles = sizeof(DROPFILES); df->pt.x = 0; df->pt.y = 0; df->fNC = FALSE; df->fWide = TRUE;
        wchar_t* dst = (wchar_t*)((char*)df + sizeof(DROPFILES));
        memcpy(dst, w.data(), (size_t)wlen * sizeof(wchar_t)); dst[wlen] = 0; // extra null terminates the list
        GlobalUnlock(h);
        if (OpenClipboard(nullptr)) { EmptyClipboard(); SetClipboardData(CF_HDROP, h); CloseClipboard(); } else GlobalFree(h);
#else
        (void)pathObj;
#endif
    }
}

class $modify(MLPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        readSettings();
        auto stamp = (long long)std::time(nullptr);
        g_stamp = stamp; g_finished = false;
        g_buf = tickHeader();
        g_fbuf = "call,tick,run_tick,phase,started,dt,group,objectKey,otherKey,controlId,unk,finished,doStart,startedFlag,processed" +
                 planetHeader() + "\n";
        g_path = saveFile(fmt::format("memleak_{}.csv", stamp));
        g_fpath = saveFile(fmt::format("memleak_{}_follow.csv", stamp));
        g_mpath = saveFile(fmt::format("memleak_{}_moves.csv", stamp));
        g_tpath = saveFile(fmt::format("memleak_{}_triggers.csv", stamp));
        g_mbuf = "tick,run_tick,phase,planet,count,dx,dy,lockPlayerY,px_before,py_before,px_after,py_after\n";
        g_tbuf = "trigger_ptr,group,objectKey,otherKey,mode,acceleration,accelVar,maxSpeed,maxSpeedVar,startSpeed,startSpeedVar,"
                 "startDir,startDirVar,startSpeedRef,startDirRef,delay,delayVar,xOnly,yOnly,maxRange,maxRangeVar,maxRangeRef,"
                 "steer,steerVar,steerLowOn,steerLow,steerHighOn,steerHigh,speedLow,speedHigh,breakForce,breakAngle,breakSteer,"
                 "breakSteerLimit,targetDir,ignoreDisabled,rotateDir,rotOffset,nearAccel,nearAccelVar,nearDist,nearDistVar,"
                 "nearFriction,nearFrictionVar,friction,frictionVar,easing,easingVar,rotEasing,rotDeadZ,priority,exclusive,startMode,"
                 "p310,p311,p312,p313,p314,p315\n";
        g_dumpedTriggers.clear();
        g_active = true; g_announced = false;
        g_tick = 0; g_time = 0.0; g_call = 0;
        resetRunState();
        resetForceState();
        g_warpResets = 0;
        findObjects(this);
        flushLogs();
        writeSetup(this);
        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        if (!g_active) return;
        readSettings();
        resetRunState();
        resetForceState();
        findObjects(this);
        if (g_mode == Mode::Log) { writeTickRow(this, g_buf, "reset", 0.f, 0); flushLogs(); }
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (g_active && g_noclip && object != m_anticheatSpike) return;
        PlayLayer::destroyPlayer(player, object);
    }

    void levelComplete() {
        if (g_active) {
            appendResult(fmt::format("{},{},LEVEL_COMPLETE,{},{},,,,,,,,,,,,,,,,,,,,{}\n", g_runIndex, g_runSeed, g_turbo, g_runTick,
                                     (long long)std::time(nullptr)));
        }
        PlayLayer::levelComplete();
    }

    void onQuit() {
        flushLogs();
        g_active = false;
        g_buf.clear(); g_fbuf.clear(); g_traj.clear(); g_mbuf.clear(); g_tbuf.clear();
        PlayLayer::onQuit();
    }
};

class $modify(MLLayer, GJBaseGameLayer) {
    // Swallow all jump input while a verifier log is running, so his taps can't disturb the run (noclip carries him through).
    void handleButton(bool down, int button, bool isPlayer1) {
        if (g_active && g_mode == Mode::Log) return;
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void update(float dt) {
        int k = (g_active && PlayLayer::get() == static_cast<GJBaseGameLayer*>(this)) ? g_turbo : 1;
        for (int i = 0; i < k; i++) {
            GJBaseGameLayer::update(dt);
            if (g_restartQueued) break;   // let the restart happen before running more steps
        }
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        if (!g_active || !PlayLayer::get()) return;
        g_tick++; g_runTick++; g_time += dt;
        // Block the fake crash's slow-motion so the planets keep moving at normal speed after a failed check.
        if (g_blockCrash && g_mode != Mode::Force && inPlanetArea(this) && m_gameState.m_timeWarp != 1.f) {
            m_gameState.m_timeWarp = 1.f;
            g_warpResets++;
        }
        if (foundCount() < 6 && (g_tick % 60) == 1) findObjects(this);
        int flags = (isHalfTick ? 1 : 0) | (isLastTick ? 2 : 0);
        if (g_mode == Mode::Log && inPlanetArea(this)) {
            writeTickRow(this, g_buf, "t", dt, flags);
            if (++g_rows >= 2000) flushLogs();
        }
        seedTestStep(this, dt, flags);
        forceStep(this);
        if (g_mode == Mode::Log && !g_finished && playerX(this) > 36500.f) {
            g_finished = true;
            flushLogs();
            if (auto pl = PlayLayer::get()) writeSetup(pl);
            auto zip = saveFile(fmt::format("memleak_{}.zip", g_stamp));
            std::vector<ZipEntry> files;
            for (auto const& p : { g_path, g_fpath, g_mpath, g_tpath,
                                   saveFile(fmt::format("setup_{}.txt", g_stamp)), saveFile(fmt::format("level_{}.txt", g_stamp)) }) {
                auto fp = fsPath(p.string()); files.push_back({fp, utf8Of(fp.filename())});
            }
            std::string mhReport;
            auto mh = findMegaHackFiles(mhReport);
            auto mhList = saveFile(fmt::format("megahack_{}.txt", g_stamp));
            (void)geode::utils::file::writeString(mhList, mhReport);
            files.push_back({fsPath(mhList.string()), fmt::format("megahack_{}.txt", g_stamp)});
            files.insert(files.end(), mh.begin(), mh.end());
            if (writeZip(zip, files)) copyPathToClipboard(zip);
        }
    }

    void processAdvancedFollowAction(AdvancedFollowInstance& instance, bool started, float dt) {
        if (g_active && g_mode == Mode::Force && g_ftHolding &&
            (instance.m_group == 397 || instance.m_group == 400 || instance.m_group == 403)) return;
        bool log = g_active && g_mode == Mode::Log && PlayLayer::get() &&
                   (instance.m_group == 397 || instance.m_group == 400 || instance.m_group == 403) && inPlanetArea(this);
        long long id = 0;
        auto row = [&](char const* phase) {
            g_fbuf += fmt::format("{},{},{},{},{},{:.9g},{},{},{},{},{},{},{},{},{}",
                id, g_tick, g_runTick, phase, started ? 1 : 0, dt, instance.m_group, instance.m_objectKey,
                instance.m_otherObjectKey, instance.m_controlId, instance.m_relatedToGJGameStateUnkUint7,
                instance.m_finished ? 1 : 0, instance.m_doStart ? 1 : 0, instance.m_started ? 1 : 0, instance.m_processed ? 1 : 0);
            addPlanetState(g_fbuf, this);
            g_fbuf += '\n';
        };
        if (log) {
            id = ++g_call; row("before");
            auto t = instance.m_gameObject;
            if (t && std::find(g_dumpedTriggers.begin(), g_dumpedTriggers.end(), (void*)t) == g_dumpedTriggers.end()) {
                g_dumpedTriggers.push_back((void*)t);
                g_tbuf += fmt::format("{},{},{},{},{}", (void*)t, instance.m_group, instance.m_objectKey, instance.m_otherObjectKey, t->m_followMode);
                float fs[] = {t->m_acceleration, t->m_accelerationVariance, t->m_maxSpeed, t->m_maxSpeedVariance, t->m_startSpeed,
                              t->m_startSpeedVariance, t->m_startDirection, t->m_startDirectionVariance};
                for (float f : fs) g_tbuf += fmt::format(",{:.9g}", f);
                g_tbuf += fmt::format(",{},{},{:.9g},{:.9g},{},{},{:.9g},{:.9g},{},{:.9g},{:.9g},{},{:.9g},{},{:.9g}",
                    t->m_startSpeedReference, t->m_startDirectionReference, t->m_delay, t->m_delayVariance,
                    t->m_xOnly ? 1 : 0, t->m_yOnly ? 1 : 0, t->m_maxRange, t->m_maxRangeVariance, t->m_maxRangeReference,
                    t->m_steerForce, t->m_steerForceVariance, t->m_steerForceLowEnabled ? 1 : 0, t->m_steerForceLow,
                    t->m_steerForceHighEnabled ? 1 : 0, t->m_steerForceHigh);
                float gs[] = {t->m_speedRangeLow, t->m_speedRangeHigh, t->m_breakForce, t->m_breakAngle, t->m_breakSteerForce,
                              t->m_breakSteerSpeedLimit};
                for (float f : gs) g_tbuf += fmt::format(",{:.9g}", f);
                g_tbuf += fmt::format(",{},{},{},{:.9g}", t->m_targetDirection ? 1 : 0, t->m_ignoreDisabled ? 1 : 0,
                                      t->m_rotateDirection ? 1 : 0, t->m_rotationOffset);
                float hs[] = {t->m_nearAcceleration, t->m_nearAccelerationVariance, t->m_nearDistance, t->m_nearDistanceVariance,
                              t->m_nearFriction, t->m_nearFrictionVariance, t->m_friction, t->m_frictionVariance, t->m_easing,
                              t->m_easingVariance, t->m_rotateEasing, t->m_rotateDeadZ};
                for (float f : hs) g_tbuf += fmt::format(",{:.9g}", f);
                g_tbuf += fmt::format(",{},{},{}", t->m_priority, t->m_exclusive ? 1 : 0, t->m_startMode);
                float ps[] = {t->m_property310, t->m_property311, t->m_property312, t->m_property313, t->m_property314, t->m_property315};
                for (float f : ps) g_tbuf += fmt::format(",{:.9g}", f);
                g_tbuf += '\n';
            }
        }
        auto prevPhase = g_phase; g_phase = "advfollow";
        GJBaseGameLayer::processAdvancedFollowAction(instance, started, dt);
        g_phase = prevPhase;
        if (log) row("after");
    }

    void processMoveActionsStep(float dt, bool visibleFrame) {
        auto prevPhase = g_phase; g_phase = visibleFrame ? "move_visible" : "move";
        GJBaseGameLayer::processMoveActionsStep(dt, visibleFrame);
        g_phase = prevPhase;
    }

    void moveObjects(CCArray* objects, double dx, double dy, bool lockPlayerY) {
        int which = -1;
        if (g_active && g_mode == Mode::Log && objects && PlayLayer::get() && inPlanetArea(this)) {
            for (auto obj : CCArrayExt<GameObject*>(objects)) {
                for (int i = 0; i < 3; i++) if (obj == g_planet[i]) which = i;
                if (obj == g_marker[1]) which = 3;
                if (which >= 0) break;
            }
        }
        double bx = 0, by = 0;
        GameObject* o = which < 0 ? nullptr : (which == 3 ? g_marker[1] : g_planet[which]);
        if (o) { bx = o->m_positionX; by = o->m_positionY; }
        GJBaseGameLayer::moveObjects(objects, dx, dy, lockPlayerY);
        if (o) {
            g_mbuf += fmt::format("{},{},{},{},{},{:.17g},{:.17g},{},{:.17g},{:.17g},{:.17g},{:.17g}\n", g_tick, g_runTick, g_phase,
                which == 3 ? 428 : PG[which], objects->count(), dx, dy, lockPlayerY ? 1 : 0, bx, by, o->m_positionX, o->m_positionY);
        }
    }
};
