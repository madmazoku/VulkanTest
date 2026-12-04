#include "board_simulation.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vector_relational.hpp>
#include <random>
#include <stdexcept>
#include <utility>

namespace vt
{
namespace
{
constexpr float gravity = 9.81f;
constexpr float startRepulsion = 8.0f;
constexpr float goalSpring = 15.0f;
constexpr float goalDamping = 2.0f;
constexpr float captureRadiusFactor = 0.28f;
constexpr float captureSpeed = 0.16f;
constexpr unsigned captureTicks = 36;    // 0.3 seconds at 120 Hz.
constexpr unsigned checkpointTicks = 24; // 0.2 seconds at 120 Hz.
constexpr unsigned respawnTicks = 144;   // 1.2 seconds at 120 Hz.
constexpr float fallPlaybackRate = .55f;
constexpr float fallSlowdownSeconds = .14f;

bool overlapsHole(const LevelDefinition& level, glm::vec2 center, float margin)
{
    return std::any_of(
        level.holes.begin(), level.holes.end(), [center, margin](const BoardHole& hole)
        { return hole.radius > 0 && glm::distance(hole.center, center) < hole.radius + margin; });
}

bool overlapsCheckpoint(const LevelDefinition& level, glm::vec2 center, float margin)
{
    return std::any_of(level.checkpoints.begin(), level.checkpoints.end(),
                       [center, margin](const BoardCheckpoint& checkpoint)
                       {
                           return checkpoint.radius > 0 &&
                                  glm::distance(checkpoint.center, center) < checkpoint.radius + margin;
                       });
}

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
    const bool valid =
        finite(level.halfSize) && finite(level.start) && finite(level.goal) && level.ball.radius > 0 &&
        std::isfinite(level.ball.radius) && level.ball.mass > 0 && std::isfinite(level.ball.mass) &&
        level.ball.inertiaRatio >= 0 && std::isfinite(level.ball.inertiaRatio) &&
        level.halfSize.x > level.ball.radius && level.halfSize.y > level.ball.radius &&
        level.wallHeight > 0 && std::isfinite(level.wallHeight) && level.startRadius > 0 &&
        std::isfinite(level.startRadius) && level.goalRadius > 0 && std::isfinite(level.goalRadius) &&
        level.rollingResistance >= 0 && std::isfinite(level.rollingResistance) &&
        level.wallRestitution >= 0 && std::isfinite(level.wallRestitution);
    if (!valid)
        throw std::invalid_argument("Invalid board level definition");
    if (glm::any(glm::greaterThanEqual(glm::abs(level.goal) + level.goalRadius, level.halfSize)))
        throw std::invalid_argument("Invalid board goal");
    for (const auto& hole : level.holes)
    {
        if (!std::isfinite(hole.radius) || hole.radius < 0 || !finite(hole.center) ||
            (hole.radius > 0 &&
             glm::any(glm::greaterThanEqual(glm::abs(hole.center) + hole.radius, level.halfSize))))
            throw std::invalid_argument("Invalid board hole");
    }
    for (std::size_t i = 0; i < level.holes.size(); ++i)
    {
        const auto& hole = level.holes[i];
        for (std::size_t j = i + 1; j < level.holes.size(); ++j)
        {
            const auto& other = level.holes[j];
            if (hole.radius > 0 && other.radius > 0 &&
                glm::distance(hole.center, other.center) < hole.radius + other.radius)
                throw std::invalid_argument("Board holes overlap");
        }
    }
    for (const auto& region : level.materialRegions)
        if (!finite(region.center) || !std::isfinite(region.radius) || region.radius < 0 ||
            region.surface >= BoardSurface::Count || region.material > BoardMaterial::Grip)
            throw std::invalid_argument("Invalid board material region");

