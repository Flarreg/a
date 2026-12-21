#include "SheetRules.hpp"

#include <algorithm>
#include <array>

namespace {
    // "/path/to/GJ_GameSheet-uhd.png" -> "GJ_GameSheet"
    std::string_view stem(std::string_view path) {
        if (auto const slash = path.find_last_of("/\\"); slash != path.npos) path.remove_prefix(slash + 1);
        if (auto const dot = path.rfind('.'); dot != path.npos) path = path.substr(0, dot);
        for (std::string_view suffix : { "-uhd", "-hd" }) {
            if (path.ends_with(suffix)) path.remove_suffix(suffix.size());
        }
        return path;
    }

    template <size_t N>
    bool startsWithAny(std::string_view name, std::array<std::string_view, N> const& prefixes) {
        return std::ranges::any_of(prefixes, [&](auto p) { return name.starts_with(p); });
    }

    constexpr std::array<std::string_view, 5> kSoft {
        "GJ_GameSheetGlow", "GJ_ParticleSheet", "PlayerExplosion_", "streak_", "groundSquareShadow",
    };
    constexpr std::array<std::string_view, 7> kLevelArt {
        "PixelSheet_", "FireSheet_", "game_bg_", "groundSquare_", "fg_", "bigFont", "gjFont",
    };
    constexpr std::array<std::string_view, 8> kIcons {
        "player_", "ship_", "bird_", "dart_", "robot_", "spider_", "swing_", "jetpack_",
    };
}

sharp::Treatment sharp::classify(std::string_view path) {
    auto const name = stem(path);
    if (startsWithAny(name, kSoft)) return Treatment::ColorOnly;
    if (name == "GJ_GameSheet" || name == "GJ_GameSheet02" || name == "GJ_GameSheet03") return Treatment::Sharpen;
    if (startsWithAny(name, kLevelArt) || startsWithAny(name, kIcons)) return Treatment::Sharpen;
    return Treatment::Skip;
}

bool sharp::isMainBlockSheet(std::string_view path) {
    return stem(path) == "GJ_GameSheet";
}

bool sharp::repeatsSideways(std::string_view path) {
    auto const name = stem(path);
    return name.starts_with("game_bg_") || name.starts_with("groundSquare_") || name.starts_with("fg_");
}
