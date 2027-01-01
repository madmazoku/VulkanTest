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
    level.layout.halfSize = {4.5f, 5.5f};
    level.layout.objects = {std::make_shared<GoalAltar>(glm::vec2(2, 3))};
    level.layout.spawn = {1.42f, 3};
    BoardSimulation board(level);
    steps(board, 1);
    expect(board.frame().ball.velocity.x > 0, "A slow ball rolls down the bowl toward its center");
    constexpr unsigned goalDurationTicks = 4 * BoardSimulation::ticksPerSecond / 10;
    unsigned settled = 0;
    for (int tick = 0; tick < 900 && !board.frame().finished; ++tick)
    {
        board.step({{}, 0});
        const auto& frame = board.frame();
        settled = frame.objects[0].hold > 0 ? settled + 1 : 0;
        expectNear({{frame.objects[0].hold, float(settled) / goalDurationTicks, 1e-6}},
                   "The finish ring must advance uniformly over 0.4 seconds of uninterrupted settling");
    }
    expect(settled == goalDurationTicks && board.frame().finished && board.frame().objects[0].hold == 1,
           "The goal must catch a slow ball after the full settling time");
    const auto completeTick = board.frame().tick;
    const auto completeRunTicks = board.frame().runTicks();
    steps(board, 100, {-1, 0});
    expectEqual(board.frame().tick, completeTick, "A completed board must stay settled");
    expectEqual(board.frame().runTicks(), completeRunTicks, "Victory freezes the run clock");
    expect(board.frame().tiltRadians.x < 0, "A completed board must keep following the tilt command");
}

void goalCrossingChecks()
{
    LevelDefinition level;
    level.layout.spawn = {-3.4f, 0};
    level.layout.objects = {std::make_shared<GoalAltar>(glm::vec2(1, 0))};
    const auto& goal = static_cast<const GoalAltar&>(*level.layout.objects[0]);
    BoardSimulation board(level);
    bool entered = false;
    bool passedThrough = false;
    for (int i = 0; i < 330; ++i)
    {
        board.step({{1, 0}, 55});
        entered |= glm::distance(glm::vec2(board.frame().ball.position), goal.seat().center) < goal.radius();
        passedThrough |= entered && !board.frame().objects[0].occupied && !board.frame().finished &&
                         board.frame().ball.position.x > goal.seat().center.x + goal.radius();
    }
    expect(passedThrough, "A fast ball must be able to cross the goal without being awarded a win");
}

void completedRunChecks()
{
    LevelDefinition level;
    level.layout.halfSize = {4.5f, 5.5f};
    level.layout.objects = {std::make_shared<StartAltar>(glm::vec2(-2.5f, -3.5f)),
                            std::make_shared<GoalAltar>(glm::vec2(2, 3))};
    BoardSimulation board(level);
    for (int i = 0; i < 1800 && !board.frame().finished; ++i)
        steerTo(board, level.layout.objects[1]->seat().center);
    expect(board.frame().finished,
           "A board must be completable from the start altar using ordinary tilt input");
    expect(board.frame().runStartTick && board.frame().runTicks() > 0,
           "A completed normal run retains its elapsed time");
    const auto finishedRunTicks = board.frame().runTicks();
    steps(board, 120);
    expectEqual(board.frame().runTicks(), finishedRunTicks, "A completed normal run keeps its result");
}

void cupEntryChecks()
{
    const auto level = makePrototypeLevel();
    const auto& goal = *firstOf<GoalAltar>(level.layout.objects);
    const BoardMesh mesh(level);
    for (float speed : {1.5f, 2.f})
    {
        const glm::vec2 approach = goal.seat().center - glm::vec2(goal.radius() + .12f, 0);
        BallState ball;
        ball.position = {approach, mesh.floorHeight(approach) + ballRadius};
        ball.velocity = {speed, 0, 0};
        ball.angularVelocity = {0, speed / ballRadius, 0};
        bool entered = false, exited = false;
        for (int tick = 0; tick < 840; ++tick)
        {
            advanceBall(mesh, level.physics.ball, ball, {0, 0, -9.81f}, BoardSimulation::stepSeconds);
            const float offset = glm::distance(glm::vec2(ball.position), goal.seat().center);
            entered |= offset < goal.radius();
            exited |= entered && offset > goal.radius();
            if (exited)
                break;
        }
        if (speed < 2.f)
            expect(entered && !exited &&
                       glm::distance(glm::vec2(ball.position), goal.seat().center) < .28f * goal.radius() &&
                       glm::length(ball.velocity) < .16f,
                   "The cup settles a moderate approach on a level board");
        else
            expect(exited && ball.position.x > goal.seat().center.x,
                   "A fast approach still exits across the far lip");
    }
}

void cupSeamChecks()
{
    const auto level = makePrototypeLevel();
    const auto& goal = *firstOf<GoalAltar>(level.layout.objects);
    const BoardMesh mesh(level);
    const glm::vec2 approach = goal.seat().center - glm::vec2(goal.radius() + .12f, 0);
    BallState ball;
    ball.position = {approach, ballRadius};
    ball.velocity = {2, 0, 0};
    ball.angularVelocity = {0, 2 / ballRadius, 0};

    bool crossedCenter = false, supported = false;
    int supportedSteps = 0;
    float seamImpulse = 0;
    for (int tick = 0; tick < 100 && !crossedCenter; ++tick)
    {
        const auto distance = glm::distance(glm::vec2(ball.position), goal.seat().center);
        const auto contacts =
            advanceBall(mesh, level.physics.ball, ball, {0, 0, -9.81f}, BoardSimulation::stepSeconds);
        if (distance < .65f * goal.radius() && supported)
        {
            ++supportedSteps;
            seamImpulse = std::max(seamImpulse, contacts.impactImpulse);
        }
        supported = contacts.floor.has_value();
        crossedCenter = ball.position.x >= goal.seat().center.x;
    }
    expect(crossedCenter && supportedSteps >= 4 && seamImpulse == 0,
           "A rolling ball crosses the supported cup faces without reporting an impact");
}
} // namespace vt::checks