    for (std::size_t i = 0; i < level.checkpoints.size(); ++i)
    {
        const auto& checkpoint = level.checkpoints[i];
        const float margin = std::max(checkpoint.radius, level.ball.radius);
        if (!std::isfinite(checkpoint.radius) || checkpoint.radius < 0 || !finite(checkpoint.center) ||
            (checkpoint.radius > 0 &&
             (glm::any(glm::greaterThanEqual(glm::abs(checkpoint.center) + margin, level.halfSize)) ||
              overlapsHole(level, checkpoint.center, margin) ||
              glm::distance(checkpoint.center, level.goal) < checkpoint.radius + level.goalRadius)))
            throw std::invalid_argument("Invalid board checkpoint");
        if (checkpoint.radius <= 0)
            continue;
        for (std::size_t j = i + 1; j < level.checkpoints.size(); ++j)
        {
            const auto& other = level.checkpoints[j];
            if (other.radius > 0 &&
                glm::distance(checkpoint.center, other.center) < checkpoint.radius + other.radius)
                throw std::invalid_argument("Checkpoints overlap");
        }
    }
}
} // namespace

LevelDefinition makePrototypeLevel()
{
    LevelDefinition level;
    level.halfSize = {8, 10};
    level.start = {-2.5f, -4.5f};
    level.goal = {3.5f, 6.5f};
    level.holes = {
        {{{-.35f, -4.5f}, .96f}, {{-3.6f, -.5f}, 1.18f}, {{2.9f, 1.7f}, 1.28f}, {{-1.2f, 5.35f}, 1.06f}}};
    level.checkpoints = {{{{-1.45f, -2.55f}, .77f}, {{.55f, 3.55f}, .77f}}};
    return level;
}

LevelDefinition makeRandomLevel(std::uint32_t seed, const BoardPhysicsSettings& settings)
{
    auto level = makePrototypeLevel();
    level.setPhysicsSettings(settings);
    const float spawnRadius = std::max(level.ball.radius, BallSpec{}.radius);
    std::mt19937 random(seed);
    // Markers sit at cell centers, one cell away from the walls whenever the board is large enough.
    const glm::ivec2 cells = glm::max(glm::ivec2(1), glm::ivec2(glm::round(2.0f * level.halfSize)));
    const glm::vec2 cell = 2.0f * level.halfSize / glm::vec2(cells);
    const auto range = [](int count)
    { return count >= 3 ? std::pair{1, count - 2} : std::pair{0, count - 1}; };
    const auto columns = range(cells.x), rows = range(cells.y);
    std::uniform_int_distribution<int> column(columns.first, columns.second), row(rows.first, rows.second);
    auto point = [&]() { return (glm::vec2(column(random), row(random)) + 0.5f) * cell - level.halfSize; };
    for (int attempt = 0; attempt < 64; ++attempt)
    {
        const auto start = point();
        const auto goal = point();
        if (glm::distance(start, goal) >= 3.5f &&
            glm::all(glm::lessThanEqual(glm::abs(start) + spawnRadius, level.halfSize)) &&
            !overlapsHole(level, start, spawnRadius) && !overlapsHole(level, goal, level.goalRadius) &&
            !overlapsCheckpoint(level, start, spawnRadius) &&
            !overlapsCheckpoint(level, goal, level.goalRadius))
        {
            level.start = start;
            level.goal = goal;
            break;
        }
    }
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
    if (overlapsHole(level, level.start, level.ball.radius) ||
        overlapsHole(level, level.goal, level.goalRadius))
        throw std::invalid_argument("Start or goal overlaps a hole");
    if (!mesh_ || !mesh_->matches(level))
        mesh_ = std::make_shared<const BoardMesh>(level);
    level_ = level;
    frame_ = {};
    frame_.ball.position = glm::vec3(level_.start, level_.ball.radius);
    settledTicks_ = fallTicks_ = checkpointTicks_ = 0;
    fallSpeed_ = 0;
    fallingHole_ = {};
}

