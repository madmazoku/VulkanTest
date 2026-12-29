#include "board/wall_mesh.h"
#include "board/wall_footprint.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vector_relational.hpp>
#include <unordered_map>
#include <utility>

namespace vt
{
namespace
{
constexpr glm::vec4 up{0, 0, 1, 0};
constexpr float frameBottom = -.8f;

// A circular fillet as tall as the ball acts as a launch ramp.
// Keep the full width but bring the upright face below the ball's centre.
constexpr float footRise = .10f;
constexpr float footSink = .003f; // Hides the seam between the fillet and the floor.

struct ProfileVertex
{
    glm::vec3 p;
    glm::vec4 normal; // Ideal profile normal, plus the weight of the floor tangent.
};

// A vertical section of a wall: the fillet from the floor to the upright face, then the rounded crown.
constexpr int footSteps = 5, crownSteps = 4;
constexpr int crownStart = footSteps + 1;
constexpr int profileEnd = crownStart + crownSteps;
using Profile = std::array<ProfileVertex, profileEnd + 1>;

// Sine and cosine of a step of a quarter turn. The last step is exact.
glm::vec2 quarterTurn(int step, int steps)
{
    const float angle = glm::half_pi<float>() * step / steps;
    return step == steps ? glm::vec2(1, 0) : glm::vec2(std::sin(angle), std::cos(angle));
}

// Converging normals inside a tight junction must stop before their offset curves cross.
float reachLimit(WallPoint a, WallPoint b)
{
    const auto cross = [](glm::vec2 u, glm::vec2 v) { return u.x * v.y - u.y * v.x; };
    const float turn = cross(a.normal, b.normal);
    if (std::abs(turn) < 1.e-6f)
        return 1.f;
    const auto edge = b.position - a.position;
    const float alongA = cross(edge, b.normal) / turn, alongB = cross(edge, a.normal) / turn;
    return alongA > 0 && alongB > 0 ? .82f * alongA : 1.f;
}

class WallBuilder
{
  public:
    WallBuilder(const LevelLayout& level, MeshBuilder mesh, const FloorHeight& floorHeight)
        : mesh_(std::move(mesh)), firstVertex_(mesh_.vertices.size()), halfSize_(level.halfSize),
          height_(level.wallHeight), floorHeight_(floorHeight)
    {
    }

    void addTop(const WallFootprint& footprint)
    {
        for (const auto& t : footprint.top)
            triangle(BoardSurface::WallTop, {{t[0], height_}, up}, {{t[1], height_}, up},
                     {{t[2], height_}, up});
    }

    void addSides(const WallContour& contour)
    {
        const auto profiles = makeProfiles(contour);
        for (std::size_t i = 0; i < profiles.size(); ++i)
        {
            const auto& a = profiles[i];
            const auto& b = profiles[(i + 1) % profiles.size()];
            traceOutlines(a, b, contour.exterior);
            const auto surface = surfaceAt(.5f * glm::vec2(a[profileEnd].p + b[profileEnd].p));
            for (int j = contour.exterior ? footSteps : 0; j < profileEnd - 1; ++j)
            {
                triangle(surface, a[j], b[j], b[j + 1]);
                triangle(surface, a[j], b[j + 1], a[j + 1]);
            }
            stitchCrown(contour, i, surface, a[profileEnd - 1], b[profileEnd - 1]);
        }
    }

    WallMesh finish()
    {
        return std::move(result_);
    }

  private:
    void triangle(BoardSurface surface, const ProfileVertex& a, const ProfileVertex& b,
                  const ProfileVertex& c)
    {
        const auto old = mesh_.triangles.size();
        mesh_.triangle(surface, a.p, b.p, c.p);
        if (old == mesh_.triangles.size())
            return;
        auto& normals = result_.normals;
        normals.resize(mesh_.vertices.size() - firstVertex_);
        const auto ids = mesh_.triangles.back().vertices;
        normals[ids[0] - firstVertex_] = a.normal;
        normals[ids[1] - firstVertex_] = b.normal;
        normals[ids[2] - firstVertex_] = c.normal;
    }

    BoardSurface surfaceAt(glm::vec2 crown) const
    {
        const auto offset = glm::abs(crown) - halfSize_;
        return std::max(offset.x, offset.y) < -MazeLayout::crownRadius ? BoardSurface::InnerWall
                                                                       : BoardSurface::Frame;
    }

    // One profile per station of the contour.
    std::vector<Profile> makeProfiles(const WallContour& contour) const
    {
        const auto& stations = contour.stations;
        std::vector<Profile> profiles(stations.size());
        for (std::size_t i = 0; i < stations.size(); ++i)
        {
            const auto& p = contour.points[stations[i]];
            const auto& before = contour.points[stations[(i + stations.size() - 1) % stations.size()]];
            const auto& after = contour.points[stations[(i + 1) % stations.size()]];
            constexpr float fullReach = MazeLayout::fillet + MazeLayout::crownRadius;
            const float scale =
                std::min({1.f, reachLimit(p, before) / fullReach, reachLimit(p, after) / fullReach});
            if (contour.exterior)
                profiles[i][footSteps] = {{p.position + MazeLayout::crownRadius * p.normal, frameBottom},
                                          {p.normal, 0, 0}};
            else
                shapeFoot(profiles[i], p, scale);
            shapeCrown(profiles[i], p, scale);
        }
        return profiles;
    }

