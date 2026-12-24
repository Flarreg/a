#include "Session.hpp"
#include "Exe.hpp"
#include "core/CodeScan.hpp"
#include "core/MathBits.hpp"

using namespace geode::prelude;

namespace lab {
namespace {

// Where the physics of 2.2091 sits in the exe: math helpers and oriented boxes, objects, the game layer with its effect
// manager, player and play layer, triggers. From the addresses in Geode's bindings.
constexpr std::pair<std::uint32_t, std::uint32_t> physicsCode[] = {
    { 0x06c000, 0x07d000 }, { 0x288000, 0x2a7000 }, { 0x310000, 0x372000 }, { 0x4e0000, 0x520000 }, { 0x637000, 0x66a000 },
};

// Members with an open question about who reads them (U6-02, C5-14).
constexpr std::uint32_t members[] = { 0xa18, 0x808 };

}

void dumpBasics(std::string& out) {
    out += "words player " + describe(playerWords) + "\nwords layer " + describe(layerWords) + "\nwords object " + describe(objectWords) + '\n';
    out += fmt::format("info lab {}\n", Mod::get()->getVersion().toVString());
    out += fmt::format("info geode {}\n", Loader::get()->getVersion().toVString());
    out += "info gd " GEODE_GD_VERSION_STRING "\n";
    out += "info system " + windowsName() + '\n';
    out += "info cpu " + cpuName() + '\n';
    out += "info crt " + modulePath("ucrtbase.dll") + '\n';
    for (auto* mod : Loader::get()->getAllMods()) {
        out += fmt::format("mod {} {} {}\n", mod->getID(), mod->getVersion().toVString(), mod->isLoaded() ? "on" : "off");
    }
}

void dumpEnvironment(std::string& out) {
    // Every game option that is switched on, by its number
    out += "options";
    for (int i = 1; i < 260; ++i) {
        auto const key = fmt::format("{:04}", i);
        if (GameManager::get()->getGameVariable(key.c_str())) out += ' ' + key;
    }
    out += '\n';
    mathTable(out);
}

void dumpConstants(std::string& out) {
    auto const code = gameCode();
    if (!code.image) {
        out += "note the exe could not be read\n";
        return;
    }
    for (auto const& [from, to] : physicsCode) {
        if (from < code.begin || to > code.end) {
            out += "note code range outside the exe\n";
            continue;
        }
        scanConstants(code.image, code.imageSize, from, to, out);
        for (auto const member : members) scanMember(code.image, from, to, member, out);
    }
}

}
