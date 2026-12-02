#include "board_simulation.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <random>
#include <stdexcept>
#include <utility>

namespace vt
{
namespace
{
constexpr float gravity = 9.81f;
constexpr float goalSpring = 15.0f;
constexpr float goalDamping = 2.0f;
constexpr float captureRadiusFactor = 0.28f;
constexpr float captureSpeed = 0.16f;
constexpr unsigned captureTicks = 36; // 0.3 seconds at 120 Hz.

glm::vec2 finiteTilt(glm::vec2 command, float angle)
{
    if (!std::isfinite(command.x) || !std::isfinite(command.y) || !std::isfinite(angle))
        return glm::vec2(0);
    const float magnitude = glm::length(command);
    return command / std::max(1.0f, magnitude) * glm::radians(std::clamp(angle, 0.0f, 60.0f));
}

// Rejects levels whose physics would divide by zero or invert the wall clamp.
void validate(const LevelDefinition& level)
{
    const auto finite = [](glm::vec2 v) { return std::isfinite(v.x) && std::isfinite(v.y); };
    const bool valid = finite(level.halfSize) && finite(level.start) && finite(level.goal) &&
                       level.ball.radius > 0 && std::isfinite(level.ball.radius) && level.ball.mass > 0 &&
                       std::isfinite(level.ball.mass) && level.ball.inertiaRatio >= 0 &&
                       std::isfinite(level.ball.inertiaRatio) && level.halfSize.x > level.ball.radius &&
                       level.halfSize.y > level.ball.radius && level.wallHeight > 0 &&
                       std::isfinite(level.wallHeight) && level.goalRadius > 0 &&
                       std::isfinite(level.goalRadius) && level.rollingResistance >= 0 &&
                       std::isfinite(level.rollingResistance) && level.wallRestitution >= 0 &&
                       std::isfinite(level.wallRestitution);
    if (!valid)
        throw std::invalid_argument("Invalid board level definition");
}
} // namespace

LevelDefinition makeRandomLevel(std::uint32_t seed)
{
    LevelDefinition level;
    std::mt19937 random(seed);
    // Markers sit at cell centers, one cell away from the walls whenever the board is large enough.
    const glm::ivec2 cells = glm::max(glm::ivec2(1), glm::ivec2(glm::round(2.0f * level.halfSize)));
    const glm::vec2 cell = 2.0f * level.halfSize / glm::vec2(cells);
    const auto range = [](int count)
    { return count >= 3 ? std::pair{1, count - 2} : std::pair{0, count - 1}; };
    const auto columns = range(cells.x), rows = range(cells.y);
    std::uniform_int_distribution<int> column(columns.first, columns.second), row(rows.first, rows.second);
    auto point = [&]() { return (glm::vec2(column(random), row(random)) + 0.5f) * cell - level.halfSize; };
    level.start = point();
    level.goal = point();
    // A small board may not offer a distant cell; stop after a bounded search.
    for (int attempt = 0; attempt < 64 && glm::distance(level.start, level.goal) < 3.5f; ++attempt)
        level.goal = point();
    return level;
}

BoardSimulation::BoardSimulation(LevelDefinition level)
{
    reset(level);
}

void BoardSimulation::reset(LevelDefinition level)
{
    validate(level);
    const glm::vec2 limits = level.halfSize - level.ball.radius;
    level.start = glm::clamp(level.start, -limits, limits);
    level_ = level;
    frame_ = {};
    frame_.ball.position = glm::vec3(level_.start, level_.ball.radius);
    settledTicks_ = 0;
}

void BoardSimulation::step(glm::vec2 tiltCommand, float maxAngleDegrees)
{
    // The board keeps following the controller after the goal is complete; only the ball stays settled.
    frame_.tiltRadians = finiteTilt(tiltCommand, maxAngleDegrees);
    if (frame_.goal == GoalState::Complete)
        return;
    ++frame_.tick;
    const float angle = glm::length(frame_.tiltRadians);
    glm::vec2 force{0};
    if (angle > 0)
        force = gravity * level_.ball.mass * std::sin(angle) * (frame_.tiltRadians / angle);
    const glm::vec2 displacement = level_.goal - glm::vec2(frame_.ball.position);
    if (glm::length(displacement) < level_.goalRadius)
        force += level_.ball.mass * (goalSpring * displacement - goalDamping * frame_.ball.velocity);

    // The floor constrains this prototype to no-slip rolling. Its reaction couples translation and spin.
    const float effectiveMass = level_.ball.mass * (1.0f + level_.ball.inertiaRatio);
    auto& velocity = frame_.ball.velocity;
    velocity += stepSeconds * force / effectiveMass;
    const float speed = glm::length(velocity);
    const float resistance = level_.rollingResistance * level_.ball.mass * gravity * std::cos(angle);
    const float speedLoss = resistance / effectiveMass * stepSeconds;
    velocity = speed > speedLoss ? velocity * ((speed - speedLoss) / speed) : glm::vec2(0);

    moveAgainstWalls();
    updateGoal();
}

void BoardSimulation::roll(float seconds)
{
    auto& ball = frame_.ball;
    const glm::vec3 velocity(ball.velocity, 0.0f);
    ball.angularVelocity = glm::cross(glm::vec3(0, 0, 1), velocity) / level_.ball.radius;
    ball.position += velocity * seconds;
    const float angularSpeed = glm::length(ball.angularVelocity);
    if (angularSpeed > 0 && seconds > 0)
        ball.orientation = glm::normalize(
            glm::angleAxis(angularSpeed * seconds, ball.angularVelocity / angularSpeed) * ball.orientation);
}

void BoardSimulation::moveAgainstWalls()
{
    auto& ball = frame_.ball;
    const glm::vec2 limits = level_.halfSize - level_.ball.radius;
    float remaining = stepSeconds;
    // Resolve contacts at their time of impact so the rotation follows both sides of a bounce.
    for (int impact = 0; impact < 4 && remaining > 0; ++impact)
    {
        float hitTime = remaining;
        int hitAxis = -1;
        for (int axis = 0; axis < 2; ++axis)
        {
            const float speed = ball.velocity[axis];
            if (speed == 0)
                continue;
            const float wall = std::copysign(limits[axis], speed);
            const float seconds = std::max(0.0f, (wall - ball.position[axis]) / speed);
            if (seconds <= hitTime)
            {
                hitTime = seconds;
                hitAxis = axis;
            }
        }
        roll(hitTime);
        remaining -= hitTime;
        if (hitAxis < 0)
            break;
        ball.position[hitAxis] = std::copysign(limits[hitAxis], ball.velocity[hitAxis]);
        ball.velocity[hitAxis] *= -level_.wallRestitution;
    }
    const auto clamped = glm::clamp(glm::vec2(ball.position), -limits, limits);
    ball.position = glm::vec3(clamped, level_.ball.radius);
    roll(0); // Refresh the contact-constrained angular velocity after the last impact.
}

void BoardSimulation::updateGoal()
{
    const float distance = glm::distance(glm::vec2(frame_.ball.position), level_.goal);
    frame_.goal = distance < level_.goalRadius ? GoalState::Attracting : GoalState::Outside;
    const bool settled = distance < level_.goalRadius * captureRadiusFactor &&
                         glm::length(frame_.ball.velocity) <= captureSpeed;
    settledTicks_ = settled ? settledTicks_ + 1 : 0;
    frame_.goalHold = float(settledTicks_) / float(captureTicks);
    if (settledTicks_ == captureTicks)
    {
        frame_.goal = GoalState::Complete;
        frame_.ball.velocity = glm::vec2(0);
        frame_.ball.angularVelocity = glm::vec3(0);
    }
}

} // namespace vt
