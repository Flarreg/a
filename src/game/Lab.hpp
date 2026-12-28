#pragma once
// The logger. Hooks report to it; it counts steps, feeds a test's inputs and memory writes in, and writes the log.
//
// Log lines (numbers with a dot in the game are raw bits in hex, see src/core/Bits.hpp):
//   run NAME ...                  start of an attempt
//   f DT                          a frame starts
//   pic                           the game has drawn a picture since the last frame (it draws only some of them)
//   s K FLAGS [DT]                step K starts; flags 1 = half step, 2 = last step of the frame; DT only when it changed
//   b1 u1 q1 p1 c1 e1 NAME=VALUE  player 1's values that changed: after the buttons, after PlayerObject::update, before and
//                                 after postCollision, after checkCollisions, at the end of the step. 2 = player 2
//   lb le NAME=VALUE              the same for the layer, after the buttons and at the end of the step
//   ob UID .. / oe UID ..         the same for a watched object
//   in WHERE UID ID NAME=VALUE    what the game keeps about an object's box and picture: around a step that went another way than the
//                                 replica expected, for watched objects, teleport portals and everything near the players;
//                                 in tests with `expect`, WHERE = e, for teleport portals with the other values
//   miss P O                      first step in which players and layer / the watched objects were not as expected, -1 = none
//   M1 DWORDS / m1 WHERE OFFSET=DWORD   all of the player's memory once, then every changed word (runs with `raw`)
//   h SUM                         instead of all values: a checksum of them at the end of the step (runs with `sums`)
//   each N                        … only after every Nth step
//   blk K SUM .., blt K SUM ..    after step K: for every 256 objects of the line `grouped` a checksum of place and switch, and one of turn and size (tests with `blocks`)
//   grp UID X Y ROT SX SY OFF     the same objects in full, at the first reset of a loaded level
//   rnd K STATE                   the generator of the random triggers at the same moment
//   objs uUID ID ID ..            all objects of a level that is too big for a line each: their object ids; uUID = the unique id of the next one,
//                                 if it does not follow the last. With x and y for the id 38, which the game adds
//   wr NAME VALUE CLOCK           a test wrote a value; CLOCK = the player's m_totalTime at that moment
//   vtable V ..                   the level's 2000 random amounts, and vary I ..: at every reset, where in it every object begins (tests with `vary`)
//   anything else                 a call of one of the game's functions, see Hooks.cpp
#include "core/Attempt.hpp"
#include "Words.hpp"

#include <unordered_map>

namespace lab {

class Lab {
public:
    enum class Mode { Off, Test, Record };
    static constexpr std::size_t LogLimit = 200'000'000;

    static Lab& get();

    Attempt attempt;
    std::string log;
    bool passInput = false;    // set while a test presses a key or a mouse button itself
    bool pictured = false;     // the game drew a picture since the last frame: the camera then starts from what was drawn
    int falling[3] = {};       // last logged answer of playerIsFallingBugged per player, -1 = none yet

    Mode mode() const { return m_mode; }
    bool testing() const { return m_mode == Mode::Test; }
    bool on() const { return m_mode != Mode::Off; }
    unsigned channels() const { return m_channels; }
    // Lines are only written from the run's first interesting step on.
    bool logging() const { return on() && !(m_channels & (Quiet | Long)) && attempt.step() >= m_from; }
    // Deaths and what a long run writes at the end of its steps
    bool ending() const { return on() && !(m_channels & Quiet) && attempt.step() >= m_from; }
    bool logging(Channel channel) const { return on() && (m_channels & channel) && attempt.step() >= m_from; }

    void newLevel() { m_blocksKnown = false; }
    void beginTest(Test const& test, Run const& run, GJBaseGameLayer* layer);
    void beginRecording(GJBaseGameLayer* layer);
    void stop();

    GJBaseGameLayer* layer() const { return m_layer; }
    int who(PlayerObject* player) const {
        if (!m_layer || !player) return 0;
        return player == m_layer->m_player1 ? 1 : player == m_layer->m_player2 ? 2 : 0;
    }
    Line line(std::string_view tag) { return Line(log, tag); }

    // Called by the hooks, in this order within a frame.
    void afterReset();
    void frameStart(float dt);
    void stepStart(float dt, bool half, bool last);
    void buttonsDone();
    void beforeUpdate(PlayerObject* player, float dt);
    void sample(char const* where, PlayerObject* player);
    void afterSetVelocity(PlayerObject* player, int type);
    void frameEnd();

    void seeds(char const* where);
    void amounts(bool table);       // what Areas with random amounts and Advanced Follows draw from
    // One line about an object, or about all objects of a level. `ask` also calls the game's hitbox getters.
    void object(GameObject* object, bool ask);
    void objects(GJBaseGameLayer* layer, bool ask);
    void objectNumbers(GJBaseGameLayer* layer);       // the short version of it

private:
    Mode m_mode = Mode::Off;
    unsigned m_channels = 0;
    int m_from = 0;
    GJBaseGameLayer* m_layer = nullptr;
    std::vector<GameObject*> m_watched;
    std::vector<Track<ObjectWords>> m_objectTracks;
    std::unordered_map<GameObject*, Track<InsideWords>> m_insides;
    std::vector<GameObject*> m_portals;     // teleport portals
    Track<PlayerWords> m_playerTracks[2];
    Track<LayerWords> m_layerTrack;
    std::vector<std::uint32_t> m_memory[2];
    std::array<double, 64> m_clock {};
    float m_stepTime = 0;
    float m_updateTime[2] = {};
    std::vector<GameObject*> m_blocks;      // grouped objects that are no decoration, in the level's order
    int m_blocksEvery = 0, m_every = 1, m_sumEach = 1;
    bool m_blocksKnown = false;     // have they been written in full since the level was loaded?
    std::size_t m_given = 0;       // how many of the run's queued inputs the game has got
    bool m_firstGiven = false;     // and those of step 0
    std::size_t m_queueKept = 0;   // inputs the game itself has not used yet; everything behind them came from the person
    bool m_open = false;       // a step has started and its end is not logged yet
    int m_frameFrom = 0;       // steps before this frame

    void begin(Mode mode, GJBaseGameLayer* layer);
    void write(When when);
    void endStep();
    bool full() const;
    void sampleLayer(char const* tag);
    void sampleObjects(char const* tag);
    std::uint32_t sumStep();
    std::uint32_t sumWatched();
    void sampleInsides(char const* where);
    void window(int step);
    void sumBlocks();
    void sampleMemory(char const* where, PlayerObject* player, int who);
};

}
