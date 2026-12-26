#pragma once

#include "input/motion.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace vt
{

enum class InputSource
{
    DeviceMotion,
    GamepadMotion,
    Stick,
    Mouse,
    Keyboard,
    Count
};
struct InputSelection
{
    InputSource source;
    std::uint32_t deviceId; // SDL instance ID for explicit controller choices; zero selects by kind.
    InputSelection(InputSource source, std::uint32_t deviceId = 0) : source(source), deviceId(deviceId) {}
    bool operator==(const InputSelection&) const = default;
};

struct InputOption
{
    InputSelection selection;
    std::string label;
};

enum class Action
{
    Settings,
    Calibrate,
    Hop,
    Quit,
    Count
};

constexpr std::size_t actionCount = static_cast<std::size_t>(Action::Count);
constexpr std::size_t actionIndex(Action action)
{
    return static_cast<std::size_t>(action);
}

struct ButtonState
{
    bool pressed = false;
    bool down = false;
    bool released = false;
};
using ActionStates = std::array<ButtonState, actionCount>;
using ActionFlags = std::array<bool, actionCount>;

// The complete consumer contract. No SDL types, physical buttons or platform checks.
struct InputFrame
{
    float tiltX = 0;     // [-1, +1], right
    float tiltY = 0;     // [-1, +1], forward
    float zoomDelta = 0; // change this frame; positive = zoom in
    bool available = false;
    bool builtInMotion = false; // Active IMU belongs to the host chassis.
    Vec3 boardAcceleration{};   // Linear acceleration (m/s^2) in calibrated board axes: right, forward, up.
    float liftSpeed = 0;        // One-shot upward release speed (board units/s) from a vertical flick.
    Angles physicalTilt{};      // Filtered angle relative to calibration, before gameplay sensitivity.
    std::uint32_t deviceId = 0;
    InputSource source = InputSource::Keyboard;
    ActionStates actions{};

    [[nodiscard]] bool pressed(Action action) const
    {
        return actions[actionIndex(action)].pressed;
    }
};

struct InputContext
{
    bool captureKeyboard = false;
    bool captureMouse = false;
    bool focused = true;
    bool allowMouseDrag = false; // An input-owned right drag can cross UI while wheel remains captured.
};

struct InputUpdate
{
    float deltaSeconds = 0;
    float maxAngleDegrees = 25;
    InputContext context{};
};

// Diagnostic data is separate from gameplay input.
struct MotionDiagnostics
{
    std::string name = "No device";
    Vec3 acceleration{};    // m/s^2, includes gravity
    Vec3 angularVelocity{}; // rad/s
    Angles tilt{};
    bool hasAccel = false;
    bool hasGyro = false;
    bool ready = false;
    unsigned accelSamples = 0;
    unsigned gyroSamples = 0;
    float accelAgeSeconds = -1;
    float gyroAgeSeconds = -1;
};

const char* sourceName(InputSource source);
// The board follows the attitude of a held device.
constexpr bool usesMotion(InputSource source)
{
    return source == InputSource::DeviceMotion || source == InputSource::GamepadMotion;
}

} // namespace vt
