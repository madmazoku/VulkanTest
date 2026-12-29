#include "input/strategies/mouse_input.h"
#include <SDL3/SDL.h>
#include <glm/common.hpp>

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
        constexpr float pixelsToFullTilt = 250.f;
        pendingTilt_ += glm::vec2(event.motion.xrel, -event.motion.yrel) / pixelsToFullTilt;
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
    pendingTilt_ = {};
    wheel_ = 0;
}

InputFrame MouseInput::getFrame(const InputUpdate& update)
{
    InputFrame frame;
    frame.source = source();
    frame.available = true;
    if (update.context.focused && (!update.context.captureMouse || update.context.allowMouseDrag))
    {
        tilt_ = glm::clamp(tilt_ + pendingTilt_, -1.f, 1.f);
    }
    if (update.context.focused && !update.context.captureMouse)
    {
        frame.zoomDelta = wheel_;
        frame.presses[actionIndex(Action::Hop)] = pendingHop_;
    }
    pendingHop_ = false;
    frame.tilt = tilt_;
    pendingTilt_ = {};
    wheel_ = 0;
    return frame;
}

void MouseInput::calibrate()
{
    tilt_ = pendingTilt_ = {};
}

} // namespace vt
