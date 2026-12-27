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
    EventType type() const override
    {
        return EventType::BallImpact;
    }

    float impulse; // Strongest collision of the step (N·s).
    ImpactTarget target;
};

// An airborne ball hit the floor, even if it bounced off at once.
struct BallLanded : GameEvent
{
    EventType type() const override
    {
        return EventType::BallLanded;
    }
};

struct CheckpointCaptured : GameEvent
{
    explicit CheckpointCaptured(std::size_t checkpoint) : object(checkpoint) {}
    EventType type() const override
    {
        return EventType::CheckpointCaptured;
    }

    std::size_t object; // Its place in LevelLayout::objects.
};

struct BallLost : GameEvent
{
    EventType type() const override
    {
        return EventType::BallLost;
    }
};

struct BallRespawned : GameEvent
{
    EventType type() const override
    {
        return EventType::BallRespawned;
    }
};

struct RunFinished : GameEvent
{
    EventType type() const override
    {
        return EventType::RunFinished;
    }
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
