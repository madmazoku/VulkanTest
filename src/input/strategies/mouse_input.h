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
    glm::vec2 tilt_{0};
    glm::vec2 pendingTilt_{0};
    float wheel_ = 0;
};

} // namespace vt
