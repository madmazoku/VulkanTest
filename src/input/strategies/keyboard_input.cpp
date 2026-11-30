#include "keyboard_input.h"
#include <SDL3/SDL.h>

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
                                {SDL_SCANCODE_SPACE, Action::Calibrate},
                                {SDL_SCANCODE_ESCAPE, Action::Settings},
                                {SDL_SCANCODE_M, Action::Map},
                                {SDL_SCANCODE_Q, Action::Quit}};

} // namespace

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
    frame.tiltX = float(key(SDL_SCANCODE_D) || key(SDL_SCANCODE_RIGHT)) -
                  float(key(SDL_SCANCODE_A) || key(SDL_SCANCODE_LEFT));
    frame.tiltY = float(key(SDL_SCANCODE_W) || key(SDL_SCANCODE_UP)) -
                  float(key(SDL_SCANCODE_S) || key(SDL_SCANCODE_DOWN));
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
