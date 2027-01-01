#include "play/simulation.h"
#include "level/board_error.h"
#include "play/ball_contacts.h"
#include "play/ball_site.h"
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

bool overPit(std::span<const Pit> pits, glm::vec2 point)
{
    return std::any_of(pits.begin(), pits.end(), [&](const Pit& pit) { return pit.contains(point); });
}

// Where the ball is lost. Stones in a pit can stop it a little above the lava.
float lossHeight(std::span<const Pit> pits, glm::vec2 point)
{
    constexpr float margin = .01f;
    float bottom = lavaHeight;
    for (const auto& pit : pits)
        if (pit.bottom + margin > bottom && pit.contains(point))
            bottom = pit.bottom + margin;
    return bottom + ballRadius;
}
} // namespace

class BoardSimulation::ObjectRun final : public RunControl
{
  public:
    ObjectRun(WorldFrame& frame, const BoardMesh& mesh, std::size_t object, StepEvents& events)
        : frame_(frame), mesh_(mesh), object_(object), events_(events)
    {
    }

    bool ballOnFloor() const override
    {
        return frame_.floorContact && !frame_.fall;
    }
    float ballSpeed() const override
    {
        return glm::length(frame_.ball.velocity);
    }
    bool respawnHere() override
    {
        if (!mesh_.respawnPosition(mesh_.objects()[object_]->seat().center))
            return false;
        frame_.respawnObject = object_;
        return true;
    }
    bool respawnsHere() const override
    {
        return frame_.respawnObject == object_;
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
    void listenToTicks(bool listen) override
    {
        frame_.objects[object_].ticking = listen;
    }
    unsigned& counter() override
    {
        return frame_.objects[object_].counter;
    }
    void showProgress(float share) override
    {
        frame_.objects[object_].hold = share;
    }

  private:
    WorldFrame& frame_;
    const BoardMesh& mesh_;
    std::size_t object_;
    StepEvents& events_;
};

BoardSimulation::BoardSimulation(LevelDefinition level)
{
    reset(level);
}

void BoardSimulation::reset(LevelDefinition level)
{
    auto mesh = mesh_;
    if (!mesh || !mesh->matches(level.layout, level.physics.terrain))
        mesh = std::make_shared<const BoardMesh>(level);
    // Even at the top of the standard hop the ball centre remains below the wall top.
    if (mesh->wallClearance() < 2.5f * ballRadius)
        throw BoardError("The walls are too low above the terrain for a hop");

    WorldFrame frame;
    const auto& objects = mesh->objects();
    frame.objects.resize(objects.size());
    StepEvents events; // Nothing is reported before the first step.
    for (std::size_t i = 0; i < objects.size(); ++i)
    {
        ObjectRun run(frame, *mesh, i, events);
        if (const auto* behavior = objects[i]->behavior())
            behavior->onRunStart(run);
    }
    const auto start = startPlace(level.layout);
    const auto p = frame.respawnObject ? objects[*frame.respawnObject]->seat().center : level.layout.spawn;
    const auto spawn = mesh->respawnPosition(p);
    if (!spawn)
        throw BoardError("The board has no safe respawn position");

    // Publish only once the geometry and initial run are valid.
    mesh_ = std::move(mesh);
    level_ = std::move(level);
    frame_ = std::move(frame);
    start_ = start;
    spawnBall(*spawn);
}

void BoardSimulation::spawnBall(glm::vec3 position)
{
    frame_.ball = {};
    frame_.ball.position = position;
    frame_.riseAboveSupport = 0;
    lastSupportZ_ = position.z;
    const auto material = mesh_->floorMaterialAt(position);
    frame_.floorContact = FloorContact{material, 0, glm::vec2(position)};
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
    notifyObjects(events);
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
    const float contactHeight = lossHeight(mesh_->pits(), glm::vec2(current));
    if (previous.z <= contactHeight || current.z > contactHeight)
        return;
    const float fraction = (previous.z - contactHeight) / (previous.z - current.z);
    const glm::vec3 contact = glm::mix(previous, current, fraction);
    // Only a pit or the outside of the frame leads this deep. Both lose the ball,
    // but only a pit has lava to hit.
    frame_.fall = Fall{contact, frame_.tick, overPit(mesh_->pits(), glm::vec2(contact))};
    ++frame_.losses;
    events.add(BallLost());
}

bool BoardSimulation::advanceFall(StepEvents& events)
{
    if (frame_.tick - frame_.fall->startTick < lossPresentationTicks)
        return false;
    const auto p =
        frame_.respawnObject ? mesh_->objects()[*frame_.respawnObject]->seat().center : level_.layout.spawn;
    const auto position = mesh_->respawnPosition(p);
    if (!position)
        throw BoardError("The active respawn position is no longer safe");
    frame_.fall.reset();
    spawnBall(*position);
    ++frame_.respawns;
    events.add(BallRespawned());
    return true;
}

void BoardSimulation::refreshOccupancy()
{
    const auto& objects = mesh_->objects();
    for (std::size_t i = 0; i < objects.size(); ++i)
        frame_.objects[i].occupied =
            frame_.floorContact && !frame_.fall && objects[i]->occupies(glm::vec2(frame_.ball.position));
}

void BoardSimulation::notifyObjects(StepEvents& events)
{
    const auto& objects = mesh_->objects();
    for (std::size_t i = 0; i < objects.size(); ++i)
    {
        const auto* behavior = objects[i]->behavior();
        if (!behavior)
            continue;
        ObjectRun run(frame_, *mesh_, i, events);
        auto& state = frame_.objects[i];
        const auto& site = objects[i]->site();
        const bool inside = site && ballInArea(*site, frame_);
        if (inside != state.ballInside)
        {
            state.ballInside = inside;
            if (inside)
                behavior->onEnter(run);
            else
                behavior->onLeave(run);
        }
        if (state.ticking)
            behavior->onTick(run);
    }
}
} // namespace vt
