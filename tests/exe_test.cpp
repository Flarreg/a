// Runs on Windows or Wine: the parts that ask Windows itself, and the constant finder on a real exe.
#include "core/Bits.hpp"
#include "core/CodeScan.hpp"
#include "core/MathBits.hpp"
#include "game/Exe.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <windows.h>

__attribute__((noinline)) double probe(double v) { return v * 0.123456789 + 1.5; }

int main(int argc, char** argv) {
    int failures = 0;
    auto const check = [&](bool ok, char const* what) { if (!ok) { ++failures; std::printf("FAILED: %s\n", what); } };
    auto const code = lab::gameCode();
    check(code.image && code.end > code.begin && code.imageSize > code.end, "code section");
    auto const at = static_cast<std::uint32_t>(reinterpret_cast<std::uint8_t const*>(&probe) - code.image);
    check(at >= code.begin && at < code.end, "own function lies in the code");
    std::string out;
    lab::scanConstants(code.image, code.imageSize, code.begin, code.end, out);
    std::string bits;
    lab::putHex(bits, lab::bitsOf(0.123456789), 16);
    check(out.find(bits) != std::string::npos, "constant found in the exe");
    std::printf("%s | %s | %s | %d constants in %u KB of code\n", lab::windowsName().c_str(), lab::cpuName().c_str(), lab::modulePath("ucrtbase.dll").c_str(),
        static_cast<int>(std::count(out.begin(), out.end(), '\n')), (code.end - code.begin) / 1024);
    // another step rate: the game's own code is not here, so nothing may be touched, and nothing is to put back
    check(!lab::setStepRate(2400) && lab::setStepRate(0), "no step rate in a program that is not the game");
    // mulsd xmm0, [rip + ?]; ret, pointed at a number of our own
    auto* page = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    std::uint8_t const mul[] = { 0xf2, 0x0f, 0x59, 0x05, 0, 0, 0, 0, 0xc3 };
    std::memcpy(page, mul, sizeof mul);
    double* own = lab::pageBehind(page, 4096);
    check(own != nullptr, "a page behind the code");
    if (own) {
        own[1] = 40.5;
        check(lab::pointAt(page, own + 1), "instruction pointed at our number");
        check(reinterpret_cast<double (*)(double)>(page)(2.0) == 81.0, "it reads our number");
    }
    volatile double keep = probe(3);
    (void)keep;
    if (argc > 1) {
        std::string table;
        lab::mathTable(table);
        if (auto* f = std::fopen(argv[1], "wb")) { std::fwrite(table.data(), 1, table.size(), f); std::fclose(f); }
    }
    std::puts(failures ? "FAILED" : "all passed");
    return failures;
}
