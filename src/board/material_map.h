#pragma once

#include "board/mesh_builder.h"
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <span>

namespace vt
{
// The floor areas on a grid. Every node keeps its material, the nearest other one and
// the distance to it. material_map.glsl reads the same nodes in the same way.
class MaterialMap
{
  public:
    static constexpr float spacing = gpu::materialMapSpacing; // At most. The nodes fit the board exactly.

    struct Place
    {
        BoardMaterial material;
        BoardMaterial neighbor; // Behind the nearest border, or the same material when it is far away.
        float depth;            // Distance to that border, up to gpu::materialReach.
    };

    explicit MaterialMap(const LevelLayout& level);
    Place at(glm::vec2 point) const;
    // The nearest node of the actual wall projection, used for reflected light.
    void paintWalls(std::span<const glm::vec3> vertices, std::span<const BoardMeshTriangle> triangles,
                    BoardMaterial frame);
    BoardMaterial wallMaterialAt(glm::vec2 point) const;
    std::span<const std::uint32_t> wallNodes() const
    {
        return wallNodes_;
    }

    // True when some material lies within its own distance. A negative distance ignores the material.
    template <typename DistanceOf> bool within(glm::vec2 center, float largest, DistanceOf distanceOf) const
    {
        // The inner nodes of a patch measure its border better than the outermost ones.
        const auto low = glm::max(glm::ivec2(toGrid(center - largest)) - 2, 0);
        const auto high = glm::min(glm::ivec2(toGrid(center + largest)) + 3, size_ - 1);
        for (int y = low.y; y <= high.y; ++y)
            for (int x = low.x; x <= high.x; ++x)
            {
                const auto node = unpack(nodes_[y * size_.x + x]);
                const float distance = distanceOf(node.material);
                if (distance >= 0 && glm::distance(center, position({x, y})) - node.depth <= distance)
                    return true;
            }
        return false;
    }

    glm::ivec2 size() const
    {
        return size_;
    }
    std::span<const std::uint32_t> nodes() const
    {
        return nodes_;
    }

  private:
    // Signed distance from every node to the nearest of these contours, never zero outside.
    std::vector<float> distancesTo(const std::vector<std::vector<glm::vec2>>& contours) const;
    Place findNeighbor(std::span<const Place> places, glm::ivec2 node) const;
    static Place unpack(std::uint32_t node);
    glm::vec2 toGrid(glm::vec2 point) const; // Clamped to the board.
    glm::vec2 position(glm::ivec2 node) const;

    glm::vec2 halfSize_;
    glm::ivec2 size_;
    std::vector<std::uint32_t> nodes_, wallNodes_;
};
} // namespace vt
