#pragma once

#include "board/mesh.h"
#include "shared/shader_interface.h"
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <vector>

namespace vt
{
// One entry per rotated patch. Zero width reserves a patch without planting it.
struct GardenGrid
{
    // Allow one pebble radius for the soil blend and one for a stone crossing its edge.
    static constexpr float gravelRadius = .14f;
    static constexpr float gravelMargin = 2 * gravelRadius;
    glm::vec4 transform;                  // Board offset XY and the scaled rotation's first column.
    glm::ivec4 bounds;                    // First cell and cell counts in the rotated grid.
    std::vector<gpu::GardenGroup> groups; // Board center, width and packed atlas/turn/density bits.

    explicit GardenGrid(const BoardMesh& mesh);
};

// Whether a group of plants stands on the lawn, clear of walls, pits, objects and other ground.
// The gravel keeps a margin of its own.
bool roomForPlants(const BoardMesh& mesh, glm::vec2 center, float radius, float gravelMargin = 0);
} // namespace vt
