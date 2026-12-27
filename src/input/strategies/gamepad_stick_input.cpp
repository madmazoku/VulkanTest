#include "input/strategies/gamepad_stick_input.h"

namespace vt
{

InputFrame GamepadStickInput::getFrame(const InputUpdate& update)
{
    InputFrame frame = commandFrame(update);
    if (frame.available && update.context.focused)
    {
        frame.tiltX = stickAxis(SDL_GetGamepadAxis(pad(), SDL_GAMEPAD_AXIS_LEFTX) / 32768.0f);
        frame.tiltY = -stickAxis(SDL_GetGamepadAxis(pad(), SDL_GAMEPAD_AXIS_LEFTY) / 32768.0f);
    }
    return frame;
}

} // namespace vt
