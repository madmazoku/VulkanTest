#pragma once

#include "board/mesh.h"
#include "level/altar.h"
#include "level/builtin_levels.h"
#include "play/hold_trigger.h"
#include "play/run_events.h"
#include "play/world_frame.h"
#include <memory>
#include <vector>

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
    static constexpr unsigned lossPresentationTicks = 72; // From reaching the lava to the respawn.

    explicit BoardSimulation(LevelDefinition level = makePrototypeLevel());
    void reset(LevelDefinition level);
    void restartWithPhysics(const PhysicsSettings& settings);
    float hopSpeed() const;
    // Returns how the world reacted: moments that frame() alone does not show.
    // Player input is a cause, not an event, and arrives in StepInput.
    StepEvents step(const StepInput& input);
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
    // An object that the ball activates by staying in its zone.
    struct HeldObject
    {
        std::shared_ptr<const BoardObject> object;
        HoldZone zone;
        HoldTrigger trigger;
        std::optional<std::size_t> checkpoint; // Its number, for a checkpoint.
    };

    void spawnBall(glm::vec2 spawn);
    void updateRunStart();
    void updateSupport();
    void detectLavaContact(glm::vec3 previous, StepEvents& events);
    // True when the lost ball has returned to the board.
    bool advanceFall(StepEvents& events);
    void updateObjects(StepEvents& events);
    // An active checkpoint is not charged again.
    bool canActivate(const HeldObject& held) const;
    void activate(const HeldObject& held, StepEvents& events);
    void captureCheckpoint(std::size_t index, glm::vec2 center, StepEvents& events);
    void finishRun(StepEvents& events);
    // Copies the progress of the triggers to the frame.
    void showHolds();

    LevelDefinition level_;
    std::shared_ptr<const BoardMesh> mesh_;
    WorldFrame frame_;
    float lastSupportZ_ = 0;
    StartPlace start_;
    glm::vec2 respawnPoint_{0}; // The start, then the last captured checkpoint.
    HoldZone goalZone_;         // Empty on a board without a goal.
    std::vector<HeldObject> heldObjects_;
    unsigned lossTicks_ = 0;
};

} // namespace vt
