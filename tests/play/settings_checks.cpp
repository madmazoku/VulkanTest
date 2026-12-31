#include "generator/random_level.h"
#include "level/board_error.h"
#include "play_checks.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <glm/geometric.hpp>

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
    expectEqual(glm::length(board.frame().ball.velocity), 0,
                "The ball must come to rest on the measuring lane");
    return {travelTicks, board.frame().ball.position.x - coastStart};
}
} // namespace

void physicsSettingsChecks()
{
    LevelDefinition lane;
    lane.layout.halfSize = {8, 5};
    lane.layout.spawn = {-5, 0};
    const auto defaults = lane.physics;
    BoardSimulation board(lane);
    board.step({{1, 0}, 1.9f});
    expectEqual(board.frame().ball.velocity.x, 0, "The default ball must stay put at 1.9 degrees");
    board.step({{1, 0}, 2.1f});
    expect(board.frame().ball.velocity.x > 0, "The default ball must roll at 2.1 degrees");

    board.reset(lane);
    const auto reference = measureRolling(board);
    expectNear({{reference.travelTicks * BoardSimulation::stepSeconds, 1.35f, .015},
                {reference.coastDistance, 2.964f, .03}},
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
    std::printf("Physics baseline (10 deg, 0.75 m): %.3f s, coast %.3f m\n",
                reference.travelTicks * BoardSimulation::stepSeconds, reference.coastDistance);

    LevelDefinition nearHole;
    nearHole.layout.spawn = {-1.38f, 0};
    nearHole.layout.areas.push_back(circularPit({0, 0}, .9f));
    settings = nearHole.physics;
    settings.terrain.relief = TerrainSettings::maxRelief;
    // Walls high enough for a hop on level ground, but not on this one.
    const float level = BoardMesh(nearHole).wallClearance(),
                hilly = BoardMesh(nearHole.layout, settings.terrain).wallClearance();
    nearHole.layout.wallHeight += 2.5f * ballRadius - .5f * (level + hilly);
    board.reset(nearHole);
    steps(board, 12, {-1, 0});
    const auto before = board.frame();
    try
    {
        board.restartWithPhysics(settings);
        expect(false, "The walls must clear the actual terrain and a hop");
    }
    catch (const BoardError&)
    {
        expect(board.level() == nearHole && board.frame().ball.position == before.ball.position &&
                   board.frame().tick == before.tick,
               "A rejected edit must retain the active level and run");
    }
    settings = nearHole.physics;
    settings.ball.mass = .2f;
    board.restartWithPhysics(settings);
    expect(board.level().layout.spawn == nearHole.layout.spawn && board.frame().tick == 0 &&
               board.level().physics.ball.mass == settings.ball.mass,
           "Applying a valid edit restarts the same layout with the edited mass");
    for (std::uint32_t seed = 0; seed < 16; ++seed)
    {
        board.reset(makeRandomLevel(seed, settings));
        expectEqual(board.level().physics.ball.mass, settings.ball.mass, "New layouts retain the settings");
        const auto randomizedStart = startPlace(board.level().layout).center;
        board.restartWithPhysics(defaults);
        expect(startPlace(board.level().layout).center == randomizedStart &&
                   board.level().physics.ball.mass == defaults.ball.mass,
               "Applying the defaults keeps the random layout");
    }
}
} // namespace vt::checks
