#include <Geode/Geode.hpp>

#include <string>

using namespace geode::prelude;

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
