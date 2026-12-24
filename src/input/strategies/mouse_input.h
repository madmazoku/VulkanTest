#pragma once

#include "input/input_strategy.h"

namespace vt
{

class MouseInput final : public IInputStrategy
{
  public:
    InputSource source() const override
    {
        return InputSource::Mouse;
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
    bool pendingHop_ = false;
    float tiltX_ = 0;
    float tiltY_ = 0;
    float pendingX_ = 0;
    float pendingY_ = 0;
    float wheel_ = 0;
};

} // namespace vt
