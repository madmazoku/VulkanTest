#include "level/floor_seat.h"
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace vt
{
float smootherStep(float t)
{
    t = glm::clamp(t, 0.f, 1.f);
    return t * t * t * (t * (6.f * t - 15.f) + 10.f);
}

float FloorSeat::shapeHeight(glm::vec2 position) const
{
    if (!shape || radius <= 0)
        return 0;
    const glm::vec2 offset = position - center;
    const float length = glm::length(offset);
    const float distance = length / radius;
    if (distance <= rim)
        return shape->height(offset);
    const float t = (distance - rim) / apronWidth;
    if (t >= 1)
        return 0;
    // Quintic Hermite curve from the edge of the shape to zero height, slope and curvature.
    const auto edge = shape->edge(offset / length);
    const float width = apronWidth * radius;
    const float left = 1 - t, fade = left * left * left;
    return edge.height * (1 - smootherStep(t)) + edge.slope * width * t * fade * (1 + 3 * t) +
           .5f * edge.curvature * width * width * t * t * fade;
}
} // namespace vt
