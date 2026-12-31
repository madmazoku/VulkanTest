#include "level/pit.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vector_relational.hpp>
#include <utility>

namespace vt
{
namespace
{
Pit makePit(std::size_t area, BoardMaterial material, std::vector<glm::vec2> outline)
{
    float size = contourArea(outline);
    if (size < 0)
    {
        std::reverse(outline.begin(), outline.end());
        size = -size;
    }
    Pit pit{.area = area, .material = material, .outline = std::move(outline)};
    pit.low = pit.high = pit.outline.front();
    for (const auto corner : pit.outline)
    {
        pit.low = glm::min(pit.low, corner);
        pit.high = glm::max(pit.high, corner);
    }
    pit.center = size > 0 ? contourCentroid(pit.outline) : pit.outline.front();
    pit.radius = std::sqrt(size / glm::pi<float>());
    return pit;
}
} // namespace

bool Pit::contains(glm::vec2 point) const
{
    return glm::all(glm::greaterThanEqual(point, low)) && glm::all(glm::lessThanEqual(point, high)) &&
           contourContains(outline, point);
}

bool Pit::closerThan(float reach, const Segment2& segment) const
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

std::vector<Pit> pitsOf(const LevelLayout& level)
{
    std::vector<Pit> pits;
    for (std::size_t i = 0; i < level.areas.size(); ++i)
    {
        const auto& area = level.areas[i];
        if (materialIn(level.materials, area.material).level != SurfaceLevel::Pit)
            continue;
        for (const auto& contour : area.contours)
            pits.push_back(makePit(i, area.material, contour));
    }
    return pits;
}
} // namespace vt
