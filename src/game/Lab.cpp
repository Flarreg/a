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
    m_insides.clear();
    m_portals.clear();
    for (auto& t : m_playerTracks) t.forget();
    for (auto& m : m_memory) m.clear();
    m_layerTrack.forget();
    m_clock = {};
    m_stepTime = 0;
    m_updateTime[0] = m_updateTime[1] = 0;
    m_queueKept = m_given = 0;
    m_firstGiven = false;
    m_blocks.clear();
    m_open = false;
    falling[1] = falling[2] = -1;
}

namespace {
// 749 is the exit of a portal 747, which the game makes itself.
bool inBlock(GameObject* o) { return o->m_objectType != GameObjectType::Decoration && o->m_groups && o->m_groupCount > 0 && o->m_objectID != 749; }
}

void Lab::beginTest(Test const& test, Run const& run, GJBaseGameLayer* layer) {
    begin(Mode::Test, layer);
    attempt.begin(run);
    m_channels = test.log;
    if (run.from > 0) m_from = run.from;
    line("run") << run.name;
    m_blocksEvery = test.blocks;
    m_every = test.every;
    m_sumEach = test.each;
    if (m_channels & Sums && m_sumEach > 1) line("each") << m_sumEach;
    if (m_blocksEvery) for (auto* object : CCArrayExt<GameObject*>(layer->m_objects)) if (object && inBlock(object)) m_blocks.push_back(object);
    if (!run.expect.empty() || !run.show.empty()) {
        for (auto* o : CCArrayExt<GameObject*>(layer->m_objects)) if (o && (o->m_objectID == 747 || o->m_objectID == 749 || o->m_objectID == 2902 || o->m_objectID == 2064)) m_portals.push_back(o);
    }
    if (!run.show.empty()) window(-1);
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
    m_insides.clear();
    m_portals.clear();
    m_blocks.clear();
    attempt.end();
}

// ---- values ----

void Lab::sample(char const* where, PlayerObject* player) {
    int const n = who(player);
    // A recording only keeps the end of every step.
    if (!n || !(m_channels & Long ? ending() && *where == 'e' : logging()) || (m_mode == Mode::Record && *where != 'e')) return;
    std::array<std::uint64_t, PlayerWords> now;
    readPlayer(player, now);
    std::string const tag = std::string(where) + static_cast<char>('0' + n);
    m_playerTracks[n - 1].log(log, tag, playerWords, now);
    sampleMemory(where, player, n);
    if (!(m_channels & Long)) sampleInsides(where);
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
    if (!(m_channels & Long ? ending() && tag[1] == 'e' : logging())) return;
    std::array<std::uint64_t, LayerWords> now;
    readLayer(m_layer, now);
    m_layerTrack.log(log, tag, layerWords, now);
}

void Lab::sampleObjects(char const* tag) {
    if (!(m_channels & Long ? ending() && tag[1] == 'e' && full() : logging())) return;
    for (std::size_t i = 0; i < m_watched.size(); ++i) {
        std::array<std::uint64_t, ObjectWords> now;
        readObject(m_watched[i], now);
        m_objectTracks[i].log(log, std::string(tag) + ' ' + std::to_string(uid(m_watched[i])), objectWords, now);
    }
}

namespace {

// FNV over whole 64-bit words, folded to 32 bits
struct Sum {
    std::uint64_t h = 14695981039346656037ull;
    void add(std::uint64_t v) { h = (h ^ v) * 1099511628211ull; h ^= h >> 29; }
    std::uint32_t done() const { return static_cast<std::uint32_t>(h ^ h >> 32); }
};

// What the replica has no value for, or only sometimes. They are still in the values written every so many steps.
bool inSum(std::string_view word) {
    static constexpr std::string_view out[] = { "slopeId", "topId", "bottomId", "prevTopId", "prevBottomId", "snapped", "slope", "potSlope", "ground",      // these have another number in every level
        "slotD", "camOffY", "camX", "camY", "flyY", "portalY", "centerY", "staticY", "dualStatic", "levelTop", "portal1", "portal2", "timeScale" };
    return std::ranges::find(out, word) == std::end(out);
}

template <std::size_t N>
void addAll(Sum& sum, std::array<Word, N> const& words, std::array<std::uint64_t, N> const& now) {
    for (std::size_t i = 0; i < N; ++i) if (inSum(words[i].name)) sum.add(now[i]);
}

}

