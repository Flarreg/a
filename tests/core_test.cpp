// Offline tests of the game-free part: number format, delta log, test file, attempt rules, runner.
#include "core/Bits.hpp"
#include "core/CodeScan.hpp"
#include "core/Runner.hpp"
#include "core/ShakeSeed.hpp"
#include "core/Track.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <tuple>
#include <utility>

using namespace lab;

static int failures = 0;
#define CHECK(...) do { if (!(__VA_ARGS__)) { ++failures; std::printf("line %d: %s\n", __LINE__, #__VA_ARGS__); } } while (0)

struct Crash : std::runtime_error { using std::runtime_error::runtime_error; };

// A stand-in for the game: loading takes some frames, a frame of dt seconds runs dt * 240 steps, leaving takes a while.
struct Fake : Game {
    Attempt now;
    std::string log, progress;
    std::map<std::string, std::string> files;
    std::vector<std::string> calls;
    int loading = 0, leaving = 0, frames = 0, dieAt = -1, oddAt = -1, updates = 0;
    bool inLevel = false, stuck = false, neverStarts = false, stopped = false, done = false;
    std::string crashIn;
    float x0 = 0;
    double time = 0;
    int specialSlices = 3;

    bool enter(Test const& t, std::string& error) override {
        CHECK(!inLevel);
        if (t.level == "bad") { error = "cannot load"; return false; }
        calls.push_back("enter " + t.id); inLevel = true; loading = 5; return true;
    }
    bool playing() override { return inLevel && loading <= 0 && !neverStarts; }
    void restart(Test const& t, Run const& r) override {
        CHECK(inLevel); calls.push_back("run " + t.id + "/" + r.name); now.begin(r); log += "run " + r.name + "\n";
    }
    void frame(float dt) override {
        ++updates; time += 0.0005;
        if (loading > 0) --loading;
        if (leaving > 0 && --leaving == 0) inLevel = false;
        if (!now.active() || !inLevel || stuck || leaving > 0) return;
        for (int n = static_cast<int>(std::lround(dt * 240)); n > 0; --n) {
            now.onStep();
            now.endsAt(x0 + 1.5f * static_cast<float>(now.step()));
            if (now.step() == dieAt) now.onDeath();
            if (now.step() == oddAt) now.saw(0x10002, 0x0003); else now.saw(0x10001, 0x0002);
            if (!crashIn.empty() && now.run().name == crashIn && now.step() == 10) throw Crash("boom");
        }
    }
    Attempt const& attempt() override { return now; }
    std::string takeLog() override { return std::exchange(log, {}); }
    void leave() override { now.end(); leaving = 4; calls.push_back("leave"); }
    bool idle() override { return !inLevel; }
    bool special(Test const&) override { log += "slice\n"; return --specialSlices <= 0; }
    double clock() override { return time; }
    // How long something took goes to a list of its own: it is not the same on every machine.
    std::vector<std::string> times;
    void store(std::string const& t, std::string const& text) override {
        for (std::size_t at = 0, end; at < text.size(); at = end) {
            end = std::min(text.find('\n', at), text.size() - 1) + 1;
            auto const line = text.substr(at, end - at);
            if (line.starts_with("took ") || line.starts_with("loaded ")) times.push_back(line); else files[t] += line;
        }
    }
    void saveProgress(std::string const& json) override { progress = json; }
    void finished(bool s) override { done = true; stopped = s; }
};

struct Body { char pad[0xa18]; double at; float other; };
extern "C" char const __executable_start, _end;
__attribute__((noinline)) double scale(double v) { return v * 0.123456789 + 1.5; }
__attribute__((noinline)) float scaleFloat(float v) { return v < 7.25f ? v * 0.3f : v; }
__attribute__((noinline)) double readMember(Body const* b, double now) { return now - b->at; }

static Suite suite(std::string const& tests) {
    std::string error;
    auto s = readSuite("{\"format\":1,\"tests\":[" + tests + "]}", error);
    if (!s) { ++failures; std::printf("suite: %s\n", error.c_str()); return {}; }
    return *s;
}

