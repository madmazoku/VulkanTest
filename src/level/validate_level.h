#pragma once

#include "level/level_definition.h"

namespace vt
{
// Throws BoardError for levels whose physics would divide by zero or leave no playable area,
// and when pits, walls and other openings of the floor have no room beside each other.
void validateLevel(const LevelDefinition& level);

// Throws BoardError when objects have no room beside each other, the pits and the walls
// or inside the frame.
// Expects a level accepted by validateLevel() with the start inside the frame.
void validatePlacement(const LevelDefinition& level);
} // namespace vt
