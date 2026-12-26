#pragma once

#include "play/world_frame.h"
#include <limits>

namespace vt
{
// A circle on the floor and the pace at which the ball counts as staying in it.
struct HoldZone
{
    glm::vec2 center{0};
    float radius = 0; // An empty zone never holds the ball.
    float maxSpeed = std::numeric_limits<float>::infinity();

    // The ball must touch the floor: flying or falling over the zone does not count.
    bool holds(const WorldFrame& world) const;
};

// Fires once a condition has lasted long enough without a break. What happens next is up to the caller.
class HoldTrigger
{
  public:
    explicit HoldTrigger(unsigned requiredTicks) : requiredTicks_(requiredTicks) {}

    // Call on every simulation step. True on the step that completes the hold.
    bool advance(bool holding)
    {
        ticks_ = holding ? ticks_ + 1 : 0;
        return ticks_ == requiredTicks_;
    }
    void reset()
    {
        ticks_ = 0;
    }
    float progress() const
    {
        return float(ticks_) / float(requiredTicks_);
    }

  private:
    unsigned requiredTicks_;
    unsigned ticks_ = 0;
};
} // namespace vt
