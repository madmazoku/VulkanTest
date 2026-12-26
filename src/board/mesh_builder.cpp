#include "board/mesh_builder.h"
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

void MeshBuilder::triangle(BoardSurface surface, glm::vec3 a, glm::vec3 b, glm::vec3 c)
{
    const auto cross = glm::cross(b - a, c - a);
    const float area = glm::length(cross);
    if (area > 0)
        triangles.push_back({{index(a), index(b), index(c)}, cross / area, surface, owner});
}

void MeshBuilder::quad(BoardSurface surface, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d)
{
    triangle(surface, a, b, c);
    triangle(surface, a, c, d);
}

// A sphere can touch a face or wrap around an exposed edge. Interior seams and
// concave corners already have covering faces and must not create cylindrical bumps.
void markExposedEdges(std::span<const glm::vec3> vertices, std::span<BoardMeshTriangle> triangles)
{
    std::unordered_map<std::uint64_t, std::pair<std::size_t, int>> owners;
    owners.reserve(triangles.size() * 2);
    for (std::size_t i = 0; i < triangles.size(); ++i)
    {
        auto& tri = triangles[i];
        for (int e = 0; e < 3; ++e)
        {
            const auto [low, high] = std::minmax(tri.vertices[e], tri.vertices[(e + 1) % 3]);
            const auto key = (std::uint64_t(low) << 32) | high;
            auto [it, first] = owners.try_emplace(key, i, e);
            tri.exposedEdges[e] = first;
            if (first)
                continue;
            auto& adjacent = triangles[it->second.first];
            const auto edge = vertices[tri.vertices[(e + 1) % 3]] - vertices[tri.vertices[e]];
            const bool convex =
                glm::dot(glm::cross(adjacent.normal, tri.normal), edge) < -1e-5f * glm::length(edge);
            adjacent.exposedEdges[it->second.second] = tri.exposedEdges[e] = convex;
        }
    }
}
} // namespace vt
