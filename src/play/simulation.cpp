#include "play/simulation.h"
#include "level/validate_level.h"
#include "play/ball_contacts.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vector_relational.hpp>
#include <span>
#include <stdexcept>
#include <utility>

namespace vt
{
namespace
{
constexpr float gravity = 9.81f;
constexpr float fallPlaybackRate = .55f;
constexpr float fallSlowdownSeconds = .14f;

glm::vec2 finiteTilt(glm::vec2 command, float angle)
{
    if (!std::isfinite(command.x) || !std::isfinite(command.y) || !std::isfinite(angle))
        return glm::vec2(0);
    const float magnitude = glm::length(command);
    return command / std::max(1.0f, magnitude) * glm::radians(std::clamp(angle, 0.0f, 60.0f));
}

// Gravity in the coordinates of a tilted board.
glm::vec3 boardGravity(glm::vec2 tiltRadians)
{
    const float angle = glm::length(tiltRadians);
    glm::vec3 result{0, 0, -gravity * std::cos(angle)};
    if (angle > 0)
        result += glm::vec3(gravity * std::sin(angle) * tiltRadians / angle, 0);
    return result;
}

// The fall slows down after the first contact with lava.
float fallPlayback(unsigned lossTicks)
{
    const float seconds = float(lossTicks) * BoardSimulation::stepSeconds;
    return glm::mix(1.0f, fallPlaybackRate, glm::smoothstep(0.f, fallSlowdownSeconds, seconds));
}

bool overPit(std::span<const BoardHole> holes, glm::vec2 point)
{
    return std::any_of(
        holes.begin(), holes.end(), [&](const BoardHole& hole)
        { return hole.radius > 0 && glm::distance(hole.center, point) <= hole.radius * throatScale; });
}
} // namespace

BoardSimulation::BoardSimulation(LevelDefinition level)
{
    reset(level);
}

void BoardSimulation::reset(LevelDefinition level)
{
    validateLevel(level);
    const glm::vec2 limits = level.halfSize - level.ball.radius;
    level.spawn = glm::clamp(level.spawn, -limits, limits);
    validatePlacement(level);
    if (!mesh_ || !mesh_->matches(level))
        mesh_ = std::make_shared<const BoardMesh>(level);
    level_ = level;
    frame_ = {};
    start_ = startPlace(level_);
    respawnPoint_ = start_.center;
    spawnBall(respawnPoint_);

    goalZone_ = {};
    if (const auto* goal = firstOf<GoalAltar>(level_.objects))
        goalZone_ = {goal->seat().center, goal->seat().radius};
    heldObjects_.clear();
    for (const auto& object : level_.objects)
    {
        std::optional<std::size_t> checkpoint;
        if (dynamic_cast<const CheckpointAltar*>(object.get()))
        {
            checkpoint = frame_.visitedCheckpoints.size();
            frame_.visitedCheckpoints.push_back(false);
        }
        if (const auto rule = object->holdRule())
            heldObjects_.push_back({object, rule->zone, HoldTrigger(rule->ticks), checkpoint});
    }
    lossTicks_ = 0;
}

void BoardSimulation::spawnBall(glm::vec2 spawn)
{
    frame_.ball = {};
    frame_.ball.position = glm::vec3(spawn, mesh_->floorHeight(spawn) + level_.ball.radius);
    frame_.lavaContactTick.reset();
    frame_.riseAboveSupport = 0;
    lastSupportZ_ = frame_.ball.position.z;
    frame_.floorContact = FloorContact{mesh_->materialAt(BoardSurface::Floor, glm::vec3(spawn, 0)), 0, spawn};
    frame_.grassTrail.update(frame_.tick, level_.ball.radius, frame_.floorContact);
}

void BoardSimulation::restartWithPhysics(const PhysicsSettings& settings)
{
    auto candidate = level_;
    candidate.setPhysicsSettings(settings);
    const float radius = candidate.ball.radius;
    if (radius >= candidate.wallHeight ||
        glm::any(glm::greaterThan(glm::abs(startPlace(candidate).center) + radius, candidate.halfSize)))
        throw std::invalid_argument("The ball does not fit at the start or inside the walls.");
    reset(candidate);
}

float BoardSimulation::hopSpeed() const
{
    // A button gives the same 1.5-radius rise as a full flick on level ground (v^2 = 2gh).
    return std::sqrt(3.f * gravity * level_.ball.radius);
}

StepEvents BoardSimulation::step(const StepInput& input)
{
    // The board keeps following the controller after the goal is complete; only the ball stays settled.
    frame_.tiltRadians = finiteTilt(input.tilt, input.maxAngleDegrees);
    if (frame_.goal == GoalState::Complete)
        return {};
    ++frame_.tick;
    if (input.liftSpeed > 0 && frame_.floorContact && !frame_.falling)
    {
        // The supported ball inherits one release velocity. Measured acceleration still acts in flight.
        frame_.ball.velocity.z = std::max(frame_.ball.velocity.z, std::min(input.liftSpeed, hopSpeed()));
    }
    // In board coordinates a translating floor accelerates a free ball in the opposite direction.
    const glm::vec3 acceleration = boardGravity(frame_.tiltRadians) - input.boardAcceleration;
    const glm::vec3 previous = frame_.ball.position;
    const float playback = frame_.falling ? fallPlayback(lossTicks_) : 1.f;
    const auto contacts = advanceBall(*mesh_, level_, frame_.ball, acceleration, stepSeconds * playback);
    frame_.floorContact = contacts.floor;
    updateRunStart();
    updateSupport();
    StepEvents events;
    if (!frame_.falling)
        detectLavaContact(previous, events);
    else if (advanceFall(events))
        return events;
    if (!frame_.falling && contacts.impactImpulse > 0)
        events.add(BallImpact(contacts.impactImpulse, contacts.impactTarget));
    if (!frame_.falling && contacts.landing)
        events.add(BallLanded());
    frame_.grassTrail.update(frame_.tick, level_.ball.radius, frame_.falling ? std::nullopt : contacts.floor,
                             frame_.falling ? std::nullopt : contacts.landing);
    updateObjects(events);
    return events;
}

void BoardSimulation::updateRunStart()
{
    if (!frame_.runStartTick && glm::distance(glm::vec2(frame_.ball.position), start_.center) > start_.radius)
        frame_.runStartTick = frame_.tick;
}

void BoardSimulation::updateSupport()
{
    if (frame_.floorContact)
        lastSupportZ_ = frame_.ball.position.z;
    frame_.riseAboveSupport = std::max(0.f, frame_.ball.position.z - lastSupportZ_);
}

void BoardSimulation::detectLavaContact(glm::vec3 previous, StepEvents& events)
{
    const glm::vec3 current = frame_.ball.position;
    const float contactHeight = lavaHeight + level_.ball.radius;
    if (previous.z <= contactHeight || current.z > contactHeight)
        return;
    const float fraction = (previous.z - contactHeight) / (previous.z - current.z);
    const glm::vec3 contact = glm::mix(previous, current, fraction);
    // Only a pit or the outside of the frame leads this deep. Both lose the ball,
    // but only a pit has lava to hit.
    frame_.falling = true;
    ++frame_.losses;
    frame_.fallOrigin = contact;
    if (overPit(mesh_->holes(), glm::vec2(contact)))
        frame_.lavaContactTick = frame_.tick;
    events.add(BallLost());
}

bool BoardSimulation::advanceFall(StepEvents& events)
{
    ++lossTicks_;
    if (lossTicks_ < lossPresentationTicks)
        return false;
    spawnBall(respawnPoint_);
    frame_.falling = false;
    ++frame_.respawns;
    lossTicks_ = 0;
    events.add(BallRespawned());
    return true;
}

void BoardSimulation::updateObjects(StepEvents& events)
{
    frame_.goal = ballInZone(goalZone_, frame_) ? GoalState::InGoal : GoalState::Outside;
    for (auto& held : heldObjects_)
        if (held.trigger.advance(canActivate(held) && ballInZone(held.zone, frame_)))
            activate(held, events);
    showHolds();
}

bool BoardSimulation::canActivate(const HeldObject& held) const
{
    return !held.checkpoint || frame_.activeCheckpoint != held.checkpoint;
}

void BoardSimulation::activate(const HeldObject& held, StepEvents& events)
{
    if (held.checkpoint)
        captureCheckpoint(*held.checkpoint, held.object->seat().center, events);
    else if (dynamic_cast<const GoalAltar*>(held.object.get()))
        finishRun(events);
}

void BoardSimulation::captureCheckpoint(std::size_t index, glm::vec2 center, StepEvents& events)
{
    frame_.activeCheckpoint = index;
    frame_.visitedCheckpoints[index] = true;
    respawnPoint_ = center;
    events.add(CheckpointCaptured(index));
}

void BoardSimulation::finishRun(StepEvents& events)
{
    frame_.goal = GoalState::Complete;
    frame_.ball.velocity = {};
    frame_.ball.angularVelocity = glm::vec3(0);
    frame_.floorContact->tangentialSpeed = 0;
    events.add(RunFinished());
}

void BoardSimulation::showHolds()
{
    frame_.chargingCheckpoint.reset();
    frame_.checkpointHold = 0;
    for (const auto& held : heldObjects_)
    {
        const float progress = held.trigger.progress();
        if (held.checkpoint)
        {
            if (!canActivate(held) || progress <= 0)
                continue;
            frame_.chargingCheckpoint = held.checkpoint;
            frame_.checkpointHold = progress;
        }
        else if (dynamic_cast<const GoalAltar*>(held.object.get()))
            frame_.goalHold = progress;
    }
}

} // namespace vt
