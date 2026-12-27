#include "input/motion_state.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace vt
{
namespace
{
constexpr std::uint64_t maxSampleAgeNs = 500'000'000;
}

bool MotionState::Samples::add(const Vec3& value, std::uint64_t timestampNs)
{
    const auto lastValid = std::max(pendingTimestamp, heldTimestamp);
    if (!timestampNs || timestampNs < lastValid || !std::isfinite(value.x) || !std::isfinite(value.y) ||
        !std::isfinite(value.z))
        return false;
    if (count && timestampNs - pendingTimestamp >= maxSampleAgeNs)
        discard();
    sum += glm::dvec3(value);
    ++count;
    pendingTimestamp = timestampNs;
    return true;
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
    ++diagnostics_.accelSamples;
    if (!acceleration_.add(value, timestampNs) || !estimator_.ready())
        return;

    // Keep the order of the push and brake even if SDL delivers both during one render frame.
    constexpr std::uint64_t maxGap = 60'000'000, maxStroke = 250'000'000;
    if (stroke_.start && (timestampNs - stroke_.last > maxGap || timestampNs - stroke_.start > maxStroke))
        stroke_ = {};
    const float z = estimator_.linearAcceleration(value).z;
    if (!stroke_.start)
    {
        if (z >= 1.5f)
            stroke_ = {timestampNs, timestampNs, z, 0};
        return;
    }
    const float seconds = float(timestampNs - stroke_.last) * 1.e-9f;
    const float upward = std::max(0.f, z);
    stroke_.speed += .5f * (stroke_.lastUpward + upward) * seconds;
    stroke_.lastUpward = upward;
    stroke_.last = timestampNs;
    if (z <= -1.2f)
    {
        // Map the hand's upward change in speed to the scale of the virtual ball.
        if (stroke_.speed >= .085f && timestampNs - stroke_.start >= 15'000'000)
        {
            pendingLift_ = 12.f * stroke_.speed;
            liftTime_ = timestampNs;
        }
        stroke_ = {};
    }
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

    if (elapsed(liftTime_) > 80'000'000)
        pendingLift_ = 0;
    if (!freshAcceleration)
    {
        stroke_ = {};
        pendingLift_ = 0;
        estimator_.loseGravity();
    }
    estimator_.update(diagnostics_.acceleration, diagnostics_.angularVelocity, freshAcceleration, freshGyro,
                      deltaSeconds);
    diagnostics_.ready = freshAcceleration && estimator_.ready();
    diagnostics_.tilt = estimator_.tilt();
}

void MotionState::calibrate()
{
    stroke_ = {};
    pendingLift_ = 0;
    acceleration_.discard();
    gyro_.discard();
    estimator_.calibrate();
    diagnostics_.tilt = {};
}

void MotionState::rotateScreen(int quarterTurns)
{
    for (auto* samples : {&acceleration_, &gyro_})
        samples->sum = glm::dvec3(screenAxes(Vec3(samples->sum), quarterTurns));
    diagnostics_.acceleration = screenAxes(diagnostics_.acceleration, quarterTurns);
    diagnostics_.angularVelocity = screenAxes(diagnostics_.angularVelocity, quarterTurns);
    estimator_.rotateScreen(quarterTurns);
}

void MotionState::reset()
{
    *this = MotionState{};
}

void MotionState::applyMotion(InputFrame& frame, float maxAngleDegrees)
{
    applyMotionTilt(frame, diagnostics_, maxAngleDegrees);
    const float lift = std::exchange(pendingLift_, 0.f);
    frame.liftSpeed = frame.available ? lift : 0.f;
    // Keep the last tilt longer than the last shove if the sensor stream pauses.
    frame.boardAcceleration = frame.available && diagnostics_.accelAgeSeconds <= .060f
                                  ? estimator_.linearAcceleration(diagnostics_.acceleration)
                                  : Vec3(0);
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
