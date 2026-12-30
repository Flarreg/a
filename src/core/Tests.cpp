#include "Tests.hpp"

#include <matjson.hpp>

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <stdexcept>

namespace lab {
namespace {

using Json = matjson::Value;

[[noreturn]] void fail(std::string const& what) { throw std::runtime_error(what); }

double number(Json const& v, char const* what) {
    if (!v.isNumber()) fail(std::string(what) + " is not a number");
    return v.asDouble().unwrapOr(0.0);
}

int whole(Json const& v, char const* what) { return static_cast<int>(number(v, what)); }

std::string text(Json const& v, char const* what) {
    if (!v.isString()) fail(std::string(what) + " is not a text");
    return v.asString().unwrapOr("");
}

std::uint64_t hexBits(std::string_view s, char const* what) {
    if (!s.starts_with("0x")) fail(std::string(what) + " needs 0x bits");
    std::uint64_t bits = 0;
    auto const [end, bad] = std::from_chars(s.data() + 2, s.data() + s.size(), bits, 16);
    if (bad != std::errc() || end != s.data() + s.size()) fail(std::string(what) + " has bad bits");
    return bits;
}

// Calls `use` with every row of a list of lists that has at least `least` entries.
template <class F>
void rows(Json const& run, char const* key, std::size_t least, F use) {
    if (!run.contains(key)) return;
    auto const& list = run[key];
    if (!list.isArray()) fail(std::string(key) + " is not a list");
    for (auto const& row : list) {
        if (!row.isArray() || row.size() < least) fail(std::string(key) + " has a short row");
        use(row);
    }
}

bool flag(Json const& v, char const* key) { return v.contains(key) && number(v[key], key) != 0; }

Write readWrite(Json const& row) {
    Write w;
    w.from = whole(row[0], "w step");
    w.to = whole(row[1], "w step");
    w.word = text(row[2], "w word");
    auto const& value = row[3];
    if (value.isString()) {
        auto const s = text(value, "w value");
        if (s.starts_with("now-")) {
            w.clockAge = std::atoi(s.c_str() + 4);
            if (w.clockAge <= 0 || w.clockAge > 60) fail("w clock age out of range");
        }
        else {
            w.bits = hexBits(s, "w value");
        }
    }
    else {
        w.number = number(value, "w value");
    }
    if (row.size() > 4) {
        auto const when = text(row[4], "w when");
        if (when == "cmd") w.when = When::Cmd;
        else if (when == "set2") w.when = When::Set2;
        else if (when != "pre") fail("w when is unknown: " + when);
    }
    return w;
}

Run readRun(Json const& v) {
    Run r;
    r.name = text(v["n"], "n");
    r.end = whole(v["end"], "end");
    if (r.end < 0 || r.end > 2000000) fail("end is out of range");
    if (v.contains("fps")) r.fps = number(v["fps"], "fps");
    if (r.fps < 1 || r.fps > 1000) fail("fps is out of range");
    if (v.contains("x")) r.x = static_cast<float>(number(v["x"], "x"));
    if (v.contains("y")) r.y = static_cast<float>(number(v["y"], "y"));
    r.cbs = flag(v, "cbs");
    r.cos = flag(v, "cos");
    r.held = flag(v, "held");
    r.reload = flag(v, "reload");
    if (v.contains("from")) r.from = whole(v["from"], "from");
    if (v.contains("seed")) r.seed = static_cast<std::uint32_t>(number(v["seed"], "seed"));
    if (v.contains("tseed")) r.triggerSeed = static_cast<std::uint32_t>(number(v["tseed"], "tseed"));
    if (v.contains("shake")) {
        auto const& shake = v["shake"];
        if (shake.isNumber()) {
            double const seed = number(shake, "shake");
            if (seed < 0 || seed > 4294967295.0 || seed != static_cast<double>(static_cast<std::uint32_t>(seed))) fail("shake is no seed");
            r.shake = Shakes { Shakes::Seed, static_cast<std::uint32_t>(seed) };
        }
        else if (auto const word = text(shake, "shake"); word == "off") r.shake = Shakes { Shakes::Off };
        else if (word == "free") r.shake = Shakes {};
        else fail("shake is unknown: " + word);
    }
    if (v.contains("tps")) {
        r.tps = number(v["tps"], "tps");
        if (r.tps < 1 || r.tps > 100000) fail("tps is out of range");
        auto const way = v.contains("way") ? text(v["way"], "way") : "patch";
        if (way == "call") r.way = Way::Call;
        else if (way != "patch") fail("way is unknown: " + way);
    }
    if (v.contains("death")) {
        auto const death = text(v["death"], "death");
        if (death == "real") r.death = Death::Real;
        else if (death == "pass") r.death = Death::Pass;
        else if (death != "stop") fail("death is unknown: " + death);
    }
    if (v.contains("raw")) {
        auto const& raw = v["raw"];
        if (!raw.isArray() || raw.size() != 2) fail("raw needs two steps");
        r.rawFrom = whole(raw[0], "raw");
        r.rawTo = whole(raw[1], "raw");
    }
    if (v.contains("check")) {
        auto const& check = v["check"];
        if (!check.isArray() || check.size() != 2) fail("check needs a step and bits");
        r.check = Check { whole(check[0], "check"), static_cast<std::uint32_t>(hexBits(text(check[1], "check"), "check")) };
    }
    auto const player = [](Json const& row, std::size_t at) {
        int const p = row.size() > at ? whole(row[at], "player") : 1;
        if (p != 1 && p != 2) fail("player is not 1 or 2");
        return p;
    };
    rows(v, "in", 2, [&](Json const& row) { r.inputs.push_back({ whole(row[0], "in"), whole(row[1], "in") != 0, player(row, 2) }); });
    rows(v, "q", 3, [&](Json const& row) { r.queue.push_back({ whole(row[0], "q"), number(row[1], "q"), whole(row[2], "q") != 0, player(row, 3) }); });
    std::ranges::stable_sort(r.queue, {}, &Queued::step);
    rows(v, "w", 4, [&](Json const& row) { r.writes.push_back(readWrite(row)); });
    rows(v, "dt", 2, [&](Json const& row) { r.frames.push_back({ whole(row[0], "dt"), number(row[1], "dt") }); });
    rows(v, "delta", 2, [&](Json const& row) { r.delta.push_back({ number(row[0], "delta"), whole(row[1], "delta") }); });
    if (v.contains("expect")) {
        auto const s = text(v["expect"], "expect");
        if (s.size() % 8) fail("expect needs 8 digits for every step");
        r.expect.reserve(s.size() / 8);
        for (std::size_t at = 0; at < s.size(); at += 8) {
            std::uint32_t x = 0;
            auto const [end, error] = std::from_chars(s.data() + at, s.data() + at + 8, x, 16);
            if (error != std::errc {} || end != s.data() + at + 8) fail("expect has a digit that is not hexadecimal");
            r.expect.push_back(x);
        }
    }
    rows(v, "show", 2, [&](Json const& row) { r.show.push_back({ whole(row[0], "show"), whole(row[1], "show") }); });
    rows(v, "keys", 3, [&](Json const& row) {
        auto const device = text(row[1], "keys");
        if (device != "key" && device != "mouse") fail("keys device is unknown: " + device);
        r.keys.push_back({ whole(row[0], "keys"), device == "mouse", whole(row[2], "keys") != 0 });
    });
    return r;
}

unsigned readChannels(Json const& list) {
    unsigned out = 0;
    for (auto const& name : list) {
        auto const s = text(name, "log");
        if (s == "phases") out |= Phases;
        else if (s == "obb") out |= Obb;
        else if (s == "rects") out |= Rects;
        else if (s == "queue") out |= Queue;
        else if (s == "frames") out |= Frames;
        else if (s == "rand") out |= Rand;
        else if (s == "quiet") out |= Quiet;
        else if (s == "ends") out |= Ends;
        else if (s == "sums") out |= Sums;
        else if (s == "vary") out |= Vary;
        else if (s == "shake") out |= Shaking;
        else fail("log channel is unknown: " + s);
    }
    return out;
}

Test readTest(Json const& v) {
    Test t;
    t.id = text(v["id"], "id");
    try {
        t.card = text(v["card"], "card");
        t.title = text(v["title"], "title");
        if (v.contains("level")) t.level = text(v["level"], "level");
        if (v.contains("special")) t.special = text(v["special"], "special");
        if (t.level.empty() == t.special.empty()) fail("needs either a level or a special job");
        t.ldm = flag(v, "ldm");
        if (v.contains("log")) t.log = readChannels(v["log"]);
        if (v.contains("watch")) for (auto const& g : v["watch"]) t.watch.push_back(whole(g, "watch"));
        if (v.contains("each") && (t.each = whole(v["each"], "each")) < 1) fail("each needs a number of steps");
        if (v.contains("every") && (t.every = whole(v["every"], "every")) < 1) fail("every needs a number of steps");
        if (v.contains("blocks") && (t.blocks = whole(v["blocks"], "blocks")) < 1) fail("blocks needs a number of steps");
        for (auto const& run : v["runs"]) t.runs.push_back(readRun(run));
        if (!t.level.empty() && t.runs.empty()) fail("has no runs");
    }
    catch (std::runtime_error const& e) {
        fail("test " + t.id + ": " + e.what());
    }
    return t;
}

}

std::optional<Suite> readSuite(std::string_view json, std::string& error) {
    auto parsed = matjson::parse(json);
    if (!parsed) {
        error = "tests.json is not valid JSON";
        return std::nullopt;
    }
    auto const root = std::move(parsed).unwrap();
    try {
        if (!root.contains("format") || whole(root["format"], "format") != 1) fail("tests.json has another format");
        Suite suite;
        for (auto const& t : root["tests"]) suite.tests.push_back(readTest(t));
        if (suite.tests.empty()) fail("tests.json has no tests");
        return suite;
    }
    catch (std::runtime_error const& e) {
        error = e.what();
        return std::nullopt;
    }
}

}
