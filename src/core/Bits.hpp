#pragma once
// Small helpers for the log: numbers go out as their raw bits, so nothing is ever rounded.
#include <bit>
#include <concepts>
#include <cstdint>
#include <string>
#include <string_view>

namespace lab {

inline void putHex(std::string& out, std::uint64_t value, int digits) {
    static constexpr char digit[] = "0123456789abcdef";
    for (int i = digits - 1; i >= 0; --i) out += digit[(value >> (4 * i)) & 15];
}

inline std::uint64_t bitsOf(float v) { return std::bit_cast<std::uint32_t>(v); }
inline std::uint64_t bitsOf(double v) { return std::bit_cast<std::uint64_t>(v); }

// One log line: a tag, then fields separated by spaces. The line ends when the object goes away.
class Line {
    std::string& m_out;

public:
    Line(std::string& out, std::string_view tag) : m_out(out) { m_out += tag; }
    ~Line() { m_out += '\n'; }
    Line(Line const&) = delete;

    Line& operator<<(float v) { m_out += ' '; putHex(m_out, bitsOf(v), 8); return *this; }
    Line& operator<<(double v) { m_out += ' '; putHex(m_out, bitsOf(v), 16); return *this; }
    Line& operator<<(std::string_view v) { m_out += ' '; m_out += v; return *this; }
    Line& operator<<(char const* v) { return *this << std::string_view(v); }
    Line& operator<<(bool v) { m_out += v ? " 1" : " 0"; return *this; }
    template <std::integral T>
        requires(!std::same_as<T, bool>)
    Line& operator<<(T v) { m_out += ' '; m_out += std::to_string(v); return *this; }
};

}
