#include "level/area_fill.h"
#include <glm/common.hpp>

namespace vt
{
SurfacePatch lavaIn(const FilledPlace& place, float inset)
{
    glm::vec2 low(place.rim.front()), high = low;
    for (const auto& p : place.rim)
    {
        low = glm::min(low, glm::vec2(p));
        high = glm::max(high, glm::vec2(p));
    }
    low += inset;
    high -= inset;
    SurfacePatch patch{.surface = BoardSurface::Lava, .triangles = {}};
    patch.quad({low, lavaHeight}, {high.x, low.y, lavaHeight}, {high, lavaHeight},
               {low.x, high.y, lavaHeight});
    return patch;
}
} // namespace vt
