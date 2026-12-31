#pragma once

#include "level/level_definition.h"

namespace vt
{
LevelDefinition makePrototypeLevel();
// A flat board for the checks: new materials in regions of irregular shape that meet each other.
LevelDefinition makeMaterialLevel();
// A board for the checks: a wall, a pit and a piece of the floor filled with hexagonal columns.
LevelDefinition makeColumnLevel();
LevelDefinition makeRandomLevel(std::uint32_t seed, const PhysicsSettings& settings = {});
} // namespace vt
