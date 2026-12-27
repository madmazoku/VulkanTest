#pragma once

#include "level/level_definition.h"

namespace vt
{
LevelDefinition makePrototypeLevel();
// A flat board for the checks: new materials in regions of irregular shape that meet each other.
LevelDefinition makeMaterialLevel();
LevelDefinition makeRandomLevel(std::uint32_t seed, const PhysicsSettings& settings = {});
} // namespace vt
