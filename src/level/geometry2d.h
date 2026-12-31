#pragma once

#include <glm/vec2.hpp>
#include <optional>

namespace vt
{
struct Segment2
{
    glm::vec2 a, b;
};

// Clip into an axis-aligned rectangle centred at the origin.
std::optional<Segment2> clipSegment(Segment2 edge, glm::vec2 halfSize);
glm::vec2 nearestPoint(glm::vec2 point, const Segment2& segment);
float distanceTo(glm::vec2 point, const Segment2& segment);
float distanceTo(const Segment2& a, const Segment2& b);
} // namespace vt
