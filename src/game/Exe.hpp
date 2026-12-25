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

// Makes the game step `tps` times a second the way TPS bypasses do: the two instructions that read the 1/240 (getModifiedDelta) and the 4.0
// (update) are pointed at numbers of our own. The numbers of the game stay as they are, because slopes read the same 4.0. 0 puts everything
// back. False if the game's code is not the one expected.
bool setStepRate(double tps);
bool pointAt(std::uint8_t* instruction, double const* number);     // an instruction of 8 bytes whose last 4 say where its number is
double* pageBehind(std::uint8_t const* image, std::uint32_t size); // memory of our own that the code of `image` can reach

std::string windowsName();                   // "wine 9.0" under Proton, else "windows"
std::string cpuName();
std::string modulePath(char const* module);  // where a loaded DLL came from

}
