#pragma once

#include "board/seat_mesh.h"

namespace vt
{
// Seats of the objects built into a raised floor. Leaves out those that would run into the frame,
// a hole or an earlier seat.
std::vector<PlacedSeat> placeSeats(const LevelLayout& layout, const BoardObjects& objects);

// Builds the flat floor with its holes and seats. shapeFloor() raises it to the terrain.
void buildFloor(MeshBuilder& mesh, const LevelDefinition& level, std::span<const PlacedSeat> seats);
} // namespace vt
