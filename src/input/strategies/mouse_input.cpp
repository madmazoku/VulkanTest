#include "input/strategies/mouse_input.h"
#include <SDL3/SDL.h>
#include <algorithm>

namespace vt
{

void MouseInput::onEvent(const SDL_Event& event)
{
    if (event.type == SDL_EVENT_MOUSE_REMOVED && !SDL_HasMouse())
    {
        lost_ = true;
    }
    if (event.type == SDL_EVENT_MOUSE_MOTION && (event.motion.state & SDL_BUTTON_RMASK))
    {
        pendingX_ += event.motion.xrel / 250.0f;
        pendingY_ -= event.motion.yrel / 250.0f;
    }
    if (event.type == SDL_EVENT_MOUSE_WHEEL)
    {
        wheel_ += event.wheel.y * 0.12f;
    }
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT &&
        event.button.which != SDL_TOUCH_MOUSEID)
        pendingHop_ = true;
}

void MouseInput::discardPending()
{
    pendingHop_ = false;
    pendingX_ = pendingY_ = wheel_ = 0;
}

InputFrame MouseInput::getFrame(const InputUpdate& update)
{
    InputFrame frame;
    frame.source = source();
    frame.available = true;
    if (update.context.focused && (!update.context.captureMouse || update.context.allowMouseDrag))
    {
        tiltX_ = std::clamp(tiltX_ + pendingX_, -1.0f, 1.0f);
        tiltY_ = std::clamp(tiltY_ + pendingY_, -1.0f, 1.0f);
    }
    if (update.context.focused && !update.context.captureMouse)
    {
        frame.zoomDelta = wheel_;
        frame.actions[actionIndex(Action::Hop)].pressed = pendingHop_;
    }
    pendingHop_ = false;
    frame.tiltX = tiltX_;
    frame.tiltY = tiltY_;
    pendingX_ = pendingY_ = wheel_ = 0;
    return frame;
}

void MouseInput::calibrate()
{
    tiltX_ = tiltY_ = pendingX_ = pendingY_ = 0;
}

} // namespace vt
