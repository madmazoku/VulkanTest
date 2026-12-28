#include "play/simulation.h"
#include "level/validate_level.h"
#include "play/ball_contacts.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <span>
#include <utility>

namespace vt
{
namespace
{
constexpr float gravity = 9.81f;
constexpr float steepestTiltDegrees = 60;
constexpr float fallPlaybackRate = .55f;
constexpr float fallSlowdownSeconds = .14f;

glm::vec2 finiteTilt(glm::vec2 command, float angle)
{
    if (!std::isfinite(command.x) || !std::isfinite(command.y) || !std::isfinite(angle))
        return glm::vec2(0);
    const float magnitude = glm::length(command);
    return command / std::max(1.0f, magnitude) * glm::radians(std::clamp(angle, 0.0f, steepestTiltDegrees));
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
float fallPlayback(std::uint64_t ticks)
{
    const float seconds = float(ticks) * BoardSimulation::stepSeconds;
    return glm::mix(1.0f, fallPlaybackRate, glm::smoothstep(0.f, fallSlowdownSeconds, seconds));
}

bool overPit(std::span<const BoardHole> holes, glm::vec2 point)
{
    return std::any_of(holes.begin(), holes.end(), [&](const BoardHole& hole)
                       { return glm::distance(hole.center, point) <= hole.radius * throatScale; });
}
} // namespace

class BoardSimulation::ObjectRun final : public RunControl
{
  public:
    ObjectRun(WorldFrame& frame, std::size_t object, StepEvents& events)
        : frame_(frame), object_(object), events_(events)
    {
    }

    void respawnHere() override
    {
        frame_.respawnObject = object_;
    }
    void captureCheckpoint() override
    {
        frame_.objects[object_].visited = true;
        events_.add(CheckpointCaptured(object_));
    }
    void finish() override
    {
        frame_.finished = true;
        frame_.ball.velocity = {};
        frame_.ball.angularVelocity = glm::vec3(0);
        if (frame_.floorContact)
            frame_.floorContact->tangentialSpeed = 0;
        events_.add(RunFinished());
    }

