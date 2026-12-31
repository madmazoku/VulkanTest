#pragma once
#include "level/level_definition.h"
#include <array>

namespace vt
{
struct WallPoint
{
    glm::vec2 position, normal;
};

struct WallContour
{
    bool exterior = false; // Only the outermost loop drops below the board instead of meeting the floor.
    std::vector<WallPoint> points;        // Closed crown edge, in winding order.
    std::vector<std::size_t> stations;    // Indices needed for the curved side profile.
    std::vector<BoardMaterial> materials; // Of the side from every station to the next one.
};

struct CrownTriangle
{
    std::array<glm::vec2, 3> corners;
    BoardMaterial material;
};

struct WallFootprint
{
    std::vector<CrownTriangle> top;
    std::vector<WallContour> contours;
};

// The top of the frame and all walls as one shape: they grow together where they meet.
WallFootprint buildWallFootprint(const LevelLayout& level, const TerrainSettings& terrain);
} // namespace vt
