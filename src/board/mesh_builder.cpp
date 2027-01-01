#include "board/mesh_builder.h"
#include "level/board_error.h"
#include <algorithm>
#include <glm/geometric.hpp>
#include <utility>

namespace vt
{
std::uint32_t MeshBuilder::index(glm::vec3 position)
{
    auto [entry, inserted] = indices.try_emplace(position, static_cast<std::uint32_t>(vertices.size()));
    if (inserted)
        vertices.push_back(position);
    return entry->second;
}

void MeshBuilder::floorTriangle(glm::vec3 a, glm::vec3 b, glm::vec3 c)
{
    triangle({BoardSurface::Floor, BoardMaterial::Lawn}, a, b, c);
}

void MeshBuilder::triangle(SurfaceStyle style, glm::vec3 a, glm::vec3 b, glm::vec3 c)
{
    const auto cross = glm::cross(b - a, c - a);
    const float area = glm::length(cross);
    if (area > 0)
        triangles.push_back(
            {{index(a), index(b), index(c)}, cross / area, style.surface, owner, style.material});
}

void MeshBuilder::floorQuad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d)
{
    quad({BoardSurface::Floor, BoardMaterial::Lawn}, a, b, c, d);
}

void MeshBuilder::quad(SurfaceStyle style, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d)
{
    triangle(style, a, b, c);
    triangle(style, a, c, d);
}

// A sphere can touch a face or wrap around an exposed edge. Interior seams and
// concave corners already have covering faces and must not create cylindrical bumps.
void markExposedEdges(std::span<const glm::vec3> vertices, std::span<BoardMeshTriangle> triangles)
{
    struct EdgeOwner
    {
        std::size_t triangle;
        int edge;
        bool paired = false;
    };
    // Pieces with a sharp edge between them have vertices of their own, so compare positions.
    std::unordered_map<glm::vec3, std::uint32_t, PointHash> places;
    places.reserve(vertices.size());
    std::vector<std::uint32_t> place(vertices.size());
    for (std::uint32_t i = 0; i < vertices.size(); ++i)
        place[i] = places.try_emplace(vertices[i], i).first->second;
    std::unordered_map<std::uint64_t, EdgeOwner> owners;
    owners.reserve(triangles.size() * 2);
    for (std::size_t i = 0; i < triangles.size(); ++i)
    {
        auto& tri = triangles[i];
        for (int e = 0; e < 3; ++e)
        {
            const auto [low, high] = std::minmax(place[tri.vertices[e]], place[tri.vertices[(e + 1) % 3]]);
            const auto key = (std::uint64_t(low) << 32) | high;
            auto [it, first] = owners.try_emplace(key, EdgeOwner{i, e});
            tri.exposedEdges[e] = first;
            if (first)
                continue;
            auto& owner = it->second;
            if (owner.paired)
                throw BoardError("Non-manifold mesh edge has more than two incident faces");
            owner.paired = true;
            auto& adjacent = triangles[owner.triangle];
            const auto edge = vertices[tri.vertices[(e + 1) % 3]] - vertices[tri.vertices[e]];
            const bool convex =
                glm::dot(glm::cross(adjacent.normal, tri.normal), edge) < -1e-5f * glm::length(edge);
            adjacent.exposedEdges[owner.edge] = tri.exposedEdges[e] = convex;
        }
    }
}
} // namespace vt
