#pragma once

#include "level/level_definition.h"

namespace vt
{
// One contour an area really takes up, prepared for questions about it.
struct AreaOutline
{
    std::size_t area = 0; // Its place in LevelLayout::areas.
    BoardMaterial material{};
    std::shared_ptr<const AreaFill> fill; // Of the material.
    std::vector<glm::vec2> outline;       // Counterclockwise.
    glm::vec2 low{0}, high{0};            // The bounds of the outline.

    bool contains(glm::vec2 point) const;
    // Also true inside the outline.
    bool closerThan(float reach, const Segment2& segment) const;
    bool closerThan(float reach, glm::vec2 point) const
    {
        return closerThan(reach, Segment2{point, point});
    }
    bool closerThan(float reach, const FloorArea& floor) const
    {
        return closerThan(reach + floor.radius, floor.axis);
    }
    bool closerThan(float reach, const AreaOutline& other) const;
};

// What the materials of one level make of their areas, in the order of the areas. The drawn contours must
// have at least three corners.
std::vector<AreaOutline> outlinesOf(const LevelLayout& layout, SurfaceLevel level);
} // namespace vt
