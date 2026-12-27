#pragma once
#include "view/camera.h"
namespace vt::checks
{
inline glm::vec3 project(const BoardCamera& camera, glm::vec3 position)
{
    const auto clip = camera.viewProjection * camera.board * glm::vec4(position, 1);
    return glm::vec3(clip) / clip.w;
}

inline glm::vec3 unprojectNear(const BoardCamera& camera, glm::vec2 position)
{
    const auto point = glm::inverse(camera.viewProjection) * glm::vec4(position, 0, 1);
    return glm::vec3(point) / point.w;
}
} // namespace vt::checks
