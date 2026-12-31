#pragma once

#include "level/area_outline.h"

namespace vt
{
struct Pit : AreaOutline
{
    // The disk with the same centre of mass and size. Light and hot air take the pit for it.
    glm::vec2 center{0};
    float radius = 0;
};

// Every contour of an area below the floor is a pit.
std::vector<Pit> pitsOf(const LevelLayout& level);
} // namespace vt
