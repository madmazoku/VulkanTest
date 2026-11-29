#include "motion.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace vt
{

void MotionEstimator::reset()
{
    *this = MotionEstimator{};
}

void MotionEstimator::update(const Vec3& acceleration, const Vec3& gyro, bool hasAccel, bool hasGyro,
                             float deltaSeconds)
{
    deltaSeconds = std::clamp(deltaSeconds, 0.0f, 0.05f);
    const float magnitude = glm::length(acceleration);
    const bool usable = hasAccel && magnitude > 1.0f;
    if (!ready_)
    {
        if (!usable)
        {
            return;
        }
        gravity_ = glm::normalize(acceleration);
        ready_ = true;
        calibrate();
        return;
    }

    // A stationary world vector rotates oppositely to the device angular velocity.
    if (hasGyro)
    {
        gravity_ = glm::normalize(gravity_ - glm::cross(gyro, gravity_) * deltaSeconds);
    }

    // Reject strong translations: accelerometer is a gravity reference near 1 g.
    if (usable && std::abs(magnitude - 9.80665f) < 2.0f)
    {
        const Vec3 measured = glm::normalize(acceleration);
        const float blend = 1 - std::exp(-deltaSeconds / (hasGyro ? 0.65f : 0.12f));
        gravity_ = glm::normalize(glm::mix(gravity_, measured, blend));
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
    value = std::clamp(value, -1.0f, 1.0f);
    return std::abs(value) <= deadzone ? 0.0f
                                       : std::copysign((std::abs(value) - deadzone) / (1 - deadzone), value);
}

} // namespace vt
