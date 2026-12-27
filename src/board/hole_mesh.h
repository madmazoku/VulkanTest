#pragma once

#include "board/mesh_builder.h"

namespace vt
{
// Builds the rounded lip, the shaft and the lava of a pit. The boundary is its cut in the floor.
void buildHole(MeshBuilder& mesh, glm::vec2 center, std::span<const glm::vec2> boundary);
} // namespace vt
