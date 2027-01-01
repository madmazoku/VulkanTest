#pragma once

#include "board/floor_grid.h"
#include "level/floor_seat.h"

namespace vt
{
// The seat of an object on the board.
struct PlacedSeat : FloorSeat
{
    std::uint32_t object = 0; // In LevelLayout::objects.
};

// Fills the cut that the rim of the seat has made in the floor.
void buildSeat(MeshBuilder& mesh, const FloorSeat& seat, const FloorCut& cut);
} // namespace vt
