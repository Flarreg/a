#include "Session.hpp"
#include "Exe.hpp"
#include "ui/Cover.hpp"
#include "ui/Panel.hpp"

#include <asp/fs/fs.hpp>
#include <asp/fs/std.hpp>

#include <cctype>
#include <chrono>
#include <fstream>

using namespace geode::prelude;

namespace lab {
namespace {

void muteGame(bool mute) {
    FMOD::ChannelGroup* master = nullptr;
    if (auto* system = FMODAudioEngine::get()->m_system; system && system->getMasterChannelGroup(&master) == FMOD_OK && master) master->setMute(mute);
}

std::string fileName(std::string const& test) {
    std::string out;
    for (char c : test) out += std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '.' ? c : '_';
    return out + ".txt";
}

}

Session& Session::get() {
    static auto& session = *new Session();      // never destroyed: it holds a game object
    return session;
}

asp::fs::Path Session::folder() { return dirs::getGeodeDir() / "physics-lab"; }
asp::fs::Path Session::resultsFile() { return folder() / "physics-lab-results.zip"; }

// ---- files ----

std::string Session::readTests(std::string& error) {
    // A tests.json next to the results replaces the built-in one.
    auto const own = folder() / "tests.json";
    auto const file = own.exists() ? own : Mod::get()->getResourcesDir() / "tests.json";
    auto text = file::readString(file);
    if (!text) {
        error = "tests.json can't be read";
        return "";
    }
    return std::move(text).unwrap();
}

Progress Session::readProgress(std::string const& tests) {
    // Progress only counts for the tests it was made with.
    if (file::readString(folder() / "run" / "tests.json").unwrapOr("") != tests) return {};
    return Progress::fromJson(file::readString(folder() / "run" / "progress.json").unwrapOr(""));
}

void Session::store(std::string const& test, std::string const& text) {
    if (text.empty()) return;
    auto const path = (folder() / "run" / fileName(test)).toStdPath();
    if (!path) return;
    std::ofstream out(path.unwrap(), std::ios::binary | std::ios::app);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
}

void Session::saveProgress(std::string const& json) {
    (void)file::writeStringSafe(folder() / "run" / "progress.json", json);
}

bool Session::pack(std::string& error) {
    auto const target = resultsFile();
    auto made = file::Zip::create(target);
    if (!made) {
        error = "the results file can't be written";
        return false;
    }
    auto zip = std::move(made).unwrap();
    auto files = file::readDirectory(folder() / "run");
    if (!files) return true;
    for (auto const& file : files.unwrap()) {
        // The tests came with the mod and hold whole levels: they stay here.
        if (!file.isFile() || file.filename() == "tests.json") continue;
        if (auto added = zip.addFrom(file); !added) log::warn("{} is missing in the results: {}", file, added.unwrapErr());
    }
    return true;
}

Session::Status Session::status() {
    Status s;
    auto const tests = readTests(s.problem);
    if (tests.empty()) return s;
    auto const suite = readSuite(tests, s.problem);
    if (!suite) return s;
    auto const progress = readProgress(tests);
    s.total = static_cast<int>(suite->tests.size());
    for (auto const& t : suite->tests) s.done += progress.done.contains(t.id);
    s.unfinished = s.done > 0 && s.done < s.total;
    s.results = resultsFile().exists();
    return s;
}

// ---- start and end ----

bool Session::begin(std::string& error) {
    if (active()) return false;
    auto const tests = readTests(error);
    if (tests.empty()) return false;
    auto suite = readSuite(tests, error);
    if (!suite) return false;

    auto progress = readProgress(tests);
    bool complete = true;
    for (auto const& t : suite->tests) complete = complete && progress.done.contains(t.id);
    auto const run = folder() / "run";
    if (progress.done.empty() || complete) {
        progress = {};
        (void)asp::fs::removeDirAll(run, false);
    }
    if (!file::createDirectoryAll(run) || !file::writeString(run / "tests.json", tests)) {
        error = "the folder geode/physics-lab can't be written";
        return false;
    }

    m_specialTest.clear();
    muteGame(true);
    Cover::show();
    m_runner.start(std::move(*suite), std::move(progress));
    return true;
}

void Session::finished(bool stopped) {
    Lab::get().stop();
    m_level = nullptr;
    std::string error;
    pack(error);
    CCDirector::get()->replaceScene(MenuLayer::scene(false));
    GameManager::get()->fadeInMenuMusic();
    // The menu is on screen from the next frame on.
    Loader::get()->queueInMainThread([stopped, error] {
        muteGame(false);
        Cover::hide();
        Panel::showResult(stopped, error);
    });
}

void Session::tick(CCScheduler* scheduler, void (*update)(CCScheduler*, float)) {
    m_scheduler = scheduler;
    m_update = update;
    Lab::get().pictured = true;
    m_runner.frame();
    Cover::refresh(m_runner);
}

// ---- Game ----

double Session::clock() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void Session::frame(float dt) { m_update(m_scheduler, dt); }

bool Session::enter(Test const& test, std::string& error) {
    m_level = GJGameLevel::create();
    m_level->m_levelName = "Physics Lab";
    m_level->m_levelType = GJLevelType::Editor;
    if (test.level.starts_with("H4sI")) m_level->m_levelString = test.level;          // whole levels come packed
    else m_level->m_levelString = ZipUtils::compressString(test.level, false, -1, 0);
    m_level->m_lowDetailMode = test.ldm;
    m_level->m_lowDetailModeToggled = test.ldm;
    m_firstRun = true;
    auto* scene = PlayLayer::scene(m_level, false);
    if (!scene) {
        error = "the game made no level";
        return false;
    }
    CCDirector::get()->replaceScene(scene);
    return true;
}

bool Session::playing() {
    auto* play = PlayLayer::get();
    return play && play->getParent() && play->getParent() == CCDirector::get()->getRunningScene() && play->m_started && !play->m_isPaused;
}

void Session::restart(Test const& test, Run const& run) {
    auto* play = PlayLayer::get();
    auto& lab = Lab::get();
    if (!play) return;     // the runner's watchdog ends this attempt
    lab.log.clear();
    bool const firstRun = m_firstRun;
    if (m_firstRun) {
        lab.log += "test " + test.id + '\n';
        if (test.log & Long) lab.objectNumbers(play);
        else lab.objects(play, false);
        m_firstRun = false;
        lab.newLevel();
    }
    if (auto* ui = play->m_uiLayer) {
        ui->m_p1Jumping = run.held;
        ui->m_p2Jumping = false;
        ui->m_p1TouchId = -1;
        ui->m_p2TouchId = -1;
    }
    lab.beginTest(test, run, play);
    if (firstRun && test.log & Vary) lab.amounts(true);
    if (!setStepRate(run.way == Way::Patch ? run.tps : 0)) lab.line("note") << "the step rate could not be changed";
    play->resetLevel();
}

std::string Session::takeLog() { return std::exchange(Lab::get().log, {}); }

void Session::leave() {
    auto& lab = Lab::get();
    bool const ours = lab.testing();
    lab.stop();
    m_quiet = 0;
    auto* play = PlayLayer::get();
    if (!play) return;
    setStepRate(0);
    if (ours && m_runner.test() && !(m_runner.test()->log & Long)) {
        // Hitboxes as the game answers them. Asking refreshes its caches, so this comes after the last attempt.
        play->resetLevel();
        lab.log.clear();
        lab.objects(play, true);
        store(m_runner.test()->id, takeLog());
    }
    CCDirector::get()->getScheduler()->setTimeScale(1.f);
    play->onQuit();
}

bool Session::idle() {
    auto* director = CCDirector::get();
    auto* scene = director->getRunningScene();
    bool const calm = !PlayLayer::get() && scene && !director->getNextScene() && !typeinfo_cast<CCTransitionScene*>(scene);
    m_quiet = calm ? m_quiet + 1 : 0;
    return m_quiet >= 3;
}

// ---- jobs without a test level ----

bool Session::special(Test const& test) {
    if (m_specialTest != test.id) {
        m_specialTest = test.id;
        m_slice = 0;
    }
    ++m_slice;
    auto& log = Lab::get().log;
    if (test.special == "env") {
        dumpBasics(log);
        dumpEnvironment(log);
        return true;
    }
    if (test.special == "constants") {
        dumpConstants(log);
        return true;
    }
    if (test.special == "defaults") return specialDefaults();
    log += "note unknown job\n";
    return true;
}

// What the editor writes into a new, empty level.
bool Session::specialDefaults() {
    auto& log = Lab::get().log;
    if (m_slice == 1) {
        m_level = GJGameLevel::create();
        m_level->m_levelName = "Physics Lab";
        m_level->m_levelType = GJLevelType::Editor;
        CCDirector::get()->replaceScene(LevelEditorLayer::scene(m_level, false));
        return false;
    }
    if (m_slice == 40) {
        if (auto* editor = LevelEditorLayer::get()) log += "editor " + std::string(editor->getLevelString()) + '\n';
        else log += "note the editor did not open\n";
        m_quiet = 0;
        CCDirector::get()->replaceScene(CCScene::create());
        return false;
    }
    return m_slice > 40 && (idle() || m_slice > 5000);
}

}
