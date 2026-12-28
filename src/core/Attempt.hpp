#pragma once
// Book-keeping of one attempt: which step it is and when it is over. The hooks feed it.
#include "Tests.hpp"

#include <bit>
#include <cmath>

namespace lab {

class Attempt {
    Run const* m_run = nullptr;
    int m_step = -1;       // index of the step that runs or ran last, -1 before the first
    int m_death = -1;      // step of the first death
    bool m_finished = false;
    bool m_onCourse = false;
    int m_missed[2] = { -1, -1 };     // first step with another checksum than expected: players and layer, watched objects

public:
    static constexpr int AfterStop = 3;     // steps still logged after a caught death
    static constexpr int AfterReal = 90;    // the same after the game's own death

    void begin(Run const& run) { *this = {}; m_run = &run; }
    void end() { *this = {}; }

    bool active() const { return m_run != nullptr; }
    Run const& run() const { return *m_run; }
    int step() const { return m_step; }
    int next() const { return m_step + 1; }
    int death() const { return m_death; }

    void onStep() { ++m_step; }
    void onDeath() { if (m_death < 0) m_death = m_step; }
    void finish() { m_finished = true; }

    // Where the player stands at the end of a step. Attempts with a check compare it: anything far off means that
    // something else changes the game's speed or physics.
    void endsAt(float x) {
        if (m_run && m_run->check && m_run->check->step == m_step) m_onCourse = std::abs(x - std::bit_cast<float>(m_run->check->x)) < 0.01f;
    }
    bool failed() const { return m_run && m_run->check && !m_onCourse; }

    // The two checksums at the end of a step
    void saw(std::uint32_t players, std::uint32_t objects) {
        if (!m_run || m_step < 0 || static_cast<std::size_t>(m_step) >= m_run->expect.size()) return;
        std::uint32_t const want = m_run->expect[static_cast<std::size_t>(m_step)];
        if (m_missed[0] < 0 && (players & 0xffff) != want >> 16) m_missed[0] = m_step;
        if (m_missed[1] < 0 && (objects & 0xffff) != (want & 0xffff)) m_missed[1] = m_step;
    }
    int missedPlayers() const { return m_missed[0]; }
    int missedObjects() const { return m_missed[1]; }

    // Asked between frames, so the last frame always runs all of its steps.
    bool over() const {
        if (!m_run) return true;
        if (m_finished || m_step >= m_run->end) return true;
        if (m_death < 0 || m_run->death == Death::Pass) return false;
        return m_step >= m_death + (m_run->death == Death::Real ? AfterReal : AfterStop);
    }

    // Length of the frame that starts now.
    float frameTime() const {
        if (!m_run) return 1.f / 60;
        for (auto const& f : m_run->frames) if (f.step == next()) return static_cast<float>(f.seconds);
        if (m_run->tps > 0 && m_run->way == Way::Call) return static_cast<float>(1.0 / static_cast<float>(m_run->tps));
        return static_cast<float>(1.0 / m_run->fps);
    }
};

}
