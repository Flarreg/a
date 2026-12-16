// MemLeak Lab v3.4 (Geode 6.1.0, GD 2.2091) for the level MEMORY LEAK (GDC2 version).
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

using namespace geode::prelude;

namespace {
    // ---------------------------------------------------------------- settings
    enum class Mode { Log, Sweep, Verify, Force };
    Mode g_mode = Mode::Log;
    int g_turbo = 1;
    bool g_autoRestart = true;
    bool g_noclip = true;
    // Auto test: practice checkpoints + forced deaths at set x positions, so nobody has to play.
    bool g_auto = false, g_allowDeath = false, g_autoWarned = false, g_autoOff = false;
    struct AutoStep { bool die; float x; };
    std::vector<AutoStep> g_autoSteps; size_t g_autoIdx = 0;
    int g_autoBad = 0, g_postTicks = 0;
    // Macro workflow: attempt A (practice, noclip, automatic window deaths) enters the code the intended way and
    // carries it through the gate into I574; the mod then leaves practice and restarts, and attempt B is a normal
    // run for the user's macro bot, logged in full.
    bool g_macro = false; long long g_macroCode = 0; bool g_macroEntered = false; bool g_macroDone = false;
    const float WIN_OPEN[24] = {1290,2490,3930,5490,7230,8160,10590,11220,12900,14760,16800,17340,18000,20790,21660,22110,23400,25860,27360,27840,29940,33150,33840,35520};
    float g_freezeX = 0.f; bool g_freezeDone = false;
    // speed override "x:speed;x:speed" (GD speed values: 0.7 = 0.5x, 0.9 = 1x, 1.1 = 2x, 1.3 = 3x, 1.6 = 4x)
    struct SpeedStep { float x, speed; }; std::vector<SpeedStep> g_speedSteps; size_t g_speedIdx = 0;
    // portal assist: hold the player at a real speed portal's height as it passes, so GD's own collision takes the portal
    struct Assist { GameObject* obj; bool used; bool holding = false; };
    std::string g_assistLog = "event,tick,player_x,portal_x,portal_id,y_or_want,speed,result\n";
    std::vector<Assist> g_assist; std::vector<float> g_assistX; bool g_realPath = false;   // fire the level's own orbit Stop (group 151) at this x   // how many Auto steps could not be read
    // "cp X" / "die X", separated by ';' or ','. Anything else is skipped and counted in g_autoBad.
    std::vector<AutoStep> parseAutoSteps(std::string const& s) {
        std::vector<AutoStep> out; std::string tok; g_autoBad = 0;
        for (size_t i = 0; i <= s.size(); i++) {
            char c = i < s.size() ? s[i] : ';';
            if (c != ';' && c != ',') { tok += c; continue; }
            auto a = tok.find_first_not_of(" \t"), b = tok.find_last_not_of(" \t");
            tok = a == std::string::npos ? "" : tok.substr(a, b - a + 1);
            if (!tok.empty()) {
                bool die = tok.rfind("die", 0) == 0, cp = tok.rfind("cp", 0) == 0;
                char const* num = tok.c_str() + (die ? 3 : 2);
                char* end = nullptr;
                double x = (die || cp) ? std::strtod(num, &end) : 0.0;
                bool ok = (die || cp) && end != num && x > 0.0;
                if (ok) { while (*end == ' ' || *end == '\t') end++; ok = *end == 0; }
                if (ok) out.push_back({die, (float)x}); else g_autoBad++;
            }
            tok.clear();
        }
        return out;
    }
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
        g_freezeX = (float)Mod::get()->getSettingValue<double>("freeze-x");
        {
            g_assistX.clear();
            std::string ss = Mod::get()->getSettingValue<std::string>("portal-assist") + ";", tok;
            for (char c : ss) { if (c == ';' || c == ',') { char* e = nullptr; float x = std::strtof(tok.c_str(), &e); if (e != tok.c_str() && std::isfinite(x)) g_assistX.push_back(x); tok.clear(); } else if (c != ' ') tok += c; }
            g_realPath = Mod::get()->getSettingValue<bool>("real-path");
            if (g_realPath && g_assistX.empty()) g_assistX = {3022.f, 3082.f, 7935.f, 21375.f, 21510.f, 32685.f};
        }
        {
            g_speedSteps.clear();
            std::string ss = Mod::get()->getSettingValue<std::string>("speed-override"), tok;
            ss += ';';
            for (char c : ss) {
                if (c == ';' || c == ',') {
                    auto k = tok.find(':');
                    if (k != std::string::npos) {
                        char* e1 = nullptr; char* e2 = nullptr;
                        std::string a = tok.substr(0, k), b = tok.substr(k + 1);
                        float x = std::strtof(a.c_str(), &e1), sp = std::strtof(b.c_str(), &e2);
                        if (e1 != a.c_str() && e2 != b.c_str() && std::isfinite(x) && sp > 0.f && sp < 3.f) g_speedSteps.push_back({x, sp});
                    }
                    tok.clear();
                } else if (c != ' ') tok += c;
            }
            std::sort(g_speedSteps.begin(), g_speedSteps.end(), [](auto& p, auto& q) { return p.x < q.x; });
        }
        g_auto = Mod::get()->getSettingValue<bool>("auto-test");
        if (g_auto) { g_mode = Mode::Log; g_noclip = true; g_autoSteps = parseAutoSteps(Mod::get()->getSettingValue<std::string>("auto-steps")); }
        g_macro = Mod::get()->getSettingValue<bool>("macro-mode");
        g_macroCode = Mod::get()->getSettingValue<int64_t>("macro-code");
        g_macroEntered = Mod::get()->getSavedValue<int64_t>("macro-entered", -1) == g_macroCode;
        if (g_macro) {
            g_mode = Mode::Log; g_macroDone = false;
            if (g_macroCode > 0 && !g_macroEntered) {
                // attempt A: enter the code through the windows (window k is worth 2^(k-1))
                g_auto = true; g_noclip = true; g_autoSteps.clear(); g_autoBad = 0;
                for (int k = 0; k < 24; k++) if ((g_macroCode >> k) & 1) {
                    g_autoSteps.push_back({false, WIN_OPEN[k] + 50.f});
                    g_autoSteps.push_back({true, WIN_OPEN[k] + 70.f});
                }
            } else {
                // attempt B: the macro plays a normal run; no noclip, no assists
                g_auto = false; g_noclip = false; g_assistX.clear(); g_speedSteps.clear(); g_freezeX = 0.f;
            }
        }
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
        b += '\n';
    }
    std::string tickHeader() {
        return "tag,tick,run_tick,time,dt,flags,player_x,player_y,cam_x,cam_y,i574,i629,i628,i2003,sec_l,sec_r,sec_b,sec_t,"
               "i415,i407,i421,i428,i431,i567,i553,i588,i597,i1108,i1110,n_follow" + planetHeader() +
               ",mx421,my421,mpx421,mpy421,mx428,my428,mpx428,mpy428,mx431,my431,mpx431,mpy431,gx_a,gy_a,gx_b,gy_b,warp,warp_resets\n";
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
    bool g_trajWritten = false;

    void resetRunState() {
        g_runIndex = -1; g_runSeed = 0;
        g_injected = g_recorded = g_restartQueued = false;
        g_lfsrState = 0; g_havePreGate = false; g_lastPass = false; g_runTick = 0; g_trajWritten = false;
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
        float post = g_realPath ? 120.f : 0.f;   // real path: keep the trajectory through the +30/+53/+76 checks
        if (g_injected && g_recorded && g_realPath && px < GATE_X + post) writeTickRow(l, g_traj, "t", dt, flags);
        if (g_injected && g_recorded && g_realPath && !g_trajWritten && px >= GATE_X + post) {
            g_trajWritten = true;
            (void)geode::utils::file::writeString(g_trajPath, g_traj); g_traj.clear();
        }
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
            if (!g_realPath) {
                if (g_mode == Mode::Sweep || pass) (void)geode::utils::file::writeString(g_trajPath, g_traj);
                g_traj.clear();
            }
            if (pass) {
                Notification::create(fmt::format("MemLeak Lab: SEED {} LANDS ON THE MARKERS!", g_runSeed),
                                     NotificationIcon::Success, 10.f)->show();
            }
        }
        // 4. A little after the check, restart for the next seed.
        if (g_recorded && g_autoRestart && !g_lastPass && px >= GATE_X + (g_realPath ? post + 10.f : 60.f)) queueRestart();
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
    bool g_assistBound = false;
    void bindAssist(GJBaseGameLayer* l) {
        g_assistBound = true; g_assist.clear();
        if (g_assistX.empty() || !l->m_objects) return;
        for (float want : g_assistX) {
            GameObject* best = nullptr; double bd = 25.0;
            for (auto o : CCArrayExt<GameObject*>(l->m_objects)) {
                int id = o->m_objectID;
                if (id != 200 && id != 201 && id != 202 && id != 203 && id != 1334) continue;
                double d = std::fabs(o->m_positionX - want);
                if (d < bd) { bd = d; best = o; }
            }
            if (best) g_assist.push_back({best, false, false});
            g_assistLog += fmt::format("bind,{},{:.2f},{},{},{},,\n", g_tick, want, best ? best->m_objectID : -1, best ? best->m_positionX : 0.0, best ? best->m_positionY : 0.0);
        }
        (void)geode::utils::file::writeString(saveFile("assist_log.csv"), g_assistLog);
    }
}

