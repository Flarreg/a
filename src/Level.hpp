#pragma once
#include <Geode/Geode.hpp>

// The parts of MEMORY LEAK the mod cares about: three planets that orbit each other, the hidden
// markers they have to land on, and the gate where the level checks them.
namespace memleak {
    inline constexpr int PLANET_GROUPS[3] = {397, 400, 403};  // collision blocks (object 1816)
    inline constexpr int MARKER_GROUPS[3] = {421, 428, 431};  // hidden markers (object 3807)

    inline constexpr float INJECT_X = 31500.f;  // before the planets start: the seed can still be set
    inline constexpr float GATE_X = 35775.5f;   // the end check

    inline constexpr int ITEM_SEED = 574;
    inline constexpr int ITEM_CODE = 629;

    extern GameObject* g_planet[3];
    extern GameObject* g_marker[3];
    extern GameObject* g_gate[2];

    void findObjects(GJBaseGameLayer* l);
    int foundCount();  // planets and markers found so far; 6 means this is MEMORY LEAK

    // The game's own Advanced Follow state for planet i. Only for reading.
    GameObjectPhysics const* physicsFor(GJBaseGameLayer* l, int i);

    float playerX(GJBaseGameLayer* l);
    bool inPlanetArea(GJBaseGameLayer* l);

    int item(GJBaseGameLayer* l, int id);
    void setItem(GJBaseGameLayer* l, int id, int value);
}
