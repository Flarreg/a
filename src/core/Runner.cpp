#include "Runner.hpp"

#include <matjson.hpp>

#include <algorithm>

namespace lab {

std::string Progress::toJson() const {
    auto list = matjson::Value::object();
    for (auto const& [id, result] : done) list.set(id, result);
    auto root = matjson::Value::object();
    root.set("running", running);
    root.set("done", std::move(list));
    return root.dump(1);
}

Progress Progress::fromJson(std::string_view json) {
    Progress p;
    auto parsed = matjson::parse(json);
    if (!parsed) return p;
    auto const root = std::move(parsed).unwrap();
    if (!root.isObject()) return p;
    if (root.contains("done") && root["done"].isObject()) {
        for (auto const& result : root["done"]) p.done[result.getKey().value_or("")] = result.asString().unwrapOr("ok");
    }
    p.done.erase("");
    if (root.contains("running")) {
        auto const id = root["running"].asString().unwrapOr("");
        if (!id.empty()) p.done[id] = "crashed";
    }
    return p;
}

void Runner::start(Suite suite, Progress progress) {
    m_suite = std::move(suite);
    m_progress = std::move(progress);
    m_progress.running.clear();
    m_index = 0;
    m_stop = m_cut = m_repeating = false;
    to(Phase::Next);
}

void Runner::to(Phase phase) {
    m_phase = phase;
    m_since = m_game.clock();
}

void Runner::off(bool stopped) {
    m_progress.running.clear();
    m_game.saveProgress(m_progress.toJson());
    m_phase = Phase::Off;
    m_game.finished(stopped);
}

void Runner::next() {
    if (m_stop) return off(true);
    while (m_index < m_suite.tests.size() && m_progress.done.contains(m_suite.tests[m_index].id)) ++m_index;
    if (m_index >= m_suite.tests.size()) return off(false);

    auto const& test = m_suite.tests[m_index];
    m_progress.running = test.id;
    m_game.saveProgress(m_progress.toJson());
    m_run = 0;
    m_result = "ok";
    m_missRun = -1;
    to(test.special.empty() ? Phase::Loading : Phase::Special);
    if (m_phase == Phase::Loading && !m_game.enter(test, m_result)) endTest();
}

void Runner::beginRun() {
    auto const& test = current();
    // The heading is on disk before the attempt starts, so a crash shows which attempt it was.
    double const loaded = m_game.clock() - m_since;
    m_began = m_game.clock();
    m_game.restart(test, test.runs[m_run]);
    auto text = m_game.takeLog();
    if (m_phase == Phase::Loading) text += "loaded " + std::to_string(loaded) + '\n';
    m_game.store(test.id, text);
    m_stall = 0;
    m_lastStep = -1;
    to(Phase::Running);
}

void Runner::endRun(char const* note) {
    auto const& test = current();
    auto text = m_game.takeLog();
    auto const& attempt = m_game.attempt();
    if (!m_repeating && !attempt.run().expect.empty()) {
        text += "miss " + std::to_string(attempt.missedPlayers()) + ' ' + std::to_string(attempt.missedObjects()) + '\n';
        if (m_missRun < 0 && (attempt.missedPlayers() >= 0 || attempt.missedObjects() >= 0)) {
            m_missRun = static_cast<int>(m_run);
            m_missPlayers = attempt.missedPlayers();
            m_missObjects = attempt.missedObjects();
        }
    }
    text += "took " + std::to_string(m_game.clock() - m_began) + '\n';
    text += "end ";
    text += note;
    text += '\n';
    m_game.store(test.id, text);
    if (m_game.attempt().failed()) m_result = "self check failed";
    ++m_run;
    if (m_stop || m_run >= test.runs.size() || test.runs[m_run].reload) {
        m_game.leave();
        to(Phase::Leaving);
    }
    else {
        beginRun();
    }
}

// Its log goes to a file of its own, ID-why.
bool Runner::repeat() {
    if (m_repeating || m_missRun < 0 || m_stop || m_result != "ok") return false;
    auto const& test = m_suite.tests[m_index];
    // The test itself is done, whatever happens now.
    m_progress.done[test.id] = m_result;
    m_progress.running.clear();
    m_game.saveProgress(m_progress.toJson());
    m_again = test;
    m_again->id += "-why";
    m_again->blocks = 0;
    m_again->runs.resize(static_cast<std::size_t>(m_missRun) + 1);
    for (auto& run : m_again->runs) {
        run.expect.clear();
        run.show = { { -9, -9 } };          // the attempts before it only have to happen
        run.check.reset();
    }
    auto& run = m_again->runs.back();
    run.show.clear();
    for (int const k : { m_missPlayers, m_missObjects }) if (k >= 0) run.show.push_back({ k - Before, k + After });
    int const first = m_missPlayers >= 0 ? m_missPlayers : m_missObjects;
    run.rawFrom = first - 1;
    run.rawTo = first + 1;
    run.end = std::min(run.end, std::max(m_missPlayers, m_missObjects) + After);
    m_missRun = -1;
    m_run = 0;
    m_repeating = true;
    std::string error;
    if (m_game.enter(*m_again, error)) { to(Phase::Loading); return true; }
    m_repeating = false;
    return false;
}

void Runner::endTest() {
    if (m_repeating) m_result = m_progress.done[m_suite.tests[m_index].id];
    else if (repeat()) return;
    m_repeating = false;
    m_progress.done[m_suite.tests[m_index].id] = m_result;
    m_progress.running.clear();
    ++m_index;
    to(Phase::Next);
}

void Runner::frame() {
    switch (m_phase) {
        case Phase::Off: return;

        case Phase::Next:
            next();
            if (m_phase == Phase::Next || m_phase == Phase::Off) return;
            break;

        case Phase::Loading: {
            // The game waits about a second before it starts a level: run that time as fast as possible.
            double const started = m_game.clock();
            do m_game.frame(1.f / 60);
            while (!m_game.playing() && m_game.clock() - started < FrameBudget);
            if (m_game.playing()) beginRun();
            else if (m_game.clock() - m_since > LoadLimit) {
                m_result = "level did not start";
                m_run = current().runs.size();
                m_game.leave();
                to(Phase::Leaving);
            }
            return;
        }

        case Phase::Running: {
            double const started = m_game.clock();
            do {
                m_game.frame(m_game.attempt().frameTime());
                if (m_game.attempt().over()) endRun("ok");
                else if (m_game.attempt().step() != m_lastStep) {
                    m_lastStep = m_game.attempt().step();
                    m_stall = 0;
                }
                else if (++m_stall > StallFrames) endRun("stalled");
            } while (m_phase == Phase::Running && !m_stop && m_game.clock() - started < FrameBudget);
            if (m_stop && m_phase == Phase::Running) {
                m_cut = true;
                endRun("stopped");
            }
            return;
        }

        case Phase::Leaving:
            m_game.frame(1.f / 20);     // menus and fades may go faster than real time
            if (m_game.idle()) {
                auto const& test = current();
                if (m_cut) off(true);           // stopped halfway: this test runs again next time
                else if (m_run >= test.runs.size()) endTest();
                else if (m_stop) off(true);
                else if (m_game.enter(test, m_result)) to(Phase::Loading);
                else endTest();
            }
            else if (m_game.clock() - m_since > LeaveLimit) {
                m_game.leave();
                to(Phase::Leaving);
            }
            return;

        case Phase::Special: {
            if (m_stop) return off(true);
            bool const done = m_game.special(m_suite.tests[m_index]);
            m_game.store(m_suite.tests[m_index].id, m_game.takeLog());
            if (done) endTest();
            break;
        }
    }
    m_game.frame(1.f / 60);
}

}
