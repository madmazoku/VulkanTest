#pragma once

#include "level/board_object.h"
#include "play/world_frame.h"
#include <stdexcept>

namespace vt
{
// The ball must touch the floor: flying or falling over the zone does not count.
bool ballInZone(const HoldZone& zone, const WorldFrame& world);

// Fires once a condition has lasted long enough without a break. What happens next is up to the caller.
class HoldTrigger
{
  public:
    explicit HoldTrigger(unsigned requiredTicks) : requiredTicks_(requiredTicks)
    {
        if (requiredTicks == 0)
            throw std::invalid_argument("A hold requires at least one tick");
    }

    // Call on every simulation step. True on the step that completes the hold.
    bool advance(bool holding)
    {
        if (!holding)
        {
            reset();
            return false;
        }
        if (ticks_ == requiredTicks_)
            return false;
        return ++ticks_ == requiredTicks_;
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
