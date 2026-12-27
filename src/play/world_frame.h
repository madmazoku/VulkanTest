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

// What happened to one object of the board during the run.
struct ObjectState
{
    bool occupied = false; // The ball rolls on the pad.
    bool visited = false;  // Captured at least once.
    float hold = 0;        // Fraction of the required hold. Zero while the ball already respawns here.
};

struct WorldFrame
{
    BallState ball;
    std::optional<FloorContact> floorContact;
    GrassTrail grassTrail;
    float riseAboveSupport = 0; // Ball-center rise above the last floor contact, in metres.
    glm::vec2 tiltRadians{0};
    bool finished = false;
    std::uint64_t tick = 0;
    std::optional<std::uint64_t> runStartTick; // First exit from the start circle.
    std::uint32_t losses = 0;                  // Counted at death, before respawn.
    std::uint32_t respawns = 0;
    bool falling = false;
    // When the lost ball hit the lava of a pit. Empty for a ball that fell beside the board.
    std::optional<std::uint64_t> lavaContactTick;
    glm::vec3 fallOrigin{0}; // Ball center at the depth of the lava when it was lost, in board space.
    std::vector<ObjectState> objects; // In the order of LevelLayout::objects.
    // The object where a lost ball returns. Without one it returns to LevelLayout::spawn.
    std::optional<std::size_t> respawnObject;

    std::size_t visitedCheckpointCount() const
    {
        return std::count_if(objects.begin(), objects.end(),
                             [](const ObjectState& object) { return object.visited; });
    }

    std::uint64_t runTicks() const
    {
        return runStartTick ? tick - *runStartTick : 0;
    }
};

} // namespace vt
