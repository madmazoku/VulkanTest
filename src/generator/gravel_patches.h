#pragma once

#include "level/level_definition.h"

namespace vt
{
// Outlines the gravel of a generated board: about 18% of the floor between its pits and columns.
BoardArea gravelPatches(const LevelLayout& level, std::uint32_t seed);
} // namespace vt
