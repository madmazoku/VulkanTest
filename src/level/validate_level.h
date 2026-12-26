#pragma once

#include "level/level_definition.h"

namespace vt
{
// Throws std::invalid_argument for levels whose physics would divide by zero or leave no playable area.
void validateLevel(const LevelDefinition& level);

// Throws std::invalid_argument when a hole touches the start or the goal, or a maze wall touches a pad
// or a hole.
// Expects a level accepted by validateLevel() with the start inside the frame.
void validatePlacement(const LevelDefinition& level);
} // namespace vt
