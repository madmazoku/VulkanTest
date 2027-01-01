#pragma once

#include "level/level_definition.h"
#include "level/pit.h"

namespace vt
{
// Throws BoardError for a level that the game cannot play: a value is out of range, or pits, walls and
// objects have no room beside each other or inside the frame. The game trusts a finished level, so
// whoever makes or changes one calls this.
void checkLevel(const LevelDefinition& level);

// The falling ball must be able to touch the walls of a pit everywhere, or slide from there into
// an open place. Between two walls of a narrow neck it would get stuck. A part of the level check.
bool ballFits(const Pit& pit);
} // namespace vt
