#pragma once
#include "maze_layout.h"
#include <array>

namespace vt
{
struct WallPoint
{
    glm::vec2 position, normal;
};

struct WallContour
{
    std::vector<WallPoint> points;     // Closed crown edge, in winding order.
    std::vector<std::size_t> stations; // Indices needed for the curved side profile.
};

struct WallFootprint
{
    std::vector<std::array<glm::vec2, 3>> top;
    std::vector<WallContour> contours;
};

WallFootprint buildWallFootprint(const MazeLayout& maze, glm::vec2 halfSize);
} // namespace vt
