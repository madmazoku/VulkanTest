#pragma once

#include "play/grass_trail.h"
#include <algorithm>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace vt
{

struct BallState
{
    glm::vec3 position{0};
    glm::quat orientation{1, 0, 0, 0};
    glm::vec3 velocity{0};
    glm::vec3 angularVelocity{0};
};

enum class GoalState
{
    Outside,
    InGoal,
    Complete
};

struct WorldFrame
{
    BallState ball;
    std::optional<FloorContact> floorContact;
    GrassTrail grassTrail;
    float riseAboveSupport = 0; // Ball-center rise above the last floor contact, in board units.
    glm::vec2 tiltRadians{0};
    GoalState goal = GoalState::Outside;
    float goalHold = 0; // Fraction of required time settled at the center.
    std::uint64_t tick = 0;
    std::optional<std::uint64_t> runStartTick; // First exit from the start circle.
    std::uint32_t losses = 0;                  // Counted at death, before respawn.
    std::uint32_t respawns = 0;
    bool falling = false;
    // When the lost ball hit the lava of a pit. Empty for a ball that fell beside the board.
    std::optional<std::uint64_t> lavaContactTick;
    glm::vec3 fallOrigin{0}; // Ball center at the depth of the lava when it was lost, in board space.
    // Checkpoints are numbered in the order of LevelLayout::objects.
    std::optional<std::size_t> activeCheckpoint;
    std::vector<bool> visitedCheckpoints;
    std::optional<std::size_t> chargingCheckpoint;
    float checkpointHold = 0;

    std::size_t visitedCheckpointCount() const
    {
        return std::count(visitedCheckpoints.begin(), visitedCheckpoints.end(), true);
    }

    std::uint64_t runTicks() const
    {
        return runStartTick ? tick - *runStartTick : 0;
    }
};

} // namespace vt
