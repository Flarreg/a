#include "TextureSwap.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

namespace {
    bool s_showOriginal = false;

    void applySettings() {
        auto* mod = Mod::get();
        sharp::apply({
            .enabled = mod->getSettingValue<bool>("enabled"),
            .everything = mod->getSettingValue<std::string>("scope") == "Everything",
            .extraDetail = mod->getSettingValue<std::string>("detail") == "4x on small sheets",
            .vramLimitGB = static_cast<double>(mod->getSettingValue<int64_t>("vram-limit")),
            .showOriginal = s_showOriginal,
        });
    }
}

$on_mod(Loaded) {
    listenForKeybindSettingPresses("compare-key", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat || !PlayLayer::get()) return false;
        s_showOriginal = !s_showOriginal;
        applySettings();
        Notification::create(s_showOriginal ? "Original textures" : "Sharp textures", NotificationIcon::None, 0.6f)->show();
        return true;
    });
    listenForAllSettingChanges([](std::string_view key, std::shared_ptr<SettingV3>) {
        if (key != "compare-key" && PlayLayer::get()) applySettings();
    });
}

class $modify(PlayLayer) {
    void setupHasCompleted() {
        // Before: the big sheets, while the loading screen is still up.
        // After: whatever this level's setup just loaded.
        applySettings();
        PlayLayer::setupHasCompleted();
        applySettings();
    }
};
