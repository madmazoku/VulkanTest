#pragma once

#include "level/floor_seat.h"
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace vt
{
// A circle on the floor and the pace at which the ball counts as staying in it.
struct HoldZone
{
    glm::vec2 center{0};
    float radius = 0; // An empty zone never holds the ball.
    float maxSpeed = std::numeric_limits<float>::infinity();
};

// The ball activates the object by staying in the zone for this many simulation steps in a row.
struct HoldRule
{
    HoldZone zone;
    unsigned ticks = 1;
};

// What an object may change in the current run. The simulation implements it for each object in turn.
class RunControl
{
  public:
    // From now on a lost ball returns to the centre of the object.
    virtual void respawnHere() = 0;
    // Remembers that the object was visited and reports it.
    virtual void captureCheckpoint() = 0;
    // Stops the ball and the clock.
    virtual void finish() = 0;

  protected:
    ~RunControl() = default;
};

// Something fixed to the board. The seat tells the mesh builder how to join it to the terrain.
// A derived class brings its own seat, trigger, data and behaviour. Drawing belongs to the view and the
// renderer. The object itself never changes: its state in a run is an ObjectState of the simulation.
class BoardObject
{
  public:
    virtual ~BoardObject() = default;
    BoardObject(const BoardObject&) = delete;
    BoardObject& operator=(const BoardObject&) = delete;

    // A zero seat radius leaves the floor alone, for objects that only stand on it or hang on a wall.
    const FloorSeat& seat() const
    {
        return seat_;
    }
    // The complete silhouette, in metres. Walls, holes and flowers keep out of it.
    float outerRadius() const
    {
        return outerRadius_;
    }
    // Empty for objects that the ball does not activate.
    virtual std::optional<HoldRule> holdRule() const
    {
        return {};
    }

    // The events of a run. By default an object ignores them.
    // The run starts. The ball is not on the board yet.
    virtual void onRunStart(RunControl&) const {}
    // The ball has met the hold rule. Not sent while the ball already respawns here.
    virtual void onHold(RunControl&) const {}

  protected:
    BoardObject(FloorSeat seat, float outerRadius) : seat_(std::move(seat)), outerRadius_(outerRadius) {}

  private:
    FloorSeat seat_;
    float outerRadius_;
};

using BoardObjects = std::vector<std::shared_ptr<const BoardObject>>;

// The objects of one class, in board order. They live as long as the list.
template <typename Object> std::vector<const Object*> objectsOf(const BoardObjects& objects)
{
    std::vector<const Object*> result;
    for (const auto& object : objects)
        if (const auto* match = dynamic_cast<const Object*>(object.get()))
            result.push_back(match);
    return result;
}

// The places of these objects in the list. They number the object states of a run.
template <typename Object> std::vector<std::size_t> indicesOf(const BoardObjects& objects)
{
    std::vector<std::size_t> result;
    for (std::size_t i = 0; i < objects.size(); ++i)
        if (dynamic_cast<const Object*>(objects[i].get()))
            result.push_back(i);
    return result;
}

// The first object of a class, or null.
template <typename Object> const Object* firstOf(const BoardObjects& objects)
{
    for (const auto& object : objects)
        if (const auto* match = dynamic_cast<const Object*>(object.get()))
            return match;
    return nullptr;
}
} // namespace vt
