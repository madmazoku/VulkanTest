#include "virtual_pad.h"

namespace vt::checks
{
namespace
{
bool SDLCALL recordRumble(void* userdata, Uint16 low, Uint16 high)
{
    auto& probe = *static_cast<SensorProbe*>(userdata);
    ++probe.pulses;
    probe.high = high;
    probe.low = low;
    return !probe.rejectRumble;
}
bool SDLCALL enableSensors(void* userdata, bool enabled)
{
    if (auto* probe = static_cast<SensorProbe*>(userdata))
    {
        if (enabled && probe->rejectEnable)
            return false;
        probe->enabled = enabled;
        ++probe->changes;
    }
    return true;
}
} // namespace

VirtualPad::VirtualPad(std::span<const SDL_VirtualJoystickSensorDesc> sensors)
{
    SDL_VirtualJoystickDesc description;
    SDL_INIT_INTERFACE(&description);
    description.userdata = &probe;
    description.Rumble = recordRumble;
    description.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    description.naxes = SDL_GAMEPAD_AXIS_COUNT;
    description.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    description.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
    description.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
    description.name = sensors.empty() ? "VulkanTest virtual stick" : "VulkanTest virtual IMU";
    if (!sensors.empty())
    {
        description.nsensors = static_cast<Uint16>(sensors.size());
        description.sensors = sensors.data();
        description.SetSensorsEnabled = enableSensors;
    }
    id = SDL_AttachVirtualJoystick(&description);
}

VirtualPad::~VirtualPad()
{
    if (id)
        SDL_DetachVirtualJoystick(id);
}
} // namespace vt::checks
