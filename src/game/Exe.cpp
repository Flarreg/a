#include "Exe.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <intrin.h>

#include <cstring>

namespace lab {

CodeSection gameCode() {
    CodeSection code;
    auto const* image = reinterpret_cast<std::uint8_t const*>(GetModuleHandleA(nullptr));
    if (!image) return code;
    auto const* dos = reinterpret_cast<IMAGE_DOS_HEADER const*>(image);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return code;
    auto const* nt = reinterpret_cast<IMAGE_NT_HEADERS const*>(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return code;
    auto const* section = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        if (std::strncmp(reinterpret_cast<char const*>(section->Name), ".text", 8) != 0) continue;
        code.begin = section->VirtualAddress;
        code.end = section->VirtualAddress + section->Misc.VirtualSize;
    }
    code.image = image;
    code.imageSize = nt->OptionalHeader.SizeOfImage;
    return code;
}

std::string windowsName() {
    auto* ntdll = GetModuleHandleA("ntdll.dll");
    auto* version = ntdll ? reinterpret_cast<char const* (*)()>(reinterpret_cast<void*>(GetProcAddress(ntdll, "wine_get_version"))) : nullptr;
    return version ? std::string("wine ") + version() : "windows";
}

std::string cpuName() {
    int regs[4] = {};
    char name[49] = {};
    __cpuid(regs, 0x80000000);
    if (static_cast<unsigned>(regs[0]) < 0x80000004u) return "unknown";
    for (int i = 0; i < 3; ++i) {
        __cpuid(regs, static_cast<int>(0x80000002u + i));
        std::memcpy(name + 16 * i, regs, 16);
    }
    return name;
}

std::string modulePath(char const* module) {
    char path[MAX_PATH] = {};
    auto* handle = GetModuleHandleA(module);
    if (!handle || !GetModuleFileNameA(handle, path, MAX_PATH)) return "not loaded";
    return path;
}

}
