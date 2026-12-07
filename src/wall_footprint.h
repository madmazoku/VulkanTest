#pragma once
#include "maze_layout.h"
#include <array>
namespace vt
{
struct WallRim
{
    MazeSegment edge;
    glm::vec2 normalA, normalB;
};
struct WallFootprint
{
    std::vector<std::array<glm::vec2, 3>> top;
    std::vector<WallRim> rims;
};
WallFootprint buildWallFootprint(const MazeLayout& maze, glm::vec2 halfSize);
} // namespace vt
