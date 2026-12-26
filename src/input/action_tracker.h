#pragma once

#include "input/input_frame.h"

namespace vt
{

// Combines queued presses with the current button state.
class ActionTracker
{
  public:
    ActionStates sample(const ActionFlags& down, const ActionFlags& pulses)
    {
        ActionStates result{};
        for (std::size_t i = 0; i < actionCount; ++i)
        {
            // Only an event is a press. A button held across a focus change or device selection is not.
            result[i] = {pulses[i], down[i], previous_[i] && !down[i]};
        }
        previous_ = down;
        return result;
    }

  private:
    ActionFlags previous_{};
};

} // namespace vt
