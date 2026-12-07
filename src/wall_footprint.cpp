#include "wall_footprint.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace vt
{
// Polygonize the union of round-ended strokes once, in board space. Sharing the zero contour
// avoids double walls and hidden collision faces at bends and three-way junctions.
WallFootprint buildWallFootprint(const MazeLayout& maze, glm::vec2 halfSize)
{
    constexpr float step = .12f;
    const glm::vec2 origin = -halfSize - glm::vec2(4 * step);
    const glm::ivec2 size = glm::ivec2(glm::ceil(-2.f * origin / step)) + 1;
    auto index = [&](glm::ivec2 p) { return p.y * size.x + p.x; };
    auto position = [&](int i) { return origin + step * glm::vec2(i % size.x, i / size.x); };
    std::vector<float> distances(size.x * size.y, 4 * step);
    for (const auto& e : maze.axes)
    {
        const float reach = MazeLayout::halfWidth + 4 * step;
        const auto lo = glm::clamp(glm::ivec2(glm::floor((glm::min(e.a, e.b) - reach - origin) / step)),
                                   glm::ivec2(0), size - 1);
        const auto hi = glm::clamp(glm::ivec2(glm::ceil((glm::max(e.a, e.b) + reach - origin) / step)),
                                   glm::ivec2(0), size - 1);
        for (int y = lo.y; y <= hi.y; ++y)
            for (int x = lo.x; x <= hi.x; ++x)
            {
                const int i = index({x, y});
                distances[i] = std::min(distances[i], distanceTo(position(i), e) - MazeLayout::halfWidth);
            }
    }
    auto field = distances;
    for (int y = 1; y < size.y - 1; ++y)
        for (int x = 1; x < size.x - 1; ++x)
        {
            const int i = index({x, y});
            field[i] = (4 * distances[i] + distances[i - 1] + distances[i + 1] + distances[i - size.x] +
                        distances[i + size.x]) *
                       .125f;
            if (std::abs(field[i]) < 1.e-6f)
                field[i] = 1.e-6f;
        }
    auto gradient = [&](int i)
    { return glm::vec2(field[i + 1] - field[i - 1], field[i + size.x] - field[i - size.x]); };
    struct Point
    {
        glm::vec2 p, normal;
        bool rim;
    };
    WallFootprint result;
    auto triangle = [&](std::array<int, 3> ids)
    {
        std::array<Point, 4> clipped;
        unsigned count = 0;
        for (int j = 0; j < 3; ++j)
        {
            const int a = ids[j], b = ids[(j + 1) % 3];
            if (field[a] < 0)
                clipped[count++] = {position(a), {}, false};
            if ((field[a] < 0) == (field[b] < 0))
                continue;
            // Both owners of a grid edge calculate the identical intersection.
            const int u = std::min(a, b), v = std::max(a, b);
            const float t = field[u] / (field[u] - field[v]);
            clipped[count++] = {glm::mix(position(u), position(v), t),
                                glm::normalize(glm::mix(gradient(u), gradient(v), t)), true};
        }
        for (unsigned i = 2; i < count; ++i)
            result.top.push_back({clipped[0].p, clipped[i - 1].p, clipped[i].p});
        for (unsigned i = 0; i < count; ++i)
        {
            const auto& a = clipped[i];
            const auto& b = clipped[(i + 1) % count];
            if (a.rim && b.rim)
                result.rims.push_back({{a.p, b.p}, a.normal, b.normal});
        }
    };
    for (int y = 1; y < size.y - 2; ++y)
        for (int x = 1; x < size.x - 2; ++x)
        {
            const int a = index({x, y}), b = a + 1, c = a + size.x + 1, d = a + size.x;
            if (std::min({field[a], field[b], field[c], field[d]}) > 0)
                continue;
            triangle({a, b, c});
            triangle({a, c, d});
        }
    return result;
}
} // namespace vt