class $modify(MLPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        readSettings();
        auto stamp = (long long)std::time(nullptr);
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
        g_active = Mod::get()->getSettingValue<bool>("enabled"); g_announced = false;
        g_tick = 0; g_time = 0.0; g_call = 0;
        resetRunState();
        resetForceState();
        g_warpResets = 0;
        g_autoIdx = 0; g_autoWarned = false; g_autoOff = false; g_freezeDone = false; g_speedIdx = 0;
        findObjects(this);
        g_assist.clear(); g_assistBound = false;
        flushLogs();
        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        if (!Mod::get()->getSettingValue<bool>("enabled")) { g_active = false; return; }
        if (!g_active) return;
        readSettings();
        resetRunState();
        resetForceState();
        findObjects(this);
        if (g_auto && !g_autoSteps.empty() && playerX(this) < g_autoSteps[0].x - 5.f) g_autoIdx = 0;   // restarted from the beginning
        if (g_freezeX > 0.f && playerX(this) < g_freezeX) g_freezeDone = false;
        { size_t k = 0; while (k < g_speedSteps.size() && g_speedSteps[k].x <= playerX(this)) k++; g_speedIdx = k; }
        for (auto& a : g_assist) { a.used = a.obj && a.obj->m_positionX + 15.0 < playerX(this); a.holding = false; }
        if (g_mode == Mode::Log) { writeTickRow(this, g_buf, "reset", 0.f, 0); flushLogs(); g_postTicks = 12; }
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
        g_buf.clear(); g_fbuf.clear(); g_traj.clear(); g_mbuf.clear(); g_tbuf.clear();
        PlayLayer::onQuit();
    }
};

