#include "play_checks.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <glm/geometric.hpp>
#include <stdexcept>

namespace vt::checks
{
namespace
{
struct RollMeasurement
{
    int travelTicks;
    float coastDistance;
};

RollMeasurement measureRolling(BoardSimulation& board)
{
    const float start = board.frame().ball.position.x;
    int travelTicks = 0;
    while (board.frame().ball.position.x - start < .75f && travelTicks < 600)
    {
        board.step({{1, 0}, 10});
        ++travelTicks;
    }
    expect(travelTicks < 600, "The ball must reach the measuring line at a 10 degree tilt");
    const float coastStart = board.frame().ball.position.x;
    steps(board, 1200);
    expect(glm::length(board.frame().ball.velocity) == 0, "The ball must come to rest on the measuring lane");
    return {travelTicks, board.frame().ball.position.x - coastStart};
}
} // namespace

void physicsSettingsChecks()
{
    LevelDefinition lane;
    lane.halfSize = {8, 5};
    lane.start = {-5, 0};
    lane.goal = {6, 3};
    lane.startRadius = .001f;
    const auto defaults = lane.physicsSettings();
    BoardSimulation board(lane);
    board.step({{1, 0}, 1.9f});
    expect(board.frame().ball.velocity.x == 0, "The default ball must stay put at 1.9 degrees");
    board.step({{1, 0}, 2.1f});
    expect(board.frame().ball.velocity.x > 0, "The default ball must roll at 2.1 degrees");

    board.reset(lane);
    const auto reference = measureRolling(board);
    expect(std::abs(reference.travelTicks * BoardSimulation::stepSeconds - 1.35f) < .015f &&
               std::abs(reference.coastDistance - 2.964f) < .03f,
           "The default material pair reproduces the measured 2A travel and coast");
    board.restartWithPhysics(defaults);
    const auto replay = measureRolling(board);
    expect(reference.travelTicks == replay.travelTicks && reference.coastDistance == replay.coastDistance,
           "Reapplying level defaults reproduces the same run");

    auto settings = defaults;
    settings.ball.mass *= 2;
    board.restartWithPhysics(settings);
    const auto heavier = measureRolling(board);
    expect(reference.travelTicks == heavier.travelTicks &&
               std::abs(reference.coastDistance - heavier.coastDistance) < 1e-4f,
           "Changing mass alone must not change the rolling baseline");

    settings = defaults;
    settings.ball.inertiaRatio = .4f;
    board.restartWithPhysics(settings);
    expect(measureRolling(board).travelTicks < reference.travelTicks,
           "Lower rotational inertia reduces the time to the measuring line");

    settings = defaults;
    settings.ball.material.rollingResistance = .08f;
    board.restartWithPhysics(settings);
    const auto rougher = measureRolling(board);
    expect(rougher.travelTicks > reference.travelTicks && rougher.coastDistance < reference.coastDistance,
           "More rolling resistance slows acceleration and shortens the coast");
    std::printf("Physics baseline (10 deg, 0.75 u): %.3f s, coast %.3f u\n",
                reference.travelTicks * BoardSimulation::stepSeconds, reference.coastDistance);

    LevelDefinition nearHole;
    nearHole.start = {-1.38f, 0};
    nearHole.holes.push_back({{0, 0}, .9f});
    board.reset(nearHole);
    steps(board, 12, {-1, 0});
    const auto before = board.frame();
    settings = nearHole.physicsSettings();
    settings.ball.radius = .6f;
    try
    {
        board.restartWithPhysics(settings);
        expect(false, "A radius overlapping the hole at spawn must be rejected");
    }
    catch (const std::invalid_argument&)
    {
        expect(board.level().ball.radius == nearHole.ball.radius &&
                   board.frame().ball.position == before.ball.position && board.frame().tick == before.tick,
               "A rejected edit must retain the active level and run");
    }
    settings.ball.radius = .2f;
    board.restartWithPhysics(settings);
    expect(board.level().start == nearHole.start && board.level().goal == nearHole.goal &&
               board.frame().tick == 0 && board.frame().ball.position.z == settings.ball.radius,
           "Applying a valid edit restarts the same layout with the edited radius");
    for (std::uint32_t seed = 0; seed < 16; ++seed)
    {
        board.reset(makeRandomLevel(seed, settings));
        expect(board.level().ball.radius == settings.ball.radius, "New layouts retain the settings");
        const auto randomizedStart = board.level().start;
        board.restartWithPhysics(defaults);
        expect(board.level().start == randomizedStart && board.level().ball.radius == defaults.ball.radius,
               "Level defaults still fit at a random spawn generated with a smaller ball");
    }
}
} // namespace vt::checks