void BoardSimulation::restartWithPhysics(const BoardPhysicsSettings& settings)
{
    auto candidate = level_;
    candidate.setPhysicsSettings(settings);
    const float radius = candidate.ball.radius;
    if (radius >= candidate.wallHeight ||
        glm::any(glm::greaterThan(glm::abs(candidate.start) + radius, candidate.halfSize)))
        throw std::invalid_argument("The ball does not fit at the start or inside the walls.");
    if (std::any_of(candidate.holes.begin(), candidate.holes.end(),
                    [radius](const BoardHole& hole) { return hole.radius > 0 && hole.radius <= radius; }))
        throw std::invalid_argument("The ball is too large for a hole.");
    if (candidate.wallRestitution > 1)
        throw std::invalid_argument("Wall restitution must be between 0 and 1.");
    reset(candidate);
}

void BoardSimulation::step(glm::vec2 tiltCommand, float maxAngleDegrees)
{
    // The board keeps following the controller after the goal is complete; only the ball stays settled.
    frame_.tiltRadians = finiteTilt(tiltCommand, maxAngleDegrees);
    if (frame_.goal == GoalState::Complete)
        return;
    ++frame_.tick;
    if (frame_.falling)
    {
        updateFall();
        return;
    }
    const float angle = glm::length(frame_.tiltRadians);
    glm::vec2 force{0};
    if (angle > 0)
        force = gravity * level_.ball.mass * std::sin(angle) * (frame_.tiltRadians / angle);
    const glm::vec2 position(frame_.ball.position);
    const glm::vec2 fromStart = position - level_.start;
    const float startRadiusSquared = level_.startRadius * level_.startRadius;
    const float startDistanceSquared = glm::dot(fromStart, fromStart);
    if (startDistanceSquared < startRadiusSquared)
    {
        // A shallow hill: no preferred direction at the center, and a smooth transition to flat ground.
        const float falloff = 1 - startDistanceSquared / startRadiusSquared;
        force += level_.ball.mass * startRepulsion * falloff * fromStart;
    }
    const glm::vec2 displacement = level_.goal - position;
    if (glm::length(displacement) < level_.goalRadius)
        force += level_.ball.mass * (goalSpring * displacement - goalDamping * frame_.ball.velocity);
    // Pull the ball inward along the bevel slope z(inset) = R * (1 - 0.45 * (inset / R)^2)
    // so it cannot stall mid-air on the hole lip.
    for (const auto& hole : level_.holes)
    {
        if (hole.radius <= 0)
            continue;
        const glm::vec2 toCenter = hole.center - position;
        const float distance = glm::length(toCenter);
        const float inset = hole.radius - distance;
        if (inset > 0 && distance > 1e-6f)
        {
            const float overhang = std::min(inset / level_.ball.radius, 1.0f);
            force +=
                level_.ball.mass * gravity * std::cos(angle) * (0.90f * overhang) * (toCenter / distance);
            break;
        }
    }

    // The floor constrains this prototype to no-slip rolling. Its reaction couples translation and spin.
    const float effectiveMass = level_.ball.mass * (1.0f + level_.ball.inertiaRatio);
    auto& velocity = frame_.ball.velocity;
    velocity += stepSeconds * force / effectiveMass;
    const float speed = glm::length(velocity);
    const float resistance = level_.rollingResistance * level_.ball.mass * gravity * std::cos(angle);
    const float speedLoss = resistance / effectiveMass * stepSeconds;
    velocity = speed > speedLoss ? velocity * ((speed - speedLoss) / speed) : glm::vec2(0);

    auto& ball = frame_.ball;
    const float previousHeight = ball.position.z;
    moveAgainstWalls();
    const float radius = level_.ball.radius;
    const glm::vec2 afterRoll(ball.position);
    for (const auto& hole : level_.holes)
    {
        const float inset = hole.radius - glm::distance(hole.center, afterRoll);
        if (inset <= 0)
            continue;

        // Approximate rolling over the lip until the sphere clears the opening.
        const float overhang = std::min(inset / radius, 1.0f);
        ball.position.z = radius * (1 - .45f * overhang * overhang);
        if (inset < radius)
            break;

        fallSpeed_ = std::max(0.0f, (previousHeight - ball.position.z) / stepSeconds);
        frame_.falling = true;
        frame_.fallOrigin = afterRoll;
        fallingHole_ = hole;
        frame_.goal = GoalState::Outside;
        frame_.goalHold = 0;
        frame_.chargingCheckpoint.reset();
        frame_.checkpointHold = 0;
        settledTicks_ = fallTicks_ = checkpointTicks_ = 0;
        return;
    }
    updateCheckpoint();
    updateGoal();
}

