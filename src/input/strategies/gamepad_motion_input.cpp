#include "input/strategies/gamepad_motion_input.h"
#include <utility>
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

SDL_SensorType GamepadMotionInput::accelerometerFor(SDL_Gamepad* pad)
{
    for (auto type : {SDL_SENSOR_ACCEL, SDL_SENSOR_ACCEL_R, SDL_SENSOR_ACCEL_L})
        if (SDL_GamepadHasSensor(pad, type))
            return type;
    return SDL_SENSOR_INVALID;
}

GamepadMotionInput::GamepadMotionInput(GamepadHandle handle)
    : GamepadInput(std::move(handle)), accelType_(accelerometerFor(pad())), gyroType_(SDL_SENSOR_GYRO),
      builtIn_(isBuiltInDeckPad(pad()))
{
    if (accelType_ == SDL_SENSOR_ACCEL_R)
        gyroType_ = SDL_SENSOR_GYRO_R;
    else if (accelType_ == SDL_SENSOR_ACCEL_L)
        gyroType_ = SDL_SENSOR_GYRO_L;
    auto& info = motion_.deviceInfo();
    info.name = deviceInfo_.name;
    info.hasAccel = accelType_ != SDL_SENSOR_INVALID;
    info.hasGyro = SDL_GamepadHasSensor(pad(), gyroType_);
}

GamepadMotionInput::~GamepadMotionInput()
{
    deactivate();
}

bool GamepadMotionInput::activate()
{
    if (active_)
        return true;
    auto& info = motion_.deviceInfo();
    info.hasAccel = accelType_ != SDL_SENSOR_INVALID && SDL_SetGamepadSensorEnabled(pad(), accelType_, true);
    info.hasGyro = info.hasAccel && SDL_GamepadHasSensor(pad(), gyroType_) &&
                   SDL_SetGamepadSensorEnabled(pad(), gyroType_, true);
    active_ = info.hasAccel;
    SDL_Log("Motion sensors: accel=%d gyro=%d", info.hasAccel, info.hasGyro);
    return active_;
}

void GamepadMotionInput::deactivate()
{
    if (!active_)
        return;
    if (motion_.diagnostics().hasAccel)
        SDL_SetGamepadSensorEnabled(pad(), accelType_, false);
    if (motion_.diagnostics().hasGyro)
        SDL_SetGamepadSensorEnabled(pad(), gyroType_, false);
    active_ = false;
}

void GamepadMotionInput::onEvent(const SDL_Event& event)
{
    GamepadInput::onEvent(event);
    if (event.type != SDL_EVENT_GAMEPAD_SENSOR_UPDATE || event.gsensor.which != SDL_GetGamepadID(pad()))
    {
        return;
    }
    const Vec3 values{event.gsensor.data[0], event.gsensor.data[1], event.gsensor.data[2]};
    if (motion_.diagnostics().hasAccel && event.gsensor.sensor == accelType_)
    {
        motion_.acceleration(values, event.gsensor.timestamp);
    }
    else if (motion_.diagnostics().hasGyro && event.gsensor.sensor == gyroType_)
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
        motion_.applyMotion(frame, update.maxAngleDegrees);
    }
    return frame;
}

void GamepadMotionInput::discardPending()
{
    GamepadInput::discardPending();
    motion_.discardPending();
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
