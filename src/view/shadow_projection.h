#pragma once

#include "view/camera.h"
#include <glm/mat4x4.hpp>

namespace vt
{
inline constexpr unsigned shadowSize = 2048; // Texels along each side of the map.

struct ShadowProjection
{
    glm::mat4 viewProjection;
    float texelSize;  // Metres per shadow texel.
    float slopeScale; // Converts a projected normal XY into depth change per texel before division by N.L.
};

ShadowProjection makeShadowProjection(const BoardCamera& camera, const BoardMesh& mesh,
                                      const WorldFrame& world);
} // namespace vt
