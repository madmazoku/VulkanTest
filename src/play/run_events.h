#pragma once

#include "play/ball_contacts.h"
#include "play/step_events.h"
#include <algorithm>

namespace vt
{
// Events sent by BoardSimulation.

struct BallImpact : GameEvent
{
    explicit BallImpact(float strongest, const ImpactTarget& struck = {}) : impulse(strongest), target(struck)
    {
    }

    float impulse; // Strongest collision of the step (N·s).
    ImpactTarget target;
};

// An airborne ball hit the floor, even if it bounced off at once.
struct BallLanded : GameEvent
{
};

struct CheckpointCaptured : GameEvent
{
    explicit CheckpointCaptured(std::size_t checkpoint) : object(checkpoint) {}

    std::size_t object; // Its place in LevelLayout::objects.
};

struct BallLost : GameEvent
{
};

struct BallRespawned : GameEvent
{
};

struct RunFinished : GameEvent
{
};

// Zero without impacts.
inline float strongestImpact(const StepEvents& events)
{
    float strongest = 0;
    events.each<BallImpact>([&](const BallImpact& impact)
                            { strongest = std::max(strongest, impact.impulse); });
    return strongest;
}
} // namespace vt
