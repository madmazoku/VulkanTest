#pragma once

#include "level/board_object.h"
#include "play/world_frame.h"

namespace vt
{
// The ball must touch the floor: flying or falling over the zone does not count.
bool ballInZone(const HoldZone& zone, const WorldFrame& world);
} // namespace vt