  private:
    WorldFrame& frame_;
    std::size_t object_;
    StepEvents& events_;
};

BoardSimulation::BoardSimulation(LevelDefinition level)
{
    reset(level);
}

void BoardSimulation::reset(LevelDefinition level)
{
    validateLevel(level);
    const glm::vec2 limits = level.layout.halfSize - ballRadius;
    level.layout.spawn = glm::clamp(level.layout.spawn, -limits, limits);
    validatePlacement(level);
    if (!mesh_ || !mesh_->matches(level.layout, level.physics.terrain))
        mesh_ = std::make_shared<const BoardMesh>(level);
    level_ = level;
    frame_ = {};
    start_ = startPlace(level_.layout);
    frame_.objects.resize(level_.layout.objects.size());
    heldObjects_.clear();
    StepEvents events; // Nothing is reported before the first step.
    for (std::size_t i = 0; i < level_.layout.objects.size(); ++i)
    {
        const auto& object = *level_.layout.objects[i];
        ObjectRun run(frame_, i, events);
        object.onRunStart(run);
        if (const auto rule = object.holdRule())
            heldObjects_.push_back({i, rule->zone, HoldTrigger(rule->ticks)});
    }
    spawnBall();
}

void BoardSimulation::spawnBall()
{
    const glm::vec2 spawn = frame_.respawnObject ? level_.layout.objects[*frame_.respawnObject]->seat().center
                                                 : level_.layout.spawn;
    frame_.ball = {};
    frame_.ball.position = glm::vec3(spawn, mesh_->floorHeight(spawn) + ballRadius);
    frame_.riseAboveSupport = 0;
    lastSupportZ_ = frame_.ball.position.z;
    frame_.floorContact = FloorContact{mesh_->materialAt(BoardSurface::Floor, glm::vec3(spawn, 0)), 0, spawn};
    updateTrail(frame_.floorContact);
    refreshOccupancy();
}

void BoardSimulation::restartWithPhysics(const PhysicsSettings& settings)
{
    auto candidate = level_;
    candidate.physics = settings;
    reset(candidate);
}

float BoardSimulation::hopSpeed() const
{
    // A button gives the same 1.5-radius rise as a full flick on level ground (v^2 = 2gh).
    return std::sqrt(3.f * gravity * ballRadius);
}

StepEvents BoardSimulation::step(const StepInput& input)
{
    // The board keeps following the controller after the run is finished; only the ball stays settled.
    frame_.tiltRadians = finiteTilt(input.tilt, input.maxAngleDegrees);
    if (frame_.finished)
        return {};
    ++frame_.tick;
    if (input.liftSpeed > 0 && frame_.floorContact && !frame_.fall)
    {
        // The supported ball inherits one release velocity. Measured acceleration still acts in flight.
        frame_.ball.velocity.z = std::max(frame_.ball.velocity.z, std::min(input.liftSpeed, hopSpeed()));
    }
    // In board coordinates a translating floor accelerates a free ball in the opposite direction.
    const glm::vec3 acceleration = boardGravity(frame_.tiltRadians) - input.boardAcceleration;
    const glm::vec3 previous = frame_.ball.position;
    // The rate follows the time that has passed before this step.
    const float playback = frame_.fall ? fallPlayback(frame_.tick - 1 - frame_.fall->startTick) : 1.f;
    const auto contacts =
        advanceBall(*mesh_, level_.physics.ball, frame_.ball, acceleration, stepSeconds * playback);
    frame_.floorContact = contacts.floor;
    updateRunStart();
    updateSupport();
    StepEvents events;
    if (!frame_.fall)
        detectLavaContact(previous, events);
    else if (advanceFall(events))
        return events;
    if (!frame_.fall && contacts.impactImpulse > 0)
        events.add(BallImpact(contacts.impactImpulse, contacts.impactTarget));
    if (!frame_.fall && contacts.landing)
        events.add(BallLanded());
    updateTrail(contacts.floor, contacts.landing);
    refreshOccupancy();
    advanceObjectTriggers(events);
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

void BoardSimulation::updateTrail(const std::optional<FloorContact>& support,
                                  const std::optional<FloorContact>& landing)
{
    const auto marking = [&](const std::optional<FloorContact>& contact)
    {
        const bool marks = contact && !frame_.fall && mesh_->properties(contact->material).keepsTrail;
        return marks ? contact : std::nullopt;
    };
    frame_.grassTrail.update(frame_.tick, marking(support), marking(landing));
}

void BoardSimulation::detectLavaContact(glm::vec3 previous, StepEvents& events)
{
    const glm::vec3 current = frame_.ball.position;
    const float contactHeight = lavaHeight + ballRadius;
    if (previous.z <= contactHeight || current.z > contactHeight)
        return;
    const float fraction = (previous.z - contactHeight) / (previous.z - current.z);
    const glm::vec3 contact = glm::mix(previous, current, fraction);
    // Only a pit or the outside of the frame leads this deep. Both lose the ball,
    // but only a pit has lava to hit.
    frame_.fall = Fall{contact, frame_.tick, overPit(mesh_->holes(), glm::vec2(contact))};
    ++frame_.losses;
    events.add(BallLost());
}

bool BoardSimulation::advanceFall(StepEvents& events)
{
    if (frame_.tick - frame_.fall->startTick < lossPresentationTicks)
        return false;
    frame_.fall.reset();
    spawnBall();
    ++frame_.respawns;
    events.add(BallRespawned());
    return true;
}

void BoardSimulation::refreshOccupancy()
{
    for (std::size_t i = 0; i < level_.layout.objects.size(); ++i)
        frame_.objects[i].occupied = frame_.floorContact && !frame_.fall &&
                                     level_.layout.objects[i]->occupies(glm::vec2(frame_.ball.position));
}

void BoardSimulation::advanceObjectTriggers(StepEvents& events)
{
    for (auto& held : heldObjects_)
        if (held.trigger.advance(frame_.respawnObject != held.index && ballInZone(held.zone, frame_)))
        {
            ObjectRun run(frame_, held.index, events);
            level_.layout.objects[held.index]->onHold(run);
        }
    for (const auto& held : heldObjects_)
        frame_.objects[held.index].hold = frame_.respawnObject == held.index ? 0.f : held.trigger.progress();
}
} // namespace vt
