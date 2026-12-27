#pragma once
#include "level/maze_layout.h"
#include <array>

namespace vt
{
struct LevelLayout;
struct TerrainSettings;

struct WallPoint
{
    glm::vec2 position, normal;
};

struct WallContour
{
    bool exterior = false; // Only the outermost loop drops below the board instead of meeting the floor.
    std::vector<WallPoint> points;     // Closed crown edge, in winding order.
    std::vector<std::size_t> stations; // Indices needed for the curved side profile.
};

struct WallFootprint
{
    std::vector<std::array<glm::vec2, 3>> top;
    std::vector<WallContour> contours;
};

WallFootprint buildWallFootprint(const LevelLayout& level, const TerrainSettings& terrain);
} // namespace vt
