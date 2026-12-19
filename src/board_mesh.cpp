#include "board_mesh.h"
#include "wall_footprint.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/noise.hpp>
#include <glm/vector_relational.hpp>
#include <unordered_map>

#include <utility>

namespace vt
{
namespace
{

constexpr float throatDepth = 3.0f;
constexpr float terrainSpacing = .5f * standardBallRadius;
constexpr float summitRadiusFraction = .42f;

// Sample a world-aligned height grid. Extra vertices used to cut openings interpolate
// the same field; the size of the arena and the distribution of holes cannot rescale it.
class LocalRelief
{
  public:
    explicit LocalRelief(const LevelDefinition& level)
    {
        if (level.terrain.relief == 0)
            return;
        origin_ = glm::ivec2(glm::floor(-level.halfSize / terrainSpacing));
        size_ = glm::ivec2(glm::ceil(level.halfSize / terrainSpacing)) - origin_ + 1;
        const auto seed = level.floorPatternSeed.value_or(0);
        const glm::vec2 offset = glm::vec2(23.7f, 51.3f) + glm::vec2(seed & 65535u, seed >> 16) / 193.f;
        const float wavelength = level.terrain.scale * standardBallRadius;
        const float amplitude = level.terrain.amplitude();
        heights_.reserve(std::size_t(size_.x) * size_.y);
        for (int y = 0; y < size_.y; ++y)
            for (int x = 0; x < size_.x; ++x)
            {
                const glm::vec2 p = glm::vec2(origin_ + glm::ivec2(x, y)) * terrainSpacing;
                const float n = glm::clamp(glm::perlin(p / wavelength + offset) / .60f, -1.f, 1.f);
                heights_.push_back(amplitude * n * (1.5f - .5f * n * n));
            }

        struct Pad
        {
            glm::vec2 center;
            float radius, elevation;
        };
        std::vector<Pad> pads;
        const auto addPad = [&](glm::vec2 center, float radius)
        {
            if (radius > 0)
                pads.push_back({center, radius, height(center)});
        };
        // Only the summit stays level. The flanks of the start hill merge into the surrounding slope.
        addPad(level.start, summitRadiusFraction * level.startRadius);
        addPad(level.goal, level.goalRadius);
        for (const auto& pad : level.checkpoints)
            addPad(pad.center, pad.radius);

        constexpr float blendWidth = 2.f * standardBallRadius;
        for (const auto& pad : pads)
        {
            const float reach = pad.radius + blendWidth;
            const auto lo = glm::max(glm::ivec2(0),
                                     glm::ivec2(glm::ceil((pad.center - reach) / terrainSpacing)) - origin_);
            const auto hi =
                glm::min(size_ - 1, glm::ivec2(glm::floor((pad.center + reach) / terrainSpacing)) - origin_);
            for (int y = lo.y; y <= hi.y; ++y)
                for (int x = lo.x; x <= hi.x; ++x)
                {
                    const glm::vec2 p = glm::vec2(origin_ + glm::ivec2(x, y)) * terrainSpacing;
                    const float clearance = glm::distance(p, pad.center) - pad.radius;
                    auto& z = heights_[std::size_t(y) * size_.x + x];
                    z = glm::mix(pad.elevation, z, glm::smoothstep(0.f, blendWidth, clearance));
                }
        }
    }

    float height(glm::vec2 p) const
    {
        if (heights_.empty())
            return 0;
        const glm::vec2 grid =
            glm::clamp(p / terrainSpacing - glm::vec2(origin_), glm::vec2(0), glm::vec2(size_ - 1));
        const glm::ivec2 cell = glm::min(glm::ivec2(grid), size_ - 2);
        const glm::vec2 f = grid - glm::vec2(cell);
        const auto i = std::size_t(cell.y) * size_.x + cell.x;
        // Linear along each scan line, even when the opening leaves a very thin strip.
        return glm::mix(glm::mix(heights_[i], heights_[i + 1], f.x),
                        glm::mix(heights_[i + size_.x], heights_[i + size_.x + 1], f.x), f.y);
    }