static std::string wrong(std::string const& test) {
    std::string error;
    return readSuite("{\"format\":1,\"tests\":[" + test + "]}", error) ? "accepted" : error;
}

static void play(Runner& r, int limit = 100000) {
    while (r.active() && --limit > 0) r.frame();
    CHECK(limit > 0);
}

int main(int argc, char** argv) {
    {   // numbers keep every bit
        std::string out;
        { Line(out, "t") << 1.f << 0.1 << 7 << true << "x" << std::string("y") << -3; }
        CHECK(out == "t 3f800000 3fb999999999999a 7 1 x y -3\n");
    }
    {   // only changes are written
        std::array<Word, 3> const words {{ { "x", Kind::F32 }, { "vy", Kind::F64 }, { "G", Kind::Int } }};
        Track<3> track;
        std::string out;
        track.log(out, "a", words, { bitsOf(1.f), bitsOf(2.0), 1 });
        track.log(out, "b", words, { bitsOf(1.f), bitsOf(2.0), 1 });
        track.log(out, "c", words, { bitsOf(1.f), bitsOf(-2.0), static_cast<std::uint64_t>(-5) });
        CHECK(out == "a x=3f800000 vy=4000000000000000 G=1\nc vy=c000000000000000 G=-5\n");
        track.forget();
        out.clear();
        track.log(out, "d", words, { bitsOf(1.f), bitsOf(-2.0), 0 });
        CHECK(out == "d x=3f800000 vy=c000000000000000 G=0\n");
    }
    {   // the test file: values arrive, mistakes are named
        auto s = suite(R"({"id":"A","card":"C1","title":"t","level":"l","ldm":1,"watch":[1,2],"log":["phases","queue"],"runs":[
            {"n":"r","end":50,"fps":240,"x":1.5,"y":150,"cbs":1,"held":1,"death":"pass","raw":[3,9],"seed":12345,"from":4,"check":[7,"0x3f800000"],
             "in":[[5,1],[6,0,2]],"q":[[8,1.75,1],[8,3.25,0,2]],"keys":[[4,"mouse",1]],"dt":[[12,0.5]],"delta":[[0.002,20]],
             "w":[[1,2,"y",105.5],[3,3,"vy","0x400edd9f7b638137","set2"],[4,6,"flipT","now-24"],[7,7,"G",1,"cmd"]]}]})");
        auto const& t = s.tests.at(0);
        auto const& r = t.runs.at(0);
        CHECK(t.ldm && t.log == (Phases | Queue) && t.watch == std::vector<int>({ 1, 2 }));
        CHECK(r.end == 50 && r.fps == 240 && *r.x == 1.5f && *r.y == 150.f && r.cbs && !r.cos && r.held && !r.reload);
        CHECK(r.death == Death::Pass && r.rawFrom == 3 && r.rawTo == 9 && *r.seed == 12345u && r.from == 4 && r.check->x == 0x3f800000u);
        CHECK(r.inputs[0].player == 1 && r.inputs[1].player == 2 && !r.inputs[1].down);
        CHECK(r.queue[1].at == 3.25 && r.queue[1].player == 2 && r.keys[0].mouse && r.frames[0].seconds == 0.5 && r.delta[0].times == 20);
        CHECK(r.writes[0].number == 105.5 && *r.writes[1].bits == 0x400edd9f7b638137ull && r.writes[1].when == When::Set2);
        CHECK(r.writes[2].clockAge == 24 && r.writes[3].when == When::Cmd && r.writes[0].when == When::Pre);

        CHECK(wrong("{").find("not valid JSON") != std::string::npos);
        CHECK(wrong(R"({"id":"Q","card":"c","title":"t","level":"l","runs":[]})") == "test Q: has no runs");
        CHECK(wrong(R"({"id":"Q","card":"c","title":"t","level":"l","runs":[{"n":"r","end":5,"in":[[1]]}]})") == "test Q: in has a short row");
        CHECK(wrong(R"({"id":"Q","card":"c","title":"t","level":"l","runs":[{"n":"r","end":5,"death":"slow"}]})") == "test Q: death is unknown: slow");
        CHECK(wrong(R"({"id":"Q","card":"c","title":"t","level":"l","log":["loud"],"runs":[{"n":"r","end":5}]})") == "test Q: log channel is unknown: loud");
        CHECK(wrong(R"({"id":"Q","card":"c","title":"t","runs":[]})") == "test Q: needs either a level or a special job");
        CHECK(wrong(R"({"id":"Q","card":"c","title":"t","level":"l","runs":[{"n":"r","end":5,"w":[[1,1,"y","0xzz"]]}]})") == "test Q: w value has bad bits");
    }
    {   // when an attempt is over
        Run r;
        r.name = "r";
        r.end = 20;
        Attempt a;
        CHECK(a.over());
        a.begin(r);
        CHECK(!a.over() && a.next() == 0);
        for (int i = 0; i < 10; ++i) a.onStep();
        a.onDeath();
        CHECK(a.death() == 9 && !a.over());
        for (int i = 0; i < 2; ++i) a.onStep();
        CHECK(!a.over());
        a.onStep();
        CHECK(a.over());
        r.death = Death::Pass;
        CHECK(!a.over());
        for (int i = 0; i < 8; ++i) a.onStep();
        CHECK(a.step() == 20 && a.over());
        r.fps = 240;
        r.frames = { { 21, 0.5 } };
        CHECK(a.frameTime() == 0.5f);
        a.onStep();
        CHECK(a.frameTime() == 1.f / 240);
        // another step rate: a patched game keeps its drawn frames, a bypass that replaces the function makes one frame of every step
        r.tps = 1234.5;
        CHECK(a.frameTime() == 1.f / 240);
        r.way = Way::Call;
        CHECK(a.frameTime() == static_cast<float>(1.0 / 1234.5f));
    }
    {   // the keys of the second suite
        auto s = suite(R"({"id":"A","card":"C1","title":"t","level":"H4sIAAAA","log":["sums","frames"],"blocks":120,"every":8,"each":4,"runs":[
            {"n":"r","end":250000,"tps":13.567,"tseed":77,"q":[[9,0,0],[4,0,1],[9,0,1]]},{"n":"c","end":5,"tps":2400,"way":"call"},{"n":"d","end":5}]})");
        auto const& t = s.tests.at(0);
        CHECK(t.log == (Sums | Frames) && t.blocks == 120 && t.every == 8 && t.each == 4);
        CHECK(t.runs[0].tps == 13.567 && t.runs[0].way == Way::Patch && *t.runs[0].triggerSeed == 77u && !t.runs[0].seed);
        CHECK(t.runs[1].way == Way::Call && t.runs[2].tps == 0);
        // inputs come in the order of their steps, those of one step as they were written
        CHECK(t.runs[0].queue[0].step == 4 && t.runs[0].queue[1].step == 9 && !t.runs[0].queue[1].down && t.runs[0].queue[2].down);
        CHECK(wrong(R"({"id":"Q","card":"c","title":"t","level":"l","runs":[{"n":"r","end":5,"tps":0}]})") == "test Q: tps is out of range");
        CHECK(wrong(R"({"id":"Q","card":"c","title":"t","level":"l","runs":[{"n":"r","end":5,"tps":240,"way":"hope"}]})") == "test Q: way is unknown: hope");
        CHECK(wrong(R"({"id":"Q","card":"c","title":"t","level":"l","blocks":0,"runs":[{"n":"r","end":5}]})") == "test Q: blocks needs a number of steps");
        CHECK(wrong(R"({"id":"Q","card":"c","title":"t","level":"l","every":0,"runs":[{"n":"r","end":5}]})") == "test Q: every needs a number of steps");
    }
    {   // what Shake triggers do in a run
        auto s = suite(R"({"id":"A","card":"C1","title":"t","level":"l","log":["shake"],"runs":[{"n":"r","end":5},{"n":"a","end":5,"shake":4294967295},{"n":"b","end":5,"shake":"off"},{"n":"c","end":5,"shake":"free"},{"n":"d","end":5,"shake":0}]})");
        auto const& t = s.tests.at(0);
        CHECK(t.log == Shaking && !t.runs[0].shake);
        CHECK(t.runs[1].shake->is == Shakes::Seed && t.runs[1].shake->seed == 4294967295u);
        CHECK(t.runs[2].shake->is == Shakes::Off && t.runs[3].shake->is == Shakes::Free);
        CHECK(t.runs[4].shake->is == Shakes::Seed && t.runs[4].shake->seed == 0u);
        CHECK(wrong(R"({"id":"Q","card":"c","title":"t","level":"l","runs":[{"n":"r","end":5,"shake":-1}]})") == "test Q: shake is no seed");
        CHECK(wrong(R"({"id":"Q","card":"c","title":"t","level":"l","runs":[{"n":"r","end":5,"shake":1.5}]})") == "test Q: shake is no seed");
        CHECK(wrong(R"({"id":"Q","card":"c","title":"t","level":"l","runs":[{"n":"r","end":5,"shake":"no"}]})") == "test Q: shake is unknown: no");
    }
    {   // the forced throws: the numbers the replica makes (tests/shake_numbers.txt is written by its own code)
        std::ifstream numbers("tests/shake_numbers.txt");
        unsigned seed = 0, x = 0, y = 0; int count = 0, seen = 0;
        while (numbers >> seed >> count >> std::hex >> x >> y >> std::dec) {
            auto const way = shake::thrown(seed, count);
            CHECK(std::bit_cast<unsigned>(way.x) == x && std::bit_cast<unsigned>(way.y) == y);
            ++seen;
        }
        CHECK(seen == 4000);
    }
    {   // when they come: at once, then after every interval, and again at once for a new Shake; nothing happens in no time
        shake::Clock clock;
        CHECK(clock.due(0.f, 0.f) == -1);
        CHECK(clock.due(.25f, .02f) == 0 && clock.due(0.f, .02f) == -1);
        int steps = 1;
        while (clock.due(.25f, .02f) < 0) ++steps;
        CHECK(steps == 5);                                      // 5/240 is the first time above 0.02
        clock.started();
        CHECK(clock.due(.25f, .02f) == 2);
        CHECK(clock.due(.25f, 0.f) == 3 && clock.due(.25f, 0.f) == 4);
        clock.reset();
        CHECK(clock.due(.25f, 1.f) == 0);
    }
    std::string const two = R"({"id":"A","card":"C1","title":"t","level":"l","runs":[{"n":"a1","end":30},{"n":"a2","end":30},{"n":"a3","end":30,"reload":1}]},
        {"id":"S","card":"D","title":"t","special":"x","runs":[]},{"id":"B","card":"C2","title":"t","level":"l","runs":[{"n":"b1","end":30}]})";
    {   // a whole run in order; a reload leaves the level and comes back
        Fake g;
        Runner r(g);
        r.start(suite(two), {});
        play(r);
        CHECK(g.done && !g.stopped && r.finishedTests() == 3);
        CHECK(g.calls == std::vector<std::string>({ "enter A", "run A/a1", "run A/a2", "leave", "enter A", "run A/a3", "leave", "enter B", "run B/b1", "leave" }));
        CHECK(g.files["A"] == "run a1\nend ok\nrun a2\nend ok\nrun a3\nend ok\n");
        CHECK(std::ranges::count_if(g.times, [](auto const& t) { return t.starts_with("took "); }) == 4 && g.times.size() == 7);      // four attempts, a level loaded three times
        CHECK(g.files["S"] == "slice\nslice\nslice\n");
    }
    {   // a crash costs one test, everything else is kept
        Fake g;
        g.crashIn = "a2";
        Runner r(g);
        r.start(suite(two), {});
        bool crashed = false;
        try { play(r); } catch (Crash const&) { crashed = true; }
        CHECK(crashed && g.files["A"] == "run a1\nend ok\nrun a2\n");
        Fake g2;
        Runner r2(g2);
        r2.start(suite(two), Progress::fromJson(g.progress));
        CHECK(r2.finishedTests() == 1);
        play(r2);
        CHECK(r2.progress().done.at("A") == "crashed" && r2.progress().done.at("B") == "ok");
        CHECK(g2.calls.front() == "enter B");
        CHECK(Progress::fromJson(g2.progress).done == r2.progress().done);
    }
    {   // stopping halfway: the test in hand runs again next time
        Fake g;
        Runner r(g);
        r.start(suite(two), {});
        while (g.calls.empty() || g.calls.back() != "run A/a1") r.frame();
        r.stop();
        play(r);
        CHECK(g.done && g.stopped && r.finishedTests() == 0 && g.calls.back() == "leave");
        CHECK(Progress::fromJson(g.progress).done.empty());
    }
    {   // the same when it is the last attempt of the test that gets cut short
        Fake g;
        Runner r(g);
        r.start(suite(two), {});
        while (g.calls.empty() || g.calls.back() != "run B/b1") r.frame();
        r.stop();
        play(r);
        CHECK(g.done && g.stopped && r.finishedTests() == 2 && !r.progress().done.contains("B"));
    }
    {   // a self check that ends up somewhere else says so and the run goes on; so does one that never gets there
        std::string const checked = R"({"id":"SELF","card":"c","title":"t","level":"l","runs":[{"n":"r","end":30,"check":[20,"0x41f00000"]},{"n":"s","end":9}]},
            {"id":"B","card":"c","title":"t","level":"l","runs":[{"n":"r","end":5}]})";
        for (auto const& [x0, dieAt, result] : { std::tuple { 0.f, -1, "ok" }, { 0.004f, -1, "ok" }, { 3.f, -1, "self check failed" }, { 0.f, 4, "self check failed" } }) {
            Fake g;
            g.x0 = x0;
            g.dieAt = dieAt;
            Runner r(g);
            r.start(suite(checked), {});
            play(r);
            CHECK(r.progress().done.at("SELF") == result && r.progress().done.at("B") == "ok");
        }
    }
    {   // a level that cannot load, never starts or hangs does not hold up the rest
        Fake g;
        Runner r(g);
        r.start(suite(R"({"id":"X","card":"c","title":"t","level":"bad","runs":[{"n":"r","end":5}]},{"id":"B","card":"c","title":"t","level":"l","runs":[{"n":"r","end":5}]})"), {});
        play(r);
        CHECK(r.progress().done.at("X") == "cannot load" && r.progress().done.at("B") == "ok");

        Fake n;
        n.neverStarts = true;
        Runner rn(n);
        rn.start(suite(R"({"id":"X","card":"c","title":"t","level":"l","runs":[{"n":"r","end":5}]})"), {});
        play(rn, 1000000);
        CHECK(rn.progress().done.at("X") == "level did not start");

        Fake h;
        h.stuck = true;
        Runner rh(h);
        rh.start(suite(R"({"id":"X","card":"c","title":"t","level":"l","runs":[{"n":"r","end":5}]})"), {});
        play(rh, 1000000);
        CHECK(h.files["X"] == "run r\nend stalled\n" && h.done);
    }
    {   // damaged progress files start over instead of failing
        CHECK(Progress::fromJson("").done.empty());
        CHECK(Progress::fromJson("[1,2").done.empty());
        CHECK(Progress::fromJson("[]").done.empty());
        CHECK(Progress::fromJson(R"({"running":"Z","done":{"A":"ok"}})").done == std::map<std::string, std::string>({ { "A", "ok" }, { "Z", "crashed" } }));
    }
    {   // constants and members are found in real machine code: this program's own
        auto const* image = reinterpret_cast<std::uint8_t const*>(&__executable_start);
        auto const size = static_cast<std::uint32_t>(&_end - &__executable_start);
        auto const at = [&](auto* f) { return static_cast<std::uint32_t>(reinterpret_cast<std::uint8_t const*>(f) - image); };
        std::string out;
        scanConstants(image, size, at(&scale), at(&scale) + 48, out);
        std::string bits;
        putHex(bits, bitsOf(0.123456789), 16);
        CHECK(out.find("f259") != std::string::npos && out.find(bits) != std::string::npos);
        bits.clear();
        putHex(bits, bitsOf(1.5), 16);
        CHECK(out.find("f258") != std::string::npos && out.find(bits) != std::string::npos);
        out.clear();
        scanConstants(image, size, at(&scaleFloat), at(&scaleFloat) + 48, out);
        bits.clear();
        putHex(bits, bitsOf(0.3f), 8);
        CHECK(out.find(bits) != std::string::npos && out.find("40e80000") != std::string::npos);
        out.clear();
        scanMember(image, at(&readMember), at(&readMember) + 48, 0xa18, out);
        CHECK(out.find(" 0a18") != std::string::npos && std::count(out.begin(), out.end(), '\n') == 1);
        out.clear();
        scanMember(image, at(&readMember), at(&readMember) + 48, 0xa20, out);
        CHECK(out.empty());
        volatile double keep = scale(2) + scaleFloat(3) + readMember(new Body {}, 1);
        (void)keep;
    }
    {   // a test that does not go as the replica expects is played again, with a window around the first wrong step
        std::string want; for (int i = 0; i < 60; ++i) want += "00010002";
        auto const s = suite("{\"id\":\"a\",\"card\":\"c\",\"title\":\"t\",\"level\":\"l\",\"runs\":[{\"n\":\"one\",\"end\":50,\"expect\":\"" + want + "\"},{\"n\":\"two\",\"end\":50}]},"
            "{\"id\":\"b\",\"card\":\"c\",\"title\":\"t\",\"level\":\"l\",\"runs\":[{\"n\":\"one\",\"end\":50}]}");
        CHECK(s.tests.size() == 2 && s.tests[0].runs[0].expect.size() == 60 && s.tests[0].runs[0].expect[5] == 0x00010002);
        for (int const odd : { -1, 20 }) {
            Fake g; g.oddAt = odd;
            Runner r(g);
            r.start(s, {});
            play(r);
            CHECK(g.done && !g.stopped && r.finishedTests() == 2);
            CHECK(g.files["a"].find(odd < 0 ? "miss -1 -1" : "miss 20 20") != std::string::npos);
            CHECK(g.files.contains("a-why") == (odd >= 0));
            CHECK(std::ranges::count(g.calls, "run a-why/one") == (odd >= 0) && std::ranges::count(g.calls, "run a-why/two") == 0 && std::ranges::count(g.calls, "run b/one") == 1);
            CHECK(std::ranges::count(g.calls, "enter b") == 1);
        }
        CHECK(!wrong("{\"id\":\"a\",\"card\":\"c\",\"title\":\"t\",\"level\":\"l\",\"runs\":[{\"n\":\"one\",\"end\":5,\"expect\":\"0001000g\"}]}").starts_with("accepted"));
    }
    if (argc > 1) {   // the real test file
        std::ifstream in(argv[1], std::ios::binary);
        std::string const json { std::istreambuf_iterator<char>(in), {} };
        std::string error;
        auto s = readSuite(json, error);
        if (!s) { ++failures; std::printf("tests.json: %s\n", error.c_str()); }
        else {
            Fake g;
            Runner r(g);
            r.start(*s, {});
            g.specialSlices = 1;
            play(r, 100000000);
            CHECK(r.finishedTests() == r.total());
            std::set<std::string> words;
            for (auto const& t : s->tests) for (auto const& run : t.runs) for (auto const& w : run.writes) words.insert(w.word);
            std::printf("tests.json: %d tests, %d game frames; written words:", r.total(), g.updates);
            for (auto const& w : words) std::printf(" %s", w.c_str());
            std::puts("");
        }
    }
    std::puts(failures ? "FAILED" : "all passed");
    return failures != 0;
}
