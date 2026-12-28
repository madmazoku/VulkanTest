#pragma once

#include "input/input_frame.h"
#include <cstdint>

namespace vt
{

void applyMotionTilt(InputFrame& frame, const MotionDiagnostics& motion, float maxAngleDegrees);

// Sensor transport writes raw samples. This component averages and estimates once per frame.
class MotionState
{
  public:
    void acceleration(const Vec3& value, std::uint64_t timestampNs);
    void angularVelocity(const Vec3& value, std::uint64_t timestampNs);
    void update(float deltaSeconds, std::uint64_t nowNs);
    void calibrate();
    void discardPending(); // Suspend game input, retaining the calibrated neutral pose.
    // Bring stored samples and the gravity estimate to the axes of a turned screen.
    void rotateScreen(int quarterTurns);
    void reset();
    [[nodiscard]] const MotionDiagnostics& diagnostics() const
    {
        return diagnostics_;
    }
    MotionDiagnostics& deviceInfo()
    {
        return diagnostics_;
    }
    void applyMotion(InputFrame& frame, float maxAngleDegrees);

  private:
    MotionDiagnostics diagnostics_;
    MotionEstimator estimator_;
    struct Samples
    {
        bool add(const Vec3& value, std::uint64_t timestampNs);
        void consume(Vec3& heldValue);
        void discard();

        glm::dvec3 sum{0};
        unsigned count = 0;
        std::uint64_t firstTimestamp = 0;
        std::uint64_t pendingTimestamp = 0;
        std::uint64_t heldTimestamp = 0;
    };

    struct LiftStroke
    {
        std::uint64_t start = 0, last = 0;
        float lastUpward = 0, speed = 0;
    } stroke_;
    float pendingLift_ = 0;
    std::uint64_t liftTime_ = 0;
    Samples acceleration_;
    Samples gyro_;
};

} // namespace vt
