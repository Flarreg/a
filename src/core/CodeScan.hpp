#pragma once
// Finds the float and double constants that x86-64 code uses, and code that reads or writes a member at a given offset.
// A pattern search, not a disassembler: it knows the scalar and packed SSE instructions compilers use for floating point.
#include <cstdint>
#include <string>

namespace lab {

// `image` is a loaded module, addresses are offsets from it. Writes one line per use:
//   k ADDRESS OPCODE CONSTANT_ADDRESS FLOAT_BITS DOUBLE_BITS
void scanConstants(std::uint8_t const* image, std::uint32_t imageSize, std::uint32_t from, std::uint32_t to, std::string& out);

// Every such instruction whose memory operand is [register + offset]:   m ADDRESS OPCODE OFFSET
void scanMember(std::uint8_t const* image, std::uint32_t from, std::uint32_t to, std::uint32_t offset, std::string& out);

}
