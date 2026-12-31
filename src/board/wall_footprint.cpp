#include "board/wall_footprint.h"
#include "board/terrain_relief.h"
#include "level/area_outline.h"
#include "level/board_error.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>
#include <span>
#include <type_traits>
#include <utility>

namespace vt
{
namespace
{
// Signed distance from the frame and the walls, negative inside, and moved inwards by the crown radius.
// Only nearby sides contribute to the narrow band containing the crown contour.
class CrownField
{
    static constexpr float searchDistance = .37f;
    static constexpr float filterRadius = .055f;
    static constexpr float binReach = searchDistance + filterRadius;
    static constexpr float anchorage = .18f; // How far a wall runs into the solid frame before it ends there.

    struct Side
    {
        glm::vec2 start, delta;
        float inverseLength2;
        glm::vec2 outward;
    };
    struct NearbyWall
    {
        const AreaOutline* wall;
        std::vector<Side> sides;
    };

  public:
    CrownField(const LevelLayout& level, glm::vec2 origin, glm::vec2 extent)
        : walls_(solidWalls(level)), frameMaterial_(level.frameMaterial), origin_(origin),
          halfSize_(level.halfSize), size_(glm::ivec2(glm::ceil(extent)) + 1), bins_(size_.x * size_.y)
    {
        for (const auto& wall : walls_)
        {
            const auto lo = cell(wall.low - binReach), hi = cell(wall.high + binReach);
            for (int y = lo.y; y <= hi.y; ++y)
                for (int x = lo.x; x <= hi.x; ++x)
                {
                    const auto corner = origin_ + glm::vec2(x, y);
                    auto sides = sidesNear(wall, corner - binReach, corner + 1.f + binReach);
                    if (!sides.empty() || wall.contains(corner + .5f))
                        bins_[y * size_.x + x].push_back({&wall, std::move(sides)});
                }
        }
    }

    float operator()(glm::vec2 p) const
    {
        return filtered(p, false).distance + wallCrownRadius;
    }
    glm::vec2 normal(glm::vec2 p) const
    {
        const auto g = filtered(p, true).gradient;
        return glm::dot(g, g) > 1.e-12f ? glm::normalize(g) : glm::vec2{1, 0};
    }
    // The material on top of this place and on the side of the wall below it.
    BoardMaterial materialAt(glm::vec2 p) const
    {
        const auto offset = glm::abs(p) - halfSize_;
        if (std::max(offset.x, offset.y) >= -wallCrownRadius)
            return frameMaterial_;
        const auto* wall = nearestWall(p, wallsNear(p)).wall;
        return wall ? wall->material : frameMaterial_;
    }

  private:
    struct FieldSample
    {
        float distance;
        glm::vec2 gradient;
    };
    struct WallSample
    {
        FieldSample field{searchDistance, {1, 0}};
        const AreaOutline* wall = nullptr;
    };

    // Walls with a fill stand apart and are built by it.
    static std::vector<AreaOutline> solidWalls(const LevelLayout& level)
    {
        auto walls = outlinesOf(level, SurfaceLevel::Wall);
        std::erase_if(walls, [](const AreaOutline& wall) { return wall.fill != nullptr; });
        return walls;
    }

    static std::vector<Side> sidesNear(const AreaOutline& wall, glm::vec2 low, glm::vec2 high)
    {
        std::vector<Side> sides;
        for (std::size_t i = 0; i < wall.outline.size(); ++i)
        {
            const auto a = wall.outline[i], b = wall.outline[(i + 1) % wall.outline.size()];
            if (a == b || glm::any(glm::lessThan(glm::max(a, b), low)) ||
                glm::any(glm::greaterThan(glm::min(a, b), high)))
                continue;
            sides.push_back({a, b - a, 1.f / glm::dot(b - a, b - a), -inwardNormal(a, b)});
        }
        return sides;
    }

