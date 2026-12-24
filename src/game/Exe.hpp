#pragma once
// The few things that are asked from Windows itself. No game or Geode headers here.
#include <cstdint>
#include <string>

namespace lab {

struct CodeSection {
    std::uint8_t const* image = nullptr;     // where the game's exe is loaded
    std::uint32_t imageSize = 0;
    std::uint32_t begin = 0, end = 0;        // its code, as offsets from `image`
};

CodeSection gameCode();
std::string windowsName();                   // "wine 9.0" under Proton, else "windows"
std::string cpuName();
std::string modulePath(char const* module);  // where a loaded DLL came from

}
