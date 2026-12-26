#include "play/simulation.h"
#include "level/altar.h"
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
constexpr unsigned lossPresentationTicks = 72; // 0.6 seconds after reaching lava at 120 Hz.
constexpr unsigned flashTicks = 60;            // Leave 0.1 seconds of calm before respawn.
static_assert(flashTicks < lossPresentationTicks);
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
    level.start = glm::clamp(level.start, -limits, limits);
    validatePlacement(level);
    if (!mesh_ || !mesh_->matches(level))
        mesh_ = std::make_shared<const BoardMesh>(level);
    level_ = level;
    frame_ = {};
    spawnBall(level_.start);
    heldObjects_.clear();
    for (const auto& object : level_.objects())
        if (const auto rule = object->holdRule())
            heldObjects_.push_back({object, rule->zone, HoldTrigger(rule->ticks)});
    lossTicks_ = 0;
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

void BoardSimulation::restartWithPhysics(const PhysicsSettings& settings)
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
    if (!frame_.runStartTick &&
        glm::distance(glm::vec2(frame_.ball.position), level_.start) > level_.startRadius)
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
    // but only a pit triggers the lava impact flash.
    frame_.falling = true;
    ++frame_.losses;
    frame_.fallOrigin = contact;
    frame_.lavaFlash = overPit(mesh_->holes(), glm::vec2(contact)) ? 1.f : 0.f;
    events.add(BallLost());
}

bool BoardSimulation::advanceFall(StepEvents& events)
{
    ++lossTicks_;
    if (frame_.lavaFlash > 0.f)
        frame_.lavaFlash = std::max(0.f, 1.f - float(lossTicks_) / flashTicks);
    if (lossTicks_ < lossPresentationTicks)
        return false;
    spawnBall(frame_.activeCheckpoint ? level_.checkpoints[*frame_.activeCheckpoint].center : level_.start);
    frame_.falling = false;
    ++frame_.respawns;
    lossTicks_ = 0;
    events.add(BallRespawned());
    return true;
}

void BoardSimulation::updateObjects(StepEvents& events)
{
    const HoldZone goal{level_.goal, level_.goalRadius};
    frame_.goal = ballInZone(goal, frame_) ? GoalState::InGoal : GoalState::Outside;
    for (auto& [object, zone, trigger] : heldObjects_)
        if (trigger.advance(canActivate(*object) && ballInZone(zone, frame_)))
            activate(*object, events);
    showHolds();
}

bool BoardSimulation::canActivate(const BoardObject& object) const
{
    const auto* checkpoint = dynamic_cast<const CheckpointAltar*>(&object);
    return !checkpoint || frame_.activeCheckpoint != checkpoint->index();
}

void BoardSimulation::activate(const BoardObject& object, StepEvents& events)
{
    if (const auto* checkpoint = dynamic_cast<const CheckpointAltar*>(&object))
        captureCheckpoint(checkpoint->index(), events);
    else if (dynamic_cast<const GoalAltar*>(&object))
        finishRun(events);
}

void BoardSimulation::captureCheckpoint(std::size_t index, StepEvents& events)
{
    frame_.activeCheckpoint = index;
    frame_.visitedCheckpoints[index] = true;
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
    for (const auto& [object, zone, trigger] : heldObjects_)
    {
        const auto* checkpoint = dynamic_cast<const CheckpointAltar*>(object.get());
        if (checkpoint && canActivate(*object) && trigger.progress() > 0)
        {
            frame_.chargingCheckpoint = checkpoint->index();
            frame_.checkpointHold = trigger.progress();
        }
        else if (dynamic_cast<const GoalAltar*>(object.get()))
            frame_.goalHold = trigger.progress();
    }
}

} // namespace vt
