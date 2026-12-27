#include "board/wall_footprint.h"
#include "board/terrain_relief.h"
#include "level/level_definition.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <type_traits>

namespace vt
{
namespace
{
// Only nearby axes contribute to the narrow band containing the crown contour.
class CrownField
{
    struct Axis
    {
        glm::vec2 start, delta;
        float inverseLength2;
    };

  public:
    CrownField(const LevelDefinition& level, glm::vec2 origin, glm::vec2 extent)
        : origin_(origin), halfSize_(level.halfSize), size_(glm::ivec2(glm::ceil(extent)) + 1),
          bins_(size_.x * size_.y)
    {
        if (!level.maze)
            return;
        for (const auto& source : level.maze->axes)
        {
            // Terminate even a crossing partition inside the solid frame.
            const auto clipped = clipSegment(source, halfSize_);
            if (!clipped)
                continue;
            const auto& segment = *clipped;
            const auto lo = cell(glm::min(segment.a, segment.b) - .6f);
            const auto hi = cell(glm::max(segment.a, segment.b) + .6f);
            const auto d = segment.b - segment.a;
            const float length2 = glm::dot(d, d);
            Axis axis{segment.a, d, length2 > 0 ? 1.f / length2 : 0.f};
            for (int y = lo.y; y <= hi.y; ++y)
                for (int x = lo.x; x <= hi.x; ++x)
                    bins_[y * size_.x + x].push_back(axis);
        }
    }

    float operator()(glm::vec2 p) const
    {
        return filtered<false>(p) - (MazeLayout::halfWidth - MazeLayout::crownRadius);
    }
    glm::vec2 normal(glm::vec2 p) const
    {
        const auto g = filtered<true>(p);
        return glm::dot(g, g) > 1.e-12f ? glm::normalize(g) : glm::vec2{1, 0};
    }

