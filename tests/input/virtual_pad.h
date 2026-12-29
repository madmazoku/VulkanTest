#pragma once
#include "input_checks.h"
#include <span>
namespace vt::checks
{
// Commands that SDL sent to a virtual gamepad.
struct SensorProbe
{
    bool enabled = false;
    bool rejectEnable = false;
    bool rejectRumble = false;
    int changes = 0;
    int pulses = 0;
    Uint16 high = 0;
    Uint16 low = 0;
};

inline constexpr SDL_VirtualJoystickSensorDesc motionSensors[] = {{SDL_SENSOR_ACCEL, 60},
                                                                  {SDL_SENSOR_GYRO, 60}};

// A gamepad attached for the lifetime of this object. SDL writes to the probe, so keep it non-const.
class VirtualPad
{
  public:
    explicit VirtualPad(std::span<const SDL_VirtualJoystickSensorDesc> sensors = {});
    ~VirtualPad();
    VirtualPad(const VirtualPad&) = delete;
    VirtualPad& operator=(const VirtualPad&) = delete;

    SensorProbe probe;
    SDL_JoystickID id = 0; // Zero when SDL refused the pad.
};
} // namespace vt::checks
