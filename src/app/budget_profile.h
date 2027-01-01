#pragma once

#include "render/gpu_times.h"
#include "view/camera.h"
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace vt
{
class GameSession;

// The fixed route of --profile-budget through one maze: four views, each held for the same number of frames.
// It depends only on the frame number, so two builds can be compared. See docs/frame-budget.md.
class BudgetProfile
{
  public:
    // The poses of the views and of the renderer checks belong to the walls of this maze. Seed 913 drew them
    // in its second attempt, before pits of any shape made the first one succeed.
    static constexpr std::uint32_t seed = 913u + 0x9e3779b9u;
    static constexpr unsigned framesPerView = 240;

    static unsigned viewCount();
    unsigned frame() const
    {
        return frame_;
    }
    bool finished() const
    {
        return frame_ >= viewCount() * framesPerView;
    }
    // Rolls the ball by itself, so that the grass gets a trail.
    void simulate(GameSession& session) const;
    void pose(WorldFrame& visible, BoardView& view, const GameSession& session) const;
    // Moves on to the next frame.
    void presented(std::uint64_t nowNs);
    void add(std::span<const GpuTimes> times);
    // One line per view and one for all of them. The start and the end of a view are left out.
    std::vector<std::string> report() const;

  private:
    struct Interval
    {
        unsigned frame;
        float milliseconds;
    };
    std::string line(const std::string& name, unsigned firstView, unsigned endView) const;

    unsigned frame_ = 0;
    std::uint64_t lastPresentNs_ = 0;
    std::vector<Interval> intervals_;
    std::vector<GpuTimes> gpu_;
};
} // namespace vt
