#include "../src/SheetRules.hpp"
#include "../src/Upscaler.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

using Image = std::vector<uint8_t>;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static Image up(Image const& in, int w, int h, sharp::UpscaleOptions o = {}) {
    Image out(in.size() * 4);
    sharp::upscale2x(in.data(), w, h, out.data(), o);
    return out;
}
static uint8_t at(Image const& i, int w, int x, int y, int c) { return i[(static_cast<size_t>(y) * w + x) * 4 + c]; }

static Image noise(int w, int h) {
    std::mt19937 rng(7);
    Image i(static_cast<size_t>(w) * h * 4);
    for (auto& b : i) b = rng() & 255;
    return i;
}

// A disc drawn at any scale with exact-ish edge coverage, white on dark blue.
static Image disc(int w, int h, int scale) {
    int const W = w * scale, H = h * scale, ss = 16 / scale;
    Image i(static_cast<size_t>(W) * H * 4);
    double const cx = w * 0.5 + 0.3, cy = h * 0.5 - 0.2, r = w * 0.33;
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        int hits = 0;
        for (int b = 0; b < ss; ++b) for (int a = 0; a < ss; ++a) {
            double const px = (x + (a + .5) / ss) / scale - cx, py = (y + (b + .5) / ss) / scale - cy;
            hits += px * px + py * py < r * r;
        }
        double const k = double(hits) / (ss * ss);
        uint8_t* p = &i[(static_cast<size_t>(y) * W + x) * 4];
        p[0] = std::lround(20 + 235 * k); p[1] = std::lround(30 + 225 * k); p[2] = std::lround(90 + 165 * k); p[3] = 255;
    }
    return i;
}
static double rms(Image const& a, Image const& b) {
    double s = 0;
    for (size_t i = 0; i < a.size(); ++i) s += (double(a[i]) - b[i]) * (double(a[i]) - b[i]);
    return std::sqrt(s / a.size());
}
static Image bilinear(Image const& in, int w, int h) {
    Image o(in.size() * 4);
    for (int y = 0; y < h * 2; ++y) for (int x = 0; x < w * 2; ++x) for (int c = 0; c < 4; ++c) {
        double const sx = (x + .5) / 2 - .5, sy = (y + .5) / 2 - .5;
        int const x0 = std::floor(sx), y0 = std::floor(sy);
        auto g = [&](int a, int b) { return double(at(in, w, std::clamp(a, 0, w - 1), std::clamp(b, 0, h - 1), c)); };
        double const fx = sx - x0, fy = sy - y0;
        o[(static_cast<size_t>(y) * w * 2 + x) * 4 + c] = std::lround((g(x0, y0) * (1 - fx) + g(x0 + 1, y0) * fx) * (1 - fy) + (g(x0, y0 + 1) * (1 - fx) + g(x0 + 1, y0 + 1) * fx) * fy);
    }
    return o;
}

