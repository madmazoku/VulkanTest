#include "frame_timings.h"
#include <cmath>
#include <cstdio>

namespace
{
bool near(double a, double b)
{
    return std::abs(a - b) < 1.e-5;
}
} // namespace

int main()
{
    int failures = 0;
    const auto check = [&](bool condition, const char* label)
    {
        if (!condition)
        {
            std::fprintf(stderr, "FAIL: %s\n", label);
            ++failures;
        }
    };
    vt::FrameTimings timings;
    std::uint64_t t = 0;
    timings.presented(t);
    timings.presented(t);
    const auto run = [&](int count, int milliseconds)
    {
        for (int i = 0; i < count; ++i)
            timings.presented(t += std::uint64_t(milliseconds) * 1'000'000);
    };
    const auto& stats = timings.stats();
    run(49, 10);
    check(stats.fps == 0, "Wait for a complete measurement period");
    run(1, 10);
    check(near(stats.fps, 100) && near(stats.p95Ms, 10), "Fast frames");
    run(25, 20);
    check(near(stats.fps, 50) && near(stats.averageFps, 75) && near(stats.minFps, 50) &&
              near(stats.maxFps, 100) && near(stats.p95Ms, 20),
          "Windowed FPS and frame time");
    run(225, 20);
    check(near(stats.maxFps, 50) && near(stats.averageFps, 50), "Five second window evicts old peaks");
    timings.reset();
    check(stats.fps == 0 && stats.worstMs == 0, "Reset on pause");
    timings.presented(t += 30'000'000'000);
    run(19, 20);
    run(1, 120);
    check(near(stats.averageFps, 40) && near(stats.p95Ms, 20) && near(stats.worstMs, 120),
          "Exclude pause, retain an unclamped hitch beyond P95");
    run(1, 6000);
    check(near(stats.fps, 1. / 6) && near(stats.p95Ms, 6000), "A stall longer than the window is measurable");
    run(250, 20);
    check(near(stats.averageFps, 50) && near(stats.worstMs, 20), "Recover after a long stall");
    timings.reset();
    timings.presented(t);
    run(5, 1);
    run(100, 10);
    check(near(stats.fps, 100) && near(stats.minFps, 100) && near(stats.maxFps, 55 / .505) &&
              near(stats.averageFps, 105 / 1.005),
          "A 505 ms first period contributes the same frames to average and extremes");
    run(450, 10);
    check(near(stats.minFps, 100) && near(stats.maxFps, 100) && near(stats.averageFps, 100),
          "Expire the complete first period when its end leaves the window");
    return failures ? 1 : 0;
}
