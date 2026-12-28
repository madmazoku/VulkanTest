#include "board/mesh.h"
#include "board/floor_mesh.h"
#include "board/terrain_relief.h"
#include "board/wall_mesh.h"
#include "level/altar.h"
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>
#include <limits>
#include <utility>

namespace vt
{
namespace
{
const BoardMeshTriangle* floorTriangle(const TriangleGrid& grid, std::span<const glm::vec3> vertices,
                                       std::span<const BoardMeshTriangle> triangles, glm::vec2 p)
{
    for (auto index : grid.trianglesNear(p))
    {
        const auto& tri = triangles[index];
        if (tri.surface != BoardSurface::Floor || tri.normal.z <= 0)
            continue;
        const auto a = vertices[tri.vertices[0]], b = vertices[tri.vertices[1]],
                   c = vertices[tri.vertices[2]];
        const auto side = [&](glm::vec2 v, glm::vec2 w)
        { return (w.x - v.x) * (p.y - v.y) - (w.y - v.y) * (p.x - v.x); };
        if (side(a, b) >= -1e-7f && side(b, c) >= -1e-7f && side(c, a) >= -1e-7f)
            return &tri;
    }
    return nullptr;
}

std::optional<float> heightOfFloor(const TriangleGrid& grid, std::span<const glm::vec3> vertices,
                                   std::span<const BoardMeshTriangle> triangles, glm::vec2 p)
{
    const auto* tri = floorTriangle(grid, vertices, triangles, p);
    if (!tri)
        return {};
    const auto a = vertices[tri->vertices[0]];
    return a.z - glm::dot(glm::vec2(tri->normal), p - glm::vec2(a)) / tri->normal.z;
}
} // namespace

BoardMaterial baseMaterial(BoardSurface surface)
{
    if (surface == BoardSurface::Floor)
        return BoardMaterial::Lawn;
    if (surface == BoardSurface::Hole || surface == BoardSurface::Lava)
        return BoardMaterial::Hole;
    return BoardMaterial::Border;
}

BoardMesh::BoardMesh(const LevelLayout& layout, const TerrainSettings& terrain)
    : layout_(layout), terrain_(terrain), materialMap_(layout), grid_(layout.halfSize + boardWallThickness)
{
    altars_ = objectsOf<Altar>(layout_.objects);
    const auto seats = placeSeats(layout_.objects);
    MeshBuilder floor{vertices_, triangles_, {}};
    buildFloor(floor, layout, terrain, seats);

    // The walls stand on the finished floor. Find it by its own grid, because the triangles under
    // the walls are removed afterwards.
    TriangleGrid floorGrid(layout.halfSize + boardWallThickness);
    FloorHeight wallFoot;
    if (!seats.empty() || terrain_.relief > 0)
    {
        maxTerrainSlope_ = shapeFloor(layout, terrain, seats, vertices_, triangles_);
        // The wall foot samples the same piecewise-linear floor as the ball.
        floorGrid.add(vertices_, triangles_);
        highestWallFloor_ = -std::numeric_limits<float>::infinity();
        wallFoot = [&](glm::vec2 p)
        {
            const float height = heightOfFloor(floorGrid, vertices_, triangles_, p).value_or(0.f);
            highestWallFloor_ = std::max(highestWallFloor_, height);
            return height;
        };
    }
    firstWallVertex_ = vertices_.size();
    auto walls = buildWalls(layout, terrain, vertices_, triangles_, wallFoot);
    wallNormals_ = std::move(walls.normals);
    wallOutline_ = std::move(walls.outline);
    removeBuriedFloor(vertices_, triangles_, walls.buriedOutline, floorGrid);
    markExposedEdges(vertices_, triangles_);
    grid_.add(vertices_, triangles_);
    HeightRange range{std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()};
    for (const auto& triangle : triangles_)
        if (triangle.surface == BoardSurface::Floor)
            for (const auto index : triangle.vertices)
            {
                const float height = vertices_[index].z;
                range.low = std::min(range.low, height);
                range.high = std::max(range.high, height);
            }
    if (range.low <= range.high)
        floorRange_ = range;
}

bool BoardMesh::matches(const LevelLayout& layout, const TerrainSettings& terrain) const
{
    return layout_ == layout && terrain_ == terrain;
}

std::optional<float> BoardMesh::floorHeightAt(glm::vec2 p) const
{
    if (!std::isfinite(p.x) || !std::isfinite(p.y))
        return {};
    return heightOfFloor(grid_, vertices_, triangles_, p);
}

float BoardMesh::floorHeight(glm::vec2 p) const
{
    return floorHeightAt(p).value_or(0.f);
}

std::optional<glm::vec3> BoardMesh::respawnPosition(glm::vec2 p) const
{
    const auto playable = layout_.halfSize - MazeLayout::fillet;
    if (!glm::all(glm::lessThan(glm::abs(p) + ballRadius, playable)))
        return {};
    for (const auto& hole : layout_.holes)
        if (glm::distance(p, hole.center) < hole.radius + ballRadius)
            return {};
    for (const auto& wall : wallOutline_)
        if (distanceTo(p, wall) < ballRadius)
            return {};
    const auto height = floorHeightAt(p);
    if (!height || !std::isfinite(*height) || *height <= lavaHeight)
        return {};
    return glm::vec3(p, *height + ballRadius);
}

glm::vec3 BoardMesh::floorNormal(glm::vec2 p, std::span<const glm::vec3> normals) const
{
    const auto* t = floorTriangle(grid_, vertices_, triangles_, p);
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
    if (surface != BoardSurface::Floor)
        return baseMaterial(surface);
    const glm::vec2 point(position);
    // Objects hide the ground. floor_paint.glsl draws the same priority.
    for (const auto* altar : altars_)
        if (const auto material = altar->materialAt(point))
            return *material;
    return materialMap_.at(point).material;
}

} // namespace vt
