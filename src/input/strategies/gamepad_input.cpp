#include "input/strategies/gamepad_input.h"
#include <stdexcept>
#include <utility>

namespace vt
{
namespace
{

struct Binding
{
    Action action;
    SDL_GamepadButton button;
};
constexpr Binding bindings[] = {{Action::Calibrate, SDL_GAMEPAD_BUTTON_SOUTH},
                                {Action::Hop, SDL_GAMEPAD_BUTTON_WEST},
                                {Action::Settings, SDL_GAMEPAD_BUTTON_START}};

} // namespace

GamepadInput::GamepadInput(GamepadHandle handle) : handle_(std::move(handle))
{
    if (!handle_)
        throw std::invalid_argument("GamepadInput requires an open controller");
    const char* name = SDL_GetGamepadName(pad());
    deviceInfo_.name = name ? name : "Gamepad";
    SDL_Log("Selected controller: %s", deviceInfo_.name.c_str());
}

bool GamepadInput::connected() const
{
    return SDL_GamepadConnected(pad());
}
const MotionDiagnostics* GamepadInput::diagnostics() const
{
    return &deviceInfo_;
}

void GamepadInput::onEvent(const SDL_Event& event)
{
    if (event.type != SDL_EVENT_GAMEPAD_BUTTON_DOWN || event.gbutton.which != SDL_GetGamepadID(pad()))
    {
        return;
    }
    for (const auto& binding : bindings)
    {
        if (event.gbutton.button == binding.button)
        {
            pendingPresses_[actionIndex(binding.action)] = true;
        }
    }
}

void GamepadInput::discardPending()
{
    pendingPresses_ = {};
}

InputFrame GamepadInput::commandFrame(const InputUpdate& update)
{
    InputFrame frame;
    frame.source = source();
    frame.deviceId = SDL_GetGamepadID(pad());
    frame.available = connected();
    const bool enabled = frame.available && update.context.focused;
    if (enabled)
    {
        frame.presses = pendingPresses_;
        const float zoomIn = SDL_GetGamepadButton(pad(), SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) ? 1.0f : 0.0f;
        const float zoomOut = SDL_GetGamepadButton(pad(), SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) ? 1.0f : 0.0f;
        frame.zoomDelta = (zoomIn - zoomOut) * update.deltaSeconds;
    }
    pendingPresses_ = {};
    return frame;
}

} // namespace vt
