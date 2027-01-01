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

// The loss of the ball, from the depth of the lava to the respawn.
struct Fall
{
    glm::vec3 origin{0}; // Ball center at the depth of the lava, in board space.
    std::uint64_t startTick = 0;
    bool intoLava = false; // A ball that fell beside the board hits no lava.
};

// What happened to one object of the board during the run.
struct ObjectState
{
    bool occupied = false;   // The ball rolls on the pad.
    bool visited = false;    // Captured at least once.
    bool ballInside = false; // The ball is on the site, rolling or in the air.
    bool ticking = false;    // The behaviour listens to every step.
    unsigned counter = 0;    // Belongs to the behaviour.
    float hold = 0; // What its behaviour shows, from 0 to 1: the share of the time that a capture takes.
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
    std::optional<Fall> fall;         // Only while the ball is lost.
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

// Safe lookup for frames whose object list may be shorter than the mesh's objects.
inline ObjectState objectStateIn(const WorldFrame& world, std::size_t index)
{
    return index < world.objects.size() ? world.objects[index] : ObjectState{};
}

} // namespace vt
