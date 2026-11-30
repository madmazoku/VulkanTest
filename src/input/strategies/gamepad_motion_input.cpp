#include "gamepad_motion_input.h"

namespace vt
{

GamepadMotionInput::GamepadMotionInput(SDL_Gamepad* pad) : GamepadInput(pad)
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
        motion_.acceleration(values, SDL_GetTicksNS());
    }
    else if (event.gsensor.sensor == SDL_SENSOR_GYRO)
    {
        motion_.angularVelocity(values, SDL_GetTicksNS());
    }
}

InputFrame GamepadMotionInput::getFrame(const InputUpdate& update)
{
    InputFrame frame = commandFrame(update);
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
