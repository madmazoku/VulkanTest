#pragma once
#include "check.h"
#include "simulation_steps.h"
namespace vt::checks
{
constexpr unsigned captureDurationTicks = 3 * BoardSimulation::ticksPerSecond / 10; // 0.3 seconds.

// checkpoint_checks.cpp
void checkpointTimingChecks();
void checkpointPassingChecks();
void checkpointSwitchingChecks();

// contact_checks.cpp
void spinDecayChecks();
void slidingChecks();
void floorMaterialChecks();
void wallImpactChecks();
void steadyContactChecks();
void cornerContactChecks();
void flightChecks();
void openingChecks();
void airborneCheckpointChecks();
void floorSeamChecks();

// goal_checks.cpp
void goalSettlingChecks();
void goalCrossingChecks();
void completedRunChecks();
void cupEntryChecks();
void cupSeamChecks();

// grass_trail_checks.cpp
void grassTrailChecks();

// hold_trigger_checks.cpp
void holdTriggerChecks();

// loss_checks.cpp
void lavaFallChecks();
void pitBevelChecks();
void offBoardChecks();

// motion_checks.cpp
void runClockChecks();
void coastingChecks();
void frameBounceChecks();
void boardAccelerationChecks();

// settings_checks.cpp
void physicsSettingsChecks();

// step_event_checks.cpp
void stepEventChecks();

// validation_checks.cpp
void wallPlacementChecks();
void throatChecks();
void levelValueChecks();
void startClampChecks();
} // namespace vt::checks
