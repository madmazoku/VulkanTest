#pragma once

#include "level/level_definition.h"
#include <span>

namespace vt
{

struct FloorContact
{
    BoardMaterial material;
    float tangentialSpeed; // Speed along the supporting surface in board units per second.
    glm::vec2 point{0};    // Actual contact in board XY, offset from the ball centre on slopes.
};

class GrassTrail
{
  public:
    static constexpr unsigned lifetimeTicks = 3 * boardTicksPerSecond;
    static constexpr std::size_t capacity = gpu::trailCapacity;
    struct Sample
    {
        glm::vec2 point;
        std::uint64_t tick;
        bool start;
    };

    void update(std::uint64_t tick, float radius, const std::optional<FloorContact>& support,
                const std::optional<FloorContact>& landing = {});
    std::span<const Sample> samples() const
    {
        return {samples_.data(), count_};
    }

  private:
    std::array<Sample, capacity> samples_{};
    std::size_t count_ = 0;
    bool rolling_ = false;
};

} // namespace vt
