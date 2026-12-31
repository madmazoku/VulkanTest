#pragma once
#include "check.h"
#include "simulation_steps.h"
#include <optional>
namespace vt::checks
{
constexpr unsigned captureDurationTicks = 3 * BoardSimulation::ticksPerSecond / 10; // 0.3 seconds.

// One step of a careful player who rolls the ball to a point and stops there.
inline StepEvents steerTo(BoardSimulation& board, glm::vec2 target)
{
    const auto& ball = board.frame().ball;
    return board.step({(target - glm::vec2(ball.position)) - glm::vec2(ball.velocity), 35});
}

// The object that the ball is activating, if any.
inline std::optional<std::size_t> heldObject(const WorldFrame& frame)
{
    for (std::size_t i = 0; i < frame.objects.size(); ++i)
        if (frame.objects[i].hold > 0)
            return i;
    return {};
}

// checkpoint_checks.cpp
void checkpointTimingChecks();
void checkpointPassingChecks();
void checkpointSwitchingChecks();

// contact_checks.cpp
void spinDecayChecks();
void slidingChecks();
void floorMaterialChecks();
void wallImpactChecks();
void wallOnSlopeChecks();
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

// object_event_checks.cpp
void respawnPointChecks();
void customObjectChecks();
void runCopyChecks();

// settings_checks.cpp
void physicsSettingsChecks();

// step_event_checks.cpp
void stepEventChecks();

// validation_checks.cpp
void wallPlacementChecks();
void throatChecks();
void levelValueChecks();
void problemReportChecks();
void startClampChecks();
} // namespace vt::checks
