#include "input_strategy.h"
#include "strategies/gamepad_motion_input.h"
#include "strategies/gamepad_stick_input.h"
#include "strategies/keyboard_input.h"
#include "strategies/mouse_input.h"
#ifdef __ANDROID__
#include "strategies/phone_input.h"
#endif
#include <SDL3/SDL.h>

namespace vt
{

#ifdef __ANDROID__
namespace
{
bool hasPhoneAccelerometer()
{
    int count = 0;
    SDL_SensorID* sensors = SDL_GetSensors(&count);
    bool available = false;
    for (int i = 0; i < count; ++i)
        available = available || SDL_GetSensorTypeForID(sensors[i]) == SDL_SENSOR_ACCEL;
    SDL_free(sensors);
    return available;
}
} // namespace
#endif

std::vector<InputOption> availableSdlInputSources()
{
    std::vector<InputOption> sources;
    auto add = [&](InputSource source) { sources.push_back({source, sourceName(source)}); };
#ifdef __ANDROID__
    if (hasPhoneAccelerometer())
        add(InputSource::PhoneMotion);
#endif
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    for (int i = 0; i < count; ++i)
    {
        if (SDL_Gamepad* pad = SDL_OpenGamepad(ids[i]))
        {
            const char* name = SDL_GetGamepadName(pad);
            auto addPad = [&](InputSource kind)
            {
                sources.push_back({{kind, ids[i]},
                                   std::string(sourceName(kind)) + " #" + std::to_string(ids[i]) + " - " +
                                       (name ? name : "Gamepad")});
            };
            if (SDL_GamepadHasSensor(pad, SDL_SENSOR_ACCEL))
                addPad(InputSource::GamepadMotion);
            addPad(InputSource::Stick);
            SDL_CloseGamepad(pad);
        }
    }
    SDL_free(ids);
    if (SDL_HasMouse())
        add(InputSource::Mouse);
    if (SDL_HasKeyboard())
        add(InputSource::Keyboard);
    return sources;
}

std::unique_ptr<IInputStrategy> makeSdlInputStrategy(std::optional<InputSelection> selection)
{
    const auto requested = selection ? std::optional(selection->source) : std::nullopt;
#ifdef __ANDROID__
    if ((!requested || *requested == InputSource::PhoneMotion) && hasPhoneAccelerometer())
    {
        auto phone = std::make_unique<PhoneInput>();
        if (phone->diagnostics()->hasAccel)
            return phone;
    }
#endif
    if (requested == InputSource::Keyboard)
    {
        return SDL_HasKeyboard() ? std::make_unique<KeyboardInput>() : nullptr;
    }
    if (requested == InputSource::Mouse)
    {
        return SDL_HasMouse() ? std::make_unique<MouseInput>() : nullptr;
    }
    if (requested && *requested != InputSource::GamepadMotion && *requested != InputSource::Stick)
    {
        return nullptr;
    }

    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    SDL_Gamepad* ordinaryPad = nullptr;
    for (int i = 0; i < count; ++i)
    {
        if (selection && selection->deviceId && ids[i] != selection->deviceId)
            continue;
        SDL_Gamepad* pad = SDL_OpenGamepad(ids[i]);
        if (!pad)
        {
            continue;
        }
        if (requested == InputSource::Stick)
        {
            SDL_free(ids);
            return std::make_unique<GamepadStickInput>(pad);
        }
        if (SDL_GamepadHasSensor(pad, SDL_SENSOR_ACCEL))
        {
            if (ordinaryPad)
            {
                SDL_CloseGamepad(ordinaryPad);
            }
            SDL_free(ids);
            return std::make_unique<GamepadMotionInput>(pad);
        }
        if (!requested && !ordinaryPad)
        {
            ordinaryPad = pad;
        }
        else
        {
            SDL_CloseGamepad(pad);
        }
    }
    SDL_free(ids);
    if (requested)
    {
        return nullptr;
    }
    if (ordinaryPad)
    {
        return std::make_unique<GamepadStickInput>(ordinaryPad);
    }
    if (SDL_HasMouse())
    {
        SDL_Log("Selected input: mouse");
        return std::make_unique<MouseInput>();
    }
    SDL_Log("Selected input: keyboard");
    return std::make_unique<KeyboardInput>();
}

} // namespace vt
