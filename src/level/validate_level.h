#pragma once

#include "level/level_definition.h"

namespace vt
{
// Throws std::invalid_argument for levels whose physics would divide by zero or leave no playable area.
void validateLevel(const LevelDefinition& level);

// Throws std::invalid_argument when objects, holes and maze walls have no room beside each other
// or inside the frame.
// Expects a level accepted by validateLevel() with the start inside the frame.
void validatePlacement(const LevelDefinition& level);
} // namespace vt
