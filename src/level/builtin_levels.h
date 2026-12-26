#pragma once

#include "level/level_definition.h"

namespace vt
{
LevelDefinition makePrototypeLevel();
LevelDefinition makeRandomLevel(std::uint32_t seed, const BoardPhysicsSettings& settings = {});
} // namespace vt
