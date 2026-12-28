#include "level/board_object.h"
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace vt
{
BoardObject::BoardObject(FloorSeat seat, float artworkRadius, std::vector<ObjectPart> parts)
    : seat_(std::move(seat)), outerRadius_(artworkRadius), parts_(std::move(parts))
{
    if (seat_.radius > 0)
        footprint_.push_back(FloorArea::disc(seat_.center, seat_.socketRadius()));
    for (const auto& part : parts_)
        footprint_.push_back(part.area);
    for (const auto& area : footprint_)
    {
        const float reach =
            std::max(glm::distance(seat_.center, area.axis.a), glm::distance(seat_.center, area.axis.b)) +
            area.radius;
        if (std::isfinite(reach))
            outerRadius_ = std::max(outerRadius_, reach);
    }
}

bool BoardObject::overlapsFloor(const FloorArea& area) const
{
    if (distanceTo(seat_.center, area.axis) >= outerRadius_ + area.radius)
        return false;
    return std::any_of(footprint_.begin(), footprint_.end(), [&](const FloorArea& part)
                       { return distanceTo(part.axis, area.axis) < part.radius + area.radius; });
}

std::optional<BoardMaterial> BoardObject::materialAt(glm::vec2 point) const
{
    if (glm::distance(point, seat_.center) >= outerRadius_)
        return {};
    for (auto part = parts_.rbegin(); part != parts_.rend(); ++part)
        if (part->area.contains(point))
            return part->material;
    return {};
}

std::optional<BoardMaterial> BoardObject::customMaterialAt(glm::vec2 point) const
{
    if (glm::distance(point, seat_.center) >= outerRadius_)
        return {};
    for (auto part = parts_.rbegin(); part != parts_.rend(); ++part)
        if (part->customPaint && part->area.contains(point))
            return part->material;
    return {};
}

bool BoardObject::occupies(glm::vec2 point) const
{
    if (seat_.radius > 0)
        return glm::distance(point, seat_.center) < seat_.radius;
    return materialAt(point).has_value();
}
} // namespace vt
