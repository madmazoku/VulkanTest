#pragma once

#include <cstdint>
#include <vector>

namespace vt
{
struct FrameStats
{
    double fps = 0, averageFps = 0, minFps = 0, maxFps = 0;
    double p95Ms = 0, worstMs = 0;
};

// Feed monotonic timestamps of successive successful present requests during gameplay.
class FrameTimings
{
  public:
    void presented(std::uint64_t nowNs);
    void reset();
    const FrameStats& stats() const
    {
        return stats_;
    }

  private:
    FrameStats stats_;
    std::uint64_t lastReport_ = 0;
    std::vector<std::uint64_t> times_;
    std::vector<std::uint64_t> intervals_;
};
} // namespace vt
