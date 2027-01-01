#include "view/board_drawing.h"
#include "level/altar.h"
#include "shared/shader_interface.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <span>
#include <utility>

namespace vt
{
namespace
{
using Corners = std::array<glm::vec3, 3>;

// Whether altarAt() of the shaders may find an altar from this triangle.
bool nearAltar(std::span<const FloorArea> altars, BoardSurface surface, const Corners& corners)
{
    const glm::vec2 a(corners[0]), b(corners[1]), c(corners[2]);
    const auto low = glm::min(glm::min(a, b), c), high = glm::max(glm::max(a, b), c);
    // The floor shows the altar itself, the rest only its reflected light.
    const float reach = .01f + (surface == BoardSurface::Floor ? 0.f : bounceReach);
    return std::ranges::any_of(altars,
                               [&](const FloorArea& picture)
                               {
                                   const auto center = picture.axis.a;
                                   return glm::distance(center, glm::clamp(center, low, high)) <
                                          picture.radius + reach;
                               });
}

// Adds the normal of a triangle to its corners, each weighted by its angle.
void addCornerNormals(std::span<const glm::vec3> vertices, const std::array<std::uint32_t, 3>& corners,
                      glm::vec3 normal, std::span<glm::vec3> normals)
{
    for (int i = 0; i < 3; ++i)
    {
        const auto p = vertices[corners[i]];
        const auto a = vertices[corners[(i + 1) % 3]] - p;
        const auto b = vertices[corners[(i + 2) % 3]] - p;
        const float angle = std::atan2(glm::length(glm::cross(a, b)), glm::dot(a, b));
        normals[corners[i]] += angle * normal;
    }
}

std::vector<glm::vec3> bodyNormals(const BodyMesh& shape)
{
    std::vector<glm::vec3> normals(shape.points.size(), glm::vec3(0));
    for (const auto& corners : shape.triangles)
    {
        const auto [a, b, c] = corners;
        const auto normal = glm::cross(shape.points[b] - shape.points[a], shape.points[c] - shape.points[a]);
        if (glm::dot(normal, normal) > 0)
            addCornerNormals(shape.points, corners, glm::normalize(normal), normals);
    }
    for (auto& normal : normals)
        if (glm::dot(normal, normal) > 0)
            normal = glm::normalize(normal);
    return normals;
}
} // namespace

BoardDrawing::BoardDrawing(std::shared_ptr<const BoardMesh> source)
    : mesh(std::move(source)), garden(*mesh), altars(mesh->objects(), mesh->floorPatternSeed())
{
    std::vector<FloorArea> pictures;
    for (const auto* altar : altarsOf(mesh->objects()))
        pictures.push_back(
            FloorArea::disc(altar->seat().center, .5f * gpu::altarSpan * altar->altar()->radius));
    const auto cornersOf = [&](const BoardMeshTriangle& tri) -> Corners
    {
        const auto points = mesh->vertices();
        return {points[tri.vertices[0]], points[tri.vertices[1]], points[tri.vertices[2]]};
    };
    // Surface ranges serve geometry-only passes; their subranges serve the material pass.
    // Every material has two of them: away from the altars and near them.
    std::array<std::array<std::uint32_t, 2 * gpu::materialCapacity>,
               static_cast<std::size_t>(BoardSurface::Count)>
        cursor{};
    const auto slot = [&](const BoardMeshTriangle& tri) -> std::uint32_t&
    {
        return cursor[static_cast<std::size_t>(tri.surface)]
                     [2 * static_cast<std::size_t>(tri.material) +
                      (nearAltar(pictures, tri.surface, cornersOf(tri)) ? 1 : 0)];
    };
    // The solid shapes of bodies only serve the ball.
    for (const auto& tri : mesh->triangles())
        if (tri.surface != BoardSurface::Body)
            slot(tri) += 3;
    std::uint32_t total = 0;
    for (std::size_t surface = 0; surface < cursor.size(); ++surface)
    {
        const auto first = total;
        for (std::size_t i = 0; i < cursor[surface].size(); ++i)
        {
            auto& count = cursor[surface][i];
            if (!count)
                continue;
            batches.push_back({static_cast<BoardSurface>(surface),
                               static_cast<BoardMaterial>(i / 2),
                               i % 2 == 1,
                               {total, count}});
            const auto end = total + count;
            count = total;
            total = end;
        }
        ranges[surface] = {first, total - first};
    }
    vertices.resize(total);
    const auto normals = floorShadingNormals(*mesh);
    const auto profiles = mesh->wallNormals();
    const auto firstWall = mesh->firstWallVertex();
    const auto wallEnd = firstWall + profiles.size();
    for (const auto& tri : mesh->triangles())
    {
        const auto surface = tri.surface;
        if (surface == BoardSurface::Body)
            continue;
        auto& next = slot(tri);
        for (auto index : tri.vertices)
        {
            const auto point = mesh->vertices()[index];
            const auto normal = surface == BoardSurface::Lava ? tri.normal : normals[index];
            // Opaque walls reuse the overlay opacity channel for the floor tangent weight.
            const bool upright = surface == BoardSurface::InnerWall || surface == BoardSurface::WallTop;
            const float weight = index >= firstWall && index < wallEnd ? profiles[index - firstWall].w
                                 : upright                             ? 0.f
                                                                       : 1.f;
            vertices[next++] = {point, normal, weight, glm::vec2(point)};
        }
    }
    addBodies(pictures);
    glow.first = static_cast<std::uint32_t>(vertices.size());
    appendLavaGlow(vertices, mesh->pits());
    glow.count = static_cast<std::uint32_t>(vertices.size()) - glow.first;

    // There is no floor at the center. Average the open rim once when the terrain changes.
    int pitIndex = 0;
    for (const auto& pit : mesh->pits())
    {
        const auto& outline = pit.outline;
        float height = 0;
        int count = 0;
        for (std::size_t i = 0; i < outline.size(); ++i)
        {
            constexpr float outside = .002f;
            const auto a = outline[i], b = outline[(i + 1) % outline.size()];
            const auto floor = mesh->floorHeightAt(.5f * (a + b) - outside * inwardNormal(a, b));
            height += floor.value_or(0.f);
            count += floor.has_value();
        }
        const float mouth = height / float(std::max(count, 1));
        const bool rounded = pit.fill->roundsEdge();
        const float lavaZ =
            mesh->properties(pit.material).molten ? mesh->pitLossHeight(pit.center) : lavaHeight;
        heatSources.push_back(
            {{pit.center, mouth},
             pit.radius,
             pit.reachRadius,
             std::max(.01f, pit.radius - (rounded ? throatInset : 0.f)),
             mouth - (rounded ? holeBevelDepth : 0.f),
             lavaZ,
             pit.low,
             pit.high,
             std::min(lavaHeight, lavaHeight + pit.fill->heights().low - mesh->terrain().amplitude()),
             pitIndex++});
    }
}

void BoardDrawing::addBodies(std::span<const FloorArea> pictures)
{
    const auto start = static_cast<std::uint32_t>(vertices.size());
    for (const auto& placed : mesh->bodies())
    {
        const auto& shape = placed.body.shape->shown;
        const auto normals = bodyNormals(shape);
        const auto first = static_cast<std::uint32_t>(vertices.size());
        bool lit = false;
        for (const auto& triangle : shape.triangles)
        {
            Corners corners;
            for (std::size_t i = 0; i < corners.size(); ++i)
            {
                corners[i] = placed.foot + shape.points[triangle[i]];
                // No ground grows up a body.
                constexpr float groundWeight = 0;
                vertices.push_back({corners[i], normals[triangle[i]], groundWeight, glm::vec2(corners[i])});
            }
            lit |= nearAltar(pictures, BoardSurface::Body, corners);
        }
        const auto count = static_cast<std::uint32_t>(vertices.size()) - first;
        if (count)
            batches.push_back({BoardSurface::Body, placed.body.material, lit, {first, count}});
    }
    ranges[static_cast<std::size_t>(BoardSurface::Body)] = {
        start, static_cast<std::uint32_t>(vertices.size()) - start};
}

std::vector<glm::vec3> floorShadingNormals(const BoardMesh& mesh)
{
    std::vector<glm::vec3> normals(mesh.vertices().size(), glm::vec3(0));
    for (const auto& triangle : mesh.triangles())
    {
        // The walls in one body with the frame bring normals of their own.
        if (triangle.surface == BoardSurface::Lava || triangle.vertices[0] >= mesh.firstWallVertex())
            continue;
        addCornerNormals(mesh.vertices(), triangle.vertices, triangle.normal, normals);
    }
    for (auto& normal : normals)
        if (glm::dot(normal, normal) > 0)
            normal = glm::normalize(normal);
    const auto walls = mesh.wallNormals();
    const auto first = mesh.firstWallVertex();
    for (std::size_t i = 0; i < walls.size(); ++i)
    {
        const auto n = walls[i];
        glm::vec3 normal(n);
        if (n.w > 0)
            normal +=
                n.w * (mesh.floorNormal(glm::vec2(mesh.vertices()[first + i]), normals) - glm::vec3(0, 0, 1));
        normals[first + i] = glm::normalize(normal);
    }
    return normals;
}
} // namespace vt
