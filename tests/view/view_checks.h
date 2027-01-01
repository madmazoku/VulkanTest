#pragma once
#include "check.h"
namespace vt::checks
{
// The maze of --renderer-checks, see BudgetProfile::seed.
inline constexpr std::uint32_t checkMazeSeed = 2654436682u;

// altar_pulse_checks.cpp
void altarPulseChecks();

// board_drawing_checks.cpp
void boardVisualChecks();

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
void stoneTopChecks();
void openBoardChecks();
void wallJunctionChecks();
void movingCornerChecks();
void narrowOpeningChecks();
void generatedMazeChecks();

} // namespace vt::checks