    static FieldSample signedDistance(const NearbyWall& nearby, glm::vec2 p)
    {
        glm::vec2 nearest{searchDistance, 0}, outward{1, 0};
        float best = searchDistance * searchDistance;
        bool besideSide = false; // Not beyond an end of it.
        for (const auto& side : nearby.sides)
        {
            const auto r = p - side.start;
            const float t = glm::dot(r, side.delta) * side.inverseLength2;
            const auto delta = r - side.delta * std::clamp(t, 0.f, 1.f);
            const float square = glm::dot(delta, delta);
            if (square < best)
            {
                best = square;
                nearest = delta;
                outward = side.outward;
                besideSide = t >= 0 && t <= 1;
            }
        }
        const float distance = std::sqrt(best);
        const float sign = nearby.wall->contains(p) ? -1.f : 1.f;
        if (!besideSide && distance > 1.e-6f)
            outward = sign * nearest / distance;
        return {sign * distance, outward};
    }

    // Later walls lie on top of earlier ones.
    static WallSample nearestWall(glm::vec2 p, std::span<const NearbyWall> walls)
    {
        WallSample result;
        for (const auto& nearby : walls)
            if (const auto field = signedDistance(nearby, p); field.distance <= result.field.distance)
                result = {field, nearby.wall};
        return result;
    }

    // Signed distance from the rounded inner rectangle, positive outside. Its zero stays on the
    // original playing boundary. Offsetting it outwards gives a constant-width rim.
    FieldSample rimField(glm::vec2 q, bool wantGradient) const
    {
        constexpr float corner = boardCornerRadius;
        const auto v = glm::abs(q) - (halfSize_ - corner);
        const auto outside = glm::max(v, glm::vec2(0));
        const float length = glm::length(outside);
        const float distance = length + std::min(std::max(v.x, v.y), 0.f) - corner;
        if (!wantGradient)
            return {distance, {}};
        const auto axis = v.x > v.y ? glm::vec2(1, 0) : glm::vec2(0, 1);
        return {distance, glm::sign(q) * (length > 0 ? outside / length : axis)};
    }

    // A smooth minimum rounds the two inside corners at each partition root.
    // Its derivative uses the same weights as the value, including on oblique joins.
    static FieldSample smoothMin(FieldSample frame, FieldSample partition)
    {
        constexpr float blend = .28f;
        const float h = std::clamp(.5f + .5f * (frame.distance - partition.distance) / blend, 0.f, 1.f);
        return {glm::mix(frame.distance, partition.distance, h) - blend * h * (1.f - h),
                glm::mix(frame.gradient, partition.gradient, h)};
    }

    FieldSample sample(glm::vec2 q, std::span<const NearbyWall> walls, bool wantGradient) const
    {
        const auto rim = rimField(q, wantGradient);
        const bool outerHalf = rim.distance > .5f * boardWallThickness;
        const FieldSample frame{std::max(-rim.distance, rim.distance - boardWallThickness),
                                outerHalf ? rim.gradient : -rim.gradient};
        auto wall = nearestWall(q, walls).field;
        // Terminate even a crossing wall inside the solid frame.
        if (rim.distance - anchorage > wall.distance)
            wall = {std::min(rim.distance - anchorage, searchDistance), rim.gradient};
        return smoothMin(frame, wall);
    }

