#pragma once
#include <cstdint>

// Doubles the resolution of flat, anti-aliased game art. Plain C++ with no game
// code, so it can be tested on any machine.
namespace sharp {
    struct UpscaleOptions {
        bool wrapX = false;          // image repeats sideways (backgrounds, ground)
        bool wrapY = false;          // image repeats vertically
        bool premultiplied = false;  // colors are already multiplied by alpha
        unsigned threads = 0;        // 0 = one per CPU thread
    };

    // rgba: w*h*4 bytes in. out: (2w)*(2h)*4 bytes.
    void upscale2x(uint8_t const* rgba, int w, int h, uint8_t* out, UpscaleOptions const& options);
}
