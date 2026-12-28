#include "level/board_object.h"
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace vt
{
BoardObject::BoardObject(FloorSeat seat, float outerRadius, std::vector<ObjectPart> parts)
    : seat_(std::move(seat)), outerRadius_(outerRadius), boundsRadius_(outerRadius), parts_(std::move(parts))
{
    for (const auto& part : parts_)
    {
        const float reach = std::max(glm::distance(seat_.center, part.area.axis.a),
                                     glm::distance(seat_.center, part.area.axis.b)) +
                            part.area.radius;
        if (std::isfinite(reach))
            boundsRadius_ = std::max(boundsRadius_, reach);
    }
}

std::optional<BoardMaterial> BoardObject::materialAt(glm::vec2 point) const
{
    if (glm::distance(point, seat_.center) >= boundsRadius_)
        return {};
    for (auto part = parts_.rbegin(); part != parts_.rend(); ++part)
        if (part->area.contains(point))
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
