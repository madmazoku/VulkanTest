#include "level/area_fill.h"
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <utility>

namespace vt
{
namespace
{
constexpr float throatDepth = 3.0f;

// How every point of the rim moves when the edge of the pit is set back by one metre. Points between two
// corners share the move of both, so the walls stay parallel to their side and never fold.
std::vector<glm::vec2> inwardOffsets(const FilledPlace& place)
{
    const auto& rim = place.rim;
    const auto& corners = place.corners;
    const auto count = corners.size() - 1, points = rim.size();
    const auto corner = [&](std::size_t i) { return glm::vec2(rim[corners[i] % points]); };
    std::vector<glm::vec2> normals;
    for (std::size_t i = 0; i < count; ++i)
        normals.push_back(inwardNormal(corner(i), corner(i + 1)));
    std::vector<glm::vec2> offsets;
    offsets.reserve(points);
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto first = corner(i), last = corner(i + 1);
        const auto firstOffset = cornerOffset(normals[(i + count - 1) % count], normals[i]),
                   lastOffset = cornerOffset(normals[i], normals[(i + 1) % count]);
        for (auto k = corners[i]; k < corners[i + 1]; ++k)
        {
            const float share = glm::distance(first, glm::vec2(rim[k])) / glm::distance(first, last);
            offsets.push_back(glm::mix(firstOffset, lastOffset, share));
        }
    }
    return offsets;
}

// The whole area is an open shaft with a rounded lip and lava at the bottom.
class LipFill final : public AreaFill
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
        AreaSurface result{
            .patches = {shaft(place), lavaIn(place, throatInset)}, .edge = {}, .highest = -throatDepth};
        for (std::size_t i = 0; i < place.rim.size(); ++i)
            result.edge.push_back({place.rim[i].z, place.rim[(i + 1) % place.rim.size()].z});
        return result;
    }

    HeightRange heights() const override
    {
        constexpr float fromLevel = -throatDepth - lavaHeight;
        return {fromLevel, fromLevel}; // The lava takes the ball before that.
    }

  private:
    // The lip goes down in a quarter of an ellipse, then the shaft falls straight.
    static SurfacePatch shaft(const FilledPlace& place)
    {
        SurfacePatch patch{.surface = BoardSurface::Hole, .joinsFloor = true, .triangles = {}};
        const auto offsets = inwardOffsets(place);
        const auto points = place.rim.size();
        auto upper = place.rim, lower = place.rim;
        const auto addBand = [&]
        {
            for (std::size_t i = 0; i < points; ++i)
            {
                const auto next = (i + 1) % points;
                patch.quad(upper[i], upper[next], lower[next], lower[i]);
            }
            upper = lower;
        };
        constexpr int lipBands = 8;
        for (int band = 1; band <= lipBands; ++band)
        {
            const float angle = glm::half_pi<float>() * float(band) / lipBands;
            const float inset = band == lipBands ? throatInset : throatInset * std::sin(angle);
            const float z = band == lipBands ? -holeBevelDepth : -holeBevelDepth * (1.f - std::cos(angle));
            for (std::size_t i = 0; i < points; ++i)
            {
                const auto p = glm::vec2(place.rim[i]) + inset * offsets[i];
                lower[i] = {p, z + place.ground(p)};
            }
            addBand();
        }
        // The base of the shaft and the lava share absolute elevations across the level.
        for (auto& p : lower)
            p.z = -throatDepth;
        addBand();
        return patch;
    }
};
} // namespace

std::shared_ptr<const AreaFill> lipFill()
{
    // One for all boards: fills are compared by identity.
    static const auto fill = std::make_shared<const LipFill>();
    return fill;
}
} // namespace vt
