#pragma once

#include "board/floor_grid.h"
#include "level/pit.h"

namespace vt
{
// Builds the rounded lip, the shaft and the lava of a pit that was cut out of the floor.
void buildHole(MeshBuilder& mesh, const Pit& pit, const FloorCut& cut);
} // namespace vt
