#pragma once

#include "play/world_frame.h"
#include "view/altar_sites.h"
#include <array>
#include <cstddef>
#include <optional>

namespace vt
{
// Brief flashes of the altars on completing the run or activating a checkpoint.
// Compares successive displayed frames, so posed scenes flash as well as played ones.
class AltarPulses
{
  public:
    // One strength per altar, indexed by gpu::startSite and the constants after it.
    // Negative values dim the altar.
    using Strengths = std::array<float, gpu::altarSiteCount>;

    // Seconds follow BoardView::ambientSeconds. Moving back in time ends the running pulses.
    Strengths update(const AltarLayout& altars, const WorldFrame& world, float seconds,
                     std::uint64_t attempt = 0);
    void reset()
    {
        *this = {};
    }

  private:
    std::optional<std::size_t> respawnObject_;
    bool finished_ = false;
    std::uint64_t attempt_ = 0;
    std::array<std::optional<float>, gpu::altarSiteCount> startSeconds_; // Of the latest pulse.
};
} // namespace vt
