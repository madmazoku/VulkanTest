#pragma once

#include <glm/vec2.hpp>
#include <vector>

namespace vt
{
// Closed zero lines of a field on a regular grid, in grid coordinates. Positive values are on their left,
// so the outer lines run counterclockwise. The outermost nodes must be negative.
std::vector<std::vector<glm::vec2>> traceOutlines(glm::ivec2 size, std::vector<float> values);
} // namespace vt
