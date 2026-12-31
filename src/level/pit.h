#pragma once

#include "level/level_definition.h"

namespace vt
{
// One contour of an area below the floor, prepared for questions about it.
struct Pit
{
    std::size_t area = 0; // Its place in LevelLayout::areas.
    BoardMaterial material{};
    std::vector<glm::vec2> outline; // Counterclockwise.
    glm::vec2 low{0}, high{0};      // The bounds of the outline.
    // The disk with the same centre of mass and size. Light and hot air take the pit for it.
    glm::vec2 center{0};
    float radius = 0;

    bool contains(glm::vec2 point) const;
    // Also true inside the pit.
    bool closerThan(float reach, const Segment2& segment) const;
    bool closerThan(float reach, glm::vec2 point) const
    {
        return closerThan(reach, Segment2{point, point});
    }
    bool overlaps(const FloorArea& floor) const
    {
        return closerThan(floor.radius, floor.axis);
    }
};

// In the order of the areas. Their contours must have at least three corners.
std::vector<Pit> pitsOf(const LevelLayout& level);
} // namespace vt
