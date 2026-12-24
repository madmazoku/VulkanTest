#pragma once

#include "input_frame.h"

namespace vt
{

// Edge detection shared by bindings.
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
        // A button held across focus changes or device selection is not a new jump.
        result[actionIndex(Action::Hop)].pressed = pulses[actionIndex(Action::Hop)];
        previous_ = down;
        return result;
    }

    // Accept the current button state without reporting presses.
    void hold(const ActionFlags& down)
    {
        previous_ = down;
    }

  private:
    ActionFlags previous_{};
};

} // namespace vt
