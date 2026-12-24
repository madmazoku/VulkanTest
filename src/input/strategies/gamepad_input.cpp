#include "gamepad_input.h"
#include <stdexcept>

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
                                {Action::Settings, SDL_GAMEPAD_BUTTON_START},
                                {Action::Map, SDL_GAMEPAD_BUTTON_BACK}};

} // namespace

GamepadInput::GamepadInput(SDL_Gamepad* pad) : pad_(pad)
{
    if (!pad_)
        throw std::invalid_argument("GamepadInput requires an open controller");
    const char* name = SDL_GetGamepadName(pad_);
    deviceInfo_.name = name ? name : "Gamepad";
    SDL_Log("Selected controller: %s", deviceInfo_.name.c_str());
}

GamepadInput::~GamepadInput()
{
    SDL_CloseGamepad(pad_);
}

bool GamepadInput::connected() const
{
    return SDL_GamepadConnected(pad_);
}
const MotionDiagnostics* GamepadInput::diagnostics() const
{
    return &deviceInfo_;
}

void GamepadInput::onEvent(const SDL_Event& event)
{
    if (event.type != SDL_EVENT_GAMEPAD_BUTTON_DOWN || event.gbutton.which != SDL_GetGamepadID(pad_))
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
    ActionFlags down{};
    for (const auto& binding : bindings)
    {
        down[actionIndex(binding.action)] = SDL_GetGamepadButton(pad_, binding.button);
    }
    actions_.hold(down);
    pendingPresses_ = {};
}

InputFrame GamepadInput::commandFrame(const InputUpdate& update)
{
    InputFrame frame;
    frame.source = source();
    frame.deviceId = SDL_GetGamepadID(pad_);
    frame.available = connected();
    const bool enabled = frame.available && update.context.focused;
    ActionFlags down{};
    if (enabled)
    {
        for (const auto& binding : bindings)
        {
            down[actionIndex(binding.action)] = SDL_GetGamepadButton(pad_, binding.button);
        }
        const float zoomIn = SDL_GetGamepadButton(pad_, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) ? 1.0f : 0.0f;
        const float zoomOut = SDL_GetGamepadButton(pad_, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) ? 1.0f : 0.0f;
        frame.zoomDelta = (zoomIn - zoomOut) * update.deltaSeconds;
    }
    frame.actions = actions_.sample(down, enabled ? pendingPresses_ : ActionFlags{});
    pendingPresses_ = {};
    return frame;
}

} // namespace vt
