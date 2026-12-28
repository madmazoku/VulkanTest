#pragma once

#include "input/motion.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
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

using ActionFlags = std::array<bool, actionCount>;

// The complete consumer contract. No SDL types, physical buttons or platform checks.
struct InputFrame
{
    glm::vec2 tilt{0};   // Right and forward, each from -1 to +1.
    float zoomDelta = 0; // change this frame; positive = zoom in
    bool available = false;
    bool builtInMotion = false; // Active IMU belongs to the host chassis.
    Vec3 boardAcceleration{};   // Linear acceleration (m/s^2) in calibrated board axes: right, forward, up.
    float liftSpeed = 0;        // One-shot upward release speed (m/s) from a vertical flick.
    Angles physicalTilt{};      // Filtered angle relative to calibration, before gameplay sensitivity.
    std::uint32_t deviceId = 0;
    InputSource source = InputSource::Keyboard;
    // Buttons pressed since the previous frame. A button held across a focus change is not a new press.
    ActionFlags presses{};

    [[nodiscard]] bool pressed(Action action) const
    {
        return presses[actionIndex(action)];
    }
};

struct InputContext
{
    bool captureKeyboard = false;
    bool captureMouse = false;
    bool focused = true;
    bool allowMouseDrag = false; // An input-owned right drag can cross UI while wheel remains captured.
};

inline constexpr float minTiltDegrees = 5.f, maxTiltDegrees = 60.f, defaultTiltDegrees = 25.f;

struct InputUpdate
{
    float deltaSeconds = 0;
    float maxAngleDegrees = defaultTiltDegrees;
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

// The board follows the attitude of a held device.
constexpr bool usesMotion(InputSource source)
{
    return source == InputSource::DeviceMotion || source == InputSource::GamepadMotion;
}

} // namespace vt