  private:
    glm::ivec2 origin_{0}, size_{0};
    std::vector<float> heights_;
};

float routeHeight(const LevelDefinition& level, glm::vec2 p)
{
    const float start = glm::distance(p, level.start) / level.startRadius;
    const float goal = glm::distance(p, level.goal) / level.goalRadius;
    const float bowl = std::max(0.f, 1.f - goal * goal);
    return level.startHeight * (1 - glm::smoothstep(summitRadiusFraction, 1.f, start)) -
           level.goalDepth * bowl * bowl;
}

// The same final vertex heights feed collision, decals, camera queries and both render passes.
float shapeFloor(const LevelDefinition& level, std::span<glm::vec3> vertices,
                 std::span<BoardMeshTriangle> triangles)
{
    const LocalRelief relief(level);
    std::vector<float> featureHeight(vertices.size());
    for (std::size_t i = 0; i < vertices.size(); ++i)
    {
        auto& v = vertices[i];
        // Only the floor and its rounded lip follow the terrain. The shaft base and lava
        // share absolute elevations across the level. Perimeter walls are built afterwards.
        if (v.z < -holeBevelDepth)
            continue;
        featureHeight[i] = routeHeight(level, v);
        v.z += relief.height(v) + featureHeight[i];
    }
    float maxGradient = 0;
    for (auto& tri : triangles)
    {
        const auto [a, b, c] = tri.vertices;
        tri.normal = glm::normalize(glm::cross(vertices[b] - vertices[a], vertices[c] - vertices[a]));
        if (tri.surface == BoardSurface::Floor && featureHeight[a] == 0 && featureHeight[b] == 0 &&
            featureHeight[c] == 0)
            maxGradient = std::max(maxGradient, glm::length(glm::vec2(tri.normal)) / tri.normal.z);
    }
    return glm::degrees(std::atan(maxGradient));
}

struct HoleOutline
{
    glm::vec2 center;
    // x is half the width. y increases from the south tip to the north tip.
    std::array<glm::vec2, holeCircleHalfSegments + 1> rows;

    glm::vec2 rangeAt(float y) const
    {
        const auto next = std::lower_bound(rows.begin(), rows.end(), y,
                                           [](glm::vec2 row, float value) { return row.y < value; });
        const float halfWidth =
            next == rows.begin() || next == rows.end() || next->y == y
                ? (next == rows.end() ? 0 : next->x)
                : glm::mix((next - 1)->x, next->x, (y - (next - 1)->y) / (next->y - (next - 1)->y));
        return {center.x - halfWidth, center.x + halfWidth};
    }
};

struct PointHash
{
    std::size_t operator()(const glm::vec3& p) const noexcept
    {
        const std::hash<float> hash;
        return (hash(p.x) * 73856093u ^ hash(p.y) * 19349663u ^ hash(p.z) * 83492791u);
    }
};

struct MeshBuilder
{
    std::vector<glm::vec3>& vertices;
    std::vector<BoardMeshTriangle>& triangles;
    std::unordered_map<glm::vec3, std::uint32_t, PointHash> indices;

    std::uint32_t index(glm::vec3 position)
    {
        auto [entry, inserted] = indices.try_emplace(position, static_cast<std::uint32_t>(vertices.size()));
        if (inserted)
            vertices.push_back(position);
        return entry->second;
    }

    void triangle(BoardSurface surface, glm::vec3 a, glm::vec3 b, glm::vec3 c)
    {
        const auto cross = glm::cross(b - a, c - a);
        const float area = glm::length(cross);
        if (area > 0)
            triangles.push_back({{index(a), index(b), index(c)}, cross / area, surface});
    }

    void quad(BoardSurface surface, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d)
    {
        triangle(surface, a, b, c);
        triangle(surface, a, c, d);
    }

    void floorStrip(float south, float north, glm::vec2 left, glm::vec2 right,
                    std::span<const float> southCuts, std::span<const float> northCuts)
    {
        // Join sorted scan lines with short diagonals. Adjacent strips reuse every boundary vertex.
        const auto line = [](float lo, float hi, float y, std::span<const float> cuts)
        {
            std::vector<glm::vec3> points{{lo, y, 0}};
            for (float x : cuts)
                if (x > lo && x < hi)
                    points.emplace_back(x, y, 0);
            if (hi > lo)
                points.emplace_back(hi, y, 0);
            return points;
        };
        const auto lower = line(left.x, right.x, south, southCuts);
        const auto upper = line(left.y, right.y, north, northCuts);
        std::size_t i = 0, j = 0;
        while (i + 1 < lower.size() || j + 1 < upper.size())
        {
            if (j + 1 == upper.size() || (i + 1 < lower.size() && std::abs(lower[i + 1].x - upper[j].x) <=
                                                                      std::abs(upper[j + 1].x - lower[i].x)))
            {
                triangle(BoardSurface::Floor, lower[i], lower[i + 1], upper[j]);
                ++i;
            }
            else
            {
                triangle(BoardSurface::Floor, lower[i], upper[j + 1], upper[j]);
                ++j;
            }
        }
    }

    void shaftSegment(glm::vec2 a, glm::vec2 b, glm::vec2 hole)
    {
        const glm::vec2 narrowA = glm::mix(hole, a, throatScale);
        const glm::vec2 narrowB = glm::mix(hole, b, throatScale);
        triangle(BoardSurface::Lava, {hole, lavaHeight}, {narrowA, lavaHeight}, {narrowB, lavaHeight});
        glm::vec3 previousA(a, 0), previousB(b, 0);
        constexpr int lipBands = 8;
        for (int i = 1; i <= lipBands; ++i)
        {
            const float angle = glm::half_pi<float>() * float(i) / lipBands;
            const float scale = i == lipBands ? throatScale : 1.f - (1.f - throatScale) * std::sin(angle);
            const float z = i == lipBands ? -holeBevelDepth : -holeBevelDepth * (1.f - std::cos(angle));
            const glm::vec3 nextA(glm::mix(hole, a, scale), z), nextB(glm::mix(hole, b, scale), z);
            quad(BoardSurface::Hole, previousA, previousB, nextB, nextA);
            previousA = nextA;
            previousB = nextB;
        }
        quad(BoardSurface::Hole, {narrowA, -holeBevelDepth}, {narrowB, -holeBevelDepth},
             {narrowB, -throatDepth}, {narrowA, -throatDepth});
    }

