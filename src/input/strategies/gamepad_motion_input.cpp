#include "gamepad_motion_input.h"
#if defined(__linux__) && !defined(__ANDROID__)
#include <filesystem>
#include <fstream>
#endif

namespace vt
{

namespace
{
bool isBuiltInDeckPad(SDL_Gamepad* pad)
{
#if defined(__linux__) && !defined(__ANDROID__)
    // Pinned SDL identifies the controller built into both Deck revisions as Valve Neptune.
    if (SDL_GetGamepadVendor(pad) != 0x28de || SDL_GetGamepadProduct(pad) != 0x1205 ||
        SDL_IsJoystickVirtual(SDL_GetGamepadID(pad)))
        return false;
    std::string vendor, product;
    std::getline(std::ifstream("/sys/class/dmi/id/sys_vendor"), vendor);
    std::getline(std::ifstream("/sys/class/dmi/id/product_name"), product);
    if (vendor != "Valve" || (product != "Jupiter" && product != "Galileo"))
        return false;
    const char* path = SDL_GetGamepadPath(pad);
    if (!path)
        return false;
    std::filesystem::path device(path), sysClass;
    if (device.parent_path() == "/dev" && device.filename().string().starts_with("hidraw"))
        sysClass = "/sys/class/hidraw";
    else if (device.parent_path() == "/dev/input")
        sysClass = "/sys/class/input";
    else
        return false;
    std::error_code error;
    const auto physical = std::filesystem::canonical(sysClass / device.filename() / "device", error);
    return !error && physical.string().find("/virtual/") == std::string::npos;
#else
    (void)pad;
    return false;
#endif
}
} // namespace

GamepadMotionInput::GamepadMotionInput(SDL_Gamepad* pad) : GamepadInput(pad), builtIn_(isBuiltInDeckPad(pad))
{
    auto& info = motion_.deviceInfo();
    info.name = deviceInfo_.name;
    info.hasAccel = SDL_GamepadHasSensor(pad_, SDL_SENSOR_ACCEL);
    info.hasGyro = SDL_GamepadHasSensor(pad_, SDL_SENSOR_GYRO);
}

GamepadMotionInput::~GamepadMotionInput()
{
    if (!active_)
        return;
    if (SDL_GamepadHasSensor(pad_, SDL_SENSOR_ACCEL))
        SDL_SetGamepadSensorEnabled(pad_, SDL_SENSOR_ACCEL, false);
    if (SDL_GamepadHasSensor(pad_, SDL_SENSOR_GYRO))
        SDL_SetGamepadSensorEnabled(pad_, SDL_SENSOR_GYRO, false);
}

void GamepadMotionInput::activate()
{
    if (active_)
        return;
    active_ = true;
    auto& info = motion_.deviceInfo();
    info.hasAccel = SDL_GamepadHasSensor(pad_, SDL_SENSOR_ACCEL) &&
                    SDL_SetGamepadSensorEnabled(pad_, SDL_SENSOR_ACCEL, true);
    info.hasGyro = SDL_GamepadHasSensor(pad_, SDL_SENSOR_GYRO) &&
                   SDL_SetGamepadSensorEnabled(pad_, SDL_SENSOR_GYRO, true);
    SDL_Log("Motion sensors: accel=%d gyro=%d", info.hasAccel, info.hasGyro);
}

void GamepadMotionInput::onEvent(const SDL_Event& event)
{
    GamepadInput::onEvent(event);
    if (event.type != SDL_EVENT_GAMEPAD_SENSOR_UPDATE || event.gsensor.which != SDL_GetGamepadID(pad_))
    {
        return;
    }
    const Vec3 values{event.gsensor.data[0], event.gsensor.data[1], event.gsensor.data[2]};
    if (event.gsensor.sensor == SDL_SENSOR_ACCEL)
    {
        motion_.acceleration(values, event.gsensor.timestamp);
    }
    else if (event.gsensor.sensor == SDL_SENSOR_GYRO)
    {
        motion_.angularVelocity(values, event.gsensor.timestamp);
    }
}

InputFrame GamepadMotionInput::getFrame(const InputUpdate& update)
{
    InputFrame frame = commandFrame(update);
    frame.builtInMotion = builtIn_;
    motion_.update(update.deltaSeconds, SDL_GetTicksNS());
    if (frame.available)
    {
        motion_.applyTilt(frame, update.maxAngleDegrees);
    }
    return frame;
}

void GamepadMotionInput::calibrate()
{
    motion_.calibrate();
}
const MotionDiagnostics* GamepadMotionInput::diagnostics() const
{
    return &motion_.diagnostics();
}

} // namespace vt
