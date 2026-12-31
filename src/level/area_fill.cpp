#include "level/area_fill.h"
#include <algorithm>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <iterator>
#include <utility>

namespace vt
{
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

// The net of cracks inside the walls of the pit. It lies at the same places on every board.
void addCracks(std::vector<LavaCrack>& cracks, std::span<const glm::vec2> walls, glm::vec2 low,
               glm::vec2 high)
{
    const glm::vec2 stride(3 * cellUnit, 2 * rowUnit);
    const auto first = glm::ivec2(glm::floor(low / stride)) - 1;
    const auto last = glm::ivec2(glm::ceil(high / stride)) + 1;
    for (int x = first.x; x <= last.x; ++x)
        for (int y = first.y; y <= last.y; ++y)
        {
            const glm::ivec2 cell(3 * x, 2 * y + (x & 1));
            auto a = crackJunction(cell + corners[0]);
            for (std::size_t i = 1; i < std::size(corners); ++i)
            {
                const auto b = crackJunction(cell + corners[i]);
                const auto axis = glm::normalize(b - a);
                for (const auto part : partsInside(walls, a, b))
                    cracks.push_back({{a + part.x * axis, lavaHeight}, {a + part.y * axis, lavaHeight}});
                a = b;
            }
        }
}
} // namespace

void addLava(AreaSurface& surface, const FilledPlace& place)
{
    glm::vec2 low(place.rim.front()), high = low;
    for (const auto& p : place.rim)
    {
        low = glm::min(low, glm::vec2(p));
        high = glm::max(high, glm::vec2(p));
    }
    SurfacePatch patch{.surface = BoardSurface::Lava, .triangles = {}};
    patch.quad({low, lavaHeight}, {high.x, low.y, lavaHeight}, {high, lavaHeight},
               {low.x, high.y, lavaHeight});
    surface.patches.push_back(std::move(patch));

    std::vector<glm::vec2> walls;
    for (std::size_t i = 0; i + 1 < place.corners.size(); ++i)
        walls.emplace_back(place.rim[place.corners[i]]);
    addCracks(surface.cracks, walls, low, high);
}
} // namespace vt
