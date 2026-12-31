#include "level/pit.h"
#include "level/area_fill.h"
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <utility>

namespace vt
{
std::vector<Pit> pitsOf(const LevelLayout& level)
{
    std::vector<Pit> pits;
    for (auto& outline : outlinesOf(level, SurfaceLevel::Pit))
    {
        auto& pit = pits.emplace_back();
        static_cast<AreaOutline&>(pit) = std::move(outline);
        const float size = contourArea(pit.outline);
        pit.center = size > 0 ? contourCentroid(pit.outline) : pit.outline.front();
        pit.radius = std::sqrt(size / glm::pi<float>());
        if (pit.fill)
            pit.bottom = pit.fill->heights().high;
    }
    return pits;
}
} // namespace vt
