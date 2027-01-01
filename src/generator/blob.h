#pragma once

#include <cstddef>
#include <glm/vec2.hpp>
#include <span>
#include <vector>

namespace vt
{
struct Disc
{
    glm::vec2 center{0};
    float radius = 0;
};

// A smooth outline around discs that overlap in a chain. It runs counterclockwise with even sides.
std::vector<glm::vec2> blobContour(std::span<const Disc> discs);
// The outline passes no farther than this from the nearest disc.
float blobSwell(std::size_t discs);
} // namespace vt