int main() {
    { // flat color stays exact, at any odd size
        for (auto [w, h] : { std::pair { 1, 1 }, { 3, 5 }, { 37, 70 } }) {
            Image i(static_cast<size_t>(w) * h * 4);
            for (size_t k = 0; k < i.size(); ++k) i[k] = std::array { 12, 200, 77, 255 }[k % 4];
            auto o = up(i, w, h);
            bool same = true;
            for (size_t k = 0; k < o.size(); ++k) same &= o[k] == i[k % 4];
            CHECK(same);
        }
    }
    { // never goes past the neighbors, so no halos
        int const w = 64, h = 48;
        auto i = noise(w, h), o = up(i, w, h);
        bool inside = true;
        for (int y = 0; y < h * 2; ++y) for (int x = 0; x < w * 2; ++x) for (int c = 0; c < 4; ++c) {
            int lo = 255, hi = 0;
            for (int b = -1; b <= 1; ++b) for (int a = -1; a <= 1; ++a) {
                int const v = at(i, w, std::clamp(x / 2 + a, 0, w - 1), std::clamp(y / 2 + b, 0, h - 1), c);
                lo = std::min(lo, v); hi = std::max(hi, v);
            }
            int const v = at(o, w * 2, x, y, c);
            inside &= v >= lo && v <= hi;
        }
        CHECK(inside);
    }
    { // edges land much closer to art really drawn at 2x than plain stretching does
        auto in = disc(96, 96, 1), ideal = disc(96, 96, 2);
        double const mine = rms(up(in, 96, 96), ideal), plain = rms(bilinear(in, 96, 96), ideal);
        std::printf("edge error: stretched %.2f, sharpened %.2f\n", plain, mine);
        CHECK(mine < plain * 0.5);
    }
    { // a soft gradient stays a gradient: even steps, no stairs
        for (int slope : { 1, 3, 6 }) {
            int const w = 40, h = 8;
            Image i(static_cast<size_t>(w) * h * 4, 255);
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) for (int c = 0; c < 3; ++c) i[(y * w + x) * 4 + c] = 5 + x * slope;
            auto o = up(i, w, h);
            int worst = 0;
            for (int x = 8; x < w * 2 - 8; ++x) worst = std::max(worst, std::abs((at(o, w * 2, x + 1, 8, 0) - at(o, w * 2, x, 8, 0)) * 2 - slope));
            CHECK(worst <= 2);
        }
    }
    { // repeating images match a tiled copy, so no seam
        int const w = 32, h = 24;
        auto i = noise(w, h);
        Image tiled(i.size() * 3);
        for (int y = 0; y < h; ++y) for (int t = 0; t < 3; ++t) std::copy_n(&i[y * w * 4], w * 4, &tiled[(y * w * 3 + t * w) * 4]);
        auto o = up(i, w, h, { .wrapX = true }), big = up(tiled, w * 3, h);
        bool same = true;
        for (int y = 0; y < h * 2; ++y) same &= std::equal(&o[y * w * 8], &o[y * w * 8] + w * 8, &big[(y * w * 6 + w * 2) * 4]);
        CHECK(same);
    }
    { // same result on any number of threads
        auto i = noise(61, 333);
        CHECK(up(i, 61, 333, { .threads = 1 }) == up(i, 61, 333, { .threads = 7 }));
    }
    { // premultiplied colors never exceed alpha
        auto i = noise(50, 50);
        for (size_t k = 0; k < i.size(); k += 4) for (int c = 0; c < 3; ++c) i[k + c] = std::min(i[k + c], i[k + 3]);
        auto o = up(i, 50, 50, { .premultiplied = true });
        bool ok = true;
        for (size_t k = 0; k < o.size(); k += 4) ok &= o[k] <= o[k + 3] && o[k + 1] <= o[k + 3] && o[k + 2] <= o[k + 3];
        CHECK(ok);
    }
    { // sheet rules
        using enum sharp::Treatment;
        CHECK(sharp::classify("C:/GD/Resources/GJ_GameSheet-uhd.png") == Sharpen);
        CHECK(sharp::classify("Resources\\GJ_GameSheet02-uhd.png") == Sharpen);
        CHECK(sharp::classify("GJ_GameSheetGlow-uhd.png") == ColorOnly);
        CHECK(sharp::classify("GJ_ParticleSheet-hd.png") == ColorOnly);
        CHECK(sharp::classify("GJ_GameSheet04-uhd.png") == Skip);
        CHECK(sharp::classify("x/icons/player_ball_12-uhd.png") == Sharpen);
        CHECK(sharp::classify("game_bg_07_001-uhd.png") == Sharpen);
        CHECK(sharp::classify("gjFont23-uhd.png") == Sharpen);
        CHECK(sharp::classify("geode/unzipped/some.mod/logo.png") == Skip);
        CHECK(sharp::classify("") == Skip);
        CHECK(sharp::isMainBlockSheet("a/GJ_GameSheet-uhd.png"));
        CHECK(!sharp::isMainBlockSheet("a/GJ_GameSheet02-uhd.png"));
        CHECK(sharp::repeatsSideways("groundSquare_01_001-uhd.png"));
        CHECK(!sharp::repeatsSideways("GJ_GameSheet-uhd.png"));
    }
    std::puts(failures ? "FAILED" : "all passed");
    return failures != 0;
}