    void border(BoardSurface surface, glm::vec2 a, glm::vec2 b, glm::vec2 outerA, glm::vec2 outerB,
                const LevelDefinition& level)
    {
        constexpr float radius = .045f;
        const float height = level.wallHeight;
        using Section = std::array<glm::vec3, 7>;
        const int intervals = level.maze ? int(std::ceil(glm::distance(a, b) / .20f)) : 1;
        auto radiusAt = [&](int i)
        {
            if (!level.maze)
                return radius;
            const auto p = glm::mix(a, b, float(i) / intervals);
            float nearest = 1.f;
            for (const auto& axis : level.maze->axes)
                nearest = std::min(nearest, distanceTo(p, axis));
            // Leave a full-height landing where a partition joins the frame. One sample of
            // margin keeps the crown watertight even if a thin wall falls between samples.
            return radius *
                   glm::smoothstep(MazeLayout::halfWidth + .20f, MazeLayout::halfWidth + .45f, nearest);
        };
        auto section = [&](int i, float r)
        {
            const float t = float(i) / intervals;
            const auto inner = glm::mix(a, b, t), outer = glm::mix(outerA, outerB, t);
            Section points;
            points[0] = {inner, -2 * standardBallRadius};
            for (int j = 0; j <= 3; ++j)
            {
                const float angle = j * glm::half_pi<float>() / 3;
                const float inset = j == 3 ? r : r * (1 - std::cos(angle));
                points[j + 1] = {glm::mix(inner, outer, inset / boardWallThickness),
                                 j == 3 ? height : height - r * (1 - std::sin(angle))};
            }
            points[5] = {outer, height};
            points[6] = {outer, -2 * standardBallRadius};
            return points;
        };
        float current = radiusAt(0);
        auto previous = section(0, current);
        for (int i = 1; i <= intervals; ++i)
        {
            const float r = radiusAt(i);
            if (i < intervals && current == r && r == radiusAt(i + 1))
                continue;
            const auto next = section(i, r);
            for (std::size_t j = 0; j + 1 < next.size(); ++j)
                quad(surface, previous[j], next[j], next[j + 1], previous[j + 1]);
            previous = next;
            current = r;
        }
    }
};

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

    void face(BoardSurface surface, const ProfileVertex& a, const ProfileVertex& b, const ProfileVertex& c)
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

