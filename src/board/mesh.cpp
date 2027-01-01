#include "board/mesh.h"
#include "board/area_mesh.h"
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

BoardMesh::BoardMesh(const LevelLayout& layout, const TerrainSettings& terrain)
    : layout_(layout), terrain_(terrain), materialMap_(layout), pits_(pitsOf(layout)),
      wallHeight_(layout.wallHeight), grid_(layout.halfSize + boardWallThickness)
{
    altars_ = objectsOf<Altar>(layout_.objects);
    const auto seats = placeSeats(layout_.objects);
    MeshBuilder floor{.vertices = vertices_, .triangles = triangles_, .indices = {}, .owner = {}};
    auto fills = filledAreas(layout);
    buildFloor(floor, layout, terrain, fills, seats);

    // The walls stand on the finished floor. Find it by its own grid, because the triangles under
    // the walls are removed afterwards.
    TriangleGrid floorGrid(layout.halfSize + boardWallThickness);
    GroundHeight wallFoot;
    const auto ground = groundHeight(layout, terrain, seats);
    if (!seats.empty() || terrain_.relief > 0)
    {
        maxTerrainSlope_ = shapeFloor(ground, vertices_, triangles_);
        // The wall foot samples the same piecewise-linear floor as the ball.
        floorGrid.add(vertices_, triangles_);
        highestWallFloor_ = -std::numeric_limits<float>::infinity();
        wallFoot = [&](glm::vec2 p)
        {
            const float height = heightOfFloor(floorGrid, vertices_, triangles_, p).value_or(ground(p));
            highestWallFloor_ = std::max(highestWallFloor_, height);
            return height;
        };
    }
    auto surfaces = buildFills(vertices_, triangles_, fills, layout, ground);
    for (std::size_t i = 0; i < fills.size(); ++i)
        if (fills[i].owner.part == BoardPart::Pit)
        {
            auto& pit = pits_[fills[i].owner.index];
            pit.bottom = surfaces[i].highest;
            pit.cracks = std::move(surfaces[i].cracks);
        }
        else if (fills[i].owner.part == BoardPart::Wall)
            wallHeight_ = std::max(wallHeight_, surfaces[i].highest);
    firstWallVertex_ = vertices_.size();
    auto walls = buildWalls(layout, terrain, vertices_, triangles_, wallFoot);
    wallNormals_ = std::move(walls.normals);
    wallOutline_ = std::move(walls.outline);
    for (const auto& fill : fills)
        if (const auto& outline = fill.outline.outline; fill.owner.part == BoardPart::Wall)
            for (std::size_t i = 0; i < outline.size(); ++i)
                wallOutline_.push_back({outline[i], outline[(i + 1) % outline.size()]});
    // Bodies overlap where they meet, so each one hides its own floor.
    for (const auto& outline : walls.buried)
        removeBuriedFloor(vertices_, triangles_, outline, floorGrid);
    markExposedEdges(vertices_, triangles_);
    placeBodies(ground);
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

void BoardMesh::placeBodies(const GroundHeight& ground)
{
    for (std::uint32_t i = 0; i < layout_.objects.size(); ++i)
    {
        const auto& object = *layout_.objects[i];
        for (const auto& body : object.bodies())
        {
            const auto& seat = object.seat();
            // The reference plane of the seat is level, so any point of the rim tells its height.
            const auto corner = seat.rim.outline.front();
            const glm::vec3 foot =
                glm::vec3(seat.center, ground(corner) - seat.shapeHeight(corner)) + body.foot;
            bodies_.push_back({body, i, foot});
            // Bodies only stand in the floor and share no edges with it.
            std::vector<glm::vec3> vertices;
            std::vector<BoardMeshTriangle> triangles;
            MeshBuilder solid{
                .vertices = vertices, .triangles = triangles, .indices = {}, .owner = {BoardPart::Object, i}};
            const auto& shape = body.shape->solid;
            for (const auto& [a, b, c] : shape.triangles)
                solid.triangle({BoardSurface::Body, body.material}, foot + shape.points[a],
                               foot + shape.points[b], foot + shape.points[c]);
            markExposedEdges(vertices, triangles);
            const auto first = static_cast<std::uint32_t>(vertices_.size());
            for (auto& triangle : triangles)
                for (auto& index : triangle.vertices)
                    index += first;
            vertices_.insert(vertices_.end(), vertices.begin(), vertices.end());
            triangles_.insert(triangles_.end(), triangles.begin(), triangles.end());
        }
    }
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
    const auto playable = layout_.halfSize - wallFillet;
    if (!glm::all(glm::lessThan(glm::abs(p) + ballRadius, playable)))
        return {};
    for (const auto& pit : pits_)
        if (pit.closerThan(ballRadius, p))
            return {};
    for (const auto& wall : wallOutline_)
        if (distanceTo(p, wall) < ballRadius)
            return {};
    const auto height = floorHeightAt(p);
    if (!height || !std::isfinite(*height) || *height <= lavaHeight)
        return {};
    const glm::vec3 position(p, *height + ballRadius);
    // The bounds of the triangles are enough to keep clear of a body.
    for (const auto index : candidates(position, position, ballRadius))
        if (triangles_[index].surface == BoardSurface::Body)
            return {};
    return position;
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

BoardMaterial BoardMesh::floorMaterialAt(glm::vec3 position) const
{
    const glm::vec2 point(position);
    // Objects hide the ground. floor_paint.glsl draws the same priority.
    for (const auto* altar : altars_)
        if (const auto material = altar->materialAt(point))
            return *material;
    return materialMap_.at(point).material;
}

} // namespace vt
