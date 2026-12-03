#include "board_simulation.h"
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <stdexcept>

namespace
{
int failures = 0;

void expect(bool condition, const char* message)
{
    if (!condition)
    {
        std::fprintf(stderr, "%s\n", message);
        ++failures;
    }
}

void steps(vt::BoardSimulation& simulation, int count, glm::vec2 tilt = {}, float degrees = 25)
{
    for (int i = 0; i < count; ++i)
        simulation.step(tilt, degrees);
}
} // namespace

int main()
{
    vt::LevelDefinition level;
    vt::BoardSimulation board(level);
    steps(board, 120);
    expect(glm::vec2(board.frame().ball.position) == level.start &&
               glm::length(board.frame().ball.velocity) == 0,
           "A level board must keep a resting ball at its spawn");

    steps(board, 84, {1, 0});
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
    board.reset(level);
    steps(board, 36, {1, 0});
    const float coastStart = board.frame().ball.position.x;
    steps(board, 1200);
    expect(board.frame().ball.position.x > coastStart &&
               board.frame().ball.position.x < level.halfSize.x - level.ball.radius,
           "Rolling resistance must stop the ball before any wall contact");
    expect(glm::length(board.frame().ball.velocity) == 0 &&
               glm::length(board.frame().ball.angularVelocity) == 0,
           "Resistance must stop translation and rotation");

    board.reset(level);
    bool bounced = false;
    for (int i = 0; i < 400; ++i)
    {
        board.step({1, 0}, 50);
        const auto& ball = board.frame().ball;
        const auto limits = level.halfSize - level.ball.radius;
        expect(std::abs(ball.position.x) <= limits.x && std::abs(ball.position.y) <= limits.y,
               "Swept wall collision must contain the whole ball");
        bounced |= ball.velocity.x < 0;
    }
    expect(bounced, "A direct hit must rebound from the wall");
    expect(level.wallHeight > level.ball.radius, "The visible wall must extend above the center of the ball");

    level.start = level.goal + glm::vec2(-.58f, 0);
    board.reset(level);
    steps(board, 1);
    expect(board.frame().goal == vt::GoalState::Attracting && board.frame().ball.velocity.x > 0,
           "A slow ball inside the goal must be pulled toward its center");
    steps(board, 900);
    expect(board.frame().goal == vt::GoalState::Complete && board.frame().goalHold == 1,
           "The goal must catch and settle a slow ball");
    const auto completeTick = board.frame().tick;
    steps(board, 100, {-1, 0});
    expect(board.frame().tick == completeTick, "A completed board must stay settled");
    expect(board.frame().tiltRadians.x < 0, "A completed board must keep following the tilt command");

    level.start = {-3.5f, 0};
    level.goal = {1, 0};
    board.reset(level);
    bool entered = false;
    bool passedThrough = false;
    for (int i = 0; i < 330; ++i)
    {
        board.step({1, 0}, 55);
        entered |= board.frame().goal == vt::GoalState::Attracting;
        passedThrough |= entered && board.frame().goal == vt::GoalState::Outside &&
                         board.frame().ball.position.x > level.goal.x;
    }
    expect(passedThrough, "A fast ball must be able to cross the goal without being awarded a win");

    level = {};
    board.reset(level);
    for (int i = 0; i < 1500 && board.frame().goal != vt::GoalState::Complete; ++i)
    {
        const auto& ball = board.frame().ball;
        const glm::vec2 offset = level.goal - glm::vec2(ball.position);
        const glm::vec2 steer = glm::clamp(0.40f * offset - 0.72f * ball.velocity, -1.0f, 1.0f);
        board.step(steer, 25);
    }
    expect(board.frame().goal == vt::GoalState::Complete,
           "The authored board must be completable from spawn using ordinary tilt input");

    vt::BoardSimulation prototype;
    const auto& largeLevel = prototype.level();
    expect(largeLevel.halfSize == glm::vec2(8, 10), "The playable prototype uses the expanded board");
    const auto firstHole = largeLevel.holes.front();
    for (int i = 0; i < 220 && !prototype.frame().falling; ++i)
        prototype.step({1, 0}, 25);
    const auto entry = glm::vec2(prototype.frame().ball.position);
    expect(prototype.frame().falling && glm::distance(entry, firstHole.center) < firstHole.radius,
           "Entering a visible hole starts the scripted fall");
    steps(prototype, 20, {-1, 0});
    expect(prototype.frame().falling && prototype.frame().ball.position.z < largeLevel.ball.radius &&
               glm::vec2(prototype.frame().ball.position) == entry,
           "The fall lowers the ball and ignores steering until respawn");
    steps(prototype, 48);
    expect(!prototype.frame().falling && prototype.frame().respawns == 1 &&
               prototype.frame().ball.position == glm::vec3(largeLevel.start, largeLevel.ball.radius) &&
               glm::length(prototype.frame().ball.velocity) == 0 &&
               glm::length(prototype.frame().ball.angularVelocity) == 0,
           "The same layout respawns a stationary ball at its start");

    for (std::uint32_t seed = 0; seed < 64; ++seed)
    {
        const auto layout = vt::makeRandomLevel(seed);
        const auto edge = layout.halfSize - layout.goalRadius;
        expect(glm::distance(layout.start, layout.goal) >= 3.5f && glm::abs(layout.start.x) < edge.x &&
                   glm::abs(layout.goal.x) < edge.x && glm::abs(layout.start.y) < edge.y &&
                   glm::abs(layout.goal.y) < edge.y,
               "Generated markers must be separated and fit inside the board");
        for (const auto& hole : layout.holes)
        {
            expect(glm::distance(layout.start, hole.center) >= hole.radius + layout.ball.radius &&
                       glm::distance(layout.goal, hole.center) >= hole.radius + layout.goalRadius,
                   "Generated markers must stay clear of holes");
        }
    }

    const auto rejects = [&](auto change)
    {
        vt::LevelDefinition invalid;
        change(invalid);
        try
        {
            board.reset(invalid);
        }
        catch (const std::invalid_argument&)
        {
            return true;
        }
        return false;
    };
    expect(rejects([](auto& l) { l.ball.radius = 0; }), "A ball without radius must be rejected");
    expect(rejects([](auto& l) { l.ball.mass = -1; }), "A ball without mass must be rejected");
    expect(rejects([](auto& l) { l.ball.inertiaRatio = -1; }), "A negative inertia must be rejected");
    expect(rejects([](auto& l) { l.halfSize.x = l.ball.radius; }),
           "A board narrower than the ball must be rejected");
    expect(rejects([](auto& l) { l.goalRadius = std::nanf(""); }), "A non-finite goal must be rejected");
    expect(rejects([](auto& l) { l.rollingResistance = -.1f; }), "Negative resistance must be rejected");
    expect(rejects([](auto& l) { l.holes[0] = {{0, 0}, -1}; }), "Negative hole radius must be rejected");
    expect(rejects([](auto& l) { l.holes[0] = {l.start, .5f}; }), "A hole cannot contain the spawn");
    level = {};
    level.start = {100, -100};
    board.reset(level);
    const auto limits = level.halfSize - level.ball.radius;
    expect(board.frame().ball.position.x == limits.x && board.frame().ball.position.y == -limits.y,
           "A start outside the board must be clamped to the playable area");
    expect(board.level().start == glm::vec2(limits.x, -limits.y),
           "The stored level must match the clamped start");

    std::printf("Board checks: %s\n", failures ? "FAILED" : "passed");
    return failures ? 1 : 0;
}
