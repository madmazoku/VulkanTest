#include "motion_state.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace vt
{
namespace
{
constexpr std::uint64_t maxSampleAgeNs = 500'000'000;
}

void MotionState::Samples::add(const Vec3& value, std::uint64_t timestampNs)
{
    const auto lastValid = std::max(pendingTimestamp, heldTimestamp);
    if (!timestampNs || timestampNs < lastValid || !std::isfinite(value.x) || !std::isfinite(value.y) ||
        !std::isfinite(value.z))
        return;
    if (count && timestampNs - pendingTimestamp >= maxSampleAgeNs)
        discard();
    sum += glm::dvec3(value);
    ++count;
    pendingTimestamp = timestampNs;
}

void MotionState::Samples::consume(Vec3& heldValue)
{
    if (count == 0)
        return;
    heldValue = Vec3(sum / double(count));
    heldTimestamp = pendingTimestamp;
    discard();
}

void MotionState::Samples::discard()
{
    sum = glm::dvec3(0);
    count = 0;
    pendingTimestamp = 0;
}

void MotionState::acceleration(const Vec3& value, std::uint64_t timestampNs)
{
    acceleration_.add(value, timestampNs);
    ++diagnostics_.accelSamples;
}

void MotionState::angularVelocity(const Vec3& value, std::uint64_t timestampNs)
{
    gyro_.add(value, timestampNs);
    ++diagnostics_.gyroSamples;
}

void MotionState::update(float deltaSeconds, std::uint64_t nowNs)
{
    acceleration_.consume(diagnostics_.acceleration);
    gyro_.consume(diagnostics_.angularVelocity);
    const auto elapsed = [nowNs](std::uint64_t timestamp)
    { return nowNs >= timestamp ? nowNs - timestamp : 0; };
    const auto age = [&](std::uint64_t timestamp)
    { return timestamp ? float(elapsed(timestamp)) * 1e-9f : -1.f; };
    const auto fresh = [&](std::uint64_t timestamp)
    { return timestamp && elapsed(timestamp) < maxSampleAgeNs; };
    diagnostics_.accelAgeSeconds = age(acceleration_.heldTimestamp);
    diagnostics_.gyroAgeSeconds = age(gyro_.heldTimestamp);
    const bool freshAcceleration = fresh(acceleration_.heldTimestamp);
    const bool freshGyro = fresh(gyro_.heldTimestamp);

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
    acceleration_.discard();
    gyro_.discard();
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
