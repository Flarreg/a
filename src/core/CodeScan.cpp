#include "CodeScan.hpp"
#include "Bits.hpp"

#include <cstring>

namespace lab {
namespace {

template <class T>
T load(std::uint8_t const* p) {
    T v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

bool floatOpcode(std::uint8_t op) {
    switch (op) {
        case 0x10: case 0x11: case 0x28: case 0x29: case 0x2c: case 0x2d: case 0x2e: case 0x2f:
        case 0x51: case 0x54: case 0x55: case 0x56: case 0x57: case 0x58: case 0x59: case 0x5a:
        case 0x5c: case 0x5d: case 0x5e: case 0x5f: case 0x6f: case 0xc2: return true;
        default: return false;
    }
}

struct Instruction {
    std::uint8_t prefix = 0, op = 0, modrm = 0;
    std::uint32_t rest = 0;     // where the bytes behind modrm start
    bool ok = false;
};

Instruction decode(std::uint8_t const* code, std::uint32_t at, std::uint32_t end) {
    Instruction in;
    if (at + 12 > end) return in;
    if (code[at] == 0xf2 || code[at] == 0xf3 || code[at] == 0x66) in.prefix = code[at++];
    if ((code[at] & 0xf0) == 0x40) ++at;
    if (code[at] != 0x0f || !floatOpcode(code[at + 1])) return in;
    in.op = code[at + 1];
    in.modrm = code[at + 2];
    in.rest = at + 3;
    in.ok = true;
    return in;
}

void putOpcode(std::string& out, Instruction const& in) {
    out += ' ';
    putHex(out, in.prefix, 2);
    putHex(out, in.op, 2);
}

}

void scanConstants(std::uint8_t const* image, std::uint32_t imageSize, std::uint32_t from, std::uint32_t to, std::string& out) {
    for (std::uint32_t at = from; at < to;) {
        auto const in = decode(image, at, to);
        if (!in.ok || (in.modrm & 0xc7) != 0x05) { ++at; continue; }      // [rip + disp32]
        std::uint32_t const next = in.rest + 4 + (in.op == 0xc2 ? 1 : 0);
        std::int64_t const target = static_cast<std::int64_t>(next) + load<std::int32_t>(image + in.rest);
        if (target < 0 || target + 8 > imageSize || target % 4) { ++at; continue; }
        out += "k ";
        putHex(out, at, 6);
        putOpcode(out, in);
        out += ' ';
        putHex(out, static_cast<std::uint64_t>(target), 6);
        out += ' ';
        putHex(out, load<std::uint32_t>(image + target), 8);
        out += ' ';
        putHex(out, load<std::uint64_t>(image + target), 16);
        out += '\n';
        at = next;
    }
}

void scanMember(std::uint8_t const* image, std::uint32_t from, std::uint32_t to, std::uint32_t offset, std::string& out) {
    for (std::uint32_t at = from; at < to;) {
        auto const in = decode(image, at, to);
        bool const sib = (in.modrm & 7) == 4;
        if (!in.ok || (in.modrm & 0xc0) != 0x80 || load<std::uint32_t>(image + in.rest + (sib ? 1 : 0)) != offset) { ++at; continue; }
        out += "m ";
        putHex(out, at, 6);
        putOpcode(out, in);
        out += ' ';
        putHex(out, offset, 4);
        out += '\n';
        at = in.rest + (sib ? 5 : 4);
    }
}

}
