#pragma once

#include "level/level_definition.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/vec3.hpp>
#include <span>
#include <unordered_map>
#include <vector>

namespace vt
{
// The part of the board a triangle was built for.
enum class BoardPart : std::uint8_t
{
    Terrain,
    Object, // The slab and the bodies. The index points into LevelLayout::objects.
    Pit,    // The index points into BoardMesh::pits().
    Wall    // All walls are one body, so the index stays zero.
};

struct MeshOwner
{
    BoardPart part = BoardPart::Terrain;
    std::uint32_t index = 0;
    bool operator==(const MeshOwner&) const = default;
};

struct SurfaceStyle
{
    BoardSurface surface;
    BoardMaterial material;
};

struct BoardMeshTriangle
{
    std::array<std::uint32_t, 3> vertices;
    glm::vec3 normal;
    BoardSurface surface;
    MeshOwner owner;
    BoardMaterial material;
    std::array<bool, 3> exposedEdges{}; // Open boundaries and convex creases for sphere sweeps.
};

struct PointHash
{
    std::size_t operator()(const glm::vec3& p) const noexcept
    {
        const std::hash<float> hash;
        return (hash(p.x) * 73856093u ^ hash(p.y) * 19349663u ^ hash(p.z) * 83492791u);
    }
};

// Appends triangles to a mesh. Triangles that name exactly the same position share its vertex.
struct MeshBuilder
{
    std::vector<glm::vec3>& vertices;
    std::vector<BoardMeshTriangle>& triangles;
    std::unordered_map<glm::vec3, std::uint32_t, PointHash> indices;
    MeshOwner owner{}; // Of the triangles added next.

    std::uint32_t index(glm::vec3 position);
    // Skips triangles without an area.
    // The material of the floor comes from its map, so its triangles do not need their own.
    void floorTriangle(glm::vec3 a, glm::vec3 b, glm::vec3 c);
    void triangle(SurfaceStyle style, glm::vec3 a, glm::vec3 b, glm::vec3 c);
    void floorQuad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d);
    void quad(SurfaceStyle style, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d);
};

// Fills BoardMeshTriangle::exposedEdges once all triangles are in place.
void markExposedEdges(std::span<const glm::vec3> vertices, std::span<BoardMeshTriangle> triangles);
} // namespace vt
