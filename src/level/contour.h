#pragma once

#include <glm/vec2.hpp>
#include <span>
#include <vector>

namespace vt
{
// Closed outlines on the board, without repeating the first corner. Shapes built here run counterclockwise.

// Unit vectors from the centre to the corners of a regular polygon. The number of sides is a multiple of 4,
// and the four axis directions are exact.
std::vector<glm::vec2> circleDirections(int sides);
std::vector<glm::vec2> circleContour(glm::vec2 center, float radius, std::span<const glm::vec2> directions);

// Any simple shape, convex or not.
bool contourContains(std::span<const glm::vec2> contour, glm::vec2 point);
} // namespace vt