    // Clip the complete profile, including its toe, at the vertical inner face of the frame.
    // Both owners intersect an edge in the same order, preserving collision adjacency.
    void triangle(BoardSurface surface, ProfileVertex a, ProfileVertex b, ProfileVertex c)
    {
        // Vertices within float roundoff of the frame share its exact plane.
        for (auto* v : {&a, &b, &c})
            for (int axis = 0; axis < 2; ++axis)
                if (std::abs(std::abs(v->p[axis]) - halfSize[axis]) < .00001f)
                    v->p[axis] = std::copysign(halfSize[axis], v->p[axis]);
        const auto extent =
            glm::max(glm::abs(glm::vec2(a.p)), glm::max(glm::abs(glm::vec2(b.p)), glm::abs(glm::vec2(c.p))));
        if (glm::all(glm::lessThanEqual(extent, halfSize)))
        {
            face(surface, a, b, c);
            return;
        }
        std::array<ProfileVertex, 8> polygon{a, b, c}, next;
        int count = 3;
        for (int axis = 0; axis < 2; ++axis)
            for (float sign : {-1.f, 1.f})
            {
                const float cut = sign * halfSize[axis];
                int n = 0;
                for (int i = 0; i < count; ++i)
                {
                    auto u = polygon[i], v = polygon[(i + 1) % count];
                    const float du = sign * (u.p[axis] - cut), dv = sign * (v.p[axis] - cut);
                    if (du <= 0)
                        next[n++] = u;
                    if ((du < 0 && dv > 0) || (du > 0 && dv < 0))
                    {
                        if (u.p[axis] > v.p[axis])
                            std::swap(u, v);
                        float t = (cut - u.p[axis]) / (v.p[axis] - u.p[axis]);
                        ProfileVertex hit{glm::mix(u.p, v.p, t), glm::mix(u.normal, v.normal, t)};
                        hit.p[axis] = cut;
                        next[n++] = hit;
                    }
                }
                std::copy_n(next.begin(), n, polygon.begin());
                count = n;
            }
        for (int i = 2; i < count; ++i)
            face(surface, polygon[0], polygon[i - 1], polygon[i]);
    }
};

void buildInnerWalls(WallBuilder& builder, const WallFootprint& footprint, const BoardMesh& floor,
                     bool shaped, float height, std::vector<MazeSegment>& outline,
                     std::vector<MazeSegment>& buriedOutline)
{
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
            for (int j = 0; j <= footSteps; ++j)
            {
                const float angle = glm::half_pi<float>() * j / footSteps;
                const float s = j == footSteps ? 1.f : std::sin(angle),
                            c = j == footSteps ? 0.f : std::cos(angle);
                auto xy =
                    p.position + scale * (MazeLayout::crownRadius + (1 - s) * MazeLayout::fillet) * p.normal;
                const float z =
                    shaped ? floor.floorHeight(glm::clamp(xy, -builder.halfSize, builder.halfSize)) : 0.f;
                profile[j] = {{xy, z + (1 - c) * MazeLayout::fillet - (j == 0 ? .003f : 0.f)},
                              {s * p.normal, c, c}};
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
            // Keep an overlap at the outer toe. The next ring already covers the original floor.
            buriedOutline.push_back({a[1].p, b[1].p});
            if (auto edge = clipSegment({a[footSteps].p, b[footSteps].p}, builder.halfSize))
                outline.push_back(*edge);
            for (int j = 0; j < last - 1; ++j)
            {
                builder.triangle(BoardSurface::InnerWall, a[j], b[j], b[j + 1]);
                builder.triangle(BoardSurface::InnerWall, a[j], b[j + 1], a[j + 1]);
            }
            // Stitch the last narrow band to every original crown edge. No T-junctions reach physics.
            const auto first = stations[i], endIndex = k ? stations[k] : contour.points.size(),
                       mid = (first + endIndex) / 2;
            const auto top = [&](std::size_t n) -> ProfileVertex
            { return {{contour.points[n % contour.points.size()].position, height}, up}; };
            builder.triangle(BoardSurface::InnerWall, a[last - 1], b[last - 1], top(mid));
            for (auto n = first; n < endIndex; ++n)
                builder.triangle(BoardSurface::InnerWall, n < mid ? a[last - 1] : b[last - 1], top(n + 1),
                                 top(n));
        }
    }
}

void sortUnique(std::vector<float>& points)
{
    std::sort(points.begin(), points.end());
    points.erase(std::unique(points.begin(), points.end()), points.end());
}

struct FloorPatch
{
    glm::ivec2 lo, hi; // Indices of the outer grid lines, inclusive.
    std::vector<HoleOutline> holes;
    std::vector<float> rows;
};

std::vector<float> floorAxis(const LevelDefinition& level, int axis)
{
    const float half = level.halfSize[axis];
    std::vector<float> lines{-half, half};
    if (level.terrain.relief > 0)
    {
        for (int i = int(std::floor(-half / terrainSpacing)) + 1; i * terrainSpacing < half; ++i)
            lines.push_back(i * terrainSpacing);
        sortUnique(lines);
        return lines;
    }
    for (int i = 1; i * terrainSpacing < 2 * half; ++i)
    {
        const float p = -half + i * terrainSpacing;
        if ((!level.holes.empty() && i % 5 == 0) ||
            (level.startHeight > 0 &&
             std::abs(p - level.start[axis]) <= level.startRadius + 2 * terrainSpacing) ||
            (level.goalDepth > 0 && std::abs(p - level.goal[axis]) <= level.goalRadius + 2 * terrainSpacing))
            lines.push_back(p);
    }
    sortUnique(lines);
    return lines;
}

std::vector<FloorPatch> holePatches(const LevelDefinition& level, const std::vector<float>& x,
                                    const std::vector<float>& y)
{
    std::vector<FloorPatch> patches;
    for (const auto& hole : level.holes)
    {
        if (hole.radius <= 0)
            continue;
        FloorPatch patch;
        const auto bounds = [&](const std::vector<float>& axis, float c)
        {
            // Keep the circular lip strictly inside its patch, even when tangent to a grid line.
            int lo = int(std::lower_bound(axis.begin(), axis.end(), c - hole.radius) - axis.begin()) - 1;
            int hi = int(std::upper_bound(axis.begin(), axis.end(), c + hole.radius) - axis.begin());
            return std::pair{std::max(0, lo), std::min(int(axis.size() - 1), hi)};
        };
        const auto [x0, x1] = bounds(x, hole.center.x);
        const auto [y0, y1] = bounds(y, hole.center.y);
        patch.lo = {x0, y0};
        patch.hi = {x1, y1};
        auto& outline = patch.holes.emplace_back();
        outline.center = hole.center;
        for (int i = 0; i <= holeCircleHalfSegments; ++i)
        {
            const float angle = glm::pi<float>() * float(i) / holeCircleHalfSegments;
            float rowY = hole.center.y - hole.radius * std::cos(angle);
            // Coincident circle/grid rows must share a vertex even at cos(pi/2) roundoff.
            const auto gridRow = std::lower_bound(y.begin(), y.end(), rowY - 1.e-5f);
            if (gridRow != y.end() && std::abs(*gridRow - rowY) < 1.e-5f)
                rowY = *gridRow;
            outline.rows[i] = {i == 0 || i == holeCircleHalfSegments ? 0.f : hole.radius * std::sin(angle),
                               rowY};
        }
        // Merge touching boxes, including any box newly touched by the enlarged rectangle.
        for (size_t i = 0; i < patches.size();)
        {
            const auto& other = patches[i];
            if (patch.hi.x < other.lo.x || other.hi.x < patch.lo.x || patch.hi.y < other.lo.y ||
                other.hi.y < patch.lo.y)
            {
                ++i;
                continue;
            }
            patch.lo = glm::min(patch.lo, other.lo);
            patch.hi = glm::max(patch.hi, other.hi);
            patch.holes.insert(patch.holes.end(), other.holes.begin(), other.holes.end());
            patches.erase(patches.begin() + i);
            i = 0;
        }
        patches.push_back(std::move(patch));
    }
    return patches;
}

