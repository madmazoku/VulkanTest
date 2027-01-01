#include "level/board_object.h"
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <utility>

namespace vt
{
BoardObject::BoardObject(ObjectDesign design) : design_(std::move(design)), outerRadius_(design_.roomRadius)
{
    const auto include = [&](glm::vec2 point, float radius)
    {
        const float reach = glm::distance(seat().center, point) + radius;
        if (std::isfinite(reach))
            outerRadius_ = std::max(outerRadius_, reach);
    };
    for (const auto corner : seat().rim.outline)
        include(corner, 0);
    for (const auto& [area, material] : design_.parts)
    {
        include(area.axis.a, area.radius);
        include(area.axis.b, area.radius);
    }
}

bool BoardObject::overlapsFloor(const FloorArea& area, float gap) const
{
    const FloorArea grown{area.axis, area.radius + gap};
    if (distanceTo(seat().center, grown.axis) >= outerRadius_ + grown.radius)
        return false;
    return (seat().cutsFloor() && seat().rim.closerThan(0, grown)) ||
           std::ranges::any_of(design_.parts,
                               [&](const ObjectPart& part) { return part.area.overlaps(grown); });
}

bool BoardObject::overlapsFloor(const Outline& outline, float gap) const
{
    return (seat().cutsFloor() && seat().rim.closerThan(gap, outline)) ||
           std::ranges::any_of(design_.parts,
                               [&](const ObjectPart& part) { return outline.closerThan(gap, part.area); });
}

std::optional<BoardMaterial> BoardObject::materialAt(glm::vec2 point) const
{
    const auto offset = point - seat().center;
    if (glm::length(offset) >= outerRadius_)
        return {};
    if (design_.altar)
        if (const auto stone = design_.altar->materialAt(offset))
            return stone;
    for (auto part = design_.parts.rbegin(); part != design_.parts.rend(); ++part)
        if (part->area.contains(point))
            return part->material;
    if (design_.ground && seat().rim.contains(point))
        return design_.ground;
    return {};
}

bool BoardObject::occupies(glm::vec2 point) const
{
    if (design_.pad)
        return design_.pad->contains(point);
    if (seat().cutsFloor())
        return seat().rim.contains(point);
    return materialAt(point).has_value();
}
} // namespace vt