  private:
    // Average the distance and its analytic derivative over the same small symmetric kernel.
    // This preserves the exact normals along straight sides and rounds the join between capsules.
    template <bool derivative> std::conditional_t<derivative, glm::vec2, float> filtered(glm::vec2 p) const
    {
        const auto bin = cell(p);
        const auto& axes = bins_[bin.y * size_.x + bin.x];
        const auto sample = [&](glm::vec2 q)
        {
            glm::vec2 nearest{.55f, 0};
            float best = .55f * .55f;
            for (const auto& axis : axes)
            {
                const auto r = q - axis.start;
                const auto delta =
                    r - axis.delta * std::clamp(glm::dot(r, axis.delta) * axis.inverseLength2, 0.f, 1.f);
                const float square = glm::dot(delta, delta);
                if (square < best)
                {
                    best = square;
                    nearest = delta;
                }
            }
            const float d = std::sqrt(best);
            // Signed distance from the rounded inner rectangle. Its zero stays on the
            // original playing boundary. Offsetting it outwards gives a constant-width rim.
            constexpr float corner = boardCornerRadius;
            const auto v = glm::abs(q) - (halfSize_ - corner);
            const auto outside = glm::max(v, glm::vec2(0));
            const float length = glm::length(outside);
            const float edge = length + std::min(std::max(v.x, v.y), 0.f) - corner;
            const float frame = MazeLayout::halfWidth + std::max(-edge, edge - boardWallThickness);
            // A smooth minimum rounds the two inside corners at each partition root.
            // Its derivative uses the same weights as the value, including on oblique joins.
            constexpr float blend = .28f;
            const float h = std::clamp(.5f + .5f * (frame - d) / blend, 0.f, 1.f);
            if constexpr (derivative)
            {
                const auto axis = v.x > v.y ? glm::vec2(1, 0) : glm::vec2(0, 1);
                const auto outward = glm::sign(q) * (length > 0 ? outside / length : axis);
                const auto normal = edge > .5f * boardWallThickness ? outward : -outward;
                return glm::mix(normal, d > 1.e-8f ? nearest / d : glm::vec2{0}, h);
            }
            else
                return glm::mix(frame, d, h) - blend * h * (1.f - h);
        };
        constexpr glm::vec2 dx{.055f, 0}, dy{0, .055f};
        const auto center = sample(p);
        if constexpr (!derivative)
        {
            // The filter cannot change the sign outside this band.
            if (std::abs(center - (MazeLayout::halfWidth - MazeLayout::crownRadius)) > .055f)
                return center;
        }
        return (4.f * center + sample(p + dx) + sample(p - dx) + sample(p + dy) + sample(p - dy)) * .125f;
    }
    glm::ivec2 cell(glm::vec2 p) const
    {
        return glm::clamp(glm::ivec2(glm::floor(p - origin_)), glm::ivec2(0), size_ - 1);
    }
    glm::vec2 origin_, halfSize_;
    glm::ivec2 size_;
    std::vector<std::vector<Axis>> bins_;
};

void chooseStations(WallContour& contour, float maxSpan)
{
    const auto& points = contour.points;
    const auto n = points.size();
    auto point = [&](std::size_t i) -> const WallPoint& { return points[i % n]; };
    // Check the crown and the widest offset (the toe). A short maximum span follows uneven floors.
    constexpr float reach = MazeLayout::fillet + MazeLayout::crownRadius;
    for (std::size_t first = 0; first < n;)
    {
        contour.stations.push_back(first);
        std::size_t end = first + 1;
        for (std::size_t candidate = end + 1; candidate <= n && candidate - first < n - 1; ++candidate)
        {
            const auto& a = point(first);
            const auto& b = point(candidate);
            if (glm::distance(a.position, b.position) > maxSpan || glm::dot(a.normal, b.normal) < .955f)
                break;
            bool fits = true;
            for (auto i = first + 1; i < candidate && fits; ++i)
            {
                const auto& p = point(i);
                fits = distanceTo(p.position, {a.position, b.position}) <= .003f &&
                       distanceTo(p.position + reach * p.normal,
                                  {a.position + reach * a.normal, b.position + reach * b.normal}) <= .004f;
            }
            if (!fits)
                break;
            end = candidate;
        }
        first = end;
    }
    if (contour.stations.size() < 3)
    {
        contour.stations.clear();
        for (std::size_t i = 0; i < n; ++i)
            contour.stations.push_back(i);
    }
    // At a saddle the grid can connect two nearby branches in a single triangle.
    // Keep the sweep inside the outward half-plane of each incident edge there.
    const auto& stops = contour.stations;
    for (std::size_t i = 0; i < stops.size(); ++i)
    {
        auto& p = contour.points[stops[i]];
        const auto incoming = p.position - points[stops[(i + stops.size() - 1) % stops.size()]].position;
        const auto outgoing = points[stops[(i + 1) % stops.size()]].position - p.position;
        const auto right = [](glm::vec2 e) { return glm::normalize(glm::vec2(e.y, -e.x)); };
        auto a = right(incoming), b = right(outgoing);
        if (glm::dot(a, p.normal) < .5f || glm::dot(b, p.normal) < .5f)
        {
            const auto bisector = a + b;
            if (glm::dot(bisector, bisector) > 1.e-12f)
                p.normal = glm::normalize(bisector);
        }
    }
}
} // namespace

WallFootprint buildWallFootprint(const LevelDefinition& level)
{
    constexpr float step = .12f;
    const glm::vec2 origin = -level.halfSize - glm::vec2(boardWallThickness + 2 * step);
    const glm::ivec2 size = glm::ivec2(glm::ceil(-2.f * origin / step)) + 1;
    const CrownField field(level, origin, glm::vec2(size) * step);
    auto position = [&](int i) { return origin + step * glm::vec2(i % size.x, i / size.x); };
    std::vector<float> values(size.x * size.y);
    for (int i = 0; i < int(values.size()); ++i)
    {
        const float d = field(position(i));
        values[i] = d == 0 ? 1.e-8f : d;
    }
    WallFootprint result;
    std::vector<int> crossing(3 * values.size(), -1), next;
    std::vector<WallPoint> points;
    auto intersection = [&](int i, int j)
    {
        const int a = std::min(i, j), b = std::max(i, j);
        int& id = crossing[3 * a + (b - a == 1 ? 0 : b - a == size.x ? 1 : 2)];
        if (id >= 0)
            return id;
        auto lo = position(a), hi = position(b);
        float dlo = values[a], dhi = values[b];
        // Refine on the shared grid edge so both adjacent crown triangles remain conforming.
        glm::vec2 p;
        for (int k = 0; k < 8; ++k)
        {
            p = lo + (hi - lo) * (dlo / (dlo - dhi));
            const float d = field(p);
            if (std::abs(d) < 2.e-7f)
                break;
            if ((d < 0) == (dlo < 0))
            {
                lo = p;
                dlo = d;
            }
            else
            {
                hi = p;
                dhi = d;
            }
        }
        id = int(points.size());
        points.push_back({p, field.normal(p)});
        next.push_back(-1);
        return id;
    };
    auto triangle = [&](std::array<int, 3> ids)
    {
        struct Corner
        {
            glm::vec2 p;
            int rim;
        };
        std::array<Corner, 4> clipped;
        unsigned count = 0;
        for (int j = 0; j < 3; ++j)
        {
            int a = ids[j], b = ids[(j + 1) % 3];
            if (values[a] < 0)
                clipped[count++] = {position(a), -1};
            if ((values[a] < 0) != (values[b] < 0))
            {
                int id = intersection(a, b);
                clipped[count++] = {points[id].position, id};
            }
        }
        for (unsigned i = 2; i < count; ++i)
            result.top.push_back({clipped[0].p, clipped[i - 1].p, clipped[i].p});
        for (unsigned i = 0; i < count; ++i)
        {
            const int a = clipped[i].rim, b = clipped[(i + 1) % count].rim;
            if (a >= 0 && b >= 0)
                next[a] = b;
        }
    };
    for (int y = 0; y < size.y - 1; ++y)
        for (int x = 0; x < size.x - 1; ++x)
        {
            const int a = y * size.x + x, b = a + 1, c = b + size.x, d = a + size.x;
            if (std::min({values[a], values[b], values[c], values[d]}) > 0)
                continue;
            triangle({a, b, c});
            triangle({a, c, d});
        }
    for (int first = 0; first < int(points.size()); ++first)
    {
        if (next[first] < 0)
            continue;
        WallContour contour;
        int i = first;
        do
        {
            if (contour.points.empty() || contour.points.back().position != points[i].position)
                contour.points.push_back(points[i]);
            const int to = next[i];
            next[i] = -1;
            i = to;
        } while (i >= 0 && i != first && next[i] >= 0);
        if (contour.points.size() > 1 && contour.points.front().position == contour.points.back().position)
            contour.points.pop_back();
        if (i == first && contour.points.size() >= 3)
        {
            contour.exterior =
                std::any_of(contour.points.begin(), contour.points.end(),
                            [&](const WallPoint& p)
                            {
                                return glm::any(glm::greaterThan(glm::abs(p.position),
                                                                 level.halfSize + .5f * boardWallThickness));
                            });
            // On relief, a long chord can bridge several ridges and leave gaps at the foot.
            const bool followsTerrain = !contour.exterior && level.terrain.relief > 0;
            chooseStations(contour, followsTerrain ? terrainSpacing : .48f);
            result.contours.push_back(std::move(contour));
        }
    }
    return result;
}
} // namespace vt
