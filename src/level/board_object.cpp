#include "level/board_object.h"
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace vt
{
BoardObject::BoardObject(FloorSeat seat, float roomRadius, std::vector<ObjectPart> parts,
                         std::vector<FloorArea> artwork, std::vector<ObjectBody> bodies)
    : seat_(std::move(seat)), outerRadius_(roomRadius), parts_(std::move(parts)), bodies_(std::move(bodies))
{
    for (const auto& part : parts_)
        footprint_.push_back(part.area);
    footprint_.insert(footprint_.end(), artwork.begin(), artwork.end());
    const auto include = [&](glm::vec2 point, float radius)
    {
        const float reach = glm::distance(seat_.center, point) + radius;
        if (std::isfinite(reach))
            outerRadius_ = std::max(outerRadius_, reach);
    };
    for (const auto corner : seat_.rim.outline)
        include(corner, 0);
    for (const auto& area : footprint_)
    {
        include(area.axis.a, area.radius);
        include(area.axis.b, area.radius);
    }
}

bool BoardObject::overlapsFloor(const FloorArea& area, float gap) const
{
    const FloorArea grown{area.axis, area.radius + gap};
    if (distanceTo(seat_.center, grown.axis) >= outerRadius_ + grown.radius)
        return false;
    return (seat_.cutsFloor() && seat_.rim.closerThan(0, grown)) ||
           std::any_of(footprint_.begin(), footprint_.end(),
                       [&](const FloorArea& part) { return part.overlaps(grown); });
}

bool BoardObject::overlapsFloor(const Outline& outline, float gap) const
{
    return (seat_.cutsFloor() && seat_.rim.closerThan(gap, outline)) ||
           std::any_of(footprint_.begin(), footprint_.end(),
                       [&](const FloorArea& part) { return outline.closerThan(gap, part); });
}

const ObjectPart* BoardObject::partAt(glm::vec2 point) const
{
    if (glm::distance(point, seat_.center) >= outerRadius_)
        return nullptr;
    for (auto part = parts_.rbegin(); part != parts_.rend(); ++part)
        if (part->area.contains(point))
            return &*part;
    return nullptr;
}

std::optional<BoardMaterial> BoardObject::materialAt(glm::vec2 point) const
{
    if (const auto* part = partAt(point))
        return part->material;
    return {};
}

bool BoardObject::occupies(glm::vec2 point) const
{
    if (seat_.cutsFloor())
        return seat_.rim.contains(point);
    return materialAt(point).has_value();
}
} // namespace vt
