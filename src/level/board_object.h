#pragma once

#include "level/floor_seat.h"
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

// Something fixed to the board. The seat tells the mesh builder how to join it to the terrain.
// A derived class brings its own seat, trigger and data. Drawing belongs to the view and the renderer,
// the consequences of activation belong to the simulation.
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
    // The complete silhouette, in board units. Walls, holes and flowers keep out of it.
    float outerRadius() const
    {
        return outerRadius_;
    }
    // Empty for objects that the ball does not activate.
    virtual std::optional<HoldRule> holdRule() const
    {
        return {};
    }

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

// The first object of a class, or null.
template <typename Object> const Object* firstOf(const BoardObjects& objects)
{
    for (const auto& object : objects)
        if (const auto* match = dynamic_cast<const Object*>(object.get()))
            return match;
    return nullptr;
}
} // namespace vt
