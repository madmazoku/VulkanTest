#pragma once
#include "check.h"
namespace vt::checks
{
// altar_pulse_checks.cpp
void altarPulseChecks();

// camera_checks.cpp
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

// garden_checks.cpp
void gardenChecks();

// lava_flash_checks.cpp
void lavaFlashChecks();

// shadow_checks.cpp
void shadowChecks();

// sky_checks.cpp
void skyChecks();
void convectionChecks();

// visibility_checks.cpp
void fogTimingChecks();
void invalidFogTimingChecks();
void westwardRayChecks();
void openBoardChecks();
void wallJunctionChecks();
void movingCornerChecks();
void narrowOpeningChecks();
void generatedMazeChecks();

// visual_geometry_checks.cpp
void boardVisualChecks();
} // namespace vt::checks
