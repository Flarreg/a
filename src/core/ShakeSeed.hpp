#pragma once
// A Shake trigger throws the picture about by the PC's rand(). In a Static Camera near the ground that also moves the floor of the flight band. With a
// forced seed throw N of an attempt is always the same, and always comes at the same time of the attempt. The replica has the same lines (Sim::Shake).
#include <cstdint>

namespace lab::shake {

struct Way { float x, y; };

inline std::uint32_t mixed(std::uint32_t v) {
    v ^= v >> 16; v *= 0x7feb352dU;
    v ^= v >> 15; v *= 0x846ca68bU;
    return v ^ v >> 16;
}

// Made like the game's own: a number of 0 to 32767 becomes -1 to 1, so every throw is one the game could have made.
inline Way thrown(std::uint32_t seed, int count) {
    auto const one = [&](std::uint32_t which) {
        float const r = static_cast<float>(mixed(mixed(seed + 0x9e3779b9U) + static_cast<std::uint32_t>(count) * 2U + which) & 32767U) / 32767.f;
        return (r + r) - 1.f;
    };
    return { one(0), one(1) };
}

// When it throws. The game's own clock for that runs on from attempt to attempt; this one starts with the attempt.
class Clock {
    double m_time = 0, m_last = -1;
    int m_count = 0;

public:
    void reset() { *this = {}; }
    void started() { m_last = -1; }                 // a new Shake throws at once
    // `sixtieths`: what updateCamera is given. Says which throw is due now, or -1.
    int due(float sixtieths, float interval) {
        if (!(sixtieths > 0.f)) return -1;
        m_time += static_cast<double>(sixtieths) / 60.0;
        if (m_last >= 0 && interval > 0.f && !(interval < static_cast<float>(m_time - m_last))) return -1;
        m_last = m_time;
        return m_count++;
    }
};

}
