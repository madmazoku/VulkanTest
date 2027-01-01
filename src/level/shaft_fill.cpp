#include "level/area_fill.h"
#include <algorithm>
#include <utility>

namespace vt
{
namespace
{
// The whole area is an open shaft with lava at the bottom.
class ShaftFill final : public AreaFill
{
  public:
    std::vector<std::vector<glm::vec2>> footprint(std::span<const glm::vec2> contour) const override
    {
        std::vector<glm::vec2> outline(contour.begin(), contour.end());
        if (contourArea(outline) < 0)
            std::reverse(outline.begin(), outline.end());
        return {std::move(outline)};
    }

    AreaSurface surface(const FilledPlace& place) const override
    {
        // The walls of the shaft reach below the lava and hide everything around it.
        SurfacePatch shaft{.surface = BoardSurface::Hole, .joinsFloor = true, .triangles = {}};
        AreaSurface result{.patches = {}, .cracks = {}, .edge = {}, .highest = -shaftDepth};
        for (std::size_t i = 0; i < place.rim.size(); ++i)
        {
            const auto p = place.rim[i], q = place.rim[(i + 1) % place.rim.size()];
            // The base of the shaft and the lava share absolute elevations across the level.
            shaft.quad(p, q, {glm::vec2(q), -shaftDepth}, {glm::vec2(p), -shaftDepth});
            result.edge.push_back({p.z, q.z});
        }
        result.patches.push_back(std::move(shaft));
        addLava(result, place);
        return result;
    }

    HeightRange heights() const override
    {
        constexpr float fromLevel = -shaftDepth - lavaHeight;
        return {fromLevel, fromLevel}; // The lava takes the ball before that.
    }

    bool roundsEdge() const override
    {
        return true;
    }
};
} // namespace

std::shared_ptr<const AreaFill> shaftFill()
{
    // One for all boards: fills are compared by identity.
    static const auto fill = std::make_shared<const ShaftFill>();
    return fill;
}
} // namespace vt
