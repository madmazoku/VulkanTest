#include "play_checks.h"
#include <glm/geometric.hpp>

namespace vt::checks
{
namespace
{
void captureEventChecks()
{
    LevelDefinition level;
    level.layout.halfSize = {4.5f, 5.5f};
    level.layout.spawn = {0, 2.5f};
    level.layout.objects = {std::make_shared<CheckpointAltar>(glm::vec2(2.4f, -3.4f)),
                            std::make_shared<CheckpointAltar>(glm::vec2(0, 0))};
    BoardSimulation board(level);
    StepEvents all;
    for (int tick = 0; tick < 600; ++tick)
    {
        const auto& ball = board.frame().ball;
        const glm::vec2 tilt = -1.8f * glm::vec2(ball.position) - .85f * glm::vec2(ball.velocity);
        const auto events = board.step({tilt, 25});
        all.append(events);
        events.each<CheckpointCaptured>(
            [&](const CheckpointCaptured& capture)
            {
                expect(capture.object == 1 && board.frame().respawnObject == 1,
                       "A capture names the checkpoint that has just become active");
            });
    }
    expect(all.count<CheckpointCaptured>() == 1 && !all.has<BallLost>() && !all.has<RunFinished>(),
           "Resting on an active checkpoint reports one capture");
}

void finishEventChecks()
{
    LevelDefinition level;
    level.layout.halfSize = {4.5f, 5.5f};
    level.layout.objects = {std::make_shared<GoalAltar>(glm::vec2(2, 3))};
    level.layout.spawn = {1.42f, 3};
    BoardSimulation board(level);
    StepEvents all;
    for (int tick = 0; tick < 1200; ++tick)
    {
        const auto events = board.step({});
        all.append(events);
        if (events.has<RunFinished>())
            expect(board.frame().finished, "The finish is reported on the final tick");
    }
    expectEqual(all.count<RunFinished>(), 1, "A completed run reports the finish once");
}

void landingEventChecks()
{
    LevelDefinition level;
    BoardSimulation board(level);
    StepEvents all;
    for (int tick = 0; tick < 30; ++tick)
        all.append(board.step({}));
    expect(!all.has<BallLanded>(), "A resting ball does not land");
    board.step({.liftSpeed = board.hopSpeed()});
    bool airborne = false, landed = false;
    for (int tick = 0; tick < 180 && !landed; ++tick)
    {
        airborne |= !board.frame().floorContact;
        const auto events = board.step({});
        landed = events.has<BallLanded>();
        if (landed)
        {
            expect(airborne && strongestImpact(events) > 0,
                   "A landing follows a flight and carries an impulse");
            events.each<BallImpact>(
                [](const BallImpact& impact)
                {
                    expect(impact.target.surface == BoardSurface::Floor &&
                               impact.target.owner.part == BoardPart::Terrain,
                           "A landing names the ground it hit");
                });
        }
    }
    expect(landed, "A hop ends with a landing");
}

void wallEventChecks()
{
    for (const bool added : {false, true})
    {
        LevelDefinition level;
        auto& materials = level.layout.materials;
        auto material = BoardMaterial::Border;
        if (added)
        {
            material = static_cast<BoardMaterial>(materials.size());
            materials.push_back(materialIn(materials, BoardMaterial::Border));
        }
        level.layout.frameMaterial = material;
        BoardSimulation board(level);
        StepEvents all;
        for (int tick = 0; tick < 600 && !all.has<BallImpact>(); ++tick)
            all.append(board.step({{1, 0}, 25}));
        expectEqual(all.count<BallImpact>(), 1, "A ball rolling across the board hits the frame");
        all.each<BallImpact>(
            [material](const BallImpact& impact)
            {
                expect(impact.target.surface == BoardSurface::Frame && impact.target.material == material &&
                           impact.target.owner.part == BoardPart::Wall,
                       "An impact names the wall and its selected material");
            });
    }
}

void lossEventChecks()
{
    auto level = makePrototypeLevel();
    // The same approach to the first pit as in lavaFallChecks().
    level.layout.areas.front() = circularPit({0, -4.75f}, .96f);
    BoardSimulation board(level);
    StepEvents all;
    for (int tick = 0; tick < 400 && !all.has<BallRespawned>(); ++tick)
    {
        const auto events = board.step({{1, 0}, 25});
        all.append(events);
        expect(!board.frame().fall || !events.has<BallImpact>(), "A lost ball reports no impacts");
        if (events.has<BallLost>())
            expect(board.frame().fall.has_value(), "A loss is reported as soon as the fall is confirmed");
    }
    expect(all.count<BallLost>() == 1 && all.count<BallRespawned>() == 1 && board.frame().losses == 1 &&
               board.frame().respawns == 1,
           "One fall reports one loss and one respawn");
}

// An event the simulation knows nothing about.
struct ButtonPressed : GameEvent
{
    explicit ButtonPressed(int number) : button(number) {}

    int button;
};

void containerChecks()
{
    StepEvents events;
    expect(strongestImpact(events) == 0 && !events.has<ButtonPressed>(), "A new container is empty");
    events.add(BallImpact(1));
    events.add(ButtonPressed(7));
    StepEvents later;
    later.add(BallImpact(2));
    later.add(BallImpact(.5f));
    later.add(ButtonPressed(3));
    events.append(later);

    int order = 0;
    events.each<ButtonPressed>([&](const ButtonPressed& press) { order = 10 * order + press.button; });
    expectEqual(order, 73, "Repeated events keep their order and data");
    expect(events.count<BallImpact>() == 3 && strongestImpact(events) == 2 && !events.has<BallLost>(),
           "Every reader finds only the events it asks for");

    expectEqual(events.count<GameEvent>(), 5, "A reader that knows no classes sees every event");
}
} // namespace

void stepEventChecks()
{
    captureEventChecks();
    finishEventChecks();
    landingEventChecks();
    wallEventChecks();
    lossEventChecks();
    containerChecks();
}
} // namespace vt::checks
