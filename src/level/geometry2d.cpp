#include "level/geometry2d.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace vt
{
std::optional<Segment2> clipSegment(Segment2 edge, glm::vec2 halfSize)
{
    float enter = 0, leave = 1;
    const auto delta = edge.b - edge.a;
    for (int axis = 0; axis < 2; ++axis)
    {
        if (delta[axis] == 0)
        {
            if (std::abs(edge.a[axis]) > halfSize[axis])
                return std::nullopt;
            continue;
        }
        const float t0 = (-halfSize[axis] - edge.a[axis]) / delta[axis],
                    t1 = (halfSize[axis] - edge.a[axis]) / delta[axis];
        enter = std::max(enter, std::min(t0, t1));
        leave = std::min(leave, std::max(t0, t1));
    }
    if (enter >= leave)
        return std::nullopt;
    return Segment2{glm::clamp(glm::mix(edge.a, edge.b, enter), -halfSize, halfSize),
                    glm::clamp(glm::mix(edge.a, edge.b, leave), -halfSize, halfSize)};
}

glm::vec2 nearestPoint(glm::vec2 p, const Segment2& e)
{
    const auto d = e.b - e.a;
    const float length2 = glm::dot(d, d);
    const float t = length2 > 0 ? std::clamp(glm::dot(p - e.a, d) / length2, 0.f, 1.f) : 0;
    return e.a + t * d;
}

float distanceTo(glm::vec2 p, const Segment2& e)
{
    return glm::distance(p, nearestPoint(p, e));
}

float distanceTo(const Segment2& a, const Segment2& b)
{
    auto side = [](glm::vec2 d, glm::vec2 v) { return d.x * v.y - d.y * v.x; };
    if (side(a.b - a.a, b.a - a.a) * side(a.b - a.a, b.b - a.a) < 0 &&
        side(b.b - b.a, a.a - b.a) * side(b.b - b.a, a.b - b.a) < 0)
        return 0;
    return std::min({distanceTo(a.a, b), distanceTo(a.b, b), distanceTo(b.a, a), distanceTo(b.b, a)});
}

} // namespace vt
