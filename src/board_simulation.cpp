#include "board_simulation.h"
#include "ball_contacts.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vector_relational.hpp>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace vt
{
namespace
{
constexpr float gravity = 9.81f;
constexpr float captureRadiusFactor = 0.28f;
constexpr float captureSpeed = 0.16f;
constexpr unsigned captureTicks = 48;          // 0.4 seconds at 120 Hz.
constexpr unsigned checkpointTicks = 36;       // 0.3 seconds at 120 Hz.
constexpr unsigned lossPresentationTicks = 72; // 0.6 seconds after reaching lava at 120 Hz.
constexpr unsigned flashTicks = 60;            // Leave 0.1 seconds of calm before respawn.
static_assert(flashTicks < lossPresentationTicks);
constexpr float fallPlaybackRate = .55f;
constexpr float fallSlowdownSeconds = .14f;

bool validTerrain(const TerrainSettings& terrain)
{
    return terrain.relief >= 0 && terrain.relief <= 2 && terrain.scale >= TerrainSettings::minScale &&
           terrain.scale <= TerrainSettings::maxScale;
}

bool overlapsHole(const LevelDefinition& level, glm::vec2 center, float margin)
{
    return std::any_of(
        level.holes.begin(), level.holes.end(), [center, margin](const BoardHole& hole)
        { return hole.radius > 0 && glm::distance(hole.center, center) < hole.radius + margin; });
}

glm::vec2 finiteTilt(glm::vec2 command, float angle)
{
    if (!std::isfinite(command.x) || !std::isfinite(command.y) || !std::isfinite(angle))
        return glm::vec2(0);
    const float magnitude = glm::length(command);
    return command / std::max(1.0f, magnitude) * glm::radians(std::clamp(angle, 0.0f, 60.0f));
}

// Rejects levels whose physics would divide by zero or leave no playable area.
void validate(const LevelDefinition& level)
{
    const auto finite = [](glm::vec2 v) { return std::isfinite(v.x) && std::isfinite(v.y); };
    const bool valid =
        finite(level.halfSize) && finite(level.start) && finite(level.goal) && level.ball.radius > 0 &&
        std::isfinite(level.ball.radius) && level.ball.mass > 0 && std::isfinite(level.ball.mass) &&
        level.ball.inertiaRatio > 0 && std::isfinite(level.ball.inertiaRatio) &&
        level.halfSize.x > level.ball.radius && level.halfSize.y > level.ball.radius &&
        level.wallHeight > 0 && std::isfinite(level.wallHeight) && level.startRadius > 0 &&
        std::isfinite(level.startRadius) && level.goalRadius > 0 && std::isfinite(level.goalRadius);
    const auto validMaterial = [](const ContactMaterial& m)
    {
        return std::isfinite(m.staticFriction) && std::isfinite(m.slidingFriction) &&
               m.slidingFriction >= 0 && m.staticFriction >= m.slidingFriction &&
               std::isfinite(m.rollingResistance) && m.rollingResistance >= 0 && m.restitution >= 0 &&
               m.restitution <= 1;
    };
    if (!valid || !validTerrain(level.terrain) ||
        !(level.startHeight >= 0 && std::isfinite(level.startHeight)) ||
        !(level.goalDepth >= 0 && std::isfinite(level.goalDepth)) || !validMaterial(level.ball.material) ||
        !std::all_of(level.surfaces.begin(), level.surfaces.end(), validMaterial))
        throw std::invalid_argument("Invalid board level definition");
    if (glm::any(glm::greaterThanEqual(glm::abs(level.goal) + level.goalRadius, level.halfSize)))
        throw std::invalid_argument("Invalid board goal");
    for (const auto& hole : level.holes)
    {
        if (!std::isfinite(hole.radius) || hole.radius < 0 || !finite(hole.center) ||
            (hole.radius > 0 &&
             glm::any(glm::greaterThanEqual(glm::abs(hole.center) + hole.radius, level.halfSize))))
            throw std::invalid_argument("Invalid board hole");
        // The throat is an inscribed polygon. The ball must clear its faces, not just its vertices.
        constexpr float clearance = .0001f;
        const float throatApothem =
            hole.radius * throatScale * std::cos(std::numbers::pi_v<float> / (2 * holeCircleHalfSegments));
        if (hole.radius > 0 && level.ball.radius + clearance >= throatApothem)
            throw std::invalid_argument("Ball radius is too large to pass through a hole.");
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
            region.surface >= BoardSurface::Count || region.material > BoardMaterial::Cup)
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
    level.raisedAltars = true;
    level.startHeight = .4f * standardBallRadius;
    level.goalDepth = .6f * standardBallRadius;
    level.start = {-2.5f, -4.5f};
    level.goal = {3.5f, 6.5f};
    level.holes = {
        {{-.35f, -4.5f}, .96f}, {{-3.6f, -.5f}, 1.18f}, {{2.9f, 1.7f}, 1.28f}, {{-1.2f, 5.35f}, 1.06f}};
    level.materialRegions.front() = {BoardSurface::Floor, {-1.4f, -1.0f}, .9f, BoardMaterial::Grip};
    level.checkpoints = {{{{-1.45f, -2.55f}, .77f}, {{.55f, 3.55f}, .77f}}};
    return level;
}

LevelDefinition makeRandomLevel(std::uint32_t seed, const BoardPhysicsSettings& settings)
{
    auto level = makePrototypeLevel();
    level.setPhysicsSettings(settings);
    level.materialRegions = {};
    level.floorPatternSeed = seed;
    generateMaze(level, seed);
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
    if (overlapsHole(level, level.start,
                     level.startHeight > 0 ? std::max(level.startRadius, level.ball.radius)
                                           : level.ball.radius) ||
        overlapsHole(level, level.goal, level.goalRadius))
        throw std::invalid_argument("Start or goal overlaps a hole");
    if (level.maze)
    {
        const auto validPoint = [](glm::vec2 p) { return std::isfinite(p.x) && std::isfinite(p.y); };
        const auto finiteSegment = [&](const MazeSegment& s) { return validPoint(s.a) && validPoint(s.b); };
        if (!std::all_of(level.maze->passages.begin(), level.maze->passages.end(), finiteSegment))
            throw std::invalid_argument("Invalid maze passage coordinates");
        for (const auto& axis : level.maze->axes)
        {
            if (!finiteSegment(axis))
                throw std::invalid_argument("Invalid maze wall coordinates");
            const auto blocked = [&](glm::vec2 center, float radius)
            { return distanceTo(center, axis) < radius + MazeLayout::halfWidth + MazeLayout::fillet; };
            if (blocked(level.start, std::max(level.startRadius, level.ball.radius)) ||
                blocked(level.goal, std::max(level.goalRadius, level.ball.radius)))
                throw std::invalid_argument("A maze wall overlaps the start or goal");
            for (const auto& pad : level.checkpoints)
                if (pad.radius > 0 && blocked(pad.center, std::max(pad.radius, level.ball.radius)))
                    throw std::invalid_argument("A maze wall overlaps a checkpoint");
            for (const auto& hole : level.holes)
                if (hole.radius > 0 && blocked(hole.center, hole.radius))
                    throw std::invalid_argument("A maze wall overlaps a hole");
        }
    }
    if (!mesh_ || !mesh_->matches(level))
        mesh_ = std::make_shared<const BoardMesh>(level);
    level_ = level;
    frame_ = {};
    spawnBall(level_.start);
    settledTicks_ = lossTicks_ = checkpointTicks_ = 0;
}

void BoardSimulation::spawnBall(glm::vec2 spawn)
{
    frame_.ball = {};
    frame_.ball.position = glm::vec3(spawn, mesh_->floorHeight(spawn) + level_.ball.radius);
    frame_.lavaFlash = 0;
    frame_.riseAboveSupport = 0;
    lastSupportZ_ = frame_.ball.position.z;
    frame_.floorContact = FloorContact{mesh_->materialAt(BoardSurface::Floor, glm::vec3(spawn, 0)), 0, spawn};
    frame_.grassTrail.update(frame_.tick, level_.ball.radius, frame_.floorContact);
}

void BoardSimulation::restartWithPhysics(const BoardPhysicsSettings& settings)
{
    auto candidate = level_;
    candidate.setPhysicsSettings(settings);
    const float radius = candidate.ball.radius;
    if (radius >= candidate.wallHeight ||
        glm::any(glm::greaterThan(glm::abs(candidate.start) + radius, candidate.halfSize)))
        throw std::invalid_argument("The ball does not fit at the start or inside the walls.");
    reset(candidate);
}

float BoardSimulation::hopSpeed() const
{
    // A button gives the same 1.5-radius rise as a full flick on level ground (v^2 = 2gh).
    return std::sqrt(3.f * gravity * level_.ball.radius);
}

float BoardSimulation::step(glm::vec2 tiltCommand, float maxAngleDegrees, glm::vec3 boardAcceleration,
                            float liftSpeed)
{
    // The board keeps following the controller after the goal is complete; only the ball stays settled.
    frame_.tiltRadians = finiteTilt(tiltCommand, maxAngleDegrees);
    if (frame_.goal == GoalState::Complete)
        return 0;
    ++frame_.tick;
    const float angle = glm::length(frame_.tiltRadians);
    glm::vec3 acceleration{0, 0, -gravity * std::cos(angle)};
    if (angle > 0)
        acceleration += glm::vec3(gravity * std::sin(angle) * frame_.tiltRadians / angle, 0);
    // In board coordinates a translating floor accelerates a free ball in the opposite direction.
    acceleration -= boardAcceleration;
    if (liftSpeed > 0 && frame_.floorContact && !frame_.falling)
    {
        // The supported ball inherits one release velocity. Measured acceleration still acts in flight.
        frame_.ball.velocity.z = std::max(frame_.ball.velocity.z, std::min(liftSpeed, hopSpeed()));
    }
    const glm::vec3 previous = frame_.ball.position;
    const float playback =
        frame_.falling ? glm::mix(1.0f, fallPlaybackRate,
                                  glm::smoothstep(0.f, fallSlowdownSeconds, float(lossTicks_) * stepSeconds))
                       : 1.f;
    const auto contacts = advanceBall(*mesh_, level_, frame_.ball, acceleration, stepSeconds * playback);
    frame_.floorContact = contacts.floor;
    const auto& ball = frame_.ball;
    if (!frame_.runStartTick && glm::distance(glm::vec2(ball.position), level_.start) > level_.startRadius)
        frame_.runStartTick = frame_.tick;
    if (contacts.floor)
        lastSupportZ_ = ball.position.z;
    frame_.riseAboveSupport = std::max(0.f, ball.position.z - lastSupportZ_);
    if (frame_.falling)
    {
        ++lossTicks_;
        if (frame_.lavaFlash > 0.f)
            frame_.lavaFlash = std::max(0.f, 1.f - float(lossTicks_) / flashTicks);
        if (lossTicks_ >= lossPresentationTicks)
        {
            const auto spawn =
                frame_.activeCheckpoint ? level_.checkpoints[*frame_.activeCheckpoint].center : level_.start;
            spawnBall(spawn);
            frame_.falling = false;
            ++frame_.respawns;
            lossTicks_ = 0;
            return 0;
        }
    }
    else
    {
        const float contactHeight = lavaHeight + level_.ball.radius;
        if (previous.z > contactHeight && ball.position.z <= contactHeight)
        {
            const float fraction = (previous.z - contactHeight) / (previous.z - ball.position.z);
            const glm::vec3 contact = glm::mix(previous, ball.position, fraction);
            const bool inPit =
                std::any_of(level_.holes.begin(), level_.holes.end(),
                            [&](const BoardHole& hole)
                            {
                                return hole.radius > 0 && glm::distance(hole.center, glm::vec2(contact)) <=
                                                              hole.radius * throatScale;
                            });
            // Only a pit or the outside of the frame leads this deep. Both lose the ball,
            // but only a pit triggers the lava impact flash.
            frame_.falling = true;
            ++frame_.losses;
            frame_.fallOrigin = contact;
            frame_.lavaFlash = inPit ? 1.f : 0.f;
        }
    }
    frame_.grassTrail.update(frame_.tick, level_.ball.radius, frame_.falling ? std::nullopt : contacts.floor,
                             frame_.falling ? std::nullopt : contacts.landing);
    updateCheckpoint();
    updateGoal();
    return frame_.falling ? 0.f : contacts.impactImpulse;
}

void BoardSimulation::updateCheckpoint()
{
    std::optional<std::size_t> charging;
    for (std::size_t i = 0; i < level_.checkpoints.size(); ++i)
    {
        const auto& checkpoint = level_.checkpoints[i];
        if (frame_.floorContact && !frame_.falling && frame_.activeCheckpoint != i &&
            glm::distance(checkpoint.center, glm::vec2(frame_.ball.position)) < checkpoint.captureRadius())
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
        frame_.visitedCheckpoints[*charging] = true;
        frame_.chargingCheckpoint.reset();
        checkpointTicks_ = 0;
    }
    frame_.checkpointHold = float(checkpointTicks_) / float(checkpointTicks);
}

void BoardSimulation::updateGoal()
{
    const float distance = glm::distance(glm::vec2(frame_.ball.position), level_.goal);
    frame_.goal = frame_.floorContact && !frame_.falling && distance < level_.goalRadius ? GoalState::InGoal
                                                                                         : GoalState::Outside;
    const bool settled = frame_.goal == GoalState::InGoal &&
                         distance < level_.goalRadius * captureRadiusFactor &&
                         glm::length(frame_.ball.velocity) <= captureSpeed;
    settledTicks_ = settled ? settledTicks_ + 1 : 0;
    frame_.goalHold = float(settledTicks_) / float(captureTicks);
    if (settledTicks_ == captureTicks)
    {
        frame_.goal = GoalState::Complete;
        frame_.ball.velocity = {};
        frame_.ball.angularVelocity = glm::vec3(0);
        frame_.floorContact->tangentialSpeed = 0;
    }
}

} // namespace vt
