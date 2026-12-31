#pragma once

#include "level/area_outline.h"

namespace vt
{
struct Pit : AreaOutline
{
    // The disk with the same centre of mass and size. Light and hot air take the pit for it.
    glm::vec2 center{0};
    float radius = 0;
    float bottom = lavaHeight; // The highest place where a ball can come to rest. Set by BoardMesh.
};

// Every contour that an area below the floor really takes up is a pit.
std::vector<Pit> pitsOf(const LevelLayout& level);
} // namespace vt
