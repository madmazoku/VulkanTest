#pragma once

#include "level/board_object.h"
#include "play/world_frame.h"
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
    Strengths update(const BoardObjects& objects, const WorldFrame& world, float seconds);
    void reset()
    {
        *this = {};
    }

  private:
    static constexpr float longAgo = -10;

    std::optional<std::size_t> respawnObject_;
    bool finished_ = false;
    Strengths startSeconds_{longAgo, longAgo, longAgo, longAgo};
};
} // namespace vt
