#include "keyboard_input.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

namespace vt
{
namespace
{

struct Binding
{
    SDL_Scancode key;
    Action action;
};
constexpr Binding bindings[] = {{SDL_SCANCODE_C, Action::Calibrate},
                                {SDL_SCANCODE_SPACE, Action::Hop},
                                {SDL_SCANCODE_ESCAPE, Action::Settings},
                                {SDL_SCANCODE_M, Action::Map},
                                {SDL_SCANCODE_Q, Action::Quit}};

} // namespace

float detail::stepKeyboardTilt(float current, float target, float deltaSeconds)
{
    constexpr float secondsToFullTilt = 0.5f;
    constexpr float secondsToNeutral = 0.3f;
    if (!std::isfinite(deltaSeconds) || deltaSeconds <= 0)
        return current;

    // Returning towards neutral, including braking with the opposite key, is faster than building tilt.
    const bool towardsNeutral = target == 0 || current * target < 0;
    const float duration = towardsNeutral ? secondsToNeutral : secondsToFullTilt;
    const float step = deltaSeconds / duration;
    return std::clamp(target, current - step, current + step);
}

void KeyboardInput::calibrate()
{
    tiltX_ = tiltY_ = 0;
}

void KeyboardInput::onEvent(const SDL_Event& event)
{
    if (event.type == SDL_EVENT_KEYBOARD_REMOVED && !SDL_HasKeyboard())
    {
        lost_ = true;
    }
    if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat)
    {
        return;
    }
    for (const auto& binding : bindings)
    {
        if (event.key.scancode == binding.key)
        {
            pendingPresses_[actionIndex(binding.action)] = true;
        }
    }
}

void KeyboardInput::discardPending()
{
    int numkeys = 0;
    const bool* keys = SDL_GetKeyboardState(&numkeys);
    ActionFlags down{};
    for (const auto& binding : bindings)
    {
        down[actionIndex(binding.action)] = keys && binding.key < numkeys && keys[binding.key];
    }
    actions_.hold(down);
    pendingPresses_ = {};
}

InputFrame KeyboardInput::getFrame(const InputUpdate& update)
{
    const bool enabled = update.context.focused && !update.context.captureKeyboard;
    int numkeys = 0;
    const bool* keys = SDL_GetKeyboardState(&numkeys);
    auto key = [&](SDL_Scancode code)
    { return enabled && keys && code >= 0 && code < numkeys && keys[code]; };

    InputFrame frame;
    frame.source = source();
    frame.available = true;
    if (enabled)
    {
        const float targetX = float(key(SDL_SCANCODE_D) || key(SDL_SCANCODE_RIGHT)) -
                              float(key(SDL_SCANCODE_A) || key(SDL_SCANCODE_LEFT));
        const float targetY = float(key(SDL_SCANCODE_W) || key(SDL_SCANCODE_UP)) -
                              float(key(SDL_SCANCODE_S) || key(SDL_SCANCODE_DOWN));
        tiltX_ = detail::stepKeyboardTilt(tiltX_, targetX, update.deltaSeconds);
        tiltY_ = detail::stepKeyboardTilt(tiltY_, targetY, update.deltaSeconds);
    }
    else
    {
        calibrate();
    }
    frame.tiltX = tiltX_;
    frame.tiltY = tiltY_;
    frame.zoomDelta = (float(key(SDL_SCANCODE_E)) - float(key(SDL_SCANCODE_R))) * update.deltaSeconds;

    ActionFlags down{};
    for (const auto& binding : bindings)
    {
        const auto action = actionIndex(binding.action);
        down[action] = down[action] || key(binding.key);
    }
    const ActionFlags pulses = enabled ? pendingPresses_ : ActionFlags{};
    frame.actions = actions_.sample(down, pulses);
    pendingPresses_ = {};
    return frame;
}

} // namespace vt
