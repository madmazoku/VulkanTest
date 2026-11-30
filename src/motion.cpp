#include "motion.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace vt
{
namespace
{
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

void MotionEstimator::reset()
{
    *this = MotionEstimator{};
}

void MotionEstimator::update(const Vec3& acceleration, const Vec3& gyro, bool hasAccel, bool hasGyro,
                             float deltaSeconds)
{
    if (!std::isfinite(deltaSeconds))
        return;
    deltaSeconds = std::clamp(deltaSeconds, 0.0f, 0.05f);
    const float magnitude = glm::length(acceleration);
    const bool usable = hasAccel && finite(acceleration) && std::isfinite(magnitude) && magnitude > 1.0f;
    if (!ready_)
    {
        if (!usable)
        {
            return;
        }
        if (!normalized(acceleration, gravity_))
            return;
        ready_ = true;
        calibrate();
        return;
    }

    // A stationary world vector rotates oppositely to the device angular velocity.
    if (hasGyro && finite(gyro))
    {
        normalized(gravity_ - glm::cross(gyro, gravity_) * deltaSeconds, gravity_);
    }

    // Reject strong translations: accelerometer is a gravity reference near 1 g.
    if (usable && std::abs(magnitude - 9.80665f) < 2.0f)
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
