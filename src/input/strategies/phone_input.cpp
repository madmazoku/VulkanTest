#include "phone_input.h"

namespace vt
{

PhoneInput::PhoneInput()
{
    motion_.deviceInfo().name = "Phone IMU (portrait axes)";
    scan();
}

PhoneInput::~PhoneInput()
{
    if (acceleration_)
    {
        SDL_CloseSensor(acceleration_);
    }
    if (gyro_)
    {
        SDL_CloseSensor(gyro_);
    }
}

void PhoneInput::scan()
{
    int count = 0;
    SDL_SensorID* ids = SDL_GetSensors(&count);
    for (int i = 0; i < count; ++i)
    {
        const auto type = SDL_GetSensorTypeForID(ids[i]);
        if (type == SDL_SENSOR_ACCEL && !acceleration_)
        {
            acceleration_ = SDL_OpenSensor(ids[i]);
        }
        if (type == SDL_SENSOR_GYRO && !gyro_)
        {
            gyro_ = SDL_OpenSensor(ids[i]);
        }
    }
    SDL_free(ids);
    motion_.deviceInfo().hasAccel = acceleration_ != nullptr;
    motion_.deviceInfo().hasGyro = gyro_ != nullptr;
}

void PhoneInput::onEvent(const SDL_Event& event)
{
    if (event.type != SDL_EVENT_SENSOR_UPDATE)
    {
        return;
    }
    const Vec3 values{event.sensor.data[0], event.sensor.data[1], event.sensor.data[2]};
    const Uint64 now = SDL_GetTicksNS();
    if (acceleration_ && event.sensor.which == SDL_GetSensorID(acceleration_))
    {
        motion_.acceleration(values, now);
    }
    if (gyro_ && event.sensor.which == SDL_GetSensorID(gyro_))
    {
        motion_.angularVelocity(values, now);
    }
}

InputFrame PhoneInput::getFrame(const InputUpdate& update)
{
    InputFrame frame;
    frame.source = source();
    frame.builtInMotion = true;
    motion_.update(update.deltaSeconds, SDL_GetTicksNS());
    motion_.applyTilt(frame, update.maxAngleDegrees);
    return frame;
}

void PhoneInput::calibrate()
{
    motion_.calibrate();
}
const MotionDiagnostics* PhoneInput::diagnostics() const
{
    return &motion_.diagnostics();
}

} // namespace vt
