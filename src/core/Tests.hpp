#pragma once
// The test suite as data. The format is described at the top of tools/make_tests.py, which writes it.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lab {

enum class Death { Stop, Real, Pass };   // log it and end soon | the game's own death | log it and go on
enum class Way { Patch, Call };           // how the game is made to step at another rate, see Run::way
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

// What Shake triggers do in a run: the game's own random throws, none (its option Disable Shake), or a forced seed
struct Shakes { enum Is { Free, Off, Seed } is = Free; std::uint32_t seed = 0; };

struct Run {
    std::string name;
    int end = 0;
    double fps = 60;
    std::optional<float> x, y;
    bool cbs = false, cos = false, held = false, reload = false;
    Death death = Death::Stop;
    int from = 0;
    int rawFrom = -1, rawTo = -2;
    std::optional<std::uint32_t> seed, triggerSeed;      // of the random teleport exits and of the triggers
    double tps = 0;                         // steps a second, 0 = the game's own 240
    // The two ways in which TPS bypasses do that. Patch: the 1/240 and the 4.0 in the game's code become 1/tps and tps/60.
    // Call: getModifiedDelta is replaced by float32 math, and the game is updated once for every step.
    Way way = Way::Patch;
    std::optional<Shakes> shake;            // nothing: the game's own option decides
    std::optional<Check> check;
    std::vector<Input> inputs;
    std::vector<Queued> queue;
    std::vector<Key> keys;
    std::vector<Write> writes;
    std::vector<FrameTime> frames;
    std::vector<DeltaCall> delta;
    // What the replica expects: for every step the lower halves of two checksums, players and layer << 16 | watched objects.
    std::vector<std::uint32_t> expect;
    // If not empty: everything is logged in these steps and nothing in the others. A test that did not go as expected is played again this way.
    std::vector<std::pair<int, int>> show;
};

// Ends: only the values at the end of every step. Sums: a checksum of them, and the values themselves every `every` steps.
enum Channel : unsigned { Phases = 1, Obb = 2, Rects = 4, Queue = 8, Frames = 16, Rand = 32, Quiet = 64, Ends = 128, Sums = 256, Vary = 512, Shaking = 1024, Long = Ends | Sums };

struct Test {
    std::string id, card, title, level, special;
    bool ldm = false;
    unsigned log = 0;
    std::vector<int> watch;
    int every = 32;                         // long runs: values between checksums, and watched objects, every so many steps
    int each = 1;                           // the checksums themselves only every so many steps
    int blocks = 0;                         // every so many steps checksums of where all grouped objects are that are no decoration
    std::vector<Run> runs;
};

struct Suite {
    std::vector<Test> tests;
};

// Reads tests.json. On a mistake it returns nothing and says in `error` which test is wrong and why.
std::optional<Suite> readSuite(std::string_view json, std::string& error);

}
