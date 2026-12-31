#pragma once

#include "level/level_definition.h"

namespace vt
{
// Throws BoardError for a level that the game cannot play: a value is out of range, or pits, walls and
// objects have no room beside each other or inside the frame. The game trusts a finished level, so
// whoever makes or changes one calls this.
void checkLevel(const LevelDefinition& level);
} // namespace vt
