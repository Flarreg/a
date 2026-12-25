#include "Settings.hpp"

#include <Geode/Geode.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

using namespace geode::prelude;

namespace memleak {
    Mode g_mode = Mode::Log;
    int g_turbo = 1;
    bool g_autoRestart = true;
    bool g_noclip = true;
    bool g_blockCrash = false;

    std::vector<int> g_seeds;
    std::vector<ForceTest> g_forceTests;
    std::string g_seedKey;

    bool g_realPath = false;
    std::vector<float> g_portalXs;
    std::vector<SpeedStep> g_speedSteps;
    float g_freezeX = 0.f;

    bool g_auto = false;
    std::vector<AutoStep> g_autoSteps;
    int g_autoBad = 0;

    bool g_macro = false;
    long long g_macroCode = 0;
    bool g_macroEntered = false;
    bool g_macroDone = false;

    namespace {
        // Where each of the 24 code windows opens.
        const float WIN_OPEN[24] = {
            1290, 2490, 3930, 5490, 7230, 8160, 10590, 11220,
            12900, 14760, 16800, 17340, 18000, 20790, 21660, 22110,
            23400, 25860, 27360, 27840, 29940, 33150, 33840, 35520,
        };

        // "cp X" / "die X", separated by ';' or ','. Anything else is skipped and counted in g_autoBad.
        std::vector<AutoStep> parseAutoSteps(std::string const& s) {
            std::vector<AutoStep> out;
            std::string tok;
            g_autoBad = 0;
            for (size_t i = 0; i <= s.size(); i++) {
                char c = i < s.size() ? s[i] : ';';
                if (c != ';' && c != ',') {
                    tok += c;
                    continue;
                }
                auto a = tok.find_first_not_of(" \t"), b = tok.find_last_not_of(" \t");
                tok = a == std::string::npos ? "" : tok.substr(a, b - a + 1);
                if (!tok.empty()) {
                    bool die = tok.rfind("die", 0) == 0, cp = tok.rfind("cp", 0) == 0;
                    char const* num = tok.c_str() + (die ? 3 : 2);
                    char* end = nullptr;
                    double x = (die || cp) ? std::strtod(num, &end) : 0.0;
                    bool ok = (die || cp) && end != num && x > 0.0;
                    if (ok) {
                        while (*end == ' ' || *end == '\t') end++;
                        ok = *end == 0;
                    }
                    if (ok) out.push_back({die, (float)x});
                    else g_autoBad++;
                }
                tok.clear();
            }
            return out;
        }

        // Any run of digits is a seed; everything between them is a separator.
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

        std::vector<ForceTest> parseForceTests(std::string const& s) {
            std::vector<ForceTest> out;
            std::stringstream ss(s);
            std::string part;
            while (std::getline(ss, part, ';')) {
                std::stringstream ps(part);
                std::string w;
                ps >> w;
                ForceTest t;
                t.text = part;
                while (!t.text.empty() && t.text.front() == ' ') t.text.erase(0, 1);
                if (w == "off") {
                    if (ps >> t.x >> t.y) out.push_back(t);
                }
                else if (w == "kick") {
                    t.kick = true;
                    if (ps >> t.planet >> t.tick) out.push_back(t);
                }
            }
            return out;
        }

        // "x;x;x"
        std::vector<float> parsePortals(std::string const& s) {
            std::vector<float> out;
            std::string tok;
            for (char c : s + ";") {
                if (c == ';' || c == ',') {
                    char* e = nullptr;
                    float x = std::strtof(tok.c_str(), &e);
                    if (e != tok.c_str() && std::isfinite(x)) out.push_back(x);
                    tok.clear();
                }
                else if (c != ' ') tok += c;
            }
            return out;
        }

        // "x:speed;x:speed", sorted by x. GD's speed values: 0.7 = 0.5x, 0.9 = 1x, 1.1 = 2x, 1.3 = 3x, 1.6 = 4x.
        std::vector<SpeedStep> parseSpeedSteps(std::string const& s) {
            std::vector<SpeedStep> out;
            std::string tok;
            for (char c : s + ";") {
                if (c == ';' || c == ',') {
                    auto k = tok.find(':');
                    if (k != std::string::npos) {
                        char* e1 = nullptr;
                        char* e2 = nullptr;
                        std::string a = tok.substr(0, k), b = tok.substr(k + 1);
                        float x = std::strtof(a.c_str(), &e1), sp = std::strtof(b.c_str(), &e2);
                        if (e1 != a.c_str() && e2 != b.c_str() && std::isfinite(x) && sp > 0.f && sp < 3.f) out.push_back({x, sp});
                    }
                    tok.clear();
                }
                else if (c != ' ') tok += c;
            }
            std::sort(out.begin(), out.end(), [](auto& p, auto& q) { return p.x < q.x; });
            return out;
        }

