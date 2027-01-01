#include "level/outline.h"
#include "level/contour.h"
#include <algorithm>
#include <glm/common.hpp>
#include <glm/vector_relational.hpp>
#include <utility>

namespace vt
{
Outline makeOutline(std::vector<glm::vec2> contour)
{
    if (contourArea(contour) < 0)
        std::reverse(contour.begin(), contour.end());
    Outline result;
    result.outline = std::move(contour);
    result.low = result.high = result.outline.front();
    for (const auto corner : result.outline)
    {
        result.low = glm::min(result.low, corner);
        result.high = glm::max(result.high, corner);
    }
    return result;
}

bool Outline::contains(glm::vec2 point) const
{
    return glm::all(glm::greaterThanEqual(point, low)) && glm::all(glm::lessThanEqual(point, high)) &&
           contourContains(outline, point);
}

bool Outline::closerThan(float reach, const Segment2& segment) const
{
    if (glm::any(glm::greaterThan(glm::min(segment.a, segment.b), high + reach)) ||
        glm::any(glm::lessThan(glm::max(segment.a, segment.b), low - reach)))
        return false;
    if (contains(segment.a))
        return true;
    for (std::size_t i = 0; i < outline.size(); ++i)
        if (distanceTo(segment, Segment2{outline[i], outline[(i + 1) % outline.size()]}) < reach)
            return true;
    return false;
}

bool Outline::closerThan(float reach, const Outline& other) const
{
    if (glm::any(glm::greaterThan(other.low, high + reach)) ||
        glm::any(glm::lessThan(other.high, low - reach)))
        return false;
    // Each side is tested, so only an outline around this one is left.
    if (other.contains(outline.front()))
        return true;
    for (std::size_t i = 0; i < other.outline.size(); ++i)
        if (closerThan(reach, Segment2{other.outline[i], other.outline[(i + 1) % other.outline.size()]}))
            return true;
    return false;
}
} // namespace vt
