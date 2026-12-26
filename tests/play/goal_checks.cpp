#include "play/ball_contacts.h"
#include "play_checks.h"
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace vt::checks
{
void goalSettlingChecks()
{
    LevelDefinition level;
    level.goalDepth = .6f * standardBallRadius;
    level.start = level.goal + glm::vec2(-.58f, 0);
    BoardSimulation board(level);
    steps(board, 1);
    expect(board.frame().ball.velocity.x > 0, "A slow ball rolls down the bowl toward its center");
    constexpr unsigned goalDurationTicks = 4 * BoardSimulation::ticksPerSecond / 10;
    unsigned settled = 0;
    for (int tick = 0; tick < 900 && board.frame().goal != GoalState::Complete; ++tick)
    {
        board.step({{}, 0});
        const auto& frame = board.frame();
        settled = frame.goalHold > 0 ? settled + 1 : 0;
        expect(std::abs(frame.goalHold - float(settled) / goalDurationTicks) < 1e-6f,
               "The finish ring must advance uniformly over 0.4 seconds of uninterrupted settling");
    }
    expect(settled == goalDurationTicks && board.frame().goal == GoalState::Complete &&
               board.frame().goalHold == 1,
           "The goal must catch a slow ball after the full settling time");
    const auto completeTick = board.frame().tick;
    const auto completeRunTicks = board.frame().runTicks();
    steps(board, 100, {-1, 0});
    expect(board.frame().tick == completeTick, "A completed board must stay settled");
    expect(board.frame().runTicks() == completeRunTicks, "Victory freezes the run clock");
    expect(board.frame().tiltRadians.x < 0, "A completed board must keep following the tilt command");
}

void goalCrossingChecks()
{
    LevelDefinition level;
    level.goalDepth = .6f * standardBallRadius;
    level.start = {-3.5f, 0};
    level.goal = {1, 0};
    BoardSimulation board(level);
    bool entered = false;
    bool passedThrough = false;
    for (int i = 0; i < 330; ++i)
    {
        board.step({{1, 0}, 55});
        entered |= glm::distance(glm::vec2(board.frame().ball.position), level.goal) < level.goalRadius;
        passedThrough |= entered && board.frame().goal == GoalState::Outside &&
                         board.frame().ball.position.x > level.goal.x + level.goalRadius;
    }
    expect(passedThrough, "A fast ball must be able to cross the goal without being awarded a win");
}

void completedRunChecks()
{
    LevelDefinition level;
    BoardSimulation board(level);
    for (int i = 0; i < 1500 && board.frame().goal != GoalState::Complete; ++i)
    {
        const auto& ball = board.frame().ball;
        const glm::vec2 offset = level.goal - glm::vec2(ball.position);
        const glm::vec2 steer = glm::clamp(0.40f * offset - 0.72f * glm::vec2(ball.velocity), -1.0f, 1.0f);
        board.step({steer, 25});
    }
    expect(board.frame().goal == GoalState::Complete,
           "The authored board must be completable from spawn using ordinary tilt input");
    expect(board.frame().runStartTick && board.frame().runTicks() > 0,
           "A completed normal run retains its elapsed time");
    const auto finishedRunTicks = board.frame().runTicks();
    steps(board, 120);
    expect(board.frame().runTicks() == finishedRunTicks, "A completed normal run keeps its result");
}

void cupEntryChecks()
{
    const auto level = makePrototypeLevel();
    const BoardMesh mesh(level);
    for (float speed : {1.5f, 2.f})
    {
        const glm::vec2 approach = level.goal - glm::vec2(level.goalRadius + .12f, 0);
        BallState ball;
        ball.position = {approach, mesh.floorHeight(approach) + level.ball.radius};
        ball.velocity = {speed, 0, 0};
        ball.angularVelocity = {0, speed / level.ball.radius, 0};
        bool entered = false, exited = false;
        for (int tick = 0; tick < 840; ++tick)
        {
            advanceBall(mesh, level, ball, {0, 0, -9.81f}, BoardSimulation::stepSeconds);
            const float offset = glm::distance(glm::vec2(ball.position), level.goal);
            entered |= offset < level.goalRadius;
            exited |= entered && offset > level.goalRadius;
            if (exited)
                break;
        }
        if (speed < 2.f)
            expect(entered && !exited &&
                       glm::distance(glm::vec2(ball.position), level.goal) < .28f * level.goalRadius &&
                       glm::length(ball.velocity) < .16f,
                   "The cup settles a moderate approach on a level board");
        else
            expect(exited && ball.position.x > level.goal.x,
                   "A fast approach still exits across the far lip");
    }
}

void cupSeamChecks()
{
    const auto level = makePrototypeLevel();
    const BoardMesh mesh(level);
    const glm::vec2 approach = level.goal - glm::vec2(level.goalRadius + .12f, 0);
    BallState ball;
    ball.position = {approach, level.ball.radius};
    ball.velocity = {2, 0, 0};
    ball.angularVelocity = {0, 2 / level.ball.radius, 0};

    bool crossedCenter = false, supported = false;
    int supportedSteps = 0;
    float seamImpulse = 0;
    for (int tick = 0; tick < 100 && !crossedCenter; ++tick)
    {
        const auto distance = glm::distance(glm::vec2(ball.position), level.goal);
        const auto contacts = advanceBall(mesh, level, ball, {0, 0, -9.81f}, BoardSimulation::stepSeconds);
        if (distance < .65f * level.goalRadius && supported)
        {
            ++supportedSteps;
            seamImpulse = std::max(seamImpulse, contacts.impactImpulse);
        }
        supported = contacts.floor.has_value();
        crossedCenter = ball.position.x >= level.goal.x;
    }
    expect(crossedCenter && supportedSteps >= 4 && seamImpulse == 0,
           "A rolling ball crosses the supported cup faces without reporting an impact");
}
} // namespace vt::checks