float snapToLine(float value, const std::vector<float>& axis, float tolerance)
{
    const auto near = std::lower_bound(axis.begin(), axis.end(), value - tolerance);
    return near != axis.end() && std::abs(*near - value) < tolerance ? *near : value;
}

// A sliver across two terrain cells can amplify a small slope difference into a vertical ridge.
// Cut the polygon where it crosses the column and reuse that point for both the floor and the lip.
void addColumnCrossings(FloorPatch& patch, const std::vector<float>& x)
{
    const auto contourRows = patch.rows;
    for (const auto& h : patch.holes)
        for (std::size_t j = 1; j < h.rows.size(); ++j)
            for (float side : {-1.f, 1.f})
            {
                const auto a = h.rows[j - 1], b = h.rows[j];
                const float x0 = h.center.x + side * a.x, x1 = h.center.x + side * b.x;
                for (auto it = std::upper_bound(x.begin(), x.end(), std::min(x0, x1));
                     it != x.end() && *it < std::max(x0, x1); ++it)
                    patch.rows.push_back(
                        snapToLine(glm::mix(a.y, b.y, (*it - x0) / (x1 - x0)), contourRows, 1.e-6f));
            }
    sortUnique(patch.rows);
}

void cutHoles(MeshBuilder& mesh, FloorPatch& patch, const std::vector<float>& x, const std::vector<float>& y,
              bool hasRelief)
{
    auto& rows = patch.rows;
    rows.assign(y.begin() + patch.lo.y, y.begin() + patch.hi.y + 1);
    for (const auto& h : patch.holes)
        for (auto r : h.rows)
            rows.push_back(r.y);
    sortUnique(rows);
    if (hasRelief)
        addColumnCrossings(patch, x);
    const auto rangeAt = [&](const HoleOutline& hole, float row)
    {
        const auto range = hole.rangeAt(row);
        // Near a circle tip a 1-ULP row error can shift its intersection several ULPs in X.
        return hasRelief ? glm::vec2(snapToLine(range.x, x, .0001f), snapToLine(range.y, x, .0001f)) : range;
    };
    const auto rowCuts = [&](float row)
    {
        std::vector<float> cuts(x.begin() + patch.lo.x, x.begin() + patch.hi.x + 1);
        for (const auto& h : patch.holes)
            if (row >= h.rows.front().y && row <= h.rows.back().y)
            {
                const auto range = rangeAt(h, row);
                cuts.push_back(range.x);
                cuts.push_back(range.y);
            }
        sortUnique(cuts);
        return cuts;
    };
    std::sort(patch.holes.begin(), patch.holes.end(),
              [](const auto& a, const auto& b) { return a.center.x < b.center.x; });
    auto southCuts = rowCuts(rows.front());
    for (size_t j = 1; j < rows.size(); ++j)
    {
        const float south = rows[j - 1], north = rows[j];
        auto northCuts = rowCuts(north);
        glm::vec2 left(x[patch.lo.x]);
        for (const auto& h : patch.holes)
        {
            if (south < h.rows.front().y || north > h.rows.back().y)
                continue;
            const auto a = rangeAt(h, south), b = rangeAt(h, north);
            mesh.floorStrip(south, north, left, {a.x, b.x}, southCuts, northCuts);
            mesh.shaftSegment({b.x, north}, {a.x, south}, h.center);
            mesh.shaftSegment({a.y, south}, {b.y, north}, h.center);
            left = {a.y, b.y};
        }
        mesh.floorStrip(south, north, left, glm::vec2(x[patch.hi.x]), southCuts, northCuts);
        southCuts = std::move(northCuts);
    }
}

