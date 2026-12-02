#pragma once

#include "board_world.h"

namespace vt
{

LevelDefinition makeRandomLevel(std::uint32_t seed);

class BoardSimulation
{
  public:
    static constexpr float stepSeconds = 1.0f / 120.0f;

    explicit BoardSimulation(LevelDefinition level = {});
    void reset(LevelDefinition level);
    void step(glm::vec2 tiltCommand, float maxAngleDegrees);
    const WorldFrame& frame() const
    {
        return frame_;
    }
    const LevelDefinition& level() const
    {
        return level_;
    }

  private:
    void roll(float seconds);
    void moveAgainstWalls();
    void updateGoal();

    LevelDefinition level_;
    WorldFrame frame_;
    unsigned settledTicks_ = 0;
};

} // namespace vt
