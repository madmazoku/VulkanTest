#pragma once

#include <glm/vec2.hpp>

namespace vt
{
// Positions are in viewport heights relative to screen center, Y down.
struct SkyMotion
{
    glm::vec2 spin; // Cosine and sine of the galaxy rotation.
    float drift;
    float meteorLight;
    glm::vec2 meteorHead;
    glm::vec2 meteorDirection;
};
SkyMotion makeSkyMotion(float seconds, float aspect);
} // namespace vt
