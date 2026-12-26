#include "play_checks.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>
#include <optional>

namespace vt::checks
{
void runClockChecks()
{
    LevelDefinition level;
    BoardSimulation board(level);
    steps(board, 120);
    expect(glm::vec2(board.frame().ball.position) == level.start &&
               glm::length(board.frame().ball.velocity) == 0,
           "A level board must keep a resting ball at its spawn");
    expect(!board.frame().runStartTick && board.frame().runTicks() == 0 && board.frame().losses == 0,
           "Waiting on the start leaves the run clock and losses at zero");

    std::optional<std::uint64_t> departure;
    for (int i = 0; i < 84; ++i)
    {
        board.step({{1, 0}, 25});
        if (!departure &&
            glm::distance(glm::vec2(board.frame().ball.position), level.start) > level.startRadius)
            departure = board.frame().tick;
        expect(board.frame().runStartTick == departure, "Clock starts exactly at the first exit");
    }
    const auto moving = board.frame().ball;
    expect(moving.position.x > level.start.x && moving.velocity.x > 0,
           "Tilt must accelerate the ball downhill");
    expect(std::abs(moving.angularVelocity.y - moving.velocity.x / level.ball.radius) < 1e-4f,
           "Contact must couple linear and angular velocity");
    const glm::quat rotation =
        glm::angleAxis((moving.position.x - level.start.x) / level.ball.radius, glm::vec3(0, 1, 0));
    expect(std::abs(glm::dot(rotation, moving.orientation)) > .9999f,
           "Physical orientation must accumulate the angle of no-slip rolling");
    steps(board, 1);
    expect(board.frame().ball.velocity.x > 0 && board.frame().ball.velocity.x < moving.velocity.x,
           "After leveling, inertia still moves the ball while resistance slows it");
    for (int i = 0; i < 180 && !departure; ++i)
    {
        board.step({{1, 0}, 25});
        if (glm::distance(glm::vec2(board.frame().ball.position), level.start) > level.startRadius)
            departure = board.frame().tick;
        expect(board.frame().runStartTick == departure, "Clock starts exactly at the first exit");
    }
    expect(departure.has_value(), "A rolling ball leaves the start and starts the clock");
    const auto elapsedBefore = board.frame().runTicks();
    steps(board, 12);
    expect(board.frame().runStartTick == departure && board.frame().runTicks() == elapsedBefore + 12,
           "The clock advances one tenth in twelve simulation steps");
}

void coastingChecks()
{
    LevelDefinition level;
    BoardSimulation board(level);
    steps(board, 36, {1, 0});
    const auto onStart = board.frame().ball;
    steps(board, 1);
    expect(onStart.position.x < level.start.x + level.startRadius &&
               board.frame().ball.velocity.x < onStart.velocity.x,
           "A flat start marker exerts no outward force after the board is leveled");
    const float coastStart = board.frame().ball.position.x;
    steps(board, 1200);
    expect(board.frame().ball.position.x > coastStart &&
               board.frame().ball.position.x < level.halfSize.x - level.ball.radius,
           "Rolling resistance must stop the ball before any wall contact");
    expect(glm::length(board.frame().ball.velocity) == 0 &&
               glm::length(board.frame().ball.angularVelocity) == 0,
           "Resistance must stop translation and rotation");
}

void frameBounceChecks()
{
    LevelDefinition level;
    BoardSimulation board(level);
    bool bounced = false;
    for (int i = 0; i < 400; ++i)
    {
        board.step({{1, 0}, 50});
        const auto& ball = board.frame().ball;
        const auto limits = level.halfSize - level.ball.radius;
        expect(std::abs(ball.position.x) <= limits.x && std::abs(ball.position.y) <= limits.y,
               "Swept wall collision must contain the whole ball");
        bounced |= ball.velocity.x < 0;
    }
    expect(bounced, "A direct hit must rebound from the wall");
    expect(level.wallHeight > level.ball.radius, "The visible wall must extend above the center of the ball");
}

void boardAccelerationChecks()
{
    LevelDefinition level;
    BoardSimulation board(level);
    const float rest = board.frame().ball.position.z;
    for (int i = 0; i < 6; ++i)
        board.step({{}, 25, {0, 0, 17}});
    expect(std::abs(board.frame().ball.position.z - rest) < .0002f && board.frame().floorContact,
           "Upward board acceleration loads the floor without bouncing a resting ball");
    for (int i = 0; i < 12; ++i)
        board.step({{}, 25, {0, 0, -17}});
    expect(board.frame().ball.position.z > rest + .03f && board.frame().ball.velocity.z > .65f &&
               !board.frame().floorContact,
           "When the board accelerates down faster than gravity the ball separates from the floor");
    for (int i = 0; i < 180; ++i)
        board.step({{}, 25});
    expect(board.frame().floorContact && std::abs(board.frame().ball.position.z - rest) < .0002f,
           "After the shove gravity and contacts settle the ball again");
    board.step({{}, 25, {}, 100.f});
    float assistedPeak = 0;
    for (int i = 0; i < 180; ++i)
    {
        board.step({{}, 25});
        assistedPeak = std::max(assistedPeak, board.frame().riseAboveSupport);
    }
    expect(assistedPeak > 1.4f * level.ball.radius && assistedPeak <= 1.5f * level.ball.radius,
           "assisted speed alone has a bounded height above takeoff");
    board.step({{}, 25, {}, 2.f});
    const float launchVelocity = board.frame().ball.velocity.z;
    board.step({{}, 25, {}, 4.f});
    expect(!board.frame().floorContact && board.frame().ball.velocity.z < launchVelocity,
           "another flick in flight cannot relaunch the ball");
    board.step({{}, 25, {4, 0, 0}});
    expect(board.frame().ball.velocity.x < 0 && board.frame().tiltRadians == glm::vec2(0),
           "Translating the board right moves the ball left without tilting the board");

    for (float radius : {.15f, .40f, .60f})
    {
        level.ball.radius = radius;
        board.reset(level);
        board.step({{}, 25, {}, board.hopSpeed()});
        float peak = 0;
        for (int i = 0; i < 180; ++i)
        {
            board.step({{}, 25, {}, i == 12 ? board.hopSpeed() : 0.f});
            peak = std::max(peak, board.frame().riseAboveSupport);
        }
        expect(peak > 1.4f * radius && peak <= 1.5f * radius && board.frame().floorContact,
               "a button hop scales with radius and an airborne press cannot boost it");
    }
}
} // namespace vt::checks
