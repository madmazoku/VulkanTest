#pragma once
#include "generator/maze_layout.h"
#include <array>
#include <optional>
#include <random>

namespace vt
{
inline constexpr int mazeRoomColumns = 5, mazeRoomRows = 6;
inline constexpr float laneRadius = .95f; // Clear on either side of each passage.
using Sites = std::array<glm::vec2, mazeRoomColumns * mazeRoomRows>;

inline float randomUnit(std::mt19937& rng)
{
    return float(rng() >> 8) / 16777216.f;
}

struct MazeRooms
{
    Maze maze;
    Sites sites;
    std::vector<int> route;
};

std::optional<MazeRooms> generateRooms(glm::vec2 halfSize, std::mt19937& rng);
} // namespace vt
