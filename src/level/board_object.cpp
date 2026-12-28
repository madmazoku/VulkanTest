#include "level/board_object.h"
#include <glm/geometric.hpp>

namespace vt
{
std::optional<BoardMaterial> BoardObject::materialAt(glm::vec2 point) const
{
    if (glm::distance(point, seat_.center) >= outerRadius_)
        return {};
    for (auto part = parts_.rbegin(); part != parts_.rend(); ++part)
        if (part->area.contains(point))
            return part->material;
    return {};
}
} // namespace vt
