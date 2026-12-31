#include "app/game_session.h"
#include "app_checks.h"
#include "generator/random_level.h"
#include "level/board_error.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

namespace vt::checks
{
namespace
{
constexpr float step = BoardSimulation::stepSeconds;
constexpr float maxAngle = 25;

InputFrame levelInput()
{
    InputFrame input;
    input.available = true;
    return input;
}

InputFrame tiltedInput()
{
    auto input = levelInput();
    input.tilt.x = 1;
    return input;
}

InputFrame pressing(Action action)
{
    auto input = levelInput();
    input.presses[actionIndex(action)] = true;
    return input;
}

InputFrame flick(float speed)
{
    auto input = levelInput();
    input.liftSpeed = speed;
    return input;
}

const BallState& ball(const GameSession& session)
{
    return session.simulation().frame().ball;
}

std::uint64_t tick(const GameSession& session)
{
    return session.simulation().frame().tick;
}

glm::vec3 shownPosition(const GameSession& session)
{
    return session.interpolated().ball.position;
}

void stepTimingChecks()
{
    GameSession session(LevelDefinition{});
    session.advance(levelInput(), maxAngle, 2.5f * step, true);
    expectEqual(tick(session), 2, "A long frame runs every whole step that fits");
    session.advance(levelInput(), maxAngle, .75f * step, true);
    expectEqual(tick(session), 3, "The rest of a frame counts toward the next step");
    session.advance(levelInput(), maxAngle, .5f * step, true);
    expectEqual(tick(session), 3, "A short frame waits for a whole step");

    const auto tilt = [&] { return glm::length(session.simulation().frame().tiltRadians); };
    session.advance(tiltedInput(), maxAngle, step, true);
    expectNear({{tilt(), glm::radians(maxAngle)}}, "The input tilts the board");
    auto lostDevice = tiltedInput();
    lostDevice.available = false;
    session.advance(lostDevice, maxAngle, step, true);
    expectEqual(tilt(), 0, "An unavailable device levels the board");
}

void jumpChecks()
{
    const auto riseSpeed = [](GameSession& session)
    {
        session.advance(levelInput(), maxAngle, 1.1f * step, true);
        return ball(session).velocity.z;
    };
    const auto queued = [](const InputFrame& input)
    {
        GameSession session(LevelDefinition{});
        session.advance(input, maxAngle, .5f * step, true);
        return session;
    };

    auto session = queued(pressing(Action::Hop));
    expect(tick(session) == 0 && riseSpeed(session) > .9f * session.simulation().hopSpeed(),
           "A jump pressed between two steps waits for the next one");
    const auto events = session.advance(levelInput(), maxAngle, 3, true);
    expect(events.has<BallLanded>(), "The events of every step of a long frame are returned");
    expect(session.simulation().frame().riseAboveSupport < .01f, "One press makes one jump");

    auto flicked = queued(flick(2));
    flicked.advance(flick(1), maxAngle, .1f * step, true);
    const float speed = riseSpeed(flicked);
    expect(speed > 1.8f && speed <= 2, "The strongest flick before a step sets the speed of the jump");

    // Each frame is too short for a step, so only the queued jump can change.
    const auto dropped = [&](const InputFrame& input, bool acceptLift)
    {
        auto waiting = queued(pressing(Action::Hop));
        waiting.advance(input, maxAngle, .1f * step, acceptLift);
        return riseSpeed(waiting) < .1f;
    };
    expect(dropped(pressing(Action::Hop), false), "A frame that accepts no jumps drops the queued one");
    expect(dropped(InputFrame{}, true), "Losing the device drops the queued jump");
    expect(dropped(pressing(Action::Calibrate), true), "Calibration drops the queued jump");

    auto interrupted = queued(pressing(Action::Hop));
    interrupted.dropPendingInput();
    interrupted.advance(levelInput(), maxAngle, .75f * step, true);
    expectEqual(tick(interrupted), 0, "Dropping the input also forgets the unused time");
    expect(riseSpeed(interrupted) < .1f, "Dropping the input forgets the queued jump");

    auto paused = queued(pressing(Action::Hop));
    paused.hold();
    expect(riseSpeed(paused) < .1f, "Holding play between physics steps cannot carry a jump into resume");
}

void interpolationChecks()
{
    GameSession session(LevelDefinition{});
    session.advance(tiltedInput(), maxAngle, 60.25f * step, true);
    const WorldFrame before = session.simulation().frame();
    session.advance(levelInput(), maxAngle, step, true);
    const WorldFrame after = session.simulation().frame();
    const WorldFrame shown = session.interpolated();
    expect(glm::distance(before.ball.position, after.ball.position) > .005f,
           "The interpolation check needs a moving ball");
    expect(glm::distance(shown.ball.position, glm::mix(before.ball.position, after.ball.position, .25f)) <
               1e-4f,
           "The ball is shown between the last two steps");
    expect(glm::distance(shown.tiltRadians, .75f * before.tiltRadians) < 1e-4f,
           "The board is shown between the last two steps");

    session.hold();
    expect(shownPosition(session) == ball(session).position, "A held session shows the current state");
    session.advance(levelInput(), maxAngle, .9f * step, true);
    expectEqual(tick(session), after.tick, "A held session forgets the unused time");
}

void respawnChecks()
{
    LevelDefinition level;
    level.layout.areas = {circularPit({-.5f, -3.5f}, 1.f)};
    GameSession session(level);
    const glm::vec3 home = ball(session).position;
    session.advance(tiltedInput(), maxAngle, .5f * step, true);
    glm::vec3 last = home;
    for (int i = 0; i < 2000 && !session.simulation().frame().respawns; ++i)
    {
        last = ball(session).position;
        session.advance(tiltedInput(), maxAngle, step, true);
    }
    expect(session.simulation().frame().respawns == 1 && glm::distance(last, home) > 1,
           "The respawn check needs a ball lost in the pit");
    expect(shownPosition(session) == ball(session).position,
           "A respawned ball is not drawn on the way from the pit");
}

void restartChecks()
{
    GameSession session(LevelDefinition{});
    const auto mesh = session.simulation().mesh();
    const glm::vec3 home = ball(session).position;
    FogClock fog = session.fog();
    const auto attempt = session.attempt();
    session.advance(tiltedInput(), maxAngle, 60.5f * step, true);
    session.restart(FogReset::Keep);
    expect(tick(session) == 0 && shownPosition(session) == home, "A restart shows the ball at the start");
    expect(session.simulation().mesh() == mesh && session.drawing().mesh == mesh,
           "A restart keeps the board");
    expect(session.fog().sameAttempt(fog), "A restart can keep the explored area when requested");
    expect(session.attempt() != attempt, "A restart begins a new visual attempt even when fog is kept");
    fog = session.fog();
    session.advance(tiltedInput(), maxAngle, 10.5f * step, true);
    session.restart();
    expect(tick(session) == 0 && !session.fog().sameAttempt(fog),
           "A default restart clears the explored area for a new attempt");
}

std::vector<glm::vec2> visibleArea(GameSession& session)
{
    const auto polygon = session.look(startPlace(session.level().layout).center).polygon;
    return {polygon.begin(), polygon.end()};
}

// The visible area belongs to the board in play, not to the previous one.
bool seesOwnWalls(GameSession& session)
{
    VisibilitySystem expected(*session.simulation().mesh());
    return std::ranges::equal(visibleArea(session),
                              expected.update(startPlace(session.level().layout).center).polygon);
}

bool seesAllCorners(GameSession& session)
{
    const auto area = visibleArea(session);
    const auto sees = [&](glm::vec2 side)
    {
        const glm::vec2 corner = side * session.level().layout.halfSize;
        return std::ranges::any_of(area, [&](glm::vec2 p) { return glm::distance(p, corner) < .01f; });
    };
    return sees({-1, -1}) && sees({1, -1}) && sees({-1, 1}) && sees({1, 1});
}

void showChecks()
{
    GameSession session(LevelDefinition{});
    const auto mesh = session.simulation().mesh();
    const FogClock fog = session.fog();
    session.advance(tiltedInput(), maxAngle, 60.5f * step, true);

    const auto maze = makeRandomLevel(913);
    session.show(maze);
    expect(session.simulation().mesh() != mesh && session.drawing().mesh == session.simulation().mesh(),
           "A shown level replaces the board and its vertices");
    expect(shownPosition(session) == ball(session).position && !session.fog().sameAttempt(fog),
           "A shown level starts at rest and unexplored");
    expect(seesOwnWalls(session) && !seesAllCorners(session), "The walls of a shown level block the view");
    session.show(maze, false);
    expect(seesAllCorners(session), "A level can be shown without walls blocking the view");
}
} // namespace

void gameSessionChecks()
{
    stepTimingChecks();
    jumpChecks();
    interpolationChecks();
    respawnChecks();
    restartChecks();
    showChecks();
}

void boardLoadingChecks()
{
    GameSession session(LevelDefinition{});
    BoardLoader loader;
    expect(!loader.loading() && !loader.ready(), "A new loader has nothing to load or take");
    const auto firstMesh = session.simulation().mesh();
    session.advance(tiltedInput(), maxAngle, 60.5f * step, true);
    FogClock fog = session.fog();

    auto settings = session.level().physics;
    settings.ball.mass *= 2;
    loader.start(session.simulation(), settings);
    expect(loader.loading(), "Loading lasts until the board is taken");
    bool busy = false;
    try
    {
        loader.start(session.simulation(), settings);
    }
    catch (const std::logic_error&)
    {
        busy = true;
    }
    expect(busy, "An in-flight board cannot be replaced by a blocking future assignment");
    while (!loader.ready())
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    expect(loader.loading(), "A finished board waits to be taken");
    auto heavier = loader.take();
    expect(!loader.loading() && !heavier.presentation,
           "New physics on the same layout needs no new vertices");
    session.adopt(std::move(heavier));
    expect(session.level().physics.ball.mass == settings.ball.mass &&
               session.simulation().mesh() == firstMesh && session.drawing().mesh == firstMesh,
           "New physics keeps the board");
    expect(tick(session) == 0 && shownPosition(session) == ball(session).position &&
               !session.fog().sameAttempt(fog),
           "An adopted board starts at rest and unexplored");
    session.advance(levelInput(), maxAngle, .75f * step, true);
    expectEqual(tick(session), 0, "An adopted board forgets the unused time");

    fog = session.fog();
    loader.start(session.simulation(), settings, 913);
    auto maze = loader.take();
    expect(maze.presentation && maze.presentation->drawing().mesh == maze.simulation.mesh(),
           "A new layout brings its vertices");
    const auto oldAttempt = session.attempt();
    bool mismatched = false;
    try
    {
        session.adopt({maze.simulation, std::nullopt});
    }
    catch (const std::logic_error&)
    {
        mismatched = true;
    }
    expect(mismatched && session.attempt() == oldAttempt && session.simulation().mesh() == firstMesh,
           "A presentation from a different board cannot partially replace a run");
    session.adopt(std::move(maze));
    expect(session.level().layout.floorPatternSeed == 913u &&
               session.level().physics.ball.mass == settings.ball.mass,
           "A random layout uses the requested seed and physics");
    expect(session.simulation().mesh() != firstMesh &&
               session.drawing().mesh == session.simulation().mesh() && seesOwnWalls(session) &&
               !session.fog().sameAttempt(fog),
           "A new layout replaces the vertices, the visible area and the fog");

    settings.ball.mass = -1;
    loader.start(session.simulation(), settings);
    bool failed = false;
    try
    {
        loader.take();
    }
    catch (const BoardError&)
    {
        failed = true;
    }
    expect(failed && !loader.loading(), "A failed build reports its error once and frees the loader");
}
} // namespace vt::checks
