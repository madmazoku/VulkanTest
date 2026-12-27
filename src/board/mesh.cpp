#include "board/mesh.h"
#include "board/floor_mesh.h"
#include "board/terrain_relief.h"
#include "board/wall_mesh.h"
#include <algorithm>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>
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
        if (tri.surface != BoardSurface::Floor)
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

float heightOfFloor(const TriangleGrid& grid, std::span<const glm::vec3> vertices,
                    std::span<const BoardMeshTriangle> triangles, glm::vec2 p)
{
    const auto* tri = floorTriangle(grid, vertices, triangles, p);
    if (!tri)
        return 0;
    const auto a = vertices[tri->vertices[0]];
    return a.z - glm::dot(glm::vec2(tri->normal), p - glm::vec2(a)) / tri->normal.z;
}
} // namespace

BoardMaterial baseMaterial(BoardSurface surface)
{
    if (surface == BoardSurface::Floor)
        return BoardMaterial::Smooth;
    if (surface == BoardSurface::Hole || surface == BoardSurface::Lava)
        return BoardMaterial::Hole;
    return BoardMaterial::Border;
}

BoardMesh::BoardMesh(const LevelDefinition& level)
    : layout_(level), terrain_(level.terrain), objects_(level.objects()), floorPattern_(level),
      grid_(level.halfSize + boardWallThickness)
{
    const auto seats = placeSeats(layout_, objects_);
    MeshBuilder floor{vertices_, triangles_, {}};
    buildFloor(floor, level, seats);

    // The walls stand on the finished floor. Find it by its own grid, because the triangles under
    // the walls are removed afterwards.
    TriangleGrid floorGrid(level.halfSize + boardWallThickness);
    FloorHeight wallFoot;
    if (layout_.raisedAltars || level.startHeight > 0 || level.goalDepth > 0 || terrain_.relief > 0)
    {
        maxTerrainSlope_ = shapeFloor(level, seats, vertices_, triangles_);
        // The wall foot samples the same piecewise-linear floor as the ball.
        floorGrid.add(vertices_, triangles_);
        wallFoot = [&](glm::vec2 p) { return heightOfFloor(floorGrid, vertices_, triangles_, p); };
    }
    auto walls = buildWalls(level, vertices_, triangles_, wallFoot);
    wallNormals_ = std::move(walls.normals);
    wallOutline_ = std::move(walls.outline);
    removeBuriedFloor(vertices_, triangles_, walls.buriedOutline, floorGrid);
    markExposedEdges(vertices_, triangles_);
    grid_.add(vertices_, triangles_);
}

bool BoardMesh::matches(const LevelDefinition& level) const
{
    const LevelLayout& layout = level;
    return layout_ == layout && terrain_ == level.terrain;
}

float BoardMesh::floorHeight(glm::vec2 p) const
{
    return heightOfFloor(grid_, vertices_, triangles_, p);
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
    for (auto region = layout_.materialRegions.rbegin(); region != layout_.materialRegions.rend(); ++region)
        if (region->radius > 0 && glm::distance(region->center, point) <= region->radius)
            return region->material;
    for (const auto& object : objects_)
        if (const auto& seat = object->seat();
            glm::distance(point, seat.center) < seat.radius * seat.centerMaterialRadius)
            return seat.centerMaterial;
    // The altar slab covers generated gravel. floor_paint.glsl draws the same priority.
    for (const auto& object : objects_)
        if (const auto& seat = object->seat(); glm::distance(point, seat.center) < seat.rim * seat.radius)
            return BoardMaterial::Smooth;
    if (layout_.floorPatternSeed && floorPattern_.roughAt(point))
        return BoardMaterial::Grip;
    return baseMaterial(surface);
}

bool BoardMesh::clearSmoothFloor(glm::vec2 center, float radius, float gravelMargin) const
{
    const float reach = radius + MazeLayout::fillet;
    if (glm::any(glm::greaterThanEqual(glm::abs(center) + reach, layout_.halfSize)))
        return false;
    for (const auto& hole : layout_.holes)
        if (hole.radius > 0 && glm::distance(center, hole.center) <= hole.radius + radius)
            return false;
    for (const auto& object : objects_)
        if (glm::distance(center, object->seat().center) <= object->outerRadius() + radius)
            return false;
    for (const auto& region : layout_.materialRegions)
        if (region.radius > 0 && region.material != BoardMaterial::Smooth &&
            glm::distance(center, region.center) <=
                region.radius + radius + (region.material == BoardMaterial::Grip ? gravelMargin : 0.f))
            return false;
    const float gravelReach = radius + gravelMargin;
    if (layout_.floorPatternSeed && floorPattern_.roughInBox(center - gravelReach, center + gravelReach))
        return false;
    // The outline follows the upright face, including the curved ends. The foot
    // reaches a further fillet radius into the lawn.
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

} // namespace vt
