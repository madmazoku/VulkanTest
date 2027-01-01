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
bool covers(glm::vec2 p, glm::vec3 a, glm::vec3 b, glm::vec3 c)
{
    const auto side = [&](glm::vec2 v, glm::vec2 w)
    { return (w.x - v.x) * (p.y - v.y) - (w.y - v.y) * (p.x - v.x); };
    return side(a, b) >= -1e-7f && side(b, c) >= -1e-7f && side(c, a) >= -1e-7f;
}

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
        if (covers(p, a, b, c))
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
    altars_ = altarsOf(layout_.objects);
    const auto seats = placeSeats(layout_.objects);
    MeshBuilder floor{.vertices = vertices_, .triangles = triangles_, .indices = {}, .owner = {}};
    auto fills = filledAreas(layout);
    buildFloor(floor, layout, terrain, fills, seats);

    const auto ground = groundHeight(layout, terrain, seats);
    TriangleGrid floorGrid(layout.halfSize + boardWallThickness);
    if (!seats.empty() || terrain.relief > 0)
        maxTerrainSlope_ = shapeFloor(ground, vertices_, triangles_);
    floorGrid.add(vertices_, triangles_);

    attachFilledAreas(fills, ground);
    attachWalls(fills, floorGrid, ground);
    markExposedEdges(vertices_, triangles_);
    placeBodies(ground);
    materialMap_.paintWalls(vertices_, triangles_, layout.frameMaterial);
    grid_.add(vertices_, triangles_);
    measureFloorRange();
}

void BoardMesh::attachFilledAreas(std::span<const FilledArea> fills, const GroundHeight& ground)
{
    auto surfaces = buildFills(vertices_, triangles_, fills, layout_, ground);
    for (std::size_t i = 0; i < fills.size(); ++i)
        if (fills[i].owner.part == BoardPart::Pit)
        {
            auto& pit = pits_[fills[i].owner.index];
            pit.bottom = surfaces[i].highest;
            pit.cracks = std::move(surfaces[i].cracks);
        }
        else if (fills[i].owner.part == BoardPart::Wall)
            wallHeight_ = std::max(wallHeight_, surfaces[i].highest);
}

void BoardMesh::attachWalls(std::span<const FilledArea> fills, const TriangleGrid& floorGrid,
                            const GroundHeight& ground)
{
    // This grid indexes the floor before covered triangles are removed.
    const GroundHeight wallFoot = [&](glm::vec2 p)
    { return heightOfFloor(floorGrid, vertices_, triangles_, p).value_or(ground(p)); };
    firstWallVertex_ = vertices_.size();
    auto walls = buildWalls(layout_, terrain_, vertices_, triangles_, wallFoot);
    highestWallFloor_ = std::isfinite(walls.highestFloor) ? walls.highestFloor : 0;
    wallNormals_ = std::move(walls.normals);
    wallOutline_ = std::move(walls.outline);
    for (const auto& fill : fills)
        if (const auto& outline = fill.outline.outline; fill.owner.part == BoardPart::Wall)
            for (std::size_t i = 0; i < outline.size(); ++i)
                wallOutline_.push_back({outline[i], outline[(i + 1) % outline.size()]});
    // Bodies overlap where they meet, so each one hides its own floor.
    for (const auto& outline : walls.buried)
        removeBuriedFloor(vertices_, triangles_, outline, floorGrid);
}

void BoardMesh::measureFloorRange()
{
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

std::optional<std::size_t> BoardMesh::pitAt(glm::vec2 p) const
{
    for (std::size_t i = 0; i < pits_.size(); ++i)
        if (pits_[i].contains(p))
            return i;
    return {};
}

float BoardMesh::pitLossHeight(glm::vec2 p) const
{
    const auto pit = pitAt(p);
    if (!pit)
        return lavaHeight;
    // Ordinary shafts have one absolute lava plane. Plates and stone columns have local tops.
    if (pits_[*pit].fill->roundsEdge())
        return lavaHeight;
    float height = -std::numeric_limits<float>::infinity();
    for (const auto index : grid_.trianglesNear(p))
    {
        const auto& tri = triangles_[index];
        if (tri.owner.part != BoardPart::Pit || tri.owner.index != *pit || tri.normal.z < .9999f ||
            (tri.surface != BoardSurface::Lava && tri.surface != BoardSurface::Hole))
            continue;
        const auto a = vertices_[tri.vertices[0]], b = vertices_[tri.vertices[1]],
                   c = vertices_[tri.vertices[2]];
        if (!covers(p, a, b, c))
            continue;
        const float z = a.z - glm::dot(glm::vec2(tri.normal), p - glm::vec2(a)) / tri.normal.z;
        // Stone stops the ball before its centre passes its top; lava has no collision face.
        height = std::max(height, z + (tri.surface == BoardSurface::Hole ? .01f : 0.f));
    }
    return std::isfinite(height) ? height : lavaHeight;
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
    // A sphere must clear the real faces, including the rounded wall foot.
    constexpr float clearance = ballRadius - 1.e-5f; // Permit tangency within floating-point precision.
    for (const auto index : candidates(position, position, ballRadius))
    {
        const auto& triangle = triangles_[index];
        if (triangle.owner.part != BoardPart::Wall)
            continue;
        const auto [a, b, c] = triangle.vertices;
        if (triangleDistanceSquared(glm::dvec3(position), glm::dvec3(vertices_[a]), glm::dvec3(vertices_[b]),
                                    glm::dvec3(vertices_[c])) < double(clearance) * clearance)
            return {};
    }
    // A completely enclosed sphere can be too far from every triangle for the broad phase.
    for (const auto& body : bodies_)
        if (overlapsBody(body.body.shape->solid, position - body.foot, clearance))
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
