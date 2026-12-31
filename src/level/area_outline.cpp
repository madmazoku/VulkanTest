#include "level/area_outline.h"
#include "level/area_fill.h"
#include <algorithm>
#include <glm/common.hpp>
#include <glm/vector_relational.hpp>
#include <utility>

namespace vt
{
namespace
{
AreaOutline makeOutline(std::size_t area, BoardMaterial material, std::vector<glm::vec2> outline)
{
    if (contourArea(outline) < 0)
        std::reverse(outline.begin(), outline.end());
    AreaOutline result;
    result.area = area;
    result.material = material;
    result.outline = std::move(outline);
    result.low = result.high = result.outline.front();
    for (const auto corner : result.outline)
    {
        result.low = glm::min(result.low, corner);
        result.high = glm::max(result.high, corner);
    }
    return result;
}
} // namespace

bool AreaOutline::contains(glm::vec2 point) const
{
    return glm::all(glm::greaterThanEqual(point, low)) && glm::all(glm::lessThanEqual(point, high)) &&
           contourContains(outline, point);
}

bool AreaOutline::closerThan(float reach, const Segment2& segment) const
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

bool AreaOutline::closerThan(float reach, const AreaOutline& other) const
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

std::vector<AreaOutline> outlinesOf(const LevelLayout& layout, SurfaceLevel level)
{
    std::vector<AreaOutline> outlines;
    for (std::size_t i = 0; i < layout.areas.size(); ++i)
    {
        const auto& area = layout.areas[i];
        const auto& material = materialIn(layout.materials, area.material);
        if (material.level != level)
            continue;
        const auto add = [&](std::vector<glm::vec2> outline)
        {
            outlines.push_back(makeOutline(i, area.material, std::move(outline)));
            outlines.back().fill = material.fill;
        };
        for (const auto& contour : area.contours)
            if (!material.fill)
                add(contour);
            else
                for (auto& piece : material.fill->footprint(contour))
                    add(std::move(piece));
    }
    return outlines;
}
} // namespace vt
