#pragma once
// Normal play, written down step by step, while it is switched on in the panel. A level's longest attempt since it was
// opened is saved as geode/physics-lab/recordings/<level> <steps> steps.zip when the level is left.
#include <Geode/Geode.hpp>

namespace lab {

struct Recorder {
    static bool on();
    static void set(bool on);

    static void attempt(PlayLayer* layer);     // the level was reset: an attempt starts
    static void leave(PlayLayer* layer);
};

}
