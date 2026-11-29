#pragma once

#include "input_frame.h"

namespace vt
{

// Edge detection shared by bindings and by the final command merger.
class ActionTracker
{
  public:
    ActionStates sample(const ActionFlags& down, const ActionFlags& pulses = {})
    {
        ActionStates result{};
        for (std::size_t i = 0; i < actionCount; ++i)
        {
            result[i] = {pulses[i] || (down[i] && !previous_[i]), down[i], previous_[i] && !down[i]};
        }
        previous_ = down;
        return result;
    }

  private:
    ActionFlags previous_{};
};

} // namespace vt
