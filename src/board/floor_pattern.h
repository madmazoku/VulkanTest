#pragma once

#include "level/level_definition.h"

namespace vt
{

// Positive samples select rough floor. The fragment shader interpolates the same lattice.
class FloorPattern
{
  public:
    static constexpr int side = gpu::floorPatternSide;
    using Samples = std::array<float, side * side>;
    explicit FloorPattern(const LevelDefinition& level);
    bool roughAt(glm::vec2 position) const;
    bool roughInBox(glm::vec2 low, glm::vec2 high) const;
    const Samples& samples() const
    {
        return samples_;
    }

  private:
    glm::vec2 halfSize_;
    Samples samples_{};
};

} // namespace vt
