#include "motion_state.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace vt
{

void MotionState::acceleration(const Vec3& value, std::uint64_t timestampNs)
{
    diagnostics_.acceleration = value;
    lastAcceleration_ = timestampNs;
    ++diagnostics_.accelSamples;
}

void MotionState::angularVelocity(const Vec3& value, std::uint64_t timestampNs)
{
    diagnostics_.angularVelocity = value;
    lastGyro_ = timestampNs;
    ++diagnostics_.gyroSamples;
}

void MotionState::update(float deltaSeconds, std::uint64_t nowNs)
{
    auto age = [nowNs](std::uint64_t timestamp)
    { return timestamp ? static_cast<float>(nowNs >= timestamp ? nowNs - timestamp : 0) * 1e-9f : -1.0f; };
    diagnostics_.accelAgeSeconds = age(lastAcceleration_);
    diagnostics_.gyroAgeSeconds = age(lastGyro_);
    const bool freshAcceleration = lastAcceleration_ && diagnostics_.accelAgeSeconds < 0.5f;
    const bool freshGyro = lastGyro_ && diagnostics_.gyroAgeSeconds < 0.5f;

    if (!freshAcceleration)
    {
        estimator_.reset();
    }
    estimator_.update(diagnostics_.acceleration, diagnostics_.angularVelocity, freshAcceleration, freshGyro,
                      deltaSeconds);
    diagnostics_.ready = freshAcceleration && estimator_.ready();
    diagnostics_.tilt = estimator_.tilt();
}

void MotionState::calibrate()
{
    estimator_.calibrate();
    diagnostics_.tilt = {};
}

void MotionState::reset()
{
    *this = MotionState{};
}

void MotionState::applyTilt(InputFrame& frame, float maxAngleDegrees) const
{
    applyMotionTilt(frame, diagnostics_, maxAngleDegrees);
}

void applyMotionTilt(InputFrame& frame, const MotionDiagnostics& motion, float maxAngleDegrees)
{
    frame.available = motion.ready;
    if (!std::isfinite(motion.tilt.right) || !std::isfinite(motion.tilt.forward))
        frame.available = false;
    if (!frame.available)
    {
        return;
    }
    frame.physicalTilt = motion.tilt;
    if (!std::isfinite(maxAngleDegrees))
        maxAngleDegrees = 25;
    const float range = std::max(maxAngleDegrees, 1.0f) * std::numbers::pi_v<float> / 180.0f;
    frame.tiltX = std::clamp(motion.tilt.right / range, -1.0f, 1.0f);
    frame.tiltY = std::clamp(motion.tilt.forward / range, -1.0f, 1.0f);
}

} // namespace vt
