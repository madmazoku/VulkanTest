#pragma once

#include "board/mesh_builder.h"
#include "board/triangle_grid.h"
#include <functional>
#include <glm/vec4.hpp>

namespace vt
{
struct WallMesh
{
    // One per wall vertex: the ideal profile normal, plus the weight of the floor tangent.
    std::vector<glm::vec4> normals;
    std::vector<Segment2> outline; // The visible upright faces inside the frame. They never cross.
    // Closed loops around the floor hidden under the walls, for each material.
    std::vector<std::vector<Segment2>> buried;
};

// Height of the finished floor inside the frame. Empty when the whole floor lies at zero.
using FloorHeight = std::function<float(glm::vec2)>;

// Appends the frame and the walls. They share no vertices with the floor.
WallMesh buildWalls(const LevelLayout& level, const TerrainSettings& terrain,
                    std::vector<glm::vec3>& vertices, std::vector<BoardMeshTriangle>& triangles,
                    const FloorHeight& floorHeight);

// Keep triangles that cross the wall foot intact, so their exposed portion still has exactly
// the same geometry as the floor used to position the wall. Hidden faces can be dropped whole.
// Uses only the cells of the grid.
void removeBuriedFloor(std::span<const glm::vec3> vertices, std::vector<BoardMeshTriangle>& triangles,
                       std::span<const Segment2> closedOutline, const TriangleGrid& grid);
} // namespace vt
