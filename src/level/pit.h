#pragma once

#include "level/area_fill.h"
#include "level/area_outline.h"

namespace vt
{
struct Pit : AreaOutline
{
    // The disk with the same centre of mass and size. Light and hot air take the pit for it.
    glm::vec2 center{0};
    float radius = 0;      // Equivalent area, for the light's flux.
    float reachRadius = 0; // Farthest point of the actual contour.

    // What BoardMesh adds from the surface of the material.
    float bottom = lavaHeight; // The highest place where a ball can come to rest.
    std::vector<LavaCrack> cracks;
};

// Every contour that an area below the floor really takes up is a pit.
std::vector<Pit> pitsOf(const LevelLayout& level);
} // namespace vt
