#pragma once

#include "level/geometry2d.h"
#include <vector>

namespace vt
{
// The points of the floor closer to the axis than the radius. An axis of zero length makes a disc.
struct FloorArea
{
    Segment2 axis;
    float radius = 0;

    static FloorArea disc(glm::vec2 center, float radius)
    {
        return {{center, center}, radius};
    }
    bool contains(glm::vec2 point) const
    {
        return distanceTo(point, axis) < radius;
    }
    bool overlaps(const FloorArea& other) const
    {
        return distanceTo(axis, other.axis) < radius + other.radius;
    }
};

// A contour of any shape, prepared for questions about it.
struct Outline
{
    std::vector<glm::vec2> outline; // Counterclockwise.
    glm::vec2 low{0}, high{0};      // The bounds of the outline.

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
    bool closerThan(float reach, const Outline& other) const;
};

// The contour may run in either direction and must have a corner.
Outline makeOutline(std::vector<glm::vec2> contour);
} // namespace vt
