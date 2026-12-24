#pragma once
// Delta log of a table of values: only what changed since the last look is written, as name=value.
#include "Bits.hpp"

#include <array>
#include <cstddef>
#include <span>

namespace lab {

enum class Kind : std::uint8_t { F32, F64, Int };

struct Word {
    char const* name;
    Kind kind;
};

inline void putValue(std::string& out, Kind kind, std::uint64_t bits) {
    switch (kind) {
        case Kind::F32: putHex(out, bits, 8); break;
        case Kind::F64: putHex(out, bits, 16); break;
        case Kind::Int: out += std::to_string(static_cast<std::int64_t>(bits)); break;
    }
}

template <std::size_t N>
class Track {
    std::array<std::uint64_t, N> m_last {};
    bool m_known = false;

public:
    using Values = std::array<std::uint64_t, N>;

    void forget() { m_known = false; }
    Values const& last() const { return m_last; }

    // Appends "tag a=.. b=..\n" with every value that changed; nothing at all when none did.
    void log(std::string& out, std::string_view tag, std::array<Word, N> const& words, Values const& now) {
        bool any = false;
        for (std::size_t i = 0; i < N; ++i) {
            if (m_known && now[i] == m_last[i]) continue;
            if (!any) out += tag;
            any = true;
            out += ' ';
            out += words[i].name;
            out += '=';
            putValue(out, words[i].kind, now[i]);
        }
        if (any) out += '\n';
        m_last = now;
        m_known = true;
    }
};

}
