#pragma once

#include "level/level_definition.h"
#include <array>
#include <span>

namespace vt
{

struct FloorContact
{
    BoardMaterial material;
    float tangentialSpeed; // Speed along the supporting surface in metres per second.
    glm::vec2 point{0};    // Actual contact in board XY, offset from the ball centre on slopes.
};

// The recent path of the ball over materials that keep a trail.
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

    // Pass only contacts with materials that keep a trail.
    void update(std::uint64_t tick, const std::optional<FloorContact>& support,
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