        Mode modeFromName(std::string const& name) {
            if (name == "Seed sweep") return Mode::Sweep;
            if (name == "Verify") return Mode::Verify;
            if (name == "Force test") return Mode::Force;
            return Mode::Log;
        }

        // Macro mode takes two attempts. The first enters the code the intended way, by dying in the windows
        // (window k is worth 2^(k-1)), and carries it through the gate. The second is a normal run for the
        // player's macro bot, with no noclip and no help.
        void readMacroSettings() {
            auto mod = Mod::get();
            g_macro = mod->getSettingValue<bool>("macro-mode");
            g_macroCode = mod->getSettingValue<int64_t>("macro-code");
            g_macroEntered = mod->getSavedValue<int64_t>("macro-entered", -1) == g_macroCode;
            if (!g_macro) return;

            g_mode = Mode::Log;
            g_macroDone = false;
            if (g_macroCode > 0 && !g_macroEntered) {
                g_auto = true;
                g_noclip = true;
                g_autoSteps.clear();
                g_autoBad = 0;
                for (int k = 0; k < 24; k++) {
                    if ((g_macroCode >> k) & 1) {
                        g_autoSteps.push_back({false, WIN_OPEN[k] + 50.f});
                        g_autoSteps.push_back({true, WIN_OPEN[k] + 70.f});
                    }
                }
            }
            else {
                g_auto = false;
                g_noclip = false;
                g_portalXs.clear();
                g_speedSteps.clear();
                g_freezeX = 0.f;
            }
        }

        // The Seeds setting, or seeds.txt from the mod's save folder if it says "file".
        std::string readSeedList() {
            auto s = Mod::get()->getSettingValue<std::string>("seeds");
            if (s == "file") {
                auto path = Mod::get()->getSaveDir();
                path /= "seeds.txt";
                auto txt = geode::utils::file::readString(path);
                s = txt.isOk() ? txt.unwrap() : std::string();
            }
            return s;
        }
    }

    void readSettings() {
        auto mod = Mod::get();
        g_mode = modeFromName(mod->getSettingValue<std::string>("mode"));
        g_turbo = (int)mod->getSettingValue<int64_t>("turbo");
        if (g_turbo < 1) g_turbo = 1;
        if (g_turbo > 30) g_turbo = 30;
        g_autoRestart = mod->getSettingValue<bool>("auto-restart");
        g_noclip = mod->getSettingValue<bool>("noclip");
        g_blockCrash = mod->getSettingValue<bool>("block-fake-crash");

        g_freezeX = (float)mod->getSettingValue<double>("freeze-x");
        g_portalXs = parsePortals(mod->getSettingValue<std::string>("portal-assist"));
        g_realPath = mod->getSettingValue<bool>("real-path");
        if (g_realPath && g_portalXs.empty()) g_portalXs = {3022.f, 3082.f, 7935.f, 21375.f, 21510.f, 32685.f};
        g_speedSteps = parseSpeedSteps(mod->getSettingValue<std::string>("speed-override"));

        g_auto = mod->getSettingValue<bool>("auto-test");
        if (g_auto) {
            g_mode = Mode::Log;
            g_noclip = true;
            g_autoSteps = parseAutoSteps(mod->getSettingValue<std::string>("auto-steps"));
        }
        readMacroSettings();

        auto const seeds = readSeedList();
        g_seeds = parseSeeds(seeds);
        g_seedKey = fmt::format("next-{}", std::hash<std::string>{}(seeds));

        auto const forceTests = mod->getSettingValue<std::string>("force-tests");
        g_forceTests = parseForceTests(forceTests);
        if (g_mode == Mode::Force) g_seedKey = fmt::format("force-{}", std::hash<std::string>{}(forceTests));

        if (mod->getSettingValue<bool>("restart-list")) {
            mod->setSavedValue<int>(g_seedKey, 0);
            (void)mod->setSettingValue<bool>("restart-list", false);
        }
    }
}
