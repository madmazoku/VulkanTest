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
    std::vector<WallPoint> points;     // Closed crown edge, in winding order.
    std::vector<std::size_t> stations; // Indices needed for the curved side profile.
};

using CrownTriangle = std::array<glm::vec2, 3>;

// All solid walls of one material.
struct WallFootprint
{
    BoardMaterial material{};
    std::vector<CrownTriangle> top;
    std::vector<WallContour> contours;
};

// Overlapping walls of one material are one shape without a seam. A wall of another material ends at the
// face of the later one. The frame comes after all the areas.
std::vector<WallFootprint> buildWallFootprints(const LevelLayout& level, const TerrainSettings& terrain);
} // namespace vt