void BoardSimulation::updateFall()
{
    ++fallTicks_;
    if (fallTicks_ >= respawnTicks)
    {
        frame_.ball = {};
        const auto spawn =
            frame_.activeCheckpoint ? level_.checkpoints[*frame_.activeCheckpoint].center : level_.start;
        frame_.ball.position = glm::vec3(spawn, level_.ball.radius);
        frame_.falling = false;
        ++frame_.respawns;
        return;
    }
    // Slow the presentation of the fall smoothly while keeping the ballistic trajectory intact.
    const float elapsed = float(fallTicks_) * stepSeconds;
    const float playback =
        glm::mix(1.0f, fallPlaybackRate, glm::smoothstep(0.0f, fallSlowdownSeconds, elapsed));
    const float seconds = playback * stepSeconds;
    auto& ball = frame_.ball;
    ball.position += glm::vec3(ball.velocity, -fallSpeed_ - .5f * gravity * seconds) * seconds;
    fallSpeed_ += gravity * seconds;
    // Keep the falling sphere inside the cylindrical hole throat so it cannot clip under the floor.
    const float throat = std::max(0.0f, fallingHole_.radius - level_.ball.radius);
    const glm::vec2 offset = glm::vec2(ball.position) - fallingHole_.center;
    const float distance = glm::length(offset);
    if (distance > throat && distance > 1e-6f)
    {
        const glm::vec2 normal = offset / distance;
        const glm::vec2 clamped = fallingHole_.center + normal * throat;
        ball.position.x = clamped.x;
        ball.position.y = clamped.y;
        const float outward = glm::dot(ball.velocity, normal);
        if (outward > 0)
            ball.velocity -= (1.0f + level_.wallRestitution) * outward * normal;
    }
    advanceSpin(seconds);
}

void BoardSimulation::roll(float seconds)
{
    auto& ball = frame_.ball;
    const glm::vec3 velocity(ball.velocity, 0.0f);
    ball.angularVelocity = glm::cross(glm::vec3(0, 0, 1), velocity) / level_.ball.radius;
    ball.position += velocity * seconds;
    advanceSpin(seconds);
}

void BoardSimulation::advanceSpin(float seconds)
{
    auto& ball = frame_.ball;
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

void BoardSimulation::updateCheckpoint()
{
    std::optional<std::size_t> charging;
    for (std::size_t i = 0; i < level_.checkpoints.size(); ++i)
    {
        const auto& checkpoint = level_.checkpoints[i];
        if (frame_.activeCheckpoint != i &&
            glm::distance(checkpoint.center, glm::vec2(frame_.ball.position)) < checkpoint.radius)
        {
            charging = i;
            break;
        }
    }
    if (charging != frame_.chargingCheckpoint)
        checkpointTicks_ = 0;
    frame_.chargingCheckpoint = charging;
    if (charging && ++checkpointTicks_ == checkpointTicks)
    {
        frame_.activeCheckpoint = charging;
        frame_.chargingCheckpoint.reset();
        checkpointTicks_ = 0;
    }
    frame_.checkpointHold = float(checkpointTicks_) / float(checkpointTicks);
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
