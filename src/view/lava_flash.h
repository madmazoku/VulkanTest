#pragma once

#include "play/world_frame.h"

namespace vt
{
// Strength of the flash where the ball hit lava, from 1 at contact to 0. Follows simulation steps, so a
// pause holds it.
float lavaFlash(const WorldFrame& world);
} // namespace vt
