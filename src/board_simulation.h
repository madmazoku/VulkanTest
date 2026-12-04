#pragma once

#include "board_mesh.h"
#include <memory>

namespace vt
{

LevelDefinition makePrototypeLevel();
LevelDefinition makeRandomLevel(std::uint32_t seed, const BoardPhysicsSettings& settings = {});

class BoardSimulation
{
  public:
    static constexpr float stepSeconds = 1.0f / 120.0f;

    explicit BoardSimulation(LevelDefinition level = makePrototypeLevel());
    void reset(LevelDefinition level);
    void restartWithPhysics(const BoardPhysicsSettings& settings);
    void step(glm::vec2 tiltCommand, float maxAngleDegrees);
    const WorldFrame& frame() const
    {
        return frame_;
    }
    const LevelDefinition& level() const
    {
        return level_;
    }

    const std::shared_ptr<const BoardMesh>& mesh() const
    {
        return mesh_;
    }

  private:
    void roll(float seconds);
    void advanceSpin(float seconds);
    void moveAgainstWalls();
    void updateGoal();
    void updateFall();
    void updateCheckpoint();

    LevelDefinition level_;
    std::shared_ptr<const BoardMesh> mesh_;
    WorldFrame frame_;
    unsigned settledTicks_ = 0;
    unsigned fallTicks_ = 0;
    unsigned checkpointTicks_ = 0;
    float fallSpeed_ = 0;
    BoardHole fallingHole_{};
};

} // namespace vt
