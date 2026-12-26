#include "motion.h"
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <limits>
#include <numbers>
int main()
{
    int errors = 0;
    auto check = [&](bool ok, const char* name)
    {
        if (!ok)
        {
            std::fprintf(stderr, "FAIL: %s\n", name);
            ++errors;
        }
    };
    constexpr float g = 9.80665f, rad = std::numbers::pi_v<float> / 180;
    vt::MotionEstimator f;
    f.update({0, 0, g}, {}, true, false, 0.01f);
    check(f.ready() && std::abs(f.tilt().right) < 1e-5f, "flat neutral");
    for (int i = 0; i < 300; ++i)
        f.update({-g * std::sin(20 * rad), 0, g * std::cos(20 * rad)}, {}, true, false, 0.01f);
    check(std::abs(f.tilt().right - 20 * rad) < 0.001f, "known 20 degree tilt");
    const vt::Vec3 still{-g * std::sin(20 * rad), 0, g * std::cos(20 * rad)};
    check(f.linearAcceleration(still) == vt::Vec3(0), "holding a tilted phone adds no translation");
    const vt::Vec3 pulse{2, -3, -12};
    check(glm::length(f.linearAcceleration(still + pulse) - pulse) < .02f,
          "board translation retains direction and magnitude independently of tilt sensitivity");
    f.calibrate();
    check(std::abs(f.tilt().right) < 1e-5f, "neutral recalibration");
    const auto newUp = glm::normalize(still);
    check(glm::distance(f.linearAcceleration(still + newUp * 6.f), vt::Vec3(0, 0, 6)) < .02f,
          "recalibrating at an incline maps a vertical shove to board Z");
    f.reset();
    f.update({0, g, 0}, {}, true, true, 0.01f);
    for (int i = 0; i < 300; ++i)
        f.update({-g * std::sin(15 * rad), g * std::cos(15 * rad), 0}, {}, true, false, 0.01f);
    check(std::abs(f.tilt().right - 15 * rad) < 0.001f, "upright controller basis");
    auto before = f.tilt();
    f.update({40, 0, 0}, {}, true, false, 0.01f);
    check(std::abs(f.tilt().right - before.right) < 1e-5f, "translation rejection");
    check(vt::stickAxis(0.1f) == 0 && std::abs(vt::stickAxis(-1) + 1) < 1e-6f,
          "stick deadzone and endpoints");
    // Android ROTATION_90: device +X points up and device +Y points left on the screen.
    check(vt::screenAxes({1, 0, 5}, 1) == vt::Vec3(0, 1, 5) &&
              vt::screenAxes({0, 1, 5}, 1) == vt::Vec3(-1, 0, 5),
          "device axes follow a quarter turn of the screen");
    for (int turns = 0; turns < 4; ++turns)
        check(vt::screenAxes(vt::screenAxes({1, 2, 3}, turns), -turns) == vt::Vec3(1, 2, 3),
              "opposite screen turns cancel");
    // Hold the screen pitched by 40 degrees in portrait, then in landscape at the same pitch.
    const vt::Vec3 pitched{0, g * std::sin(40 * rad), g * std::cos(40 * rad)};
    f.reset();
    f.update(vt::screenAxes(pitched, 0), {}, true, false, 0.01f);
    f.rotateScreen(1);
    const vt::Vec3 turned{pitched.y, 0, pitched.z}; // Device axes after the physical turn.
    for (int i = 0; i < 300; ++i)
        f.update(vt::screenAxes(turned, 1), {}, true, false, 0.01f);
    check(std::abs(f.tilt().right) < .001f && std::abs(f.tilt().forward) < .001f,
          "turning a tablet keeps the calibrated viewing pitch");
    f.reset();
    f.update({}, {}, false, true, 0.01f);
    check(!f.ready(), "gyro alone cannot initialize tilt");
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float infinity = std::numeric_limits<float>::infinity();
    f.reset();
    f.update({infinity, 0, g}, {}, true, false, 0.01f);
    check(!f.ready(), "nonfinite acceleration cannot initialize orientation");
    f.update({0, 0, g}, {}, true, false, 0.01f);
    for (int i = 0; i < 100; ++i)
        f.update({}, {0, 1, 0}, false, true, 0.01f);
    check(std::abs(f.tilt().right - 1.0f) < 0.01f, "gyro integrates a known angular velocity");
    const auto validTilt = f.tilt();
    f.update({nan, 0, 0}, {nan, 0, 0}, true, true, 0.01f);
    f.update({0, 0, g}, {}, true, true, nan);
    f.update({0, 0, g}, {}, true, true, infinity);
    check(std::isfinite(f.tilt().right) && std::abs(f.tilt().right - validTilt.right) < 1e-5f,
          "invalid samples and time steps preserve the last valid estimate");
    f.update({}, {0, 1, 0}, false, true, 0.01f);
    check(f.tilt().right > validTilt.right, "valid samples still work after an invalid sample");
    f.reset();
    f.update({0, 0, g}, {}, true, false, 0.01f);
    for (int i = 0; i < 100; ++i)
        f.update({0, 0, -g}, {}, true, false, 0.05f);
    check(std::isfinite(f.tilt().right) && std::isfinite(f.tilt().forward),
          "opposite gravity remains finite");
    check(vt::stickAxis(0, -0.5f) == 0 && vt::stickAxis(1, 1) == 1 && vt::stickAxis(nan) == 0 &&
              std::isfinite(vt::stickAxis(0.5f, nan)),
          "invalid deadzones and stick values remain safe");
    std::printf("Input checks: %s\n", errors ? "FAILED" : "passed");
    return errors ? 1 : 0;
}
