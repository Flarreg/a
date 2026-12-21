#pragma once

namespace sharp {
    struct Options {
        bool enabled = true;
        bool everything = false;     // false: only the main block sheet
        bool extraDetail = false;    // 4x for sheets up to 2048 px, 2x for the rest
        double vramLimitGB = 8.0;
        bool showOriginal = false;   // compare key
    };

    // Brings every loaded level texture in line with the options. Cheap when
    // there is nothing to do.
    void apply(Options const& options);
}
