#include "input/input_strategy.h"
#include "input/strategies/device_motion_input.h"
#include "input/strategies/gamepad_motion_input.h"
#include "input/strategies/gamepad_stick_input.h"
#include "input/strategies/keyboard_input.h"
#include "input/strategies/mouse_input.h"
#include <SDL3/SDL.h>
#include <string>
#include <utility>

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

std::vector<SDL_JoystickID> connectedGamepads()
{
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    std::vector<SDL_JoystickID> result(ids, ids + count);
    SDL_free(ids);
    return result;
}

std::unique_ptr<IInputStrategy> openDeviceMotion()
{
    auto device = std::make_unique<DeviceMotionInput>();
    if (device->diagnostics()->hasAccel)
        return device;
    return nullptr;
}

// Without a requested kind, a gamepad with motion sensors is better than an ordinary one.
std::unique_ptr<IInputStrategy> openGamepadInput(std::optional<InputSelection> selection)
{
    GamepadHandle ordinaryPad;
    for (const auto id : connectedGamepads())
    {
        if (selection && selection->deviceId && id != selection->deviceId)
            continue;
        auto pad = openGamepad(id);
        if (!pad)
            continue;
        if (selection && selection->source == InputSource::Stick)
            return std::make_unique<GamepadStickInput>(std::move(pad));
        if (GamepadMotionInput::accelerometerFor(pad.get()) != SDL_SENSOR_INVALID)
            return std::make_unique<GamepadMotionInput>(std::move(pad));
        if (!selection && !ordinaryPad)
            ordinaryPad = std::move(pad);
    }
    if (ordinaryPad)
        return std::make_unique<GamepadStickInput>(std::move(ordinaryPad));
    return nullptr;
}

std::unique_ptr<IInputStrategy> openSelected(InputSelection selection)
{
    switch (selection.source)
    {
    case InputSource::DeviceMotion:
        return openDeviceMotion();
    case InputSource::GamepadMotion:
    case InputSource::Stick:
        return openGamepadInput(selection);
    case InputSource::Mouse:
        return SDL_HasMouse() ? std::make_unique<MouseInput>() : nullptr;
    case InputSource::Keyboard:
        return SDL_HasKeyboard() ? std::make_unique<KeyboardInput>() : nullptr;
    case InputSource::Count:
        break;
    }
    return nullptr;
}

// A held device is the most natural controller, so Android tries its own sensors first.
// On other systems a gamepad comes before them.
std::unique_ptr<IInputStrategy> openBest()
{
#ifdef __ANDROID__
    if (auto device = openDeviceMotion())
        return device;
    if (auto pad = openGamepadInput(std::nullopt))
        return pad;
#else
    if (auto pad = openGamepadInput(std::nullopt))
        return pad;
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
} // namespace

std::vector<InputOption> availableSdlInputSources()
{
    std::vector<InputOption> sources;
    auto add = [&](InputSource source) { sources.push_back({source, sourceName(source)}); };
    if (hasDeviceAccelerometer())
        add(InputSource::DeviceMotion);
    for (const auto id : connectedGamepads())
    {
        const auto pad = openGamepad(id);
        if (!pad)
            continue;
        const char* name = SDL_GetGamepadName(pad.get());
        const auto addPad = [&](InputSource kind)
        {
            sources.push_back({{kind, id},
                               std::string(sourceName(kind)) + " #" + std::to_string(id) + " - " +
                                   (name ? name : "Gamepad")});
        };
        if (GamepadMotionInput::accelerometerFor(pad.get()) != SDL_SENSOR_INVALID)
            addPad(InputSource::GamepadMotion);
        addPad(InputSource::Stick);
    }
    if (SDL_HasMouse())
        add(InputSource::Mouse);
    if (SDL_HasKeyboard())
        add(InputSource::Keyboard);
    return sources;
}

std::unique_ptr<IInputStrategy> makeSdlInputStrategy(std::optional<InputSelection> selection)
{
    return selection ? openSelected(*selection) : openBest();
}

} // namespace vt
