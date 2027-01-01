#pragma once

#include "level/level_definition.h"

namespace vt
{
// Draws a maze that has passed checkLevel(). Throws BoardError if this seed gives none.
LevelDefinition makeRandomLevel(std::uint32_t seed, const PhysicsSettings& settings = {});
} // namespace vt
