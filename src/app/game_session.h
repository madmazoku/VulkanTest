#pragma once

#include "app/board_loader.h"
#include "input/input_frame.h"
#include "view/visibility.h"

namespace vt
{
enum class FogReset
{
    Clear,
    Keep
};

// One run on one board, together with everything derived from that board.
class GameSession
{
  public:
    explicit GameSession(LevelDefinition level);

    const BoardSimulation& simulation() const
    {
        return simulation_;
    }
    const LevelDefinition& level() const
    {
        return simulation_.level();
    }
    const BoardDrawing& drawing() const
    {
        return drawing_;
    }
    std::uint64_t attempt() const
    {
        return attempt_;
    }
    FogClock& fog()
    {
        return fog_;
    }

    // Runs the simulation steps that fit into the elapsed time and returns what happened.
    // Without acceptLift a queued jump is dropped.
    StepEvents advance(const InputFrame& input, float maxAngleDegrees, float seconds, bool acceptLift);
    // Scripted scenes step the simulation directly. Call hold() afterwards.
    StepEvents step(const StepInput& input);
    // Shows the current state without interpolation and forgets unused time and jumps.
    void hold();
    void dropPendingInput();

    // Starts the same board again. By default, explored memory is cleared for the new attempt.
    void restart(FogReset fog = FogReset::Clear);
    void adopt(LoadedBoard next);
    // Builds the level at once. Used by scripted scenes.
    void show(const LevelDefinition& level, bool wallsBlockView = true);

    // The state between the last two steps at the time of this frame.
    WorldFrame interpolated() const;
    VisibilityFrame look(glm::vec2 from)
    {
        return visibility_.update(from, fog_);
    }

  private:
    BoardSimulation simulation_;
    VisibilitySystem visibility_;
    BoardDrawing drawing_;
    FogClock fog_;
    struct PreviousPose
    {
        explicit PreviousPose(const WorldFrame& world)
            : position(world.ball.position), orientation(world.ball.orientation),
              riseAboveSupport(world.riseAboveSupport), tiltRadians(world.tiltRadians),
              respawns(world.respawns)
        {
        }
        glm::vec3 position;
        glm::quat orientation;
        float riseAboveSupport;
        glm::vec2 tiltRadians;
        std::uint32_t respawns;
    };
    PreviousPose previous_;
    std::uint64_t attempt_ = 0;
    double accumulator_ = 0; // Seconds not simulated yet.
    float pendingLift_ = 0;
};
} // namespace vt
