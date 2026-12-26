#pragma once

#include "board/floor_grid.h"

namespace vt
{
// Shares of the apron width. The terrain fit relies on the main span carrying most of the grade.
inline constexpr float apronEndSpan = .08f;
inline constexpr float apronMainSpan = 1.f - 2.f * apronEndSpan;

// Builds the slab of an object and the apron that joins it to the cut in the floor.
void buildSeat(MeshBuilder& mesh, const FloorSeat& seat, const FloorCut& cut);
} // namespace vt
