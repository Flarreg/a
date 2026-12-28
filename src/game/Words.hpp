#pragma once
// Which values of the player, the layer and an object are logged, and how a test writes one.
// Reading only looks at memory: calling the game's own getters could refresh its cached hitboxes and change the physics.
#include "core/Track.hpp"

#include <Geode/Geode.hpp>

namespace lab {

inline constexpr std::size_t PlayerWords = 75;
inline constexpr std::size_t LayerWords = 27;
inline constexpr std::size_t ObjectWords = 15;
inline constexpr std::size_t InsideWords = 57;

extern std::array<Word, PlayerWords> const playerWords;
extern std::array<Word, LayerWords> const layerWords;
extern std::array<Word, ObjectWords> const objectWords;
extern std::array<Word, InsideWords> const insideWords;     // what the game keeps about an object's box and picture

void readPlayer(PlayerObject* player, std::array<std::uint64_t, PlayerWords>& out);
void readLayer(GJBaseGameLayer* layer, std::array<std::uint64_t, LayerWords>& out);
void readObject(GameObject* object, std::array<std::uint64_t, ObjectWords>& out);
void readInside(GameObject* object, std::array<std::uint64_t, InsideWords>& out);

// Writes one named value of the player: `number`, or the raw `bits` if given. False if the name is unknown.
bool writePlayer(PlayerObject* player, std::string_view word, double number, std::optional<std::uint64_t> bits);

// "x:f32 y:f32 vy:f64 ..." for the head of a log file
std::string describe(std::span<Word const> words);

inline int uid(GameObject* object) { return object ? object->m_uniqueID : 0; }

}
