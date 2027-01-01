#pragma once

#include "level/level_definition.h"
#include "level/outline.h"

namespace vt
{
// One contour an area really takes up.
struct AreaOutline : Outline
{
    std::size_t area = 0; // Its place in LevelLayout::areas.
    BoardMaterial material{};
    std::shared_ptr<const AreaFill> fill; // Of the material.
};

// What the materials of one level make of their areas, in the order of the areas. The drawn contours must
// have at least three corners.
std::vector<AreaOutline> outlinesOf(const LevelLayout& layout, SurfaceLevel level);
} // namespace vt
