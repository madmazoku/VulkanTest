#pragma once
#include <glm/vec3.hpp>
namespace vt
{
using Vec3 = glm::vec3;
struct Angles
{
    float right = 0, forward = 0;
}; // radians
// Convert device axes to screen axes. Quarter turns follow Android's Display.getRotation().
Vec3 screenAxes(const Vec3& device, int quarterTurns);

// Input-domain algorithm: gravity/gyro fusion and a user-defined neutral pose.
// Vector mathematics is provided by GLM.
class MotionEstimator
{
  public:
    void update(const Vec3& acceleration, const Vec3& gyro, bool hasAccel, bool hasGyro, float dt);
    void reset();
    // Wait for a new gravity sample but keep the calibrated neutral pose.
    void loseGravity();
    void calibrate();
    // The screen turned relative to the device. The neutral pose stays as the user sees it.
    void rotateScreen(int quarterTurns);
    [[nodiscard]] Angles tilt() const;
    [[nodiscard]] Vec3 linearAcceleration(Vec3 reading) const;
    [[nodiscard]] bool ready() const
    {
        return ready_;
    }

  private:
    Vec3 gravity_{0, 0, 1}, neutral_{0, 0, 1}, right_{1, 0, 0}, up_{0, 1, 0};
    bool ready_ = false, calibrated_ = false;
};
float stickAxis(float value, float deadzone = 0.12f);
} // namespace vt
