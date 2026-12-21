#pragma once
#include <string_view>

// Decides what to do with each texture file, by name.
namespace sharp {
    enum class Treatment {
        Skip,       // not part of a level (menus of other mods, and so on)
        ColorOnly,  // glow and particles: full color, never sharpened
        Sharpen,
    };

    Treatment classify(std::string_view path);
    bool isMainBlockSheet(std::string_view path);
    bool repeatsSideways(std::string_view path);
}
