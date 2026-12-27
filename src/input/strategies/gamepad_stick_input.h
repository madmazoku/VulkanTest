#pragma once

#include "input/strategies/gamepad_input.h"

namespace vt
{

class GamepadStickInput final : public GamepadInput
{
  public:
    using GamepadInput::GamepadInput;
    InputSource source() const override
    {
        return InputSource::Stick;
    }
    InputFrame getFrame(const InputUpdate& update) override;
};

} // namespace vt
