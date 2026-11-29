#pragma once

#include "input/action_tracker.h"
#include "input/input_strategy.h"

namespace vt
{

class KeyboardInput final : public IInputStrategy
{
  public:
    InputSource source() const override
    {
        return InputSource::Keyboard;
    }
    void onEvent(const SDL_Event& event) override;
    InputFrame getFrame(const InputUpdate& update) override;

    bool connected() const override
    {
        return !lost_;
    }

  private:
    bool lost_ = false;
    ActionFlags pendingPresses_{};
    ActionTracker actions_;
};

} // namespace vt
