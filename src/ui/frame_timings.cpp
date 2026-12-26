#include "ui/frame_timings.h"
#include <algorithm>

namespace vt
{
void FrameTimings::reset()
{
    times_.clear();
    stats_ = {};
}

void FrameTimings::presented(std::uint64_t nowNs)
{
    constexpr std::uint64_t period = 500'000'000;
    constexpr std::uint64_t window = 10 * period;
    if (!times_.empty() && nowNs <= times_.back())
        return;
    if (times_.empty())
        lastReport_ = nowNs;
    times_.push_back(nowNs);
    if (nowNs - lastReport_ < period)
        return;
    lastReport_ = nowNs;

    // Reconstruct the same complete periods that triggered each report. Repartitioning
    // backwards can leave a short prefix in Avg that is absent from Min and Max.
    auto first = times_.begin();
    auto start = first;
    for (auto end = first + 1; end != times_.end(); ++end)
    {
        const auto elapsed = *end - *start;
        if (elapsed < period)
            continue;
        if (nowNs - *end >= window)
            first = end;
        else
        {
            stats_.fps = double(end - start) * 1.e9 / double(elapsed);
            if (start == first)
                stats_.minFps = stats_.maxFps = stats_.fps;
            stats_.minFps = std::min(stats_.minFps, stats_.fps);
            stats_.maxFps = std::max(stats_.maxFps, stats_.fps);
        }
        start = end;
    }
    times_.erase(times_.begin(), first);
    const auto count = times_.size() - 1;
    stats_.averageFps = double(count) * 1.e9 / double(nowNs - times_.front());
    intervals_.clear();
    for (std::size_t i = 1; i <= count; ++i)
        intervals_.push_back(times_[i] - times_[i - 1]);

    // Nearest-rank 95th percentile, including genuine long frames without the physics dt clamp.
    auto p95 = intervals_.begin() + (count - 1 - count / 20);
    std::nth_element(intervals_.begin(), p95, intervals_.end());
    stats_.p95Ms = double(*p95) * 1.e-6;
    stats_.worstMs = double(*std::max_element(p95, intervals_.end())) * 1.e-6;
}
} // namespace vt