std::uint32_t Lab::sumStep() {
    Sum sum;
    std::array<std::uint64_t, PlayerWords> now;
    readPlayer(m_layer->m_player1, now);
    addAll(sum, playerWords, now);
    if (m_layer->m_gameState.m_isDualMode) {
        readPlayer(m_layer->m_player2, now);
        addAll(sum, playerWords, now);
    }
    std::array<std::uint64_t, LayerWords> layer;
    readLayer(m_layer, layer);
    addAll(sum, layerWords, layer);
    return sum.done();
}

// Where the watched objects are and how they lie, without decoration and what the game makes itself
std::uint32_t Lab::sumWatched() {
    Sum sum;
    for (auto* o : m_watched) {
        if (!inBlock(o) || o->m_objectID == 38) continue;
        for (auto const v : { bitsOf(o->m_positionX), bitsOf(o->m_positionY) }) sum.add(v);
        for (float const v : { o->m_fRotationX, o->m_scaleX, o->m_scaleY }) sum.add(bitsOf(v));
        sum.add(o->m_isGroupDisabled);
    }
    return sum.done();
}

void Lab::sampleInsides(char const* where) {
    if (!testing() || (attempt.run().expect.empty() && attempt.run().show.empty())) return;
    auto const show = [&](GameObject* o) {
        std::array<std::uint64_t, InsideWords> now;
        readInside(o, now);
        m_insides[o].log(log, std::string("in ") + where + ' ' + std::to_string(uid(o)) + ' ' + std::to_string(o->m_objectID), insideWords, now);
    };
    for (auto* o : m_portals) show(o);
    if (m_channels & Long) return;
    constexpr std::size_t Most = 400;
    for (std::size_t i = 0; i < std::min(m_watched.size(), Most); ++i) show(m_watched[i]);
    bool const dual = m_layer->m_gameState.m_isDualMode;
    auto const closeTo = [&](GameObject* o, PlayerObject* p) { return std::abs(o->m_positionX - p->m_obPosition.x) < 90 && std::abs(o->m_positionY - p->m_obPosition.y) < 90; };
    if (*where == 'b') for (auto* o : CCArrayExt<GameObject*>(m_layer->m_objects)) {
        if (o && m_insides.size() < 2 * Most && !m_insides.contains(o) && (closeTo(o, m_layer->m_player1) || (dual && closeTo(o, m_layer->m_player2)))) m_insides[o];
    }
    std::vector<GameObject*> all;
    for (auto const& [o, track] : m_insides) all.push_back(o);
    std::ranges::sort(all, {}, uid);
    for (auto* o : all) show(o);
}

// Attempts with `show` log everything in some steps and nothing in the others.
void Lab::window(int step) {
    bool const in = std::ranges::any_of(attempt.run().show, [&](auto const& w) { return step >= w.first && step <= w.second; });
    m_channels = in ? Phases | Obb | Rects | Frames | Rand : Quiet;
}

void Lab::sumBlocks() {
    // Places and switches in one line, turns and sizes in another: if one of them is written down differently here and there, the other still tells.
    for (bool const places : { true, false }) {
        log += places ? "blk " : "blt ";
        log += std::to_string(attempt.step());
        for (std::size_t i = 0; i < m_blocks.size(); i += 256) {
            Sum sum;
            for (std::size_t k = i; k < std::min(i + 256, m_blocks.size()); ++k) {
                auto* o = m_blocks[k];
                if (places) {
                    sum.add(bitsOf(o->m_positionX));
                    sum.add(bitsOf(o->m_positionY));
                    sum.add(o->m_isGroupDisabled);
                }
                else {
                    sum.add(bitsOf(o->m_fRotationX));
                    sum.add(bitsOf(o->m_scaleX));
                    sum.add(bitsOf(o->m_scaleY));
                }
            }
            log += ' ';
            putHex(log, sum.done(), 8);
        }
        log += '\n';
    }
    line("rnd") << attempt.step() << static_cast<std::uint32_t>(*reinterpret_cast<std::uint64_t*>(base::get() + 0x90bf68));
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
        if (run.triggerSeed) *reinterpret_cast<std::uint64_t*>(base::get() + 0x90bf68) = *run.triggerSeed;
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
    if (testing() || logging(Rand)) seeds("reset");
    if (m_channels & Vary) amounts(false);
    // What those checksums are made of, once in full
    if (!m_blocks.empty() && !std::exchange(m_blocksKnown, true)) {
        for (auto* o : m_blocks) line("grp") << uid(o) << o->m_positionX << o->m_positionY << o->m_fRotationX << o->m_scaleX << o->m_scaleY << o->m_isGroupDisabled;
    }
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
    if (testing() && !attempt.run().show.empty()) window(attempt.next());
    if (std::exchange(pictured, false) && (logging() || logging(Frames))) log += "pic\n";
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
        // A reset leaves the buttons in the queue as they are, which lets go of a button that nobody holds. The first step takes them
        // from there, so what the test presses in that step has to come behind them.
        if (next == 0 && !std::exchange(m_firstGiven, true)) {
            for (auto const& input : run.inputs) if (input.step == 0) m_layer->queueButton(1, input.down, input.player == 2, m_layer->m_timestamp);
        }
        // Everything that is due: a step that was cut in two shifts the frames, so the step an input was meant for may lie inside the last one.
        for (; m_given < run.queue.size() && run.queue[m_given].step <= next; ++m_given) {
            auto const& q = run.queue[m_given];
            m_layer->queueButton(1, q.down, q.player == 2, m_layer->m_timestamp + q.at * (1.0 / (run.tps > 0 ? run.tps : 240.0)));
        }
    }
    if (logging()) line("f") << dt;
    if (logging(Queue)) for (auto const& b : m_layer->m_queuedButtons) line("queued") << static_cast<int>(b.m_button) << b.m_isPush << b.m_isPlayer2 << b.m_timestamp << m_layer->m_timestamp;
}

