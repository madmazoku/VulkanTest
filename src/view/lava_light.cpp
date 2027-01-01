#include "view/lava_light.h"
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace vt
{
LavaLightGrid::LavaLightGrid(glm::vec2 halfSize, std::span<const HeatSource> sources)
{
    const glm::vec2 tile = 2.f * halfSize / float(side);
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x)
        {
            const auto first = disks.size();
            const glm::vec2 low = glm::vec2(x, y) * tile - halfSize;
            for (const auto& source : sources)
            {
                const glm::vec2 center(source.mouth);
                const auto closest = glm::clamp(center, low, low + tile);
                if (glm::distance(closest, center) <= reach * source.reachRadius)
                    disks.push_back({center, source.throatZ, source.radius, source.innerRadius,
                                     source.reachRadius, source.lavaZ, source.pitIndex});
            }
            ranges[y * side + x] = {std::uint32_t(first), std::uint32_t(disks.size() - first)};
        }
}

void appendLavaGlow(std::vector<BoardVertex>& vertices, std::span<const Pit> pits)
{
    constexpr float lift = .002f; // Above the crust.
    constexpr float haze = .48f;  // Height of the glowing air.
    constexpr float wing = .058f; // Width of the halo on each side of a crack.
    constexpr glm::vec3 up{0, 0, 1};
    const auto quad = [&](BoardVertex v0, BoardVertex v1, BoardVertex v2, BoardVertex v3)
    { vertices.insert(vertices.end(), {v0, v1, v2, v0, v2, v3}); };
    for (const auto& pit : pits)
        for (const auto& crack : pit.cracks)
        {
            const auto a = crack.a + lift * up, b = crack.b + lift * up;
            const auto along = glm::normalize(glm::vec2(b - a));
            const auto aside = wing * glm::vec3(-along.y, along.x, 0);
            // materialPoint.x spans the halo width. A negative y selects crust, 0..1 is height in the air.
            // Opaque depth clips the halo to the walls of the pit.
            quad({a - aside, up, 1, {-1, -1}}, {b - aside, up, 1, {-1, -1}}, {b + aside, up, 1, {1, -1}},
                 {a + aside, up, 1, {1, -1}});
            quad({a, up, 1, {0, 0}}, {b, up, 1, {0, 0}}, {b + haze * up, up, 1, {0, 1}},
                 {a + haze * up, up, 1, {0, 1}});
        }
}
} // namespace vt
