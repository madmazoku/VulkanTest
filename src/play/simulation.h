#pragma once

#include "board/mesh.h"
#include "level/builtin_levels.h"
#include "play/hold_trigger.h"
#include "play/world_frame.h"
#include <memory>

namespace vt
{

// What acts on the board and the ball during one simulation step.
struct StepInput
{
    glm::vec2 tilt{0}; // Direction and share of the maximum angle. Longer vectors are clamped to 1.
    float maxAngleDegrees = 0;
    glm::vec3 boardAcceleration{0}; // In board coordinates.
    float liftSpeed = 0;            // Launches a supported ball, up to hopSpeed().
};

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
    float step(const StepInput& input);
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
    void updateRunStart();
    void updateSupport();
    void detectLavaContact(glm::vec3 previous);
    // True when the lost ball has returned to the board.
    bool advanceFall();
    // An active checkpoint is not charged again.
    std::optional<std::size_t> checkpointUnderBall() const;
    void updateCheckpoint();
    void updateGoal();

    LevelDefinition level_;
    std::shared_ptr<const BoardMesh> mesh_;
    WorldFrame frame_;
    float lastSupportZ_ = 0;
    HoldTrigger goalTrigger_;
    HoldTrigger checkpointTrigger_;
    unsigned lossTicks_ = 0;
};

} // namespace vt