// Stitch fine vertical patch edges to their immediate neighbours. All other cells have two triangles.
void buildFloor(MeshBuilder& mesh, const LevelDefinition& level)
{
    const auto xs = floorAxis(level, 0), ys = floorAxis(level, 1);
    const int nx = int(xs.size()) - 1, ny = int(ys.size()) - 1;
    mesh.indices.reserve(xs.size() * ys.size() + level.holes.size() * 200);
    auto patches = holePatches(level, xs, ys);
    std::vector<int> owner(nx * ny, -1);
    for (size_t i = 0; i < patches.size(); ++i)
    {
        auto& p = patches[i];
        cutHoles(mesh, p, xs, ys, level.terrain.relief > 0);
        for (int y = p.lo.y; y < p.hi.y; ++y)
            for (int x = p.lo.x; x < p.hi.x; ++x)
                owner[y * nx + x] = int(i);
    }
    for (int y = 0; y < ny; ++y)
        for (int x = 0; x < nx; ++x)
        {
            if (owner[y * nx + x] >= 0)
                continue;
            const float bottom = ys[y], top = ys[y + 1], x0 = xs[x], x1 = xs[x + 1];
            const int l = x ? owner[y * nx + x - 1] : -1, r = x + 1 < nx ? owner[y * nx + x + 1] : -1;
            if (l < 0 && r < 0)
            {
                mesh.quad(BoardSurface::Floor, {x0, bottom, 0}, {x1, bottom, 0}, {x1, top, 0}, {x0, top, 0});
                continue;
            }
            const auto side = [&](int id)
            {
                if (id < 0)
                    return std::span<const float>(&ys[y + 1], 1);
                const auto& rows = patches[id].rows;
                return std::span<const float>(std::upper_bound(rows.begin(), rows.end(), bottom),
                                              std::upper_bound(rows.begin(), rows.end(), top));
            };
            auto left = side(l), right = side(r);
            glm::vec3 a{x0, bottom, 0}, b{x1, bottom, 0};
            while (!left.empty() || !right.empty())
            {
                if (right.empty() || (!left.empty() && left.front() < right.front()))
                {
                    glm::vec3 c{x0, left.front(), 0};
                    mesh.triangle(BoardSurface::Floor, a, b, c);
                    a = c;
                    left = left.subspan(1);
                }
                else
                {
                    glm::vec3 c{x1, right.front(), 0};
                    mesh.triangle(BoardSurface::Floor, a, b, c);
                    b = c;
                    right = right.subspan(1);
                }
            }
        }
}

} // namespace

glm::vec2 surfaceCoordinates(BoardSurface surface, glm::vec3 position)
{
    if (surface == BoardSurface::West || surface == BoardSurface::East)
        return {position.y, position.z};
    if (surface == BoardSurface::North || surface == BoardSurface::South)
        return {position.x, position.z};
    return glm::vec2(position);
}

BoardMaterial baseMaterial(BoardSurface surface)
{
    if (surface == BoardSurface::Floor)
        return BoardMaterial::Smooth;
    if (surface == BoardSurface::Hole || surface == BoardSurface::Lava)
        return BoardMaterial::Hole;
    return BoardMaterial::Border;
}

BoardMesh::BoardMesh(const LevelDefinition& level)
    : maze_(level.maze), halfSize_(level.halfSize), wallHeight_(level.wallHeight), terrain_(level.terrain),
      start_(level.start), goal_(level.goal), startHeight_(level.startHeight), goalDepth_(level.goalDepth),
      startRadius_(level.startRadius), goalRadius_(level.goalRadius), checkpoints_(level.checkpoints),
      holes_(level.holes), regions_(level.materialRegions), floorPatternSeed_(level.floorPatternSeed),
      floorPattern_(level)
{
    MeshBuilder mesh{vertices_, triangles_, {}};
    const bool shaped = level.startHeight > 0 || level.goalDepth > 0 || terrain_.relief > 0;
    buildFloor(mesh, level);
    if (shaped)
        maxTerrainSlope_ = shapeFloor(level, vertices_, triangles_);
    const glm::vec2 outer = halfSize_ + boardWallThickness;
    mesh.border(BoardSurface::West, {-halfSize_.x, -halfSize_.y}, {-halfSize_.x, halfSize_.y}, -outer,
                {-outer.x, outer.y}, level);
    mesh.border(BoardSurface::East, {halfSize_.x, halfSize_.y}, {halfSize_.x, -halfSize_.y}, outer,
                {outer.x, -outer.y}, level);
    mesh.border(BoardSurface::South, {halfSize_.x, -halfSize_.y}, {-halfSize_.x, -halfSize_.y},
                {outer.x, -outer.y}, {-outer.x, -outer.y}, level);
    mesh.border(BoardSurface::North, {-halfSize_.x, halfSize_.y}, {halfSize_.x, halfSize_.y},
                {-outer.x, outer.y}, {outer.x, outer.y}, level);

    gridHalfSize_ = outer;
    gridSize_ = glm::ivec2(glm::clamp(glm::ceil(2.0f * outer), glm::vec2(1), glm::vec2(128)));
    grid_.resize(std::size_t(gridSize_.x) * gridSize_.y);
    if (maze_)
    {
        // The wall foot samples the same piecewise-linear floor as the ball.
        indexNewTriangles();
        const auto footprint = buildWallFootprint(*maze_, halfSize_);
        WallBuilder walls{{vertices_, triangles_, {}}, halfSize_, vertices_.size(), wallNormals_};
        walls.mesh.indices.reserve(footprint.top.size() * 2);
        std::vector<MazeSegment> buriedOutline;
        buildInnerWalls(walls, footprint, *this, shaped, wallHeight_, wallOutline_, buriedOutline);
        removeBuriedFloor(buriedOutline);
    }
    // A sphere can touch a face or wrap around an exposed edge. Interior seams and
    // concave corners already have covering faces and must not create cylindrical bumps.
    std::unordered_map<std::uint64_t, std::pair<std::size_t, int>> owners;
    owners.reserve(triangles_.size() * 2);
    for (std::size_t i = 0; i < triangles_.size(); ++i)
    {
        auto& tri = triangles_[i];
        for (int e = 0; e < 3; ++e)
        {
            const auto [low, high] = std::minmax(tri.vertices[e], tri.vertices[(e + 1) % 3]);
            const auto key = (std::uint64_t(low) << 32) | high;
            auto [it, first] = owners.try_emplace(key, i, e);
            tri.exposedEdges[e] = first;
            if (first)
                continue;
            auto& adjacent = triangles_[it->second.first];
            const auto edge = vertices_[tri.vertices[(e + 1) % 3]] - vertices_[tri.vertices[e]];
            const bool convex =
                glm::dot(glm::cross(adjacent.normal, tri.normal), edge) < -1e-5f * glm::length(edge);
            adjacent.exposedEdges[it->second.second] = tri.exposedEdges[e] = convex;
        }
    }
    indexNewTriangles();
}

