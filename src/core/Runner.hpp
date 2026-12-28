#pragma once
// Goes through the test suite: load a level, run its attempts, leave, next one. Knows nothing about the game itself.
#include "Attempt.hpp"
#include "Tests.hpp"

#include <map>
#include <optional>
#include <string>

namespace lab {

// What the runner needs from the game. The mod implements it with Geode, the offline tests with a fake.
struct Game {
    virtual ~Game() = default;

    virtual bool enter(Test const& test, std::string& error) = 0;   // starts loading the level
    virtual bool playing() = 0;                                     // the level is on screen and has started
    virtual void restart(Test const& test, Run const& run) = 0;     // new attempt; its log starts here
    virtual void frame(float dt) = 0;                               // one frame of the whole game
    virtual Attempt const& attempt() = 0;
    virtual std::string takeLog() = 0;                              // text logged since the last call
    virtual void leave() = 0;                                       // asks the game to leave the level
    virtual bool idle() = 0;                                        // no level and no scene change going on

    virtual bool special(Test const& test) = 0;                     // one slice of a job without a level; true when done

    virtual double clock() = 0;                                     // seconds
    virtual void store(std::string const& test, std::string const& text) = 0;   // append to the test's log file
    virtual void saveProgress(std::string const& json) = 0;
    virtual void finished(bool stopped) = 0;
};

// What is done, kept on disk so that a crash costs one test and not the whole run.
struct Progress {
    std::map<std::string, std::string> done;    // test id -> ok, crashed or the error
    std::string running;

    std::string toJson() const;
    // A test that was running when the game went away counts as crashed.
    static Progress fromJson(std::string_view json);
};

class Runner {
public:
    enum class Phase { Off, Next, Loading, Running, Leaving, Special };

    static constexpr double FrameBudget = 0.012;     // seconds of game updates per drawn frame
    static constexpr double LoadLimit = 240;        // whole levels have more than 200,000 objects
    static constexpr double LeaveLimit = 60;
    static constexpr int StallFrames = 1200;         // frames without a new step

    Runner(Game& game) : m_game(game) {}

    void start(Suite suite, Progress progress);
    void stop() { m_stop = true; }                   // finishes the current attempt, then leaves
    void frame();                                    // call once per drawn frame, in place of the game's own update

    bool active() const { return m_phase != Phase::Off; }
    Phase phase() const { return m_phase; }
    Test const* test() const { return active() && m_index < m_suite.tests.size() ? &current() : nullptr; }
    Progress const& progress() const { return m_progress; }
    int total() const { return static_cast<int>(m_suite.tests.size()); }
    int finishedTests() const { return static_cast<int>(m_progress.done.size()); }

private:
    Game& m_game;
    Suite m_suite;
    Progress m_progress;
    Phase m_phase = Phase::Off;
    std::size_t m_index = 0;
    std::size_t m_run = 0;
    double m_since = 0;
    double m_began = 0;          // clock at the start of the attempt
    std::string m_result;
    int m_stall = 0;
    int m_lastStep = -1;
    bool m_stop = false;
    // A test in which something was not as the replica expects is loaded and played once more, with everything logged around the first such steps.
    static constexpr int Before = 6, After = 3;
    std::optional<Test> m_again;     // that second round
    bool m_repeating = false;
    int m_missRun = -1, m_missPlayers = -1, m_missObjects = -1;
    bool m_cut = false;          // the stop came in the middle of an attempt

    Test const& current() const { return m_repeating ? *m_again : m_suite.tests[m_index]; }
    bool repeat();
    void to(Phase phase);
    void next();
    void beginRun();
    void endRun(char const* note);
    void endTest();
    void off(bool stopped);
};

}
