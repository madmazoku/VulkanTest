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

float GameSession::advance(const InputFrame& input, float maxAngleDegrees, float seconds, bool acceptLift)
{
    if (!acceptLift || !input.available || input.pressed(Action::Calibrate))
        pendingLift_ = 0;
    else if (input.pressed(Action::Hop))
        pendingLift_ = simulation_.hopSpeed();
    else
        pendingLift_ = std::max(pendingLift_, input.liftSpeed);

    const glm::vec2 tilt = input.available ? glm::vec2(input.tiltX, input.tiltY) : glm::vec2(0);
    float impactImpulse = 0;
    accumulator_ += seconds;
    while (accumulator_ >= BoardSimulation::stepSeconds)
    {
        previous_ = simulation_.frame();
        const float liftSpeed = std::exchange(pendingLift_, 0.f);
        impactImpulse = std::max(impactImpulse,
                                 simulation_.step(tilt, maxAngleDegrees, input.boardAcceleration, liftSpeed));
        accumulator_ -= BoardSimulation::stepSeconds;
    }
    return impactImpulse;
}

void GameSession::step(glm::vec2 tilt, float maxAngleDegrees, float liftSpeed)
{
    simulation_.step(tilt, maxAngleDegrees, {}, liftSpeed);
}

void GameSession::hold()
{
    dropPendingInput();
    previous_ = simulation_.frame();
}

void GameSession::dropPendingInput()
{
    accumulator_ = 0;
    pendingLift_ = 0;
}

void GameSession::restart()
{
    simulation_.reset(simulation_.level());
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
    fog_.restart();
    hold();
}

void GameSession::show(const LevelDefinition& level, bool wallsBlockView)
{
    simulation_.reset(level);
    fog_.restart();
    drawing_ = BoardDrawing(simulation_.mesh());
    visibility_ =
        wallsBlockView ? VisibilitySystem(*simulation_.mesh()) : VisibilitySystem(level.halfSize, {});
    previous_ = simulation_.frame();
}

WorldFrame GameSession::interpolated() const
{
    WorldFrame visible = simulation_.frame();
    const float alpha = static_cast<float>(accumulator_ / BoardSimulation::stepSeconds);
    if (previous_.respawns == visible.respawns)
    {
        visible.ball.position = glm::mix(previous_.ball.position, visible.ball.position, alpha);
        visible.riseAboveSupport = glm::mix(previous_.riseAboveSupport, visible.riseAboveSupport, alpha);
        visible.ball.orientation = glm::slerp(previous_.ball.orientation, visible.ball.orientation, alpha);
    }
    visible.tiltRadians = glm::mix(previous_.tiltRadians, visible.tiltRadians, alpha);
    return visible;
}
} // namespace vt
