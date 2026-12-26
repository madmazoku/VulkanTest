#pragma once

#include "board/mesh_builder.h"

namespace vt
{
// Pitch of the height grid and of the floor mesh above it.
inline constexpr float terrainSpacing = .5f * standardBallRadius;

// Raises the flat floor to the terrain, levels the ground under the seats and adds the shapes of the objects.
// Returns the steepest slope of the open terrain, in degrees.
float shapeFloor(const LevelDefinition& level, std::span<const FloorSeat> seats,
                 std::span<glm::vec3> vertices, std::span<BoardMeshTriangle> triangles);
} // namespace vt
