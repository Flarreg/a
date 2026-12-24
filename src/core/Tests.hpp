#pragma once
// The test suite as data. The format is described at the top of tools/make_tests.py, which writes it.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lab {

enum class Death { Stop, Real, Pass };   // log it and end soon | the game's own death | log it and go on
enum class When { Pre, Cmd, Set2 };      // before PlayerObject::update | before the inputs | after setYVelocity of type 2

struct Input { int step; bool down; int player; };
struct Queued { int step; double at; bool down; int player; };
struct Key { int step; bool mouse; bool down; };
struct FrameTime { int step; double seconds; };
struct DeltaCall { double dt; int times; };
struct Check { int step; std::uint32_t x; };

struct Write {
    int from = 0, to = 0;
    std::string word;
    When when = When::Pre;
    double number = 0;                      // the value, unless one of the next two is set
    std::optional<std::uint64_t> bits;      // raw bits
    int clockAge = 0;                       // the step clock this many steps ago
};

struct Run {
    std::string name;
    int end = 0;
    double fps = 60;
    std::optional<float> x, y;
    bool cbs = false, cos = false, held = false, reload = false;
    Death death = Death::Stop;
    int from = 0;
    int rawFrom = -1, rawTo = -2;
    std::optional<std::uint32_t> seed;
    std::optional<Check> check;
    std::vector<Input> inputs;
    std::vector<Queued> queue;
    std::vector<Key> keys;
    std::vector<Write> writes;
    std::vector<FrameTime> frames;
    std::vector<DeltaCall> delta;
};

enum Channel : unsigned { Phases = 1, Obb = 2, Rects = 4, Queue = 8, Frames = 16, Rand = 32, Quiet = 64 };

struct Test {
    std::string id, card, title, level, special;
    bool ldm = false;
    unsigned log = 0;
    std::vector<int> watch;
    std::vector<Run> runs;
};

struct Suite {
    std::vector<Test> tests;
};

// Reads tests.json. On a mistake it returns nothing and says in `error` which test is wrong and why.
std::optional<Suite> readSuite(std::string_view json, std::string& error);

}
