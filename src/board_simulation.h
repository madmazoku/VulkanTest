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
    static constexpr unsigned ticksPerSecond = boardTicksPerSecond;
    static constexpr float stepSeconds = 1.0f / ticksPerSecond;

    explicit BoardSimulation(LevelDefinition level = makePrototypeLevel());
    void reset(LevelDefinition level);
    void restartWithPhysics(const BoardPhysicsSettings& settings);
    float hopSpeed() const;
    // Returns the strongest collision impulse (N·s) for this step.
    float step(glm::vec2 tiltCommand, float maxAngleDegrees, glm::vec3 boardAcceleration = {},
               float liftSpeed = 0);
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
    void spawnBall(glm::vec2 spawn);
    void updateGoal();
    void updateCheckpoint();

    LevelDefinition level_;
    std::shared_ptr<const BoardMesh> mesh_;
    WorldFrame frame_;
    float lastSupportZ_ = 0;
    unsigned settledTicks_ = 0;
    unsigned checkpointTicks_ = 0;
    unsigned lossTicks_ = 0;
};

} // namespace vt
