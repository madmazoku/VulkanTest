#pragma once
#include "board_camera.h"
#include "board_simulation.h"
#include "check.h"
#include <cmath>
namespace vt::checks
{
inline bool near(float a, float b)
{
    return std::abs(a - b) < 1e-4f;
}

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

// view_checks.cpp
void cameraChoiceChecks();
void framingChecks();
void roomLightChecks();
void mirroredTiltChecks();
void hillClearanceChecks();
void tallWallChecks();
void bounceViewChecks();
void hopShadowChecks();
void uphillWallChecks();
void zoomDistanceChecks();
void ballFramingChecks();

// sky_checks.cpp
void skyChecks();
void convectionChecks();

// shadow_checks.cpp
void shadowChecks();

// pinch_checks.cpp
void pinchChecks();
} // namespace vt::checks
