#include "motion.h"
#include <cmath>
#include <cstdio>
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
    f.calibrate();
    check(std::abs(f.tilt().right) < 1e-5f, "neutral recalibration");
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
    f.reset();
    f.update({}, {}, false, true, 0.01f);
    check(!f.ready(), "gyro alone cannot initialize tilt");
    std::printf("Input checks: %s\n", errors ? "FAILED" : "passed");
    return errors ? 1 : 0;
}
