#include "board/wall_mesh.h"
#include "board/wall_footprint.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vector_relational.hpp>
#include <unordered_map>

namespace vt
{
namespace
{
struct ProfileVertex
{
    glm::vec3 p;
    glm::vec4 normal; // Ideal profile normal, plus the weight of the floor tangent.
};

struct WallBuilder
{
    MeshBuilder mesh;
    glm::vec2 halfSize;
    std::size_t firstVertex;
    std::vector<glm::vec4>& normals;

    void triangle(BoardSurface surface, const ProfileVertex& a, const ProfileVertex& b,
                  const ProfileVertex& c)
    {
        const auto old = mesh.triangles.size();
        mesh.triangle(surface, a.p, b.p, c.p);
        if (old == mesh.triangles.size())
            return;
        normals.resize(mesh.vertices.size() - firstVertex);
        const auto ids = mesh.triangles.back().vertices;
        normals[ids[0] - firstVertex] = a.normal;
        normals[ids[1] - firstVertex] = b.normal;
        normals[ids[2] - firstVertex] = c.normal;
    }

    BoardSurface surfaceAt(glm::vec2 crown) const
    {
        const auto offset = glm::abs(crown) - halfSize;
        if (std::max(offset.x, offset.y) < -MazeLayout::crownRadius)
            return BoardSurface::InnerWall;
        if (offset.x > offset.y)
            return crown.x < 0 ? BoardSurface::West : BoardSurface::East;
        return crown.y < 0 ? BoardSurface::South : BoardSurface::North;
    }
};

} // namespace

WallMesh buildWalls(const LevelDefinition& level, std::vector<glm::vec3>& vertices,
                    std::vector<BoardMeshTriangle>& triangles, const FloorHeight& floorHeight)
{
    WallMesh result;
    auto& [normals, outline, buriedOutline] = result;
    const float height = level.wallHeight;
    const auto footprint = buildWallFootprint(level);
    WallBuilder builder{{vertices, triangles, {}}, level.halfSize, vertices.size(), normals};
    builder.mesh.indices.reserve(footprint.top.size() * 2);
    constexpr glm::vec4 up{0, 0, 1, 0};
    for (const auto& t : footprint.top)
        builder.triangle(BoardSurface::WallTop, {{t[0], height}, up}, {{t[1], height}, up},
                         {{t[2], height}, up});

    constexpr int footSteps = 5, crownSteps = 4;
    constexpr int last = footSteps + 1 + crownSteps;
    using Profile = std::array<ProfileVertex, last + 1>;
    for (const auto& contour : footprint.contours)
    {
        const auto& stations = contour.stations;
        std::vector<Profile> profiles(stations.size());
        // Converging normals inside a tight junction must stop before their offset curves cross.
        const auto reachLimit = [](WallPoint a, WallPoint b)
        {
            const auto cross = [](glm::vec2 u, glm::vec2 v) { return u.x * v.y - u.y * v.x; };
            const float turn = cross(a.normal, b.normal);
            if (std::abs(turn) < 1.e-6f)
                return 1.f;
            const auto edge = b.position - a.position;
            const float alongA = cross(edge, b.normal) / turn, alongB = cross(edge, a.normal) / turn;
            return alongA > 0 && alongB > 0 ? .82f * alongA : 1.f;
        };
        for (std::size_t i = 0; i < stations.size(); ++i)
        {
            const auto& p = contour.points[stations[i]];
            const auto& before = contour.points[stations[(i + stations.size() - 1) % stations.size()]];
            const auto& after = contour.points[stations[(i + 1) % stations.size()]];
            constexpr float fullReach = MazeLayout::fillet + MazeLayout::crownRadius;
            const float scale =
                std::min({1.f, reachLimit(p, before) / fullReach, reachLimit(p, after) / fullReach});
            auto& profile = profiles[i];
            if (contour.exterior)
            {
                const auto xy = p.position + MazeLayout::crownRadius * p.normal;
                profile[footSteps] = {{xy, -2 * standardBallRadius}, {p.normal, 0, 0}};
            }
            else
            {
                // A circular fillet as tall as the smallest ball acts as a launch ramp.
                // Keep the full width but bring the upright face below the ball's centre.
                constexpr float rise = .10f;
                for (int j = 0; j <= footSteps; ++j)
                {
                    const float angle = glm::half_pi<float>() * j / footSteps;
                    const float s = j == footSteps ? 1.f : std::sin(angle),
                                c = j == footSteps ? 0.f : std::cos(angle);
                    auto xy = p.position +
                              scale * (MazeLayout::crownRadius + (1 - s) * MazeLayout::fillet) * p.normal;
                    // Keep straight runs exactly on the analytic visibility boundary.
                    for (int axis = 0; axis < 2; ++axis)
                        if (std::abs(std::abs(xy[axis]) - builder.halfSize[axis]) < .00001f)
                            xy[axis] = std::copysign(builder.halfSize[axis], xy[axis]);
                    const float z =
                        floorHeight ? floorHeight(glm::clamp(xy, -builder.halfSize, builder.halfSize)) : 0.f;
                    const auto n = glm::normalize(glm::vec2(rise * s, MazeLayout::fillet * c));
                    profile[j] = {{xy, z + (1 - c) * rise - (j == 0 ? .003f : 0.f)},
                                  {n.x * p.normal, n.y, n.y}};
                }
            }
            for (int j = 0; j <= crownSteps; ++j)
            {
                const float angle = glm::half_pi<float>() * j / crownSteps;
                const float s = j == crownSteps ? 1.f : std::sin(angle),
                            c = j == crownSteps ? 0.f : std::cos(angle);
                auto xy = p.position + scale * MazeLayout::crownRadius * c * p.normal;
                profile[footSteps + 1 + j] = {{xy, height - MazeLayout::crownRadius * (1 - s)},
                                              {c * p.normal, s, 0}};
            }
        }
        for (std::size_t i = 0; i < stations.size(); ++i)
        {
            const std::size_t k = (i + 1) % stations.size();
            const auto& a = profiles[i];
            const auto& b = profiles[k];
            // Closed loops give the floor cull the right parity even at a frame junction.
            const int skirt = contour.exterior ? footSteps : 1;
            buriedOutline.push_back({a[skirt].p, b[skirt].p});
            if (!contour.exterior)
            {
                // In an acute join a shortened profile can run into the solid frame.
                // Keep only the part inside the four straight visibility boundaries.
                if (const auto edge = clipSegment({a[footSteps].p, b[footSteps].p}, builder.halfSize))
                {
                    const auto& [u, v] = *edge;
                    if (u != v && !(u.x == v.x && std::abs(u.x) == builder.halfSize.x) &&
                        !(u.y == v.y && std::abs(u.y) == builder.halfSize.y))
                        outline.push_back(*edge);
                }
            }
            const auto surface = builder.surfaceAt(.5f * glm::vec2(a[last].p + b[last].p));
            for (int j = contour.exterior ? footSteps : 0; j < last - 1; ++j)
            {
                builder.triangle(surface, a[j], b[j], b[j + 1]);
                builder.triangle(surface, a[j], b[j + 1], a[j + 1]);
            }
            // Stitch the last narrow band to every original crown edge. No T-junctions reach physics.
            const auto first = stations[i], endIndex = k ? stations[k] : contour.points.size(),
                       mid = (first + endIndex) / 2;
            const auto top = [&](std::size_t n) -> ProfileVertex
            { return {{contour.points[n % contour.points.size()].position, height}, up}; };
            builder.triangle(surface, a[last - 1], b[last - 1], top(mid));
            for (auto n = first; n < endIndex; ++n)
                builder.triangle(surface, n < mid ? a[last - 1] : b[last - 1], top(n + 1), top(n));
        }
    }
    return result;
}

bool removeBuriedFloor(std::span<const glm::vec3> vertices, std::vector<BoardMeshTriangle>& triangles,
                       std::span<const MazeSegment> closedOutline, const TriangleGrid& grid)
{
    if (closedOutline.empty())
        return false;
    std::vector<std::vector<MazeSegment>> rows(grid.size().y);
    for (const auto& edge : closedOutline)
    {
        const auto a = grid.cell(edge.a), b = grid.cell(edge.b);
        for (int y = std::min(a.y, b.y); y <= std::max(a.y, b.y); ++y)
            rows[y].push_back(edge);
    }

    // The contours include the parts beyond the frame, so parity also works at perimeter joins.
    std::unordered_map<float, std::vector<float>> crossings;
    const auto inside = [&](glm::vec2 p)
    {
        auto [it, first] = crossings.try_emplace(p.y);
        auto& xs = it->second;
        if (first)
        {
            for (const auto& [a, b] : rows[grid.cell(p).y])
                if ((a.y > p.y) != (b.y > p.y))
                    xs.push_back(glm::mix(a.x, b.x, (p.y - a.y) / (b.y - a.y)));
            std::sort(xs.begin(), xs.end());
        }
        return (std::upper_bound(xs.begin(), xs.end(), p.x) - xs.begin()) % 2 != 0;
    };

    const auto hidden = [&](const BoardMeshTriangle& tri)
    {
        if (tri.surface != BoardSurface::Floor)
            return false;
        const auto [i, j, k] = tri.vertices;
        const glm::vec2 a(vertices[i]), b(vertices[j]), c(vertices[k]);
        if (!inside((a + b + c) / 3.f))
            return false;
        const auto lo = glm::min(a, glm::min(b, c)), hi = glm::max(a, glm::max(b, c));
        const auto center = .5f * (lo + hi), half = .5f * (hi - lo) + glm::vec2(.00001f);
        const int last = grid.cell(hi).y;
        for (int y = grid.cell(lo).y; y <= last; ++y)
            for (const auto& edge : rows[y])
            {
                if (glm::any(glm::lessThan(glm::max(edge.a, edge.b), lo)) ||
                    glm::any(glm::greaterThan(glm::min(edge.a, edge.b), hi)))
                    continue;
                if (clipSegment({edge.a - center, edge.b - center}, half))
                    return false;
            }
        return true;
    };
    return std::erase_if(triangles, hidden) > 0;
}
} // namespace vt
