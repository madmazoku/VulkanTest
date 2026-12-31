#pragma once

#include "board/seat_mesh.h"
#include "level/pit.h"

namespace vt
{
// Seats of the objects built into the floor. validatePlacement() makes sure that there is room for them.
std::vector<PlacedSeat> placeSeats(const BoardObjects& objects);

// Builds the flat floor with its pits and seats. shapeFloor() raises it to the terrain.
void buildFloor(MeshBuilder& mesh, const LevelLayout& level, const TerrainSettings& terrain,
                std::span<const Pit> pits, std::span<const PlacedSeat> seats);
} // namespace vt
