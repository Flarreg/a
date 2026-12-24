#include "Lab.hpp"

#include <Geode/cocos/robtop/keyboard_dispatcher/CCKeyboardDispatcher.h>

#include <algorithm>

using namespace geode::prelude;

namespace lab {

Lab& Lab::get() {
    static Lab lab;
    return lab;
}

void Lab::begin(Mode mode, GJBaseGameLayer* layer) {
    m_mode = mode;
    m_layer = layer;
    m_channels = 0;
    m_from = -1;
    m_watched.clear();
    m_objectTracks.clear();
    for (auto& t : m_playerTracks) t.forget();
    for (auto& m : m_memory) m.clear();
    m_layerTrack.forget();
    m_clock = {};
    m_stepTime = 0;
    m_updateTime[0] = m_updateTime[1] = 0;
    m_queueKept = 0;
    m_open = false;
    falling[1] = falling[2] = -1;
}

void Lab::beginTest(Test const& test, Run const& run, GJBaseGameLayer* layer) {
    begin(Mode::Test, layer);
    attempt.begin(run);
    m_channels = test.log;
    if (run.from > 0) m_from = run.from;
    line("run") << run.name;
    if (test.watch.empty()) return;
    for (auto* object : CCArrayExt<GameObject*>(layer->m_objects)) {
        if (!object || !object->m_groups) continue;
        for (int i = 0; i < object->m_groupCount; ++i) {
            if (std::ranges::find(test.watch, static_cast<int>((*object->m_groups)[i])) == test.watch.end()) continue;
            m_watched.push_back(object);
            break;
        }
    }
    m_objectTracks.resize(m_watched.size());
}

void Lab::beginRecording(GJBaseGameLayer* layer) {
    static Run const endless = [] { Run r; r.name = "record"; r.end = 1 << 30; r.death = Death::Pass; return r; }();
    begin(Mode::Record, layer);
    attempt.begin(endless);
    line("run") << "record";
}

void Lab::stop() {
    m_mode = Mode::Off;
    m_layer = nullptr;
    m_watched.clear();
    m_objectTracks.clear();
    attempt.end();
}

// ---- values ----

void Lab::sample(char const* where, PlayerObject* player) {
    int const n = who(player);
    // A recording only keeps the end of every step.
    if (!n || !logging() || (m_mode == Mode::Record && *where != 'e')) return;
    std::array<std::uint64_t, PlayerWords> now;
    readPlayer(player, now);
    std::string const tag = std::string(where) + static_cast<char>('0' + n);
    m_playerTracks[n - 1].log(log, tag, playerWords, now);
    sampleMemory(where, player, n);
}

void Lab::sampleMemory(char const* where, PlayerObject* player, int n) {
    auto const& run = attempt.run();
    if (attempt.step() < run.rawFrom || attempt.step() > run.rawTo) return;
    constexpr std::size_t size = sizeof(PlayerObject) / 4;
    auto const* memory = reinterpret_cast<std::uint32_t const*>(player);
    auto& last = m_memory[n - 1];
    if (last.empty()) {
        last.assign(memory, memory + size);
        log += "M";
        log += static_cast<char>('0' + n);
        log += ' ';
        for (auto v : last) putHex(log, v, 8);
        log += '\n';
        return;
    }
    bool any = false;
    for (std::size_t i = 0; i < size; ++i) {
        if (memory[i] == last[i]) continue;
        if (!any) {
            log += 'm';
            log += static_cast<char>('0' + n);
            log += ' ';
            log += where;
        }
        any = true;
        log += ' ';
        putHex(log, i * 4, 3);
        log += '=';
        putHex(log, memory[i], 8);
        last[i] = memory[i];
    }
    if (any) log += '\n';
}

void Lab::sampleLayer(char const* tag) {
    if (!logging()) return;
    std::array<std::uint64_t, LayerWords> now;
    readLayer(m_layer, now);
    m_layerTrack.log(log, tag, layerWords, now);
}

void Lab::sampleObjects(char const* tag) {
    if (!logging()) return;
    for (std::size_t i = 0; i < m_watched.size(); ++i) {
        std::array<std::uint64_t, ObjectWords> now;
        readObject(m_watched[i], now);
        m_objectTracks[i].log(log, std::string(tag) + ' ' + std::to_string(uid(m_watched[i])), objectWords, now);
    }
}

// ---- the attempt ----

void Lab::afterReset() {
    if (!on() || !m_layer) return;
    if (testing()) {
        auto const& run = attempt.run();
        auto* player = m_layer->m_player1;
        m_layer->m_clickBetweenSteps = run.cbs;
        m_layer->m_clickOnSteps = run.cos;
        m_layer->m_ignoreDamage = false;
        if (run.x || run.y) {
            CCPoint at = player->m_obPosition;
            if (run.x) at.x = *run.x;
            if (run.y) at.y = *run.y;
            player->setPosition(at);
            player->m_position = at;
        }
        if (run.seed) *reinterpret_cast<std::uint64_t*>(base::get() + 0x90bff0) = *run.seed;
        // How the game cuts frame times into steps, asked directly; the hook of getModifiedDelta logs every answer.
        // The remainder is put back afterwards.
        auto const extra = m_layer->m_extraDelta;
        for (auto const& call : run.delta) {
            m_layer->m_extraDelta = 0;
            for (int i = 0; i < call.times; ++i) m_layer->getModifiedDelta(static_cast<float>(call.dt));
        }
        m_layer->m_extraDelta = extra;
    }
    // Inputs the game itself starts the attempt with (a held button counts as a new press).
    m_queueKept = m_layer->m_queuedButtons.size();
    for (auto const& b : m_layer->m_queuedButtons) line("queued") << static_cast<int>(b.m_button) << b.m_isPush << b.m_isPlayer2 << b.m_timestamp;
    if (logging(Rand)) seeds("reset");
    sample("b", m_layer->m_player1);
    if (m_layer->m_gameState.m_isDualMode) sample("b", m_layer->m_player2);
    sampleLayer("lb");
    sampleObjects("ob");
}

void Lab::write(When when) {
    for (auto const& w : attempt.run().writes) {
        if (w.when != when || attempt.step() < w.from || attempt.step() > w.to) continue;
        double number = w.number;
        if (w.clockAge) {
            if (attempt.step() < w.clockAge) continue;
            number = m_clock[(attempt.step() - w.clockAge) % m_clock.size()];
        }
        if (!writePlayer(m_layer->m_player1, w.word, number, w.bits)) line("note") << "unknown word" << w.word;
        else if (w.bits) line("wr") << w.word << std::bit_cast<double>(*w.bits) << m_layer->m_player1->m_totalTime;
        else line("wr") << w.word << number << m_layer->m_player1->m_totalTime;
    }
}

void Lab::frameStart(float dt) {
    if (!on()) return;
    m_frameFrom = attempt.next();
    if (testing()) {
        // The person's own keys and clicks would end up behind the inputs the game still keeps from the last frame.
        auto& queue = m_layer->m_queuedButtons;
        if (queue.size() > m_queueKept) queue.erase(queue.begin() + m_queueKept, queue.end());
        auto const& run = attempt.run();
        int const next = attempt.next();
        passInput = true;
        for (auto const& key : run.keys) {
            if (key.step != next) continue;
            if (key.mouse) {
                auto* view = CCDirector::get()->getOpenGLView();
                auto const size = view->getFrameSize();
                int id = 0;
                float x = size.width / 2, y = size.height / 2;
                if (key.down) view->handleTouchesBegin(1, &id, &x, &y, m_layer->m_timestamp);
                else view->handleTouchesEnd(1, &id, &x, &y, m_layer->m_timestamp);
            }
            else {
                CCKeyboardDispatcher::get()->dispatchKeyboardMSG(KEY_Space, key.down, false, m_layer->m_timestamp);
            }
            line("key") << (key.mouse ? "mouse" : "space") << key.down << queue.size();
        }
        passInput = false;
        for (auto const& q : run.queue) {
            if (q.step == next) m_layer->queueButton(1, q.down, q.player == 2, m_layer->m_timestamp + q.at * (1.0 / 240));
        }
    }
    if (logging()) line("f") << dt;
    if (logging(Queue)) for (auto const& b : m_layer->m_queuedButtons) line("queued") << static_cast<int>(b.m_button) << b.m_isPush << b.m_isPlayer2 << b.m_timestamp << m_layer->m_timestamp;
}

void Lab::endStep() {
    if (!m_open) return;
    m_open = false;
    attempt.endsAt(m_layer->m_player1->m_obPosition.x);
    sample("e", m_layer->m_player1);
    if (m_layer->m_gameState.m_isDualMode) sample("e", m_layer->m_player2);
    sampleLayer("le");
    sampleObjects("oe");
}

void Lab::stepStart(float dt, bool half, bool last) {
    if (!on()) return;
    endStep();
    if (!half) attempt.onStep();
    if (logging()) {
        Line out(log, "s");
        out << attempt.step() << (half | last << 1);
        if (dt != m_stepTime) out << dt;
    }
    m_stepTime = dt;
    m_open = true;
    if (!testing() || half) return;
    write(When::Cmd);
    for (auto const& input : attempt.run().inputs) {
        if (input.step == attempt.step()) m_layer->handleButton(input.down, 1, input.player == 1);
    }
}

void Lab::buttonsDone() {
    if (!testing()) return;
    sample("b", m_layer->m_player1);
    if (m_layer->m_gameState.m_isDualMode) sample("b", m_layer->m_player2);
    sampleLayer("lb");
    sampleObjects("ob");
}

void Lab::beforeUpdate(PlayerObject* player, float dt) {
    int const n = who(player);
    if (!n) return;
    if (dt != m_updateTime[n - 1] && logging()) line("dt") << n << dt;
    m_updateTime[n - 1] = dt;
    if (n != 1 || !testing()) return;
    m_clock[attempt.step() < 0 ? 0 : attempt.step() % m_clock.size()] = player->m_totalTime;
    write(When::Pre);
}

void Lab::afterSetVelocity(PlayerObject* player, int type) {
    if (type == 2 && testing() && who(player) == 1) write(When::Set2);
}

void Lab::frameEnd() {
    if (!on()) return;
    endStep();
    if (logging(Frames)) line("n") << attempt.next() - m_frameFrom;
    m_queueKept = m_layer->m_queuedButtons.size();
    if (log.size() > LogLimit) m_channels |= Quiet;     // a level nobody ever leaves
}

// ---- lists ----

void Lab::seeds(char const* where) {
    auto out = line("seeds");
    out << where << m_layer->m_randomSeed << m_layer->m_replayRandSeed;
    // The game's own generators: triggers, variance index, variance table and random teleport exits.
    for (std::uintptr_t at : { 0x90bf68, 0x90bfd8, 0x90bff0 }) out << *reinterpret_cast<std::uint64_t*>(base::get() + at);
}

void Lab::object(GameObject* o, bool ask) {
    auto out = line(ask ? "hitbox" : "obj");
    out << uid(o) << o->m_objectID << static_cast<int>(o->m_objectType) << o->m_positionX << o->m_positionY;
    out << "at" << o->m_obPosition.x << o->m_obPosition.y << o->m_fRotationX << o->m_fRotationY << o->m_scaleX << o->m_scaleY << o->m_isFlipX << o->m_isFlipY;
    out << "size" << o->m_width << o->m_height << o->m_objectRadius << "outer" << o->m_shouldUseOuterOb;
    out << "flags" << o->m_isPassable << o->m_isNoTouch << o->m_isGroupDisabled << o->m_isDecoration << o->m_isDecoration2 << o->m_isActivated;
    out << "cell" << o->m_outerSectionIndex << o->m_middleSectionIndex << o->m_innerSectionIndex;
    if (!ask) {
        out << "rect" << o->m_objectRect.origin.x << o->m_objectRect.origin.y << o->m_objectRect.size.width << o->m_objectRect.size.height << o->m_isObjectRectDirty;
        return;
    }
    auto const rect = o->getObjectRect();
    auto const offset = o->getBoxOffset();
    out << "rect" << rect.origin.x << rect.origin.y << rect.size.width << rect.size.height << "offset" << offset.x << offset.y << "radius" << o->getObjectRadius();
    if (auto* box = o->m_orientedBox) {
        out << "box";
        for (auto const& corner : box->m_corners) out << corner.x << corner.y;
    }
}

void Lab::objects(GJBaseGameLayer* layer, bool ask) {
    for (auto* o : CCArrayExt<GameObject*>(layer->m_objects)) if (o) object(o, ask);
}

}
