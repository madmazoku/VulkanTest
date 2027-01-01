#pragma once

#include "board/seat_mesh.h"
#include "level/area_fill.h"

namespace vt
{
// Pitch of the height grid and of the floor mesh above it.
inline constexpr float terrainSpacing = .2f;

// The terrain, brought to one height along the rim of every seat, and the shapes of the objects.
GroundHeight groundHeight(const LevelLayout& level, const TerrainSettings& terrain,
                          std::span<const PlacedSeat> seats);

// Raises the flat floor to this height. Returns the steepest slope of the open terrain, in degrees.
float shapeFloor(const GroundHeight& ground, std::span<glm::vec3> vertices,
                 std::span<BoardMeshTriangle> triangles);
} // namespace vt
