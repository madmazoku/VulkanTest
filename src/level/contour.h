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
glm::vec2 nearestOnContour(std::span<const glm::vec2> contour, glm::vec2 point);

// Negative for a clockwise contour.
float contourArea(std::span<const glm::vec2> contour);
// The center of mass. The contour must enclose some area.
glm::vec2 contourCentroid(std::span<const glm::vec2> contour);

// Unit normal of a side of a counterclockwise contour.
glm::vec2 inwardNormal(glm::vec2 a, glm::vec2 b);
// How far a corner moves when both sides that meet in it move by one along their normals.
glm::vec2 cornerOffset(glm::vec2 firstNormal, glm::vec2 secondNormal);
// Moves all sides of a counterclockwise contour inwards. Meant for contours that stay simple.
std::vector<glm::vec2> insetContour(std::span<const glm::vec2> contour, float distance);
// A line of some thickness with rounded ends. Sharp turns split it into pieces that overlap at the turn,
// so every contour stays simple.
std::vector<std::vector<glm::vec2>> strokeContours(std::span<const glm::vec2> line, float halfWidth);
} // namespace vt