class $modify(MLLayer, GJBaseGameLayer) {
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
        if (!g_announced && (foundCount() == 6 || g_tick >= 1200)) {
            int f = foundCount();
            char const* m = g_mode == Mode::Log ? "Log only" : (g_mode == Mode::Sweep ? "Seed sweep" : (g_mode == Mode::Force ? "Force test" : "Verify"));
            Notification::create(fmt::format("MemLeak Lab ({}): {}/6 objects found", m, f),
                                 f == 6 ? NotificationIcon::Success : NotificationIcon::Warning)->show();
            g_announced = true;
        }
        int flags = (isHalfTick ? 1 : 0) | (isLastTick ? 2 : 0);
        if (g_mode == Mode::Log && (inPlanetArea(this) || g_postTicks > 0)) {
            if (g_postTicks > 0) g_postTicks--;
            writeTickRow(this, g_buf, inPlanetArea(this) ? "t" : "post", dt, flags);
            if (++g_rows >= 2000) flushLogs();
        }
        seedTestStep(this, dt, flags);
        forceStep(this);
        if (g_macro && PlayLayer::get()) {
            auto pl = PlayLayer::get(); float x = playerX(this);
            if (g_macroCode > 0 && !g_macroEntered && pl->m_isPracticeMode && x >= 35800.f && !g_restartQueued) {
                // code is in I629 and was copied to I574 at the gate (x 35775): keep it, leave practice, restart
                Mod::get()->setSavedValue<int64_t>("macro-entered", g_macroCode);
                writeTickRow(this, g_buf, "macro_entered", 0.f, 0); flushLogs();
                Notification::create(fmt::format("Code {} entered. Restarting for your macro run", g_macroCode), NotificationIcon::Success, 3.f)->show();
                pl->togglePracticeMode(false);
                queueRestart();
            }
            if (g_macroEntered && !pl->m_isPracticeMode && !g_macroDone && x >= 36400.f) {
                g_macroDone = true;
                Mod::get()->setSavedValue<int64_t>("macro-entered", -1);   // the run reset I574 at the gate; next attempt re-enters
                flushLogs();
                Notification::create("Macro run logged. Send the memleak_*.csv files", NotificationIcon::Success, 6.f)->show();
            }
        }
        if (!g_assistBound && !g_assistX.empty() && foundCount() == 6) bindAssist(this);   // objects finish loading after init in 2.2
        if (m_player1) for (auto& as : g_assist) {
            if (as.used || !as.obj) continue;
            double px = as.obj->m_positionX, x = playerX(this);
            if (x > px + 15.0) {
                as.used = true;
                int id = as.obj->m_objectID;
                float want = id == 200 ? 0.7f : id == 201 ? 0.9f : id == 202 ? 1.1f : id == 203 ? 1.3f : 1.6f;
                bool took = std::fabs(m_player1->m_playerSpeed - want) < 0.01f;
                g_assistLog += fmt::format("pass,{},{:.4f},{:.2f},{},{:.3f},{:.3f},{}\n", g_tick, x, px, id, want, m_player1->m_playerSpeed, took ? "took" : "MISSED_fallback");
                if (!took) m_player1->updateTimeMod(want, false);   // fallback so the run still follows the path
                (void)geode::utils::file::writeString(saveFile("assist_log.csv"), g_assistLog);
                continue;
            }
            if (x >= px - 60.0) {
                float y = (float)as.obj->m_positionY;
                m_player1->m_position.y = y;
                m_player1->setPosition({m_player1->getPositionX(), y});
                m_player1->setYVelocity(0.0, 0);
                if (!as.holding) { as.holding = true; g_assistLog += fmt::format("hold,{},{:.4f},{:.2f},{},{:.2f},{:.3f}\n", g_tick, x, px, as.obj->m_objectID, y, m_player1->m_playerSpeed); }
            }
        }
        while (g_speedIdx < g_speedSteps.size() && m_player1 && playerX(this) >= g_speedSteps[g_speedIdx].x) {
            auto sp = g_speedSteps[g_speedIdx++].speed;
            m_player1->updateTimeMod(sp, false);
            writeTickRow(this, g_buf, "speed", dt, flags);
            flushLogs();
        }
        float freezeAt = g_freezeX - ((g_mode == Mode::Sweep && g_runIndex > 0 && (g_runIndex % 2) == 1) ? 1.046875f : 0.f);   // odd sweep attempts: one tick earlier
        if (g_freezeX > 0.f && !g_freezeDone && foundCount() == 6 && playerX(this) >= freezeAt) {
            g_freezeDone = true;
            writeTickRow(this, g_buf, "freeze", dt, flags);
            this->spawnGroup(151, false, 0.0, {}, 0, 0);   // same group the level's 83.8 s timer spawns: Stop on G415 (#46045)
            flushLogs();
            Notification::create(fmt::format("Freeze test: orbit Stop fired at x {:.0f}", playerX(this)), NotificationIcon::Info, 2.f)->show();
        }
        // Auto test only acts in MEMORY LEAK (all 6 planet/marker objects found), never in other levels.
        // If they still aren't found when the first step is due, it switches itself off for this attempt
        // rather than firing steps late at the wrong place.
        if (g_auto && !g_autoOff && foundCount() < 6 && g_autoIdx == 0 && !g_autoSteps.empty() &&
            playerX(this) >= g_autoSteps[0].x) {
            g_autoOff = true;
            Notification::create("Auto test: this doesn't look like MEMORY LEAK, so it did nothing", NotificationIcon::Warning, 4.f)->show();
        }
        if (g_auto && !g_autoOff && foundCount() == 6) {
            auto pl = PlayLayer::get();
            if (!g_autoWarned) {
                g_autoWarned = true;
                if (g_autoBad > 0)
                    Notification::create(fmt::format("Auto test: {} step(s) in Auto steps could not be read and were skipped", g_autoBad),
                                         NotificationIcon::Warning, 4.f)->show();
            }
            if (pl && !pl->m_isPracticeMode) pl->togglePracticeMode(true);
            if (pl && pl->m_player1 && !pl->m_player1->m_isDead && g_autoIdx < g_autoSteps.size() && playerX(this) >= g_autoSteps[g_autoIdx].x) {
                auto st = g_autoSteps[g_autoIdx++];
                if (st.die) {
                    writeTickRow(this, g_buf, "autodie", dt, flags);
                    Notification::create(fmt::format("Auto test: death at x {:.0f}", playerX(this)), NotificationIcon::Info, 1.5f)->show();
                    g_allowDeath = true;
                    pl->destroyPlayer(pl->m_player1, nullptr);
                    g_allowDeath = false;
                    writeTickRow(this, g_buf, (pl->m_player1 && pl->m_player1->m_isDead) ? "autodie_ok" : "autodie_unconfirmed", dt, flags);
                } else {
                    int before = pl->m_checkpointArray ? (int)pl->m_checkpointArray->count() : -1;
                    pl->markCheckpoint();
                    int after = pl->m_checkpointArray ? (int)pl->m_checkpointArray->count() : -1;
                    writeTickRow(this, g_buf, after > before ? "autocp" : "autocp_unconfirmed", dt, flags);
                    Notification::create(fmt::format("Auto test: checkpoint at x {:.0f}", playerX(this)), NotificationIcon::Info, 1.5f)->show();
                }
                flushLogs();
                if (g_autoIdx == g_autoSteps.size())
                    Notification::create("Auto test: all steps done, let it run to the end", NotificationIcon::Success, 4.f)->show();
            }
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

// One-time preset: the first time this build loads, set everything for the real-path seed sweep,
// so nothing has to be changed by hand. Runs once per preset id; later changes by the user are kept.
$on_mod(Loaded) {
    const char* PRESET = "hit-test-1";
    auto m = Mod::get();
    if (m->getSavedValue<std::string>("preset") == PRESET) return;
    // test the search hit 8421308: real path, Stop fired at the tick the hit needs (attempt 2: one tick earlier)
    std::string seeds = "8421308,8421308";
    m->setSettingValue<bool>("enabled", true);
    m->setSettingValue<bool>("macro-mode", false);
    m->setSettingValue<std::string>("mode", "Seed sweep");
    m->setSettingValue<std::string>("seeds", seeds);
    m->setSettingValue<bool>("real-path", true);
    m->setSettingValue<bool>("auto-restart", true);
    m->setSettingValue<bool>("noclip", true);
    m->setSettingValue<int64_t>("turbo", 1);
    m->setSettingValue<bool>("auto-test", false);
    m->setSettingValue<double>("freeze-x", 35581.7);
    m->setSettingValue<std::string>("speed-override", "");
    m->setSettingValue<std::string>("portal-assist", "");
    m->setSettingValue<bool>("block-fake-crash", false);
    m->setSettingValue<bool>("restart-list", false);
    m->setSavedValue<int>(fmt::format("next-{}", std::hash<std::string>{}(seeds)), 0);
    m->setSavedValue<std::string>("preset", PRESET);
}
