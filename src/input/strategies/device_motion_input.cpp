#include "device_motion_input.h"

namespace vt
{

DeviceMotionInput::DeviceMotionInput()
{
    motion_.deviceInfo().name = "Device motion sensors";
    scan();
}

DeviceMotionInput::~DeviceMotionInput()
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

void DeviceMotionInput::scan()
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

void DeviceMotionInput::onEvent(const SDL_Event& event)
{
    if (event.type != SDL_EVENT_SENSOR_UPDATE)
    {
        return;
    }
    const Vec3 values{event.sensor.data[0], event.sensor.data[1], event.sensor.data[2]};
    if (acceleration_ && event.sensor.which == SDL_GetSensorID(acceleration_))
    {
#ifdef _WIN32
        // The pinned SDL Windows sensor driver passes through the Windows Sensor API
        // convention (face-up Z = -g). Gamepad events already use SDL's +g convention.
        motion_.acceleration(-values, event.sensor.timestamp);
#else
        motion_.acceleration(values, event.sensor.timestamp);
#endif
    }
    if (gyro_ && event.sensor.which == SDL_GetSensorID(gyro_))
    {
        motion_.angularVelocity(values, event.sensor.timestamp);
    }
}

InputFrame DeviceMotionInput::getFrame(const InputUpdate& update)
{
    InputFrame frame;
    frame.source = source();
    frame.builtInMotion = true;
    motion_.update(update.deltaSeconds, SDL_GetTicksNS());
    motion_.applyMotion(frame, update.maxAngleDegrees);
    return frame;
}

void DeviceMotionInput::calibrate()
{
    motion_.calibrate();
}
const MotionDiagnostics* DeviceMotionInput::diagnostics() const
{
    return &motion_.diagnostics();
}

} // namespace vt
