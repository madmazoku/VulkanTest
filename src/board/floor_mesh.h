#pragma once

#include "board/mesh_builder.h"

namespace vt
{
// Seats of the objects built into a raised floor. Leaves out those that would run into the frame,
// a hole or an earlier seat.
std::vector<FloorSeat> placeSeats(const LevelLayout& layout, const BoardObjects& objects);

// Builds the flat floor with its holes and seats. shapeFloor() raises it to the terrain.
void buildFloor(MeshBuilder& mesh, const LevelDefinition& level, std::span<const FloorSeat> seats);
} // namespace vt
