#include "board_mesh.h"
#include "wall_footprint.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/noise.hpp>
#include <glm/vector_relational.hpp>
#include <map>
#include <tuple>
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

struct MeshBuilder
{
    std::vector<glm::vec3>& vertices;
    std::vector<BoardMeshTriangle>& triangles;
    std::map<std::tuple<float, float, float>, std::uint32_t> indices;

    std::uint32_t index(glm::vec3 position)
    {
        auto [entry, inserted] = indices.try_emplace({position.x, position.y, position.z},
                                                     static_cast<std::uint32_t>(vertices.size()));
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
    std::vector<float> rows{-halfSize_.y, halfSize_.y};
    std::vector<HoleOutline> outlines;
    for (const auto& hole : holes_)
    {
        if (hole.radius <= 0)
            continue;
        auto& outline = outlines.emplace_back();
        outline.center = hole.center;
        for (int i = 0; i <= holeCircleHalfSegments; ++i)
        {
            const float angle = glm::pi<float>() * float(i) / holeCircleHalfSegments;
            const float halfWidth =
                i == 0 || i == holeCircleHalfSegments ? 0.0f : hole.radius * std::sin(angle);
            auto& row = outline.rows[i];
            row = {halfWidth, hole.center.y - hole.radius * std::cos(angle)};
            rows.push_back(row.y);
        }
    }
    std::vector<float> columns;
    const bool shaped = level.startHeight > 0 || level.goalDepth > 0 || terrain_.relief > 0;
    if (shaped)
    {
        constexpr float spacing = standardBallRadius * .5f;
        const auto needsDetail = [&](float coordinate, int axis)
        {
            return terrain_.relief > 0 ||
                   (startHeight_ > 0 && std::abs(coordinate - start_[axis]) <= startRadius_ + 2 * spacing) ||
                   (goalDepth_ > 0 && std::abs(coordinate - goal_[axis]) <= goalRadius_ + 2 * spacing);
        };
        for (int x = 1; x * spacing < 2 * halfSize_.x; ++x)
            if (needsDetail(-halfSize_.x + x * spacing, 0))
                columns.push_back(-halfSize_.x + x * spacing);
        const auto holeRows = rows;
        for (int y = 1; y * spacing < 2 * halfSize_.y; ++y)
        {
            const float row = -halfSize_.y + y * spacing;
            if (needsDetail(row, 1) && std::none_of(holeRows.begin(), holeRows.end(),
                                                    [&](float r) { return std::abs(r - row) < .01f; }))
                rows.push_back(row);
        }
    }
    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());

    const auto rowCuts = [&](float y)
    {
        auto cuts = columns;
        for (const auto& hole : outlines)
        {
            if (y >= hole.rows.front().y && y <= hole.rows.back().y)
            {
                const auto range = hole.rangeAt(y);
                cuts.push_back(range.x);
                if (range.y != range.x)
                    cuts.push_back(range.y);
            }
        }
        std::sort(cuts.begin(), cuts.end());
        cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
        return cuts;
    };

    const glm::vec2 outer = halfSize_ + boardWallThickness;
    auto southCuts = rowCuts(rows.front());
    for (std::size_t i = 1; i < rows.size(); ++i)
    {
        const float south = rows[i - 1], north = rows[i];
        auto northCuts = rowCuts(north);
        std::vector<const HoleOutline*> active;
        for (const auto& hole : outlines)
            if (south >= hole.rows.front().y && north <= hole.rows.back().y)
                active.push_back(&hole);
        std::sort(active.begin(), active.end(),
                  [](const HoleOutline* a, const HoleOutline* b) { return a->center.x < b->center.x; });

        glm::vec2 left(-halfSize_.x);
        for (const auto* hole : active)
        {
            const auto a = hole->rangeAt(south);
            const auto b = hole->rangeAt(north);
            const glm::vec2 right{a.x, b.x};
            mesh.floorStrip(south, north, left, right, southCuts, northCuts);
            mesh.shaftSegment({b.x, north}, {a.x, south}, hole->center);
            mesh.shaftSegment({a.y, south}, {b.y, north}, hole->center);
            left = {a.y, b.y};
        }
        mesh.floorStrip(south, north, left, glm::vec2(halfSize_.x), southCuts, northCuts);
        southCuts = std::move(northCuts);

        const float outerSouth = i == 1 ? -outer.y : south;
        const float outerNorth = i + 1 == rows.size() ? outer.y : north;
        mesh.border(BoardSurface::West, {-halfSize_.x, south}, {-halfSize_.x, north}, {-outer.x, outerSouth},
                    {-outer.x, outerNorth}, wallHeight_);
        mesh.border(BoardSurface::East, {halfSize_.x, north}, {halfSize_.x, south}, {outer.x, outerNorth},
                    {outer.x, outerSouth}, wallHeight_);
    }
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
        for (auto top : footprint.top)
            walls.triangle(BoardSurface::WallTop, {top[0], wallHeight_}, {top[1], wallHeight_},
                           {top[2], wallHeight_});
        wallOutline_.reserve(footprint.rims.size());
        for (const auto& rim : footprint.rims)
        {
            wallOutline_.push_back(rim.edge);
            auto profile = [&](glm::vec2 p, glm::vec2 normal)
            {
                std::array<glm::vec3, 5> points;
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
            const auto a = profile(rim.edge.a, rim.normalA), b = profile(rim.edge.b, rim.normalB);
            for (int j = 0; j < 4; ++j)
                walls.quad(BoardSurface::InnerWall, a[j], b[j], b[j + 1], a[j + 1]);
        }
    }
    // A sphere can touch a face or wrap around an exposed edge. Interior seams and
    // concave corners already have covering faces and must not create cylindrical bumps.
    using Edge = std::pair<std::uint32_t, std::uint32_t>;
    std::map<Edge, std::pair<std::size_t, int>> owners;
    for (std::size_t i = 0; i < triangles_.size(); ++i)
    {
        auto& tri = triangles_[i];
        for (int e = 0; e < 3; ++e)
        {
            const auto key = std::minmax(tri.vertices[e], tri.vertices[(e + 1) % 3]);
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
