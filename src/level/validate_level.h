#pragma once

#include "level/level_definition.h"

namespace vt
{
bool overlapsHole(const LevelDefinition& level, glm::vec2 center, float margin);

// Throws std::invalid_argument for levels whose physics would divide by zero or leave no playable area.
void validateLevel(const LevelDefinition& level);
} // namespace vt
