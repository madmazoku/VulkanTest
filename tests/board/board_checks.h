#pragma once
#include "board_simulation.h"
#include "check.h"
namespace vt::checks
{
constexpr unsigned captureDurationTicks = 3 * BoardSimulation::ticksPerSecond / 10; // 0.3 seconds.

inline void steps(BoardSimulation& simulation, int count, glm::vec2 tilt = {}, float degrees = 25)
{
    for (int i = 0; i < count; ++i)
        simulation.step(tilt, degrees);
}

// Print the values stored in baselines.inc.
void printBoardBaselines();

// motion_checks.cpp
void runClockChecks();
void coastingChecks();
void frameBounceChecks();
void boardAccelerationChecks();

// goal_checks.cpp
void goalSettlingChecks();
void goalCrossingChecks();
void completedRunChecks();
void cupEntryChecks();
void cupSeamChecks();

// loss_checks.cpp
void lavaFallChecks();
void pitBevelChecks();
void offBoardChecks();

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

// settings_checks.cpp
void physicsSettingsChecks();

// mesh_checks.cpp
void meshChecks();
void floorPatchChecks();

// wall_checks.cpp
void innerWallChecks();
void wallProfileChecks();

// terrain_checks.cpp
void levelTerrainChecks();
void reliefChecks();
void shortWaveChecks();
void reliefRouteChecks();
void reliefEnclosureChecks();
void localReliefChecks();

// altar_checks.cpp
void altarChecks();
void altarRuneChecks();

// surface_checks.cpp
void grassTrailChecks();
void floorPatternChecks();
void gardenChecks();

// visual_checks.cpp
void boardVisualChecks();

// generation_checks.cpp
void layoutChecks();
void layoutMeshChecks();

// baseline_checks.cpp
void baselineChecks();

// validation_checks.cpp
void wallPlacementChecks();
void throatChecks();
void levelValueChecks();
void startClampChecks();
} // namespace vt::checks
