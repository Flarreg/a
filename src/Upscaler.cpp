#include "Upscaler.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <thread>
#include <vector>

// How it works, for each source pixel (which becomes 2x2 output pixels):
//  1. Interpolate smoothly between the source pixels.
//  2. Look at the darkest and brightest neighbors. On a real edge, push the
//     result toward whichever side it is on, so the edge gets narrower. It can
//     never go past those neighbors, so it can't create halos.
//  3. Skip step 2 on gradients, or soft glows would turn into steps.
//  4. Nudge the 2x2 block so it still averages to the source pixel. This keeps
//     edges exactly where the artist put them.
namespace {
    constexpr float kEdgeStrength = 2.6f;
    constexpr int kBand = 32;

    // Cubic interpolation weights a quarter pixel past the second sample.
    constexpr float kFar = -0.0703125f, kNear = 0.8671875f, kNext = 0.2265625f, kLast = -0.0234375f;

    int mapIndex(int i, int size, bool wrap) {
        if (wrap) {
            i %= size;
            return i < 0 ? i + size : i;
        }
        return std::clamp(i, 0, size - 1);
    }

    // One source row with two extra pixels on each side, plus its horizontal
    // min/max over 3 and 5 pixels.
    struct Row {
        std::vector<float> px, min3, max3, min5, max5;
        int y = -1000;

        void load(uint8_t const* src, int w, bool wrapX) {
            size_t const n = static_cast<size_t>(w) * 4;
            px.resize(n + 16);
            for (auto* v : { &min3, &max3, &min5, &max5 }) v->resize(n);
            for (size_t i = 0; i < n; ++i) px[i + 8] = src[i];
            for (int x : { -2, -1, w, w + 1 }) {
                int const from = mapIndex(x, w, wrapX);
                for (int c = 0; c < 4; ++c) px[(x + 2) * 4 + c] = src[from * 4 + c];
            }
            float const* p = px.data() + 8;
            for (size_t i = 0; i < n; ++i) {
                float const a = p[static_cast<ptrdiff_t>(i) - 4], b = p[i], c = p[i + 4];
                float const d = p[static_cast<ptrdiff_t>(i) - 8], e = p[i + 8];
                float const lo = std::min(std::min(a, b), c), hi = std::max(std::max(a, b), c);
                min3[i] = lo;
                max3[i] = hi;
                min5[i] = std::min(std::min(lo, d), e);
                max5[i] = std::max(std::max(hi, d), e);
            }
        }
    };

    struct Worker {
        Row rows[5];
        std::vector<float> vert[2], lo, hi, gain, quad[4];

        Row& row(uint8_t const* rgba, int w, int h, int y, sharp::UpscaleOptions const& opt) {
            Row& r = rows[((y % 5) + 5) % 5];
            if (r.y != y) {
                r.load(rgba + static_cast<size_t>(mapIndex(y, h, opt.wrapY)) * w * 4, w, opt.wrapX);
                r.y = y;
            }
            return r;
        }

