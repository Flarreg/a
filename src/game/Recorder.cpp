#include "Recorder.hpp"
#include "Session.hpp"
#include "Shake.hpp"

#include <cctype>

using namespace geode::prelude;

namespace lab {
namespace {

struct Attempts {
    std::string head;        // what is true for every attempt: level, words, objects
    std::string longest;
    int steps = 0;
    std::optional<std::uint32_t> shake;     // the shake seed that was forced in it
    std::optional<std::uint32_t> now;       // and in the one that is being recorded
};

Attempts& kept() {
    static Attempts attempts;
    return attempts;
}

// Ends the attempt that is being recorded and keeps it if it is the longest one.
void close() {
    auto& lab = Lab::get();
    if (lab.mode() != Lab::Mode::Record) return;
    if (int const steps = lab.attempt.next(); steps > kept().steps) {
        kept().steps = steps;
        kept().longest = std::move(lab.log);
        kept().shake = kept().now;
    }
    lab.log.clear();
    lab.stop();
}

std::string describeLevel(PlayLayer* layer) {
    auto* level = layer->m_level;
    auto& log = Lab::get().log;
    log = fmt::format("recording {} {}\n", static_cast<int>(level->m_levelID.value()), std::string(level->m_levelName));
    dumpBasics(log);
    for (auto* object : CCArrayExt<GameObject*>(layer->m_objects)) {
        if (object && object->m_objectType != GameObjectType::Decoration) Lab::get().object(object, false);
    }
    return std::exchange(log, {});
}

}

bool Recorder::on() { return Mod::get()->getSavedValue<bool>("record"); }
void Recorder::set(bool on) { Mod::get()->setSavedValue("record", on); }

void Recorder::attempt(PlayLayer* layer) {
    close();
    if (!on() || layer->m_isPracticeMode || Session::get().active()) return;
    if (kept().head.empty()) kept().head = describeLevel(layer);
    kept().now = Shake::seed();
    Lab::get().beginRecording(layer);
    Lab::get().afterReset();
}

void Recorder::leave(PlayLayer* layer) {
    close();
    auto const attempts = std::exchange(kept(), {});
    if (attempts.steps < 1) return;
    std::string name;
    for (char c : std::string(layer->m_level->m_levelName)) name += std::isalnum(static_cast<unsigned char>(c)) || c == '-' ? c : '_';
    // Whoever plays it back has to know.
    auto const mark = attempts.shake ? fmt::format(" SHAKE SEED {}", *attempts.shake) : std::string();
    auto const folder = Session::folder() / "recordings";
    (void)file::createDirectoryAll(folder);
    auto made = file::Zip::create(folder / fmt::format("{}-{} {} steps{}.zip", static_cast<int>(layer->m_level->m_levelID.value()), name, attempts.steps, mark));
    if (!made) return log::warn("The recording can't be saved: {}", made.unwrapErr());
    auto zip = std::move(made).unwrap();
    auto const needs = attempts.shake ? fmt::format("NEEDS FORCED SHAKE SEED {} (Physics Lab mod, not vanilla GD)\n", *attempts.shake) : std::string();
    (void)zip.add("recording.txt", needs + attempts.head + attempts.longest);
    // The level itself, as the game stores it
    (void)zip.add("level.txt", std::string(layer->m_level->m_levelString));
}

}
