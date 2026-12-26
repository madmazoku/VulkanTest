#pragma once

#include "board/mesh_builder.h"

namespace vt
{
// Finds triangles by their place on the board. Cells hold triangle indices in ascending order.
class TriangleGrid
{
  public:
    explicit TriangleGrid(glm::vec2 halfSize);

    // Takes the whole mesh and indexes the triangles added since the previous call.
    void add(std::span<const glm::vec3> vertices, std::span<const BoardMeshTriangle> triangles);
    void clear();

    // Points outside the board belong to the nearest cell.
    glm::ivec2 cell(glm::vec2 point) const;
    glm::ivec2 size() const
    {
        return size_;
    }
    std::span<const std::uint32_t> trianglesNear(glm::vec2 point) const
    {
        return cells_[cellIndex(cell(point))];
    }
    // Triangles whose bounds touch the swept sphere's AABB.
    std::vector<std::uint32_t> candidates(glm::vec3 start, glm::vec3 end, float radius) const;

  private:
    struct Bounds
    {
        glm::vec3 minimum;
        glm::vec3 maximum;
    };

    std::size_t cellIndex(glm::ivec2 coordinates) const;

    glm::vec2 halfSize_;
    glm::ivec2 size_;
    std::vector<std::vector<std::uint32_t>> cells_;
    std::vector<Bounds> bounds_; // One per indexed triangle.
};
} // namespace vt
