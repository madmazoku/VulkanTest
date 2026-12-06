#include "board_mesh.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vector_relational.hpp>
#include <map>
#include <tuple>
#include <utility>

namespace vt
{
namespace
{

constexpr int circleHalfSegments = 32;
constexpr float bevelDepth = .28f;
constexpr float throatDepth = 3.0f;
constexpr float throatScale = .95f;

struct HoleOutline
{
    glm::vec2 center;
    // x is half the width. y increases from the south tip to the north tip.
    std::array<glm::vec2, circleHalfSegments + 1> rows;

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
        const glm::vec3 center{(left.x + left.y + right.x + right.y) / 4, (south + north) / 2, 0};
        // Match horizontal edges at slab boundaries, including where a neighboring hole starts.
        glm::vec3 previous{left.x, south, 0};
        const auto edge = [&](glm::vec3 next)
        {
            triangle(BoardSurface::Floor, center, previous, next);
            previous = next;
        };
        for (const float x : southCuts)
            if (x > left.x && x < right.x)
                edge({x, south, 0});
        edge({right.x, south, 0});
        edge({right.y, north, 0});
        for (auto cut = northCuts.rbegin(); cut != northCuts.rend(); ++cut)
            if (*cut > left.y && *cut < right.y)
                edge({*cut, north, 0});
        edge({left.y, north, 0});
        edge({left.x, south, 0});
    }

    void shaftSegment(glm::vec2 a, glm::vec2 b, glm::vec2 hole)
    {
        const glm::vec2 narrowA = glm::mix(hole, a, throatScale);
        const glm::vec2 narrowB = glm::mix(hole, b, throatScale);
        quad(BoardSurface::Hole, {a, 0}, {b, 0}, {narrowB, -bevelDepth}, {narrowA, -bevelDepth});
        quad(BoardSurface::Hole, {narrowA, -bevelDepth}, {narrowB, -bevelDepth}, {narrowB, -throatDepth},
             {narrowA, -throatDepth});
    }

    void border(BoardSurface surface, glm::vec2 a, glm::vec2 b, glm::vec2 outerA, glm::vec2 outerB,
                float height)
    {
        quad(surface, {a, 0}, {b, 0}, {b, height}, {a, height});
        quad(surface, {a, height}, {b, height}, {outerB, height}, {outerA, height});
        quad(surface, {outerB, 0}, {outerA, 0}, {outerA, height}, {outerB, height});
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
    if (surface == BoardSurface::Hole)
        return BoardMaterial::Hole;
    return BoardMaterial::Border;
}

BoardMesh::BoardMesh(const LevelDefinition& level)
    : halfSize_(level.halfSize), wallHeight_(level.wallHeight), holes_(level.holes),
      regions_(level.materialRegions), floorPatternSeed_(level.floorPatternSeed), floorPattern_(level)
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
        for (int i = 0; i <= circleHalfSegments; ++i)
        {
            const float angle = glm::pi<float>() * float(i) / circleHalfSegments;
            const float halfWidth = i == 0 || i == circleHalfSegments ? 0.0f : hole.radius * std::sin(angle);
            auto& row = outline.rows[i];
            row = {halfWidth, hole.center.y - hole.radius * std::cos(angle)};
            rows.push_back(row.y);
        }
    }
    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());

    const auto rowCuts = [&](float y)
    {
        std::vector<float> cuts;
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
    gridHalfSize_ = outer;
    gridSize_ = glm::ivec2(glm::clamp(glm::ceil(2.0f * outer), glm::vec2(1), glm::vec2(128)));
    grid_.resize(std::size_t(gridSize_.x) * gridSize_.y);
    bounds_.reserve(triangles_.size());
    for (const auto& triangle : triangles_)
    {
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
    return halfSize_ == level.halfSize && wallHeight_ == level.wallHeight && holes_ == level.holes &&
           regions_ == level.materialRegions && floorPatternSeed_ == level.floorPatternSeed;
}

BoardMaterial BoardMesh::materialAt(BoardSurface surface, glm::vec3 position) const
{
    const glm::vec2 point = surfaceCoordinates(surface, position);
    for (auto region = regions_.rbegin(); region != regions_.rend(); ++region)
        if (region->surface == surface && region->radius > 0 &&
            glm::distance(region->center, point) <= region->radius)
            return region->material;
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
            result.insert(result.end(), triangles.begin(), triangles.end());
        }
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    std::erase_if(result,
                  [&](std::uint32_t index)
                  {
                      const auto& bounds = bounds_[index];
                      return glm::any(glm::lessThan(bounds.maximum, minimum)) ||
                             glm::any(glm::greaterThan(bounds.minimum, maximum));
                  });
    return result;
}

} // namespace vt
