#include "input/input_strategy.h"
#include "input/strategies/device_motion_input.h"
#include "input/strategies/gamepad_motion_input.h"
#include "input/strategies/gamepad_stick_input.h"
#include "input/strategies/keyboard_input.h"
#include "input/strategies/mouse_input.h"
#include <SDL3/SDL.h>

namespace vt
{

namespace
{
bool hasDeviceAccelerometer()
{
    int count = 0;
    SDL_SensorID* sensors = SDL_GetSensors(&count);
    bool available = false;
    for (int i = 0; i < count; ++i)
        available = available || SDL_GetSensorTypeForID(sensors[i]) == SDL_SENSOR_ACCEL;
    SDL_free(sensors);
    return available;
}
std::unique_ptr<IInputStrategy> openDeviceMotion()
{
    auto device = std::make_unique<DeviceMotionInput>();
    if (device->diagnostics()->hasAccel)
        return device;
    return nullptr;
}
} // namespace

std::vector<InputOption> availableSdlInputSources()
{
    std::vector<InputOption> sources;
    auto add = [&](InputSource source) { sources.push_back({source, sourceName(source)}); };
    if (hasDeviceAccelerometer())
        add(InputSource::DeviceMotion);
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
            if (GamepadMotionInput::accelerometerFor(pad) != SDL_SENSOR_INVALID)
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
    if (requested == InputSource::DeviceMotion)
        return openDeviceMotion();
#ifdef __ANDROID__
    if (!requested)
        if (auto device = openDeviceMotion())
            return device;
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
        if (GamepadMotionInput::accelerometerFor(pad) != SDL_SENSOR_INVALID)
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
#ifndef __ANDROID__
    if (auto device = openDeviceMotion())
        return device;
#endif
    if (SDL_HasMouse())
    {
        SDL_Log("Selected input: mouse");
        return std::make_unique<MouseInput>();
    }
    SDL_Log("Selected input: keyboard");
    return std::make_unique<KeyboardInput>();
}

} // namespace vt
