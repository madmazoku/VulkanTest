#pragma once

#include "board/seat_mesh.h"

namespace vt
{
// Pitch of the height grid and of the floor mesh above it.
inline constexpr float terrainSpacing = .2f;

// Raises the flat floor to the terrain, levels the ground under the seats and adds the shapes of the objects.
// Returns the steepest slope of the open terrain, in degrees.
float shapeFloor(const LevelLayout& level, const TerrainSettings& terrain, std::span<const PlacedSeat> seats,
                 std::span<glm::vec3> vertices, std::span<BoardMeshTriangle> triangles);
} // namespace vt
