#pragma once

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
    // One strength per altar in LevelDefinition::altars() order. Negative values dim the altar.
    using Strengths = std::array<float, std::tuple_size_v<AltarSites>>;

    // Seconds follow BoardView::ambientSeconds. Moving back in time ends the running pulses.
    Strengths update(const WorldFrame& world, float seconds);
    void reset()
    {
        *this = {};
    }

  private:
    static constexpr float longAgo = -10;
    static constexpr std::size_t goalSite = 1, firstCheckpointSite = 2;

    std::optional<std::size_t> activeCheckpoint_;
    bool goalComplete_ = false;
    Strengths startSeconds_{longAgo, longAgo, longAgo, longAgo};
};
} // namespace vt