// Keep triangles that cross the wall foot intact, so their exposed portion still has exactly
// the same geometry as the floor used to position the wall. Hidden faces can be dropped whole.
void BoardMesh::removeBuriedFloor(std::span<const MazeSegment> closedOutline)
{
    if (closedOutline.empty())
        return;
    std::vector<std::vector<MazeSegment>> rows(gridSize_.y);
    for (const auto& edge : closedOutline)
    {
        const auto a = cell(edge.a), b = cell(edge.b);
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
            for (const auto& [a, b] : rows[cell(p).y])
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
        const glm::vec2 a(vertices_[i]), b(vertices_[j]), c(vertices_[k]);
        if (!inside((a + b + c) / 3.f))
            return false;
        const auto lo = glm::min(a, glm::min(b, c)), hi = glm::max(a, glm::max(b, c));
        const auto center = .5f * (lo + hi), half = .5f * (hi - lo) + glm::vec2(.00001f);
        const int last = cell(hi).y;
        for (int y = cell(lo).y; y <= last; ++y)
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
    if (std::erase_if(triangles_, hidden) > 0)
    {
        bounds_.clear();
        for (auto& bucket : grid_)
            bucket.clear();
    }
}

void BoardMesh::indexNewTriangles()
{
    bounds_.reserve(triangles_.size());
    for (std::size_t i = bounds_.size(); i < triangles_.size(); ++i)
    {
        const auto& triangle = triangles_[i];
        const auto a = vertices_[triangle.vertices[0]];
        const auto b = vertices_[triangle.vertices[1]];
        const auto c = vertices_[triangle.vertices[2]];
        const Bounds bounds{glm::min(a, glm::min(b, c)), glm::max(a, glm::max(b, c))};
        const auto first = cell(glm::vec2(bounds.minimum));
        const auto last = cell(glm::vec2(bounds.maximum));
        for (int y = first.y; y <= last.y; ++y)
            for (int x = first.x; x <= last.x; ++x)
                grid_[cellIndex({x, y})].push_back(static_cast<std::uint32_t>(bounds_.size()));
        bounds_.push_back(bounds);
    }
}

bool BoardMesh::matches(const LevelDefinition& level) const
{
    return maze_ == level.maze && terrain_ == level.terrain && start_ == level.start && goal_ == level.goal &&
           startHeight_ == level.startHeight && goalDepth_ == level.goalDepth &&
           startRadius_ == level.startRadius && goalRadius_ == level.goalRadius &&
           checkpoints_ == level.checkpoints && halfSize_ == level.halfSize &&
           wallHeight_ == level.wallHeight && holes_ == level.holes && regions_ == level.materialRegions &&
           floorPatternSeed_ == level.floorPatternSeed;
}

const BoardMeshTriangle* BoardMesh::floorTriangle(glm::vec2 p) const
{
    for (auto index : grid_[cellIndex(cell(p))])
    {
        const auto& tri = triangles_[index];
        if (tri.surface != BoardSurface::Floor)
            continue;
        const auto a = vertices_[tri.vertices[0]], b = vertices_[tri.vertices[1]],
                   c = vertices_[tri.vertices[2]];
        const auto side = [&](glm::vec2 v, glm::vec2 w)
        { return (w.x - v.x) * (p.y - v.y) - (w.y - v.y) * (p.x - v.x); };
        if (side(a, b) >= -1e-7f && side(b, c) >= -1e-7f && side(c, a) >= -1e-7f)
            return &tri;
    }
    return nullptr;
}

float BoardMesh::floorHeight(glm::vec2 p) const
{
    const auto* tri = floorTriangle(p);
    if (!tri)
        return 0;
    const auto a = vertices_[tri->vertices[0]];
    return a.z - glm::dot(glm::vec2(tri->normal), p - glm::vec2(a)) / tri->normal.z;
}

glm::vec3 BoardMesh::floorNormal(glm::vec2 p, std::span<const glm::vec3> normals) const
{
    const auto* t = floorTriangle(p);
    if (!t)
        return {0, 0, 1};
    const auto [i, j, k] = t->vertices;
    const glm::vec2 a = vertices_[i], b = glm::vec2(vertices_[j]) - a, c = glm::vec2(vertices_[k]) - a,
                    q = p - a;
    const auto det = [](glm::vec2 u, glm::vec2 v) { return u.x * v.y - u.y * v.x; };
    const float area = det(b, c), u = det(q, c) / area, v = det(b, q) / area;
    return glm::normalize((1 - u - v) * normals[i] + u * normals[j] + v * normals[k]);
}

BoardMaterial BoardMesh::materialAt(BoardSurface surface, glm::vec3 position) const
{
    const glm::vec2 point = surfaceCoordinates(surface, position);
    for (auto region = regions_.rbegin(); region != regions_.rend(); ++region)
        if (region->surface == surface && region->radius > 0 &&
            glm::distance(region->center, point) <= region->radius)
            return region->material;
    if (surface == BoardSurface::Floor && goalDepth_ > 0 &&
        glm::distance(point, goal_) < goalRadius_ * cupMaterialRadiusFactor)
        return BoardMaterial::Cup;
    if (surface == BoardSurface::Floor && floorPatternSeed_ && floorPattern_.roughAt(point))
        return BoardMaterial::Grip;
    return baseMaterial(surface);
}

bool BoardMesh::clearSmoothFloor(glm::vec2 center, float radius, float gravelMargin) const
{
    if (glm::any(glm::greaterThanEqual(glm::abs(center) + radius, halfSize_)))
        return false;
    for (const auto& hole : holes_)
        if (hole.radius > 0 && glm::distance(center, hole.center) <= hole.radius + radius)
            return false;
    if (goalDepth_ > 0 && glm::distance(center, goal_) <= goalRadius_ * cupMaterialRadiusFactor + radius)
        return false;
    for (const auto& region : regions_)
        if (region.surface == BoardSurface::Floor && region.radius > 0 &&
            region.material != BoardMaterial::Smooth &&
            glm::distance(center, region.center) <=
                region.radius + radius + (region.material == BoardMaterial::Grip ? gravelMargin : 0.f))
            return false;
    const float gravelReach = radius + gravelMargin;
    if (floorPatternSeed_ && floorPattern_.roughInBox(center - gravelReach, center + gravelReach))
        return false;
    // The outline follows the upright face, including the curved ends. The foot
    // reaches a further fillet radius into the lawn.
    const float reach = radius + MazeLayout::fillet;
    for (const auto& edge : wallOutline_)
    {
        if (center.y + reach < std::min(edge.a.y, edge.b.y) ||
            center.y - reach > std::max(edge.a.y, edge.b.y))
            continue;
        if (distanceTo(center, edge) <= reach)
            return false;
    }
    return true;
}

glm::ivec2 BoardMesh::cell(glm::vec2 point) const
{
    const glm::vec2 fraction = (point + gridHalfSize_) / (2.0f * gridHalfSize_);
    return glm::ivec2(glm::clamp(fraction * glm::vec2(gridSize_), glm::vec2(0), glm::vec2(gridSize_ - 1)));
}

std::size_t BoardMesh::cellIndex(glm::ivec2 coordinates) const
{
    return std::size_t(coordinates.y) * gridSize_.x + coordinates.x;
}

std::vector<std::uint32_t> BoardMesh::candidates(glm::vec3 start, glm::vec3 end, float radius) const
{
    const auto minimum = glm::min(start, end) - radius;
    const auto maximum = glm::max(start, end) + radius;
    const auto first = cell(glm::vec2(minimum));
    const auto last = cell(glm::vec2(maximum));
    std::vector<std::uint32_t> result;
    for (int y = first.y; y <= last.y; ++y)
        for (int x = first.x; x <= last.x; ++x)
        {
            const auto& triangles = grid_[cellIndex({x, y})];
            for (auto index : triangles)
            {
                const auto& bounds = bounds_[index];
                if (glm::all(glm::greaterThanEqual(bounds.maximum, minimum)) &&
                    glm::all(glm::lessThanEqual(bounds.minimum, maximum)))
                    result.push_back(index);
            }
        }
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

} // namespace vt
