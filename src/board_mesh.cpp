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

constexpr float bevelDepth = .28f;
constexpr float throatDepth = 3.0f;
// Fade background relief out around designed surfaces so rims and respawn pads stay level.
float backgroundWeight(const LevelDefinition& level, glm::vec2 p)
{
    float clearance = std::min(glm::distance(p, level.start) - level.startRadius,
                               glm::distance(p, level.goal) - level.goalRadius);
    for (const auto& hole : level.holes)
        if (hole.radius > 0)
            clearance = std::min(clearance, glm::distance(p, hole.center) - hole.radius);
    for (const auto& pad : level.checkpoints)
        if (pad.radius > 0)
            clearance = std::min(clearance, glm::distance(p, pad.center) - pad.radius);
    return glm::smoothstep(.12f, 1.65f, clearance);
}

float routeHeight(const LevelDefinition& level, glm::vec2 p)
{
    const float start = glm::distance(p, level.start) / level.startRadius;
    const float goal = glm::distance(p, level.goal) / level.goalRadius;
    const float bowl = std::max(0.f, 1.f - goal * goal);
    return level.startHeight * (1 - glm::smoothstep(.42f, 1.f, start)) - level.goalDepth * bowl * bowl;
}

// The same final vertex heights feed collision, decals, camera queries and both render passes.
float shapeFloor(const LevelDefinition& level, std::span<glm::vec3> vertices,
                 std::span<BoardMeshTriangle> triangles)
{
    std::vector<float> background(vertices.size());
    float low = 0, high = 0;
    if (level.terrain.relief > 0)
    {
        const auto seed = level.floorPatternSeed.value_or(0);
        const glm::vec2 offset = glm::vec2(23.7f, 51.3f) + glm::vec2(seed & 65535u, seed >> 16) / 193.f;
        for (std::size_t i = 0; i < vertices.size(); ++i)
        {
            if (vertices[i].z != 0)
                continue; // Wall tops, shoulders, throats and lava retain their elevations.
            const glm::vec2 xy(vertices[i]);
            background[i] = backgroundWeight(level, xy) *
                            glm::perlin(xy / (level.terrain.scale * standardBallRadius) + offset);
            low = std::min(low, background[i]);
            high = std::max(high, background[i]);
        }
    }
    const float halfRelief = .5f * level.terrain.relief * standardBallRadius;
    std::vector<float> featureHeight(vertices.size());
    for (std::size_t i = 0; i < vertices.size(); ++i)
    {
        auto& v = vertices[i];
        if (v.z != 0)
            continue;
        featureHeight[i] = routeHeight(level, v);
        const float limit = background[i] < 0 ? -low : high;
        v.z = featureHeight[i] + (limit > 0 ? background[i] / limit * halfRelief : 0.f);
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
        const glm::vec3 shoulderA(glm::mix(hole, a, .92f), -.05f);
        const glm::vec3 shoulderB(glm::mix(hole, b, .92f), -.05f);
        quad(BoardSurface::Hole, {a, 0}, {b, 0}, shoulderB, shoulderA);
        quad(BoardSurface::Hole, shoulderA, shoulderB, {narrowB, -bevelDepth}, {narrowA, -bevelDepth});
        quad(BoardSurface::Hole, {narrowA, -bevelDepth}, {narrowB, -bevelDepth}, {narrowB, -throatDepth},
             {narrowA, -throatDepth});
    }

    void border(BoardSurface surface, glm::vec2 a, glm::vec2 b, glm::vec2 outerA, glm::vec2 outerB,
                float height)
    {
        quad(surface, {a, -2 * standardBallRadius}, {b, -2 * standardBallRadius}, {b, height}, {a, height});
        quad(surface, {a, height}, {b, height}, {outerB, height}, {outerA, height});
        quad(surface, {outerB, -2 * standardBallRadius}, {outerA, -2 * standardBallRadius}, {outerA, height},
             {outerB, height});
    }
};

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
    const float half = level.halfSize[axis], spacing = .5f * standardBallRadius;
    std::vector<float> lines{-half, half};
    for (int i = 1; i * spacing < 2 * half; ++i)
    {
        const float p = -half + i * spacing;
        if (level.terrain.relief > 0 || (!level.holes.empty() && i % 5 == 0) ||
            (level.startHeight > 0 && std::abs(p - level.start[axis]) <= level.startRadius + 2 * spacing) ||
            (level.goalDepth > 0 && std::abs(p - level.goal[axis]) <= level.goalRadius + 2 * spacing))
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

void cutHoles(MeshBuilder& mesh, FloorPatch& patch, const std::vector<float>& x, const std::vector<float>& y)
{
    auto& rows = patch.rows;
    rows.assign(y.begin() + patch.lo.y, y.begin() + patch.hi.y + 1);
    for (const auto& h : patch.holes)
        for (auto r : h.rows)
            rows.push_back(r.y);
    sortUnique(rows);
    const auto rowCuts = [&](float row)
    {
        std::vector<float> cuts(x.begin() + patch.lo.x, x.begin() + patch.hi.x + 1);
        for (const auto& h : patch.holes)
            if (row >= h.rows.front().y && row <= h.rows.back().y)
            {
                const auto range = h.rangeAt(row);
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
            const auto a = h.rangeAt(south), b = h.rangeAt(north);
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
        cutHoles(mesh, p, xs, ys);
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
        return BoardMaterial::Checkerboard;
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
    const glm::vec2 outer = halfSize_ + boardWallThickness;
    mesh.border(BoardSurface::West, {-halfSize_.x, -halfSize_.y}, {-halfSize_.x, halfSize_.y}, -outer,
                {-outer.x, outer.y}, wallHeight_);
    mesh.border(BoardSurface::East, {halfSize_.x, halfSize_.y}, {halfSize_.x, -halfSize_.y}, outer,
                {outer.x, -outer.y}, wallHeight_);
    mesh.border(BoardSurface::South, {halfSize_.x, -halfSize_.y}, {-halfSize_.x, -halfSize_.y},
                {outer.x, -outer.y}, {-outer.x, -outer.y}, wallHeight_);
    mesh.border(BoardSurface::North, {-halfSize_.x, halfSize_.y}, {halfSize_.x, halfSize_.y},
                {-outer.x, outer.y}, {outer.x, outer.y}, wallHeight_);

    if (shaped)
        maxTerrainSlope_ = shapeFloor(level, vertices_, triangles_);

    gridHalfSize_ = outer;
    gridSize_ = glm::ivec2(glm::clamp(glm::ceil(2.0f * outer), glm::vec2(1), glm::vec2(128)));
    grid_.resize(std::size_t(gridSize_.x) * gridSize_.y);
    if (maze_)
    {
        // The wall foot samples the same piecewise-linear floor as the ball.
        indexNewTriangles();
        const auto footprint = buildWallFootprint(*maze_, halfSize_);
        MeshBuilder walls{vertices_, triangles_, {}};
        walls.indices.reserve(footprint.top.size() + footprint.rims.size() * 4);
        for (auto top : footprint.top)
            walls.triangle(BoardSurface::WallTop, {top[0], wallHeight_}, {top[1], wallHeight_},
                           {top[2], wallHeight_});
        wallOutline_.reserve(footprint.rims.size());
        using Profile = std::array<glm::vec3, 5>;
        std::unordered_map<std::uint32_t, Profile> profiles;
        profiles.reserve(footprint.rims.size());
        auto profile = [&](glm::vec2 p, glm::vec2 normal) -> const Profile&
        {
            auto [it, fresh] = profiles.try_emplace(walls.index({p, wallHeight_}));
            auto& points = it->second;
            if (!fresh)
                return points;
            for (int j = 0; j < 4; ++j)
            {
                float angle = j * glm::half_pi<float>() / 3;
                const auto xy = p + normal * (1 - std::sin(angle)) * MazeLayout::fillet;
                points[j] = {xy, (terrain_.relief > 0 ? floorHeight(xy) : 0.f) +
                                     (1 - std::cos(angle)) * MazeLayout::fillet - (j == 0 ? .003f : 0.f)};
            }
            points[4] = {p, wallHeight_};
            return points;
        };
        for (const auto& rim : footprint.rims)
        {
            wallOutline_.push_back(rim.edge);
            const auto& a = profile(rim.edge.a, rim.normalA);
            const auto& b = profile(rim.edge.b, rim.normalB);
            for (int j = 0; j < 4; ++j)
                walls.quad(BoardSurface::InnerWall, a[j], b[j], b[j + 1], a[j + 1]);
        }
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

float BoardMesh::floorHeight(glm::vec2 p) const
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
            return a.z - glm::dot(glm::vec2(tri.normal), p - glm::vec2(a)) / tri.normal.z;
    }
    return 0; // Open shaft or outside the board.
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