    // Average the distance and its analytic derivative over the same small symmetric kernel.
    // This preserves the exact normals along straight sides and rounds the join between walls.
    FieldSample filtered(glm::vec2 p, bool wantGradient) const
    {
        const auto walls = wallsNear(p);
        const auto center = sample(p, walls, wantGradient);
        // The filter cannot change the sign outside this band. A normal still
        // needs the derivative of the exact same filtered field.
        if (!wantGradient && std::abs(center.distance + wallCrownRadius) > filterRadius)
            return center;
        constexpr glm::vec2 dx{filterRadius, 0}, dy{0, filterRadius};
        FieldSample result{4.f * center.distance, 4.f * center.gradient};
        for (const auto offset : {dx, -dx, dy, -dy})
        {
            const auto neighbor = sample(p + offset, walls, wantGradient);
            result.distance += neighbor.distance;
            result.gradient += neighbor.gradient;
        }
        return {result.distance * .125f, result.gradient * .125f};
    }
    std::span<const NearbyWall> wallsNear(glm::vec2 p) const
    {
        const auto bin = cell(p);
        return bins_[bin.y * size_.x + bin.x];
    }
    glm::ivec2 cell(glm::vec2 p) const
    {
        return glm::clamp(glm::ivec2(glm::floor(p - origin_)), glm::ivec2(0), size_ - 1);
    }
    std::vector<AreaOutline> walls_;
    BoardMaterial frameMaterial_;
    glm::vec2 origin_, halfSize_;
    glm::ivec2 size_;
    std::vector<std::vector<NearbyWall>> bins_; // Squares of one metre.
};

void chooseStations(WallContour& contour, float maxSpan)
{
    const auto& points = contour.points;
    const auto n = points.size();
    auto point = [&](std::size_t i) -> const WallPoint& { return points[i % n]; };
    // Check the crown and the widest offset (the toe). A short maximum span follows uneven floors.
    constexpr float reach = wallFillet + wallCrownRadius;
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
// Cuts the crowns out of a fine triangle grid along the zero line of the field.
class CrownTracer
{
  public:
    explicit CrownTracer(const LevelLayout& level)
        : origin_(-level.halfSize - glm::vec2(boardWallThickness + 2 * step)),
          size_(glm::ivec2(glm::ceil(-2.f * origin_ / step)) + 1),
          field_(level, origin_, glm::vec2(size_) * step), values_(size_.x * size_.y),
          crossings_(3 * values_.size(), -1)
    {
        for (int i = 0; i < int(values_.size()); ++i)
        {
            const float d = field_(position(i));
            values_[i] = d == 0 ? 1.e-8f : d;
        }
        for (int y = 0; y < size_.y - 1; ++y)
            for (int x = 0; x < size_.x - 1; ++x)
            {
                const int a = y * size_.x + x, b = a + 1, c = b + size_.x, d = a + size_.x;
                if (std::min({values_[a], values_[b], values_[c], values_[d]}) > 0)
                    continue;
                clipTriangle({a, b, c});
                clipTriangle({a, c, d});
            }
    }

    // The part of the grid inside the crowns.
    std::vector<CrownTriangle> takeTop()
    {
        return std::move(top_);
    }
    const CrownField& field() const
    {
        return field_;
    }

    // The closed edges of the crowns, without repeated points.
    std::vector<std::vector<WallPoint>> takeLoops()
    {
        if (std::any_of(next_.begin(), next_.end(), [](int next) { return next < 0; }))
            throw BoardError("Open wall crown contour");
        std::vector<std::vector<WallPoint>> loops;
        for (int first = 0; first < int(points_.size()); ++first)
        {
            if (next_[first] < 0)
                continue;
            std::vector<WallPoint> loop;
            int i = first;
            do
            {
                if (loop.empty() || loop.back().position != points_[i].position)
                    loop.push_back(points_[i]);
                i = std::exchange(next_[i], -1);
            } while (i >= 0 && i != first && next_[i] >= 0);
            if (loop.size() > 1 && loop.front().position == loop.back().position)
                loop.pop_back();
            if (i != first)
                throw BoardError("Wall crown contour does not close");
            if (loop.size() >= 3)
                loops.push_back(std::move(loop));
        }
        return loops;
    }

  private:
    static constexpr float step = .12f;

    glm::vec2 position(int i) const
    {
        return origin_ + step * glm::vec2(i % size_.x, i / size_.x);
    }

    // The point of the crown edge between two neighbouring nodes. Both triangles of the edge share it.
    int crossing(int i, int j)
    {
        const int a = std::min(i, j), b = std::max(i, j);
        int& id = crossings_[3 * a + (b - a == 1 ? 0 : b - a == size_.x ? 1 : 2)];
        if (id < 0)
        {
            id = int(points_.size());
            const auto p = findZero(a, b);
            points_.push_back({p, field_.normal(p)});
            next_.push_back(-1);
        }
        return id;
    }

    // Refine on the shared grid edge so both adjacent crown triangles remain conforming.
    glm::vec2 findZero(int a, int b) const
    {
        auto lo = position(a), hi = position(b);
        float dlo = values_[a], dhi = values_[b];
        glm::vec2 p;
        for (int k = 0; k < 8; ++k)
        {
            p = lo + (hi - lo) * (dlo / (dlo - dhi));
            const float d = field_(p);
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
        return p;
    }

    // Adds the inner part of a triangle to the top and its cut side to the edge of the crown.
    void clipTriangle(std::array<int, 3> nodes)
    {
        struct Corner
        {
            glm::vec2 p;
            int rim; // Its place in points_, or -1 for a node of the grid.
        };
        std::array<Corner, 4> clipped;
        unsigned count = 0;
        for (int j = 0; j < 3; ++j)
        {
            const int a = nodes[j], b = nodes[(j + 1) % 3];
            if (values_[a] < 0)
                clipped[count++] = {position(a), -1};
            if ((values_[a] < 0) != (values_[b] < 0))
            {
                const int id = crossing(a, b);
                clipped[count++] = {points_[id].position, id};
            }
        }
        for (unsigned i = 2; i < count; ++i)
        {
            const std::array corners{clipped[0].p, clipped[i - 1].p, clipped[i].p};
            top_.push_back({corners, field_.materialAt((corners[0] + corners[1] + corners[2]) / 3.f)});
        }
        for (unsigned i = 0; i < count; ++i)
        {
            const int a = clipped[i].rim, b = clipped[(i + 1) % count].rim;
            if (a >= 0 && b >= 0)
            {
                if (next_[a] >= 0 && next_[a] != b)
                    throw BoardError("Branching wall crown contour");
                next_[a] = b;
            }
        }
    }

    glm::vec2 origin_;
    glm::ivec2 size_;
    CrownField field_;
    std::vector<float> values_;  // The field at the nodes. Never zero, so every node has a side.
    std::vector<int> crossings_; // Places in points_, for the three edges that start at each node.
    std::vector<WallPoint> points_;
    std::vector<int> next_; // The following point of the same crown edge.
    std::vector<CrownTriangle> top_;
};

WallContour makeContour(const LevelLayout& level, const TerrainSettings& terrain, const CrownField& field,
                        std::vector<WallPoint> points)
{
    WallContour contour;
    contour.points = std::move(points);
    contour.exterior = std::any_of(contour.points.begin(), contour.points.end(),
                                   [&](const WallPoint& p)
                                   {
                                       return glm::any(glm::greaterThan(
                                           glm::abs(p.position), level.halfSize + .5f * boardWallThickness));
                                   });
    // On relief, a long chord can bridge several ridges and leave gaps at the foot.
    const bool followsTerrain = !contour.exterior && terrain.relief > 0;
    chooseStations(contour, followsTerrain ? terrainSpacing : .48f);
    const auto& stations = contour.stations;
    for (std::size_t i = 0; i < stations.size(); ++i)
        contour.materials.push_back(
            field.materialAt(.5f * (contour.points[stations[i]].position +
                                    contour.points[stations[(i + 1) % stations.size()]].position)));
    return contour;
}
} // namespace

WallFootprint buildWallFootprint(const LevelLayout& level, const TerrainSettings& terrain)
{
    CrownTracer tracer(level);
    WallFootprint result;
    result.top = tracer.takeTop();
    for (auto& loop : tracer.takeLoops())
        result.contours.push_back(makeContour(level, terrain, tracer.field(), std::move(loop)));
    return result;
}
} // namespace vt
