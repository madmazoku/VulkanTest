#pragma once

#include "level/outline.h"
#include "play/world_frame.h"

namespace vt
{
// Rolling or in the air, but not lost.
bool ballInArea(const FloorArea& area, const WorldFrame& world);
} // namespace vt
