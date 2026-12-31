#include "view/lava_light.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <iterator>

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
                if (glm::distance(closest, center) <= reach * source.radius)
                    disks.push_back({center, source.mouth.z - holeBevelDepth, source.radius});
            }
            ranges[y * side + x] = {std::uint32_t(first), std::uint32_t(disks.size() - first)};
        }
}

namespace
{
// Three edges per hexagon cover the network once. Neighbours share the integer key
// of each junction, so its displacement is identical whichever cell emits the edge.
constexpr float cellUnit = .105f;
constexpr float rowUnit = 1.7320508f * cellUnit;
constexpr glm::ivec2 corners[] = {{2, 0}, {1, 1}, {-1, 1}, {-2, 0}};

glm::vec2 crackJunction(glm::ivec2 key)
{
    auto hash = std::uint32_t(key.x) * 1597334677u ^ std::uint32_t(key.y) * 3812015801u;
    hash = (hash ^ (hash >> 16)) * 2246822519u;
    hash ^= hash >> 13;
    const glm::vec2 jitter = glm::vec2(hash & 65535u, hash >> 16) / 65535.f - .5f;
    return glm::vec2(key) * glm::vec2(cellUnit, rowUnit) + .134f * jitter;
}

// The parts of a segment inside the contour, as distances from its start.
std::vector<glm::vec2> partsInside(std::span<const glm::vec2> contour, glm::vec2 a, glm::vec2 b)
{
    const float length = glm::distance(a, b);
    const auto axis = (b - a) / length;
    const glm::vec2 across(-axis.y, axis.x);
    std::vector<float> cuts{0, length};
    for (std::size_t i = 0; i < contour.size(); ++i)
    {
        const auto p = contour[i] - a, q = contour[(i + 1) % contour.size()] - a;
        const float above = glm::dot(p, across), below = glm::dot(q, across);
        if ((above > 0) == (below > 0))
            continue;
        const float along = glm::dot(glm::mix(p, q, above / (above - below)), axis);
        if (along > 0 && along < length)
            cuts.push_back(along);
    }
    std::sort(cuts.begin(), cuts.end());
    std::vector<glm::vec2> parts;
    for (std::size_t i = 0; i + 1 < cuts.size(); ++i)
        if (cuts[i] < cuts[i + 1] && contourContains(contour, a + .5f * (cuts[i] + cuts[i + 1]) * axis))
            parts.emplace_back(cuts[i], cuts[i + 1]);
    return parts;
}

// Clip the strip's spine to the throat. Opaque depth clips the halo to its actual polygonal wall.
void appendCrack(std::vector<BoardVertex>& vertices, glm::vec2 a, glm::vec2 b,
                 std::span<const glm::vec2> throat)
{
    const auto axis = glm::normalize(b - a);
    const glm::vec2 across(-axis.y, axis.x);
    for (const auto part : partsInside(throat, a, b))
    {
        const glm::vec2 start = a + part.x * axis, finish = a + part.y * axis;
        constexpr float base = lavaHeight + .002f;
        constexpr float top = base + .48f;
        constexpr glm::vec3 up{0, 0, 1};
        const auto wing = .058f * across;
        const auto quad = [&](BoardVertex v0, BoardVertex v1, BoardVertex v2, BoardVertex v3)
        { vertices.insert(vertices.end(), {v0, v1, v2, v0, v2, v3}); };
        // materialPoint.x spans the halo width. A negative y selects crust, 0..1 is height in the air.
        quad({{start - wing, base}, up, 1, {-1, -1}}, {{finish - wing, base}, up, 1, {-1, -1}},
             {{finish + wing, base}, up, 1, {1, -1}}, {{start + wing, base}, up, 1, {1, -1}});
        quad({{start, base}, up, 1, {0, 0}}, {{finish, base}, up, 1, {0, 0}}, {{finish, top}, up, 1, {0, 1}},
             {{start, top}, up, 1, {0, 1}});
    }
}
} // namespace

void appendLavaGlow(std::vector<BoardVertex>& vertices, std::span<const Pit> pits)
{
    const glm::vec2 stride(3 * cellUnit, 2 * rowUnit);
    for (const auto& pit : pits)
    {
        const auto throat = insetContour(pit.outline, throatInset);
        const auto first = glm::ivec2(glm::floor((pit.low + throatInset) / stride)) - 1;
        const auto last = glm::ivec2(glm::ceil((pit.high - throatInset) / stride)) + 1;
        for (int x = first.x; x <= last.x; ++x)
            for (int y = first.y; y <= last.y; ++y)
            {
                const glm::ivec2 cell(3 * x, 2 * y + (x & 1));
                auto a = crackJunction(cell + corners[0]);
                for (std::size_t i = 1; i < std::size(corners); ++i)
                {
                    const auto b = crackJunction(cell + corners[i]);
                    appendCrack(vertices, a, b, throat);
                    a = b;
                }
            }
    }
}
} // namespace vt
