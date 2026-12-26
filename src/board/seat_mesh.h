#pragma once

#include "board/floor_grid.h"

namespace vt
{
// Shares of the apron width. The terrain fit relies on the main span carrying most of the grade.
inline constexpr float apronEndSpan = .08f;
inline constexpr float apronMainSpan = 1.f - 2.f * apronEndSpan;

// A seat for which the board has room.
struct PlacedSeat : FloorSeat
{
    std::uint32_t object = 0; // In LevelLayout::objects().
};

// Builds the slab of an object and the apron that joins it to the cut in the floor.
// The cut follows a circle with these directions to its corners.
void buildSeat(MeshBuilder& mesh, const FloorSeat& seat, std::span<const glm::vec2> directions,
               const FloorCut& cut);
} // namespace vt
