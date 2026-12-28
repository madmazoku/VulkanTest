#include "app/game_session.h"
#include <algorithm>
#include <glm/common.hpp>
#include <glm/gtc/quaternion.hpp>
#include <utility>

namespace vt
{
GameSession::GameSession(LevelDefinition level)
    : simulation_(std::move(level)), visibility_(*simulation_.mesh()), drawing_(simulation_.mesh()),
      previous_(simulation_.frame())
{
}

StepEvents GameSession::advance(const InputFrame& input, float maxAngleDegrees, float seconds,
                                bool acceptLift)
{
    if (!acceptLift || !input.available || input.pressed(Action::Calibrate))
        pendingLift_ = 0;
    else if (input.pressed(Action::Hop))
        pendingLift_ = simulation_.hopSpeed();
    else
        pendingLift_ = std::max(pendingLift_, input.liftSpeed);

    const glm::vec2 tilt = input.available ? glm::vec2(input.tiltX, input.tiltY) : glm::vec2(0);
    StepEvents events;
    accumulator_ += seconds;
    while (accumulator_ >= BoardSimulation::stepSeconds)
    {
        previous_ = PreviousPose(simulation_.frame());
        const float liftSpeed = std::exchange(pendingLift_, 0.f);
        const StepInput command{tilt, maxAngleDegrees, input.boardAcceleration, liftSpeed};
        events.append(simulation_.step(command));
        accumulator_ -= BoardSimulation::stepSeconds;
    }
    return events;
}

StepEvents GameSession::step(const StepInput& input)
{
    return simulation_.step(input);
}

void GameSession::hold()
{
    dropPendingInput();
    previous_ = PreviousPose(simulation_.frame());
}

void GameSession::dropPendingInput()
{
    accumulator_ = 0;
    pendingLift_ = 0;
}

void GameSession::restart(FogReset fog)
{
    simulation_.reset(simulation_.level());
    ++attempt_;
    if (fog == FogReset::Clear)
        fog_.restart();
    hold();
}

void GameSession::adopt(LoadedBoard next)
{
    // Build everything that can fail before replacing the active board.
    if (next.drawing)
    {
        visibility_ = VisibilitySystem(*next.simulation.mesh());
        drawing_ = std::move(*next.drawing);
    }
    simulation_ = std::move(next.simulation);
    ++attempt_;
    fog_.restart();
    hold();
}

void GameSession::show(const LevelDefinition& level, bool wallsBlockView)
{
    simulation_.reset(level);
    ++attempt_;
    fog_.restart();
    drawing_ = BoardDrawing(simulation_.mesh());
    visibility_ =
        wallsBlockView ? VisibilitySystem(*simulation_.mesh()) : VisibilitySystem(level.layout.halfSize, {});
    hold();
}

WorldFrame GameSession::interpolated() const
{
    WorldFrame visible = simulation_.frame();
    const float alpha = static_cast<float>(accumulator_ / BoardSimulation::stepSeconds);
    if (previous_.respawns == visible.respawns)
    {
        visible.ball.position = glm::mix(previous_.position, visible.ball.position, alpha);
        visible.riseAboveSupport = glm::mix(previous_.riseAboveSupport, visible.riseAboveSupport, alpha);
        visible.ball.orientation = glm::slerp(previous_.orientation, visible.ball.orientation, alpha);
    }
    visible.tiltRadians = glm::mix(previous_.tiltRadians, visible.tiltRadians, alpha);
    return visible;
}
} // namespace vt