    void shapeFoot(Profile& profile, const WallPoint& p, float scale) const
    {
        for (int j = 0; j <= footSteps; ++j)
        {
            const auto turn = quarterTurn(j, footSteps);
            const float s = turn.x, c = turn.y;
            auto xy =
                p.position + scale * (MazeLayout::crownRadius + (1 - s) * MazeLayout::fillet) * p.normal;
            // Keep straight runs exactly on the analytic visibility boundary.
            for (int axis = 0; axis < 2; ++axis)
                if (std::abs(std::abs(xy[axis]) - halfSize_[axis]) < .00001f)
                    xy[axis] = std::copysign(halfSize_[axis], xy[axis]);
            const float z = floorHeight_ ? floorHeight_(glm::clamp(xy, -halfSize_, halfSize_)) : 0.f;
            const auto n = glm::normalize(glm::vec2(footRise * s, MazeLayout::fillet * c));
            profile[j] = {{xy, z + (1 - c) * footRise - (j == 0 ? footSink : 0.f)},
                          {n.x * p.normal, n.y, n.y}};
        }
    }

    void shapeCrown(Profile& profile, const WallPoint& p, float scale) const
    {
        for (int j = 0; j <= crownSteps; ++j)
        {
            const auto turn = quarterTurn(j, crownSteps);
            const float s = turn.x, c = turn.y;
            const auto xy = p.position + scale * MazeLayout::crownRadius * c * p.normal;
            profile[crownStart + j] = {{xy, height_ - MazeLayout::crownRadius * (1 - s)},
                                       {c * p.normal, s, 0}};
        }
    }

    void traceOutlines(const Profile& a, const Profile& b, bool exterior)
    {
        // Closed loops give the floor cull the right parity even at a frame junction.
        const int skirt = exterior ? footSteps : 1;
        result_.buriedOutline.push_back({a[skirt].p, b[skirt].p});
        if (exterior)
            return;
        // In an acute join a shortened profile can run into the solid frame.
        // Keep only the part inside the four straight visibility boundaries.
        if (const auto edge = clipSegment({a[footSteps].p, b[footSteps].p}, halfSize_))
        {
            const auto& [u, v] = *edge;
            if (u != v && !(u.x == v.x && std::abs(u.x) == halfSize_.x) &&
                !(u.y == v.y && std::abs(u.y) == halfSize_.y))
                result_.outline.push_back(*edge);
        }
    }

    // Stitches the last narrow band to every original crown edge. No T-junctions reach physics.
    void stitchCrown(const WallContour& contour, std::size_t station, BoardSurface surface,
                     const ProfileVertex& a, const ProfileVertex& b)
    {
        const auto& stations = contour.stations;
        const auto first = stations[station];
        const auto end = station + 1 < stations.size() ? stations[station + 1] : contour.points.size();
        const auto mid = (first + end) / 2;
        const auto top = [&](std::size_t n) -> ProfileVertex
        { return {{contour.points[n % contour.points.size()].position, height_}, up}; };
        triangle(surface, a, b, top(mid));
        for (auto n = first; n < end; ++n)
            triangle(surface, n < mid ? a : b, top(n + 1), top(n));
    }

    MeshBuilder mesh_;
    std::size_t firstVertex_;
    glm::vec2 halfSize_;
    float height_;
    const FloorHeight& floorHeight_;
    WallMesh result_;
};
} // namespace

WallMesh buildWalls(const LevelLayout& level, const TerrainSettings& terrain,
                    std::vector<glm::vec3>& vertices, std::vector<BoardMeshTriangle>& triangles,
                    const FloorHeight& floorHeight)
{
    const auto footprint = buildWallFootprint(level, terrain);
    MeshBuilder mesh{.vertices = vertices,
                     .triangles = triangles,
                     .indices = {},
                     .owner = {},
                     .materials = level.solidMaterials};
    mesh.owner = {BoardPart::Wall};
    mesh.indices.reserve(footprint.top.size() * 2);
    WallBuilder builder(level, std::move(mesh), floorHeight);
    builder.addTop(footprint);
    for (const auto& contour : footprint.contours)
        builder.addSides(contour);
    return builder.finish();
}

void removeBuriedFloor(std::span<const glm::vec3> vertices, std::vector<BoardMeshTriangle>& triangles,
                       std::span<const Segment2> closedOutline, const TriangleGrid& grid)
{
    if (closedOutline.empty())
        return;
    std::vector<std::vector<Segment2>> rows(grid.size().y);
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
    std::erase_if(triangles, hidden);
}
} // namespace vt
