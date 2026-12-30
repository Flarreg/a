#pragma once
// The setting "Force shake seed", and the tests that need a certain seed or none.
#include <Geode/Geode.hpp>

#include <optional>

namespace lab {

struct Shake {
    static std::optional<std::uint32_t> seed();      // the forced one in this attempt, if there is one
    static void attempt(PlayLayer* layer);           // the level is about to be reset
    static void label(PlayLayer* layer);             // says on the screen that the seed is forced

    // Around the game's updateCamera: puts the forced throw in and keeps the game from making its own.
    class Hold {
        GJGameState* m_state = nullptr;
        float m_interval = 0;

    public:
        Hold(GJBaseGameLayer* layer, float sixtieths);
        ~Hold();
        Hold(Hold const&) = delete;
    };
};

}