// Long runs: is everything written after this step?
bool Lab::full() const {
    int const k = attempt.step();
    return k % m_every == 0 || k == attempt.death() || k >= attempt.run().end;
}

void Lab::endStep() {
    if (!m_open) return;
    m_open = false;
    attempt.endsAt(m_layer->m_player1->m_obPosition.x);
    if (!m_blocks.empty() && ending() && attempt.step() % m_blocksEvery == 0) sumBlocks();
    if (m_channels & Sums) {
        if (!ending()) return;
        if (attempt.step() % m_sumEach == 0) {
            auto const players = sumStep();
            log += "h ";
            putHex(log, players, 8);
            log += '\n';
            if (testing() && !attempt.run().expect.empty()) attempt.saw(players, sumWatched());
        }
        if (!full()) return;
        line("s") << attempt.step() << 0;
    }
    sample("e", m_layer->m_player1);
    if (m_layer->m_gameState.m_isDualMode) sample("e", m_layer->m_player2);
    sampleLayer("le");
    sampleObjects("oe");
    if (m_channels & Long && !m_portals.empty()) sampleInsides("e");
}

void Lab::stepStart(float dt, bool half, bool last) {
    if (!on()) return;
    endStep();
    if (!half) attempt.onStep();
    if (testing() && !attempt.run().show.empty()) window(attempt.step());
    if (logging() || (m_channels & Ends && ending())) {
        Line out(log, "s");
        out << attempt.step() << (half | last << 1);
        if (dt != m_stepTime) out << dt;
    }
    m_stepTime = dt;
    m_open = true;
    if (!testing() || half) return;
    write(When::Cmd);
    for (auto const& input : attempt.run().inputs) {
        if (input.step == attempt.step() && input.step > 0) m_layer->handleButton(input.down, 1, input.player == 1);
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
    // A new time warp ends a frame before all of its steps are played: their length says how many were planned.
    if (logging(Frames)) line("n") << attempt.next() - m_frameFrom << m_stepTime;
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

void Lab::amounts(bool table) {
    if (table) {
        auto out = line("vtable");
        for (float const v : m_layer->m_varianceValues) out << v;
        return;
    }
    auto out = line("vary");
    for (auto* o : CCArrayExt<GameObject*>(m_layer->m_objects)) if (o) out << static_cast<int>(o->m_varianceIndex);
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

void Lab::objectNumbers(GJBaseGameLayer* layer) {
    {
        auto out = line("objs");
        int next = -1;
        for (auto* o : CCArrayExt<GameObject*>(layer->m_objects)) {
            if (!o) continue;
            if (int const own = uid(o); own != next) out << "u" + std::to_string(own), next = own;
            ++next;
            out << o->m_objectID;
            if (o->m_objectID == 38) out << o->m_positionX << o->m_positionY;
        }
    }
    auto out = line("grouped");
    for (auto* o : CCArrayExt<GameObject*>(layer->m_objects)) if (o && inBlock(o)) out << uid(o);
}

void Lab::objects(GJBaseGameLayer* layer, bool ask) {
    for (auto* o : CCArrayExt<GameObject*>(layer->m_objects)) if (o) object(o, ask);
}

}
