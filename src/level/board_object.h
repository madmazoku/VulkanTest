#pragma once

#include "level/floor_seat.h"
#include "level/geometry2d.h"
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace vt
{
enum class BoardMaterial : std::uint8_t;

// The points of the floor closer to the axis than the radius. An axis of zero length makes a disc.
struct FloorArea
{
    Segment2 axis;
    float radius = 0;

    static FloorArea disc(glm::vec2 center, float radius)
    {
        return {{center, center}, radius};
    }
    bool contains(glm::vec2 point) const
    {
        return distanceTo(point, axis) < radius;
    }
    bool overlaps(const FloorArea& other) const
    {
        return distanceTo(axis, other.axis) < radius + other.radius;
    }
};

// A piece of an object that lies on the floor, with its own material.
struct ObjectPart
{
    FloorArea area;
    BoardMaterial material;
    bool customPaint = false; // The object's own drawing covers this part instead of the material map.
};

// An area on the floor and the pace at which the ball counts as staying in it.
struct HoldZone
{
    FloorArea area;
    float maxSpeed = std::numeric_limits<float>::infinity();

    static HoldZone disc(glm::vec2 center, float radius,
                         float maxSpeed = std::numeric_limits<float>::infinity())
    {
        return {FloorArea::disc(center, radius), maxSpeed};
    }
    bool contains(glm::vec2 point) const
    {
        return area.contains(point);
    }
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
// A derived class brings its own seat, parts, trigger, data and behaviour. Drawing belongs to the view and
// the renderer. The object itself never changes: its state in a run is an ObjectState of the simulation.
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
    // Conservative circle around the floor footprint and any additional artwork, in metres.
    float outerRadius() const
    {
        return outerRadius_;
    }
    // The cut in the terrain and all floor parts. Objects without either have no floor footprint.
    std::span<const FloorArea> footprint() const
    {
        return footprint_;
    }
    bool overlapsFloor(const FloorArea& area) const;
    // What the object covers the floor with. Later parts lie over earlier ones.
    std::span<const ObjectPart> parts() const
    {
        return parts_;
    }
    // Empty where the ground shows.
    std::optional<BoardMaterial> materialAt(glm::vec2 point) const;
    std::optional<BoardMaterial> customMaterialAt(glm::vec2 point) const;
    // Whether the ball resting at this floor point counts as occupying the object.
    // Defaults to the seat circle when present, otherwise to the object's floor parts.
    virtual bool occupies(glm::vec2 point) const;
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
    BoardObject(FloorSeat seat, float artworkRadius = 0, std::vector<ObjectPart> parts = {});

  private:
    const ObjectPart* partAt(glm::vec2 point) const;
    FloorSeat seat_;
    float outerRadius_;
    std::vector<ObjectPart> parts_;
    std::vector<FloorArea> footprint_;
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
