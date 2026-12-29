#include "input/motion.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace vt
{
namespace
{
constexpr float standardGravity = 9.80665f;
// Shoves below the first value are noise and count in full from the second (m/s^2).
constexpr float shoveNoise = .18f, fullShove = .45f;

bool finite(const Vec3& value)
{
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}
bool normalized(const Vec3& candidate, Vec3& result)
{
    const float length = glm::length(candidate);
    if (!finite(candidate) || !std::isfinite(length) || length < 1e-6f)
        return false;
    result = candidate / length;
    return true;
}
} // namespace

Vec3 screenAxes(const Vec3& device, int quarterTurns)
{
    switch (quarterTurns & 3)
    {
    case 1:
        return {-device.y, device.x, device.z};
    case 2:
        return {-device.x, -device.y, device.z};
    case 3:
        return {device.y, -device.x, device.z};
    default:
        return device;
    }
}

void MotionEstimator::rotateScreen(int quarterTurns)
{
    gravity_ = screenAxes(gravity_, quarterTurns);
}

void MotionEstimator::reset()
{
    *this = MotionEstimator{};
}

void MotionEstimator::loseGravity()
{
    ready_ = false;
}

void MotionEstimator::update(const Vec3& acceleration, const Vec3& gyro, bool hasAccel, bool hasGyro,
                             float deltaSeconds)
{
    if (!std::isfinite(deltaSeconds))
        return;
    deltaSeconds = std::clamp(deltaSeconds, 0.0f, 0.05f);
    const float magnitude = glm::length(acceleration);
    const bool usable = hasAccel && finite(acceleration) && std::isfinite(magnitude) && magnitude > 1.0f;
    const bool gravityReference = usable && std::abs(magnitude - standardGravity) < 2.0f;
    if (!ready_)
    {
        if (!gravityReference)
        {
            return;
        }
        if (!normalized(acceleration, gravity_))
            return;
        ready_ = true;
        if (!calibrated_)
            calibrate();
        return;
    }

    // A stationary world vector rotates oppositely to the device angular velocity.
    if (hasGyro && finite(gyro))
    {
        normalized(gravity_ - glm::cross(gyro, gravity_) * deltaSeconds, gravity_);
    }

    // Reject strong translations: accelerometer is a gravity reference near 1 g.
    if (gravityReference)
    {
        const Vec3 measured = glm::normalize(acceleration);
        const float blend = 1 - std::exp(-deltaSeconds / (hasGyro ? 0.65f : 0.12f));
        normalized(glm::mix(gravity_, measured, blend), gravity_);
    }
}

void MotionEstimator::calibrate()
{
    if (!ready_)
    {
        return;
    }
    calibrated_ = true;
    neutral_ = gravity_;
    // Project device X onto neutral plane: works with a flat phone and a held pad.
    Vec3 axis{1, 0, 0};
    if (std::abs(glm::dot(axis, neutral_)) > 0.9f)
    {
        axis = {0, 1, 0};
    }
    right_ = glm::normalize(axis - neutral_ * glm::dot(axis, neutral_));
    up_ = glm::normalize(glm::cross(neutral_, right_));
}

Angles MotionEstimator::tilt() const
{
    if (!ready_)
    {
        return {};
    }
    const float normal = glm::dot(gravity_, neutral_);
    return {std::atan2(-glm::dot(gravity_, right_), normal), std::atan2(-glm::dot(gravity_, up_), normal)};
}

Vec3 MotionEstimator::linearAcceleration(Vec3 reading) const
{
    // SDL reports +1 g at rest. The residual is the acceleration of the device in its own axes.
    const Vec3 delta = reading - standardGravity * gravity_;
    const float strength = glm::length(delta);
    if (!ready_ || !std::isfinite(strength) || strength <= shoveNoise)
        return {};
    const float gain = glm::smoothstep(shoveNoise, fullShove, strength);
    // Use the same calibrated board axes as tilt. A level pad often measures +g on Y,
    // while a face-up phone measures it on Z.
    const Vec3 board{glm::dot(delta, right_), glm::dot(delta, up_), glm::dot(delta, neutral_)};
    return board * (gain * std::min(1.f, 2.f * standardGravity / strength));
}

float stickAxis(float value, float deadzone)
{
    if (!std::isfinite(value))
        return 0;
    deadzone = std::isfinite(deadzone) ? std::clamp(deadzone, 0.0f, 0.99f) : 0.12f;
    value = std::clamp(value, -1.0f, 1.0f);
    return std::abs(value) <= deadzone ? 0.0f
                                       : std::copysign((std::abs(value) - deadzone) / (1 - deadzone), value);
}

} // namespace vt