        void run(uint8_t const* rgba, int w, int h, int y, uint8_t* out, sharp::UpscaleOptions const& opt) {
            size_t const n = static_cast<size_t>(w) * 4;
            for (auto& v : vert) v.resize(n + 16);
            for (auto* v : { &lo, &hi, &gain }) v->resize(n);
            for (auto& v : quad) v.resize(n);

            Row* r[5];
            for (int i = 0; i < 5; ++i) r[i] = &row(rgba, w, h, y + i - 2, opt);

            // Smooth interpolation, vertical then horizontal.
            {
                float const *a = r[0]->px.data(), *b = r[1]->px.data(), *c = r[2]->px.data();
                float const *d = r[3]->px.data(), *e = r[4]->px.data();
                float *up = vert[0].data(), *down = vert[1].data();
                for (size_t i = 0; i < n + 16; ++i) {
                    up[i] = kLast * a[i] + kNext * b[i] + kNear * c[i] + kFar * d[i];
                    down[i] = kFar * b[i] + kNear * c[i] + kNext * d[i] + kLast * e[i];
                }
            }
            for (int v = 0; v < 2; ++v) {
                float const* p = vert[v].data();
                float *left = quad[v * 2].data(), *right = quad[v * 2 + 1].data();
                for (size_t i = 0; i < n; ++i) {
                    left[i] = kLast * p[i] + kNext * p[i + 4] + kNear * p[i + 8] + kFar * p[i + 12];
                    right[i] = kFar * p[i + 4] + kNear * p[i + 8] + kNext * p[i + 12] + kLast * p[i + 16];
                }
            }

            // Local range, and how edge-like (rather than gradient-like) it is.
            for (size_t i = 0; i < n; ++i) {
                lo[i] = std::min(std::min(r[1]->min3[i], r[2]->min3[i]), r[3]->min3[i]);
                hi[i] = std::max(std::max(r[1]->max3[i], r[2]->max3[i]), r[3]->max3[i]);
            }
            for (int x = 0; x < w; ++x) {
                float inner = 0.f, outer = 0.f;
                for (int c = 0; c < 4; ++c) {
                    size_t const i = static_cast<size_t>(x) * 4 + c;
                    float mn = lo[i], mx = hi[i];
                    for (auto* k : r) {
                        mn = std::min(mn, k->min5[i]);
                        mx = std::max(mx, k->max5[i]);
                    }
                    inner += hi[i] - lo[i];
                    outer += mx - mn;
                }
                // A gradient's range doubles when the window doubles. An edge's doesn't.
                float edge = inner > 0.f ? std::clamp((2.f - outer / inner) * 1.5f, 0.f, 1.f) : 0.f;
                edge *= std::min(inner / 32.f, 1.f);
                for (int c = 0; c < 4; ++c) gain[static_cast<size_t>(x) * 4 + c] = 1.f + edge * (kEdgeStrength - 1.f);
            }

            for (auto& q : quad) {
                float* p = q.data();
                for (size_t i = 0; i < n; ++i) {
                    float const mid = (lo[i] + hi[i]) * 0.5f;
                    p[i] = std::min(std::max(mid + (p[i] - mid) * gain[i], lo[i]), hi[i]);
                }
            }

            float const* src = r[2]->px.data() + 8;
            for (int pass = 0; pass < 3; ++pass) {
                float *a = quad[0].data(), *b = quad[1].data(), *c = quad[2].data(), *d = quad[3].data();
                for (size_t i = 0; i < n; ++i) {
                    float const fix = src[i] - (a[i] + b[i] + c[i] + d[i]) * 0.25f;
                    a[i] = std::min(std::max(a[i] + fix, lo[i]), hi[i]);
                    b[i] = std::min(std::max(b[i] + fix, lo[i]), hi[i]);
                    c[i] = std::min(std::max(c[i] + fix, lo[i]), hi[i]);
                    d[i] = std::min(std::max(d[i] + fix, lo[i]), hi[i]);
                }
            }

            for (int v = 0; v < 2; ++v) {
                uint8_t* dst = out + (static_cast<size_t>(y) * 2 + v) * w * 8;
                float const *left = quad[v * 2].data(), *right = quad[v * 2 + 1].data();
                for (int x = 0; x < w; ++x, dst += 8) {
                    for (int c = 0; c < 4; ++c) {
                        size_t const i = static_cast<size_t>(x) * 4 + c;
                        dst[c] = static_cast<uint8_t>(left[i] + 0.5f);
                        dst[c + 4] = static_cast<uint8_t>(right[i] + 0.5f);
                    }
                    if (opt.premultiplied) {
                        for (int c = 0; c < 3; ++c) {
                            dst[c] = std::min(dst[c], dst[3]);
                            dst[c + 4] = std::min(dst[c + 4], dst[7]);
                        }
                    }
                }
            }
        }
    };
}

void sharp::upscale2x(uint8_t const* rgba, int w, int h, uint8_t* out, UpscaleOptions const& options) {
    if (!rgba || !out || w <= 0 || h <= 0) return;

    unsigned threads = options.threads ? options.threads : std::max(1u, std::thread::hardware_concurrency());
    threads = std::min(threads, static_cast<unsigned>((h + kBand - 1) / kBand));

    std::atomic<int> next = 0;
    auto work = [&] {
        Worker worker;
        for (int start; (start = next.fetch_add(kBand)) < h;) {
            for (int y = start; y < std::min(start + kBand, h); ++y) worker.run(rgba, w, h, y, out, options);
        }
    };

    std::vector<std::thread> pool;
    for (unsigned i = 1; i < threads; ++i) pool.emplace_back(work);
    work();
    for (auto& t : pool) t.join();
}
