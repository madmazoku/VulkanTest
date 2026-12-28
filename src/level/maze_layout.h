#pragma once
#include "level/geometry2d.h"
#include <memory>
#include <vector>

namespace vt
{
struct LevelLayout;

// The shape in board coordinates is shared across physics restarts and both views.
struct MazeLayout
{
    static constexpr float halfWidth = .18f;
    static constexpr float fillet = .15f;
    static constexpr float crownRadius = .06f;
    std::vector<Segment2> axes;
    std::vector<Segment2> passages; // A clear connection through every selected portal.
};

void generateMaze(LevelLayout& level, unsigned seed);
} // namespace vt
