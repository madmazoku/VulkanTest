#pragma once

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace vt
{
struct BoardVertex
{
    glm::vec3 position;
    glm::vec3 normal;
    float surfaceWeight = 1; // Overlay opacity or ground coverage on an opaque wall profile.
    glm::vec2 materialPoint{0};
};

struct BoardDrawRange
{
    std::uint32_t first = 0, count = 0;
};
} // namespace vt
