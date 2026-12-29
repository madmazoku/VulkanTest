#include "input/strategies/device_motion_input.h"

namespace vt
{

int screenQuarterTurns(SDL_DisplayOrientation natural, SDL_DisplayOrientation current)
{
    const auto index = [](SDL_DisplayOrientation orientation)
    {
        switch (orientation)
        {
        case SDL_ORIENTATION_PORTRAIT:
            return 0;
        case SDL_ORIENTATION_LANDSCAPE:
            return 1;
        case SDL_ORIENTATION_PORTRAIT_FLIPPED:
            return 2;
        case SDL_ORIENTATION_LANDSCAPE_FLIPPED:
            return 3;
        default:
            return -1;
        }
    };
    const int from = index(natural), to = index(current);
    return from < 0 || to < 0 ? 0 : (to - from) & 3;
}

DeviceMotionInput::DeviceMotionInput()
{
    followScreen();
    motion_.deviceInfo().name = "Device motion sensors";
}

DeviceMotionInput::~DeviceMotionInput()
{
    deactivate();
}

bool DeviceMotionInput::activate()
{
    if (!acceleration_)
        scan();
    return acceleration_ != nullptr;
}

void DeviceMotionInput::deactivate()
{
    if (acceleration_)
    {
        SDL_CloseSensor(acceleration_);
        acceleration_ = nullptr;
    }
    if (gyro_)
    {
        SDL_CloseSensor(gyro_);
        gyro_ = nullptr;
    }
    motion_.deviceInfo().hasAccel = false;
    motion_.deviceInfo().hasGyro = false;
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

void DeviceMotionInput::followScreen()
{
#ifdef __ANDROID__
    // Sensor axes are fixed to the device while the system may turn the picture on large screens.
    const auto display = SDL_GetPrimaryDisplay();
    const int turns = screenQuarterTurns(SDL_GetNaturalDisplayOrientation(display),
                                         SDL_GetCurrentDisplayOrientation(display));
    if (turns == screenTurns_)
        return;
    motion_.rotateScreen((turns - screenTurns_) & 3);
    screenTurns_ = turns;
#endif
}

void DeviceMotionInput::onEvent(const SDL_Event& event)
{
    if (event.type != SDL_EVENT_SENSOR_UPDATE)
    {
        return;
    }
    const Vec3 values =
        screenAxes({event.sensor.data[0], event.sensor.data[1], event.sensor.data[2]}, screenTurns_);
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
    followScreen();
    InputFrame frame;
    frame.source = source();
    frame.builtInMotion = true;
    motion_.update(update.deltaSeconds, SDL_GetTicksNS());
    motion_.applyMotion(frame, update.maxAngleDegrees);
    return frame;
}

void DeviceMotionInput::discardPending()
{
    motion_.discardPending();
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
