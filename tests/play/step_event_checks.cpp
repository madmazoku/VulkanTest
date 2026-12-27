#include "play_checks.h"
#include <glm/geometric.hpp>
#include <vector>

namespace vt::checks
{
namespace
{
void captureEventChecks()
{
    LevelDefinition level;
    level.layout.spawn = {0, 2.5f};
    level.layout.objects = {std::make_shared<CheckpointAltar>(glm::vec2(2.5f, -3.5f)),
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
    expect(all.count<RunFinished>() == 1, "A completed run reports the finish once");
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
    BoardSimulation board((LevelDefinition()));
    StepEvents all;
    for (int tick = 0; tick < 600 && !all.has<BallImpact>(); ++tick)
        all.append(board.step({{1, 0}, 25}));
    expect(all.count<BallImpact>() == 1, "A ball rolling across the board hits the frame");
    all.each<BallImpact>(
        [](const BallImpact& impact)
        {
            expect(impact.target.surface == BoardSurface::Frame &&
                       impact.target.material == BoardMaterial::Border &&
                       impact.target.owner.part == BoardPart::Wall,
                   "An impact names the wall and its material");
        });
}

void lossEventChecks()
{
    auto level = makePrototypeLevel();
    level.layout.holes.front().center.y -= .25f; // The same approach to the first pit as in lavaFallChecks().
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
constexpr auto buttonPressedType = static_cast<EventType>(1000);
struct ButtonPressed : GameEvent
{
    explicit ButtonPressed(int number) : button(number) {}
    EventType type() const override
    {
        return buttonPressedType;
    }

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
    expect(order == 73, "Repeated events keep their order and data");
    expect(events.count<BallImpact>() == 3 && strongestImpact(events) == 2 && !events.has<BallLost>(),
           "Every reader finds only the events it asks for");

    std::vector<EventType> types;
    events.each<GameEvent>([&](const GameEvent& event) { types.push_back(event.type()); });
    expect(types == std::vector{EventType::BallImpact, buttonPressedType, EventType::BallImpact,
                                EventType::BallImpact, buttonPressedType},
           "A reader that knows no classes sees every event and its type");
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
