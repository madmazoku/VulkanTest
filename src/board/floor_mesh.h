#pragma once

#include "board/area_mesh.h"
#include "board/seat_mesh.h"

namespace vt
{
// Seats of the objects built into the floor. validatePlacement() makes sure that there is room for them.
std::vector<PlacedSeat> placeSeats(const BoardObjects& objects);

// Builds the flat floor with its seats and an opening for every filled area. shapeFloor() raises it
// to the terrain.
void buildFloor(MeshBuilder& mesh, const LevelLayout& level, const TerrainSettings& terrain,
                std::span<FilledArea> fills, std::span<const PlacedSeat> seats);
} // namespace vt
