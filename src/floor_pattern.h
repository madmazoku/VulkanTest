#pragma once

#include "board_world.h"

namespace vt
{

// Positive samples select rough floor. The fragment shader interpolates the same lattice.
class FloorPattern
{
  public:
    static constexpr int side = 32;
    using Samples = std::array<float, side * side>;
    explicit FloorPattern(const LevelDefinition& level);
    bool roughAt(glm::vec2 position) const;
    const Samples& samples() const
    {
        return samples_;
    }

  private:
    glm::vec2 halfSize_;
    Samples samples_{};
};

} // namespace vt
