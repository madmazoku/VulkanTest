#pragma once

#include "level/altar_artwork.h"
#include "level/body_shape.h"
#include "level/floor_seat.h"
#include "level/object_behavior.h"
#include "level/outline.h"
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace vt
{
// A piece of an object that lies on the floor, with its own material.
struct ObjectPart
{
    FloorArea area;
    BoardMaterial material;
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

// Everything an object is made of. Any part may be missing.
struct ObjectDesign
{
    FloorSeat seat = {};                 // Without a rim it leaves the floor alone.
    std::vector<ObjectPart> parts = {};  // What covers the floor. Later parts lie over earlier ones.
    std::vector<ObjectBody> bodies = {}; // What stands on the seat. The ball hits it.
    std::optional<AltarArtwork> altar = {};
    // The ball resting here occupies the object. Defaults to the inside of the rim, or to the parts.
    std::optional<FloorArea> pad = {};
    std::optional<HoldZone> site = {}; // Where the behaviour notices the ball.
    std::shared_ptr<const ObjectBehavior> behavior = {};
    float roomRadius = 0; // The free circle the object asks for, in metres. Other objects stay out.
};

// Something fixed to the board. It never changes: its state in a run is an ObjectState of the simulation.
// Drawing belongs to the view and the renderer.
class BoardObject
{
  public:
    explicit BoardObject(ObjectDesign design);
    BoardObject(const BoardObject&) = delete;
    BoardObject& operator=(const BoardObject&) = delete;

    const FloorSeat& seat() const
    {
        return design_.seat;
    }
    // Conservative circle around the seat, the floor parts and the room the object asks for, in metres.
    float outerRadius() const
    {
        return outerRadius_;
    }
    // Whether the seat or a part comes closer to this floor than the gap.
    bool overlapsFloor(const FloorArea& area, float gap = 0) const;
    bool overlapsFloor(const Outline& outline, float gap) const;
    std::span<const ObjectPart> parts() const
    {
        return design_.parts;
    }
    std::span<const ObjectBody> bodies() const
    {
        return design_.bodies;
    }
    const std::optional<AltarArtwork>& altar() const
    {
        return design_.altar;
    }
    const std::optional<FloorArea>& pad() const
    {
        return design_.pad;
    }
    const std::optional<HoldZone>& site() const
    {
        return design_.site;
    }
    // Null for an object that only stands there.
    const ObjectBehavior* behavior() const
    {
        return design_.behavior.get();
    }
    // Empty where the ground shows.
    std::optional<BoardMaterial> materialAt(glm::vec2 point) const;
    // Whether the ball resting at this floor point counts as occupying the object.
    bool occupies(glm::vec2 point) const;

  private:
    ObjectDesign design_;
    float outerRadius_;
};

using BoardObjects = std::vector<std::shared_ptr<const BoardObject>>;
} // namespace vt
