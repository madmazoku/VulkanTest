#pragma once

#include "input_frame.h"
#include <cstdint>

namespace vt
{

void applyMotionTilt(InputFrame& frame, const MotionDiagnostics& motion, float maxAngleDegrees);

// Sensor transport writes raw samples. This component owns only estimation/freshness.
class MotionState
{
  public:
    void acceleration(const Vec3& value, std::uint64_t timestampNs);
    void angularVelocity(const Vec3& value, std::uint64_t timestampNs);
    void update(float deltaSeconds, std::uint64_t nowNs);
    void calibrate();
    void reset();
    [[nodiscard]] const MotionDiagnostics& diagnostics() const
    {
        return diagnostics_;
    }
    MotionDiagnostics& deviceInfo()
    {
        return diagnostics_;
    }
    void applyTilt(InputFrame& frame, float maxAngleDegrees) const;

  private:
    MotionDiagnostics diagnostics_;
    MotionEstimator estimator_;
    std::uint64_t lastAcceleration_ = 0;
    std::uint64_t lastGyro_ = 0;
};

} // namespace vt
