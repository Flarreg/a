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

double* pageBehind(std::uint8_t const* image, std::uint32_t size) {
    // An instruction reaches 2 GB: the first free page behind the game.
    auto const from = (reinterpret_cast<std::uintptr_t>(image) + size + 0xffff) & ~std::uintptr_t(0xffff);
    for (std::uintptr_t at = from; at < from + 0x60000000; at += 0x10000) {
        if (auto* page = VirtualAlloc(reinterpret_cast<void*>(at), 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) return static_cast<double*>(page);
    }
    return nullptr;
}

bool pointAt(std::uint8_t* instruction, double const* number) {
    auto const way = reinterpret_cast<std::uint8_t const*>(number) - (instruction + 8);
    auto const short_ = static_cast<std::int32_t>(way);
    DWORD old = 0;
    if (short_ != way || !VirtualProtect(instruction + 4, 4, PAGE_EXECUTE_READWRITE, &old)) return false;
    std::memcpy(instruction + 4, &short_, 4);
    VirtualProtect(instruction + 4, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), instruction, 8);
    return true;
}

bool setStepRate(double tps) {
    // mulsd xmm7, [1/240] in getModifiedDelta and mulsd xmm1, [4.0] in update, both seen in the user's own 2.2091 (test CONST)
    struct Site { std::uint32_t at; std::uint8_t code[4]; std::uint32_t number; };
    static constexpr Site sites[] = { { 0x340671, { 0xf2, 0x0f, 0x59, 0x3d }, 0x835040 }, { 0x340900, { 0xf2, 0x0f, 0x59, 0x0d }, 0x8352f0 } };
    static double* own = nullptr;
    static bool on = false;
    if (tps <= 0 && !on) return true;
    auto const code = gameCode();
    if (!code.image || code.imageSize < 0x840000) return false;
    auto* image = const_cast<std::uint8_t*>(code.image);
    for (auto const& s : sites) if (std::memcmp(image + s.at, s.code, sizeof s.code) != 0) return false;
    if (!own && !(own = pageBehind(image, code.imageSize))) return false;
    on = tps > 0;
    if (on) { own[0] = 1.0 / tps; own[1] = tps / 60.0; }
    bool done = true;
    for (int i = 0; i < 2; ++i) done &= pointAt(image + sites[i].at, on ? own + i : reinterpret_cast<double const*>(image + sites[i].number));
    return done;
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
