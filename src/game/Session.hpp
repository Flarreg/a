#pragma once
// Connects the runner to the game: enters and leaves levels, feeds frames, keeps the files.
#include "core/Runner.hpp"
#include "Lab.hpp"

#include <Geode/Geode.hpp>

namespace lab {

class Session final : public Game {
public:
    static Session& get();

    // What the panel shows.
    struct Status {
        int done = 0, total = 0;
        bool unfinished = false;     // a run was started and is not complete
        bool results = false;        // a results file exists
        std::string problem;         // why nothing can run
    };
    Status status();

    bool active() const { return m_runner.active(); }
    Runner const& runner() const { return m_runner; }
    bool begin(std::string& error);      // starts, or continues an unfinished run
    void stop() { m_runner.stop(); }

    // In place of the game's own scheduler update while a run is on.
    void tick(cocos2d::CCScheduler* scheduler, void (*update)(cocos2d::CCScheduler*, float));

    static asp::fs::Path folder();       // <game>/geode/physics-lab
    static asp::fs::Path resultsFile();
    bool pack(std::string& error);       // writes the results file from everything that is there

    bool enter(Test const& test, std::string& error) override;
    bool playing() override;
    void restart(Test const& test, Run const& run) override;
    void frame(float dt) override;
    Attempt const& attempt() override { return Lab::get().attempt; }
    std::string takeLog() override;
    void leave() override;
    bool idle() override;
    bool special(Test const& test) override;
    double clock() override;
    void store(std::string const& test, std::string const& text) override;
    void saveProgress(std::string const& json) override;
    void finished(bool stopped) override;

private:
    Runner m_runner { *this };
    cocos2d::CCScheduler* m_scheduler = nullptr;
    void (*m_update)(cocos2d::CCScheduler*, float) = nullptr;
    geode::Ref<GJGameLevel> m_level;
    bool m_firstRun = false;         // the next attempt is the first one in this level
    int m_quiet = 0;                 // frames without a level or a scene change
    int m_slice = 0;                 // how often the current special job was called
    std::string m_specialTest;

    std::string readTests(std::string& error);
    Progress readProgress(std::string const& tests);
    bool specialDefaults();
};

// Dumps.cpp
void dumpBasics(std::string& out);          // versions, mods and the meaning of the logged words
void dumpEnvironment(std::string& out);
void dumpConstants(std::string& out);

}
