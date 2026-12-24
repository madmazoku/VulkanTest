#pragma once

#include "input/action_tracker.h"
#include "input/input_strategy.h"

namespace vt
{

namespace detail
{
float stepKeyboardTilt(float current, float target, float deltaSeconds);
} // namespace detail

class KeyboardInput final : public IInputStrategy
{
  public:
    InputSource source() const override
    {
        return InputSource::Keyboard;
    }
    void onEvent(const SDL_Event& event) override;
    void discardPending() override;
    InputFrame getFrame(const InputUpdate& update) override;
    void calibrate() override;

    bool connected() const override
    {
        return !lost_;
    }

  private:
    bool lost_ = false;
    float tiltX_ = 0;
    float tiltY_ = 0;
    ActionFlags pendingPresses_{};
    ActionTracker actions_;
};

} // namespace vt
