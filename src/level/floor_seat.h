#pragma once

#include "level/outline.h"
#include <cstdint>
#include <glm/mat2x2.hpp>
#include <memory>
#include <span>
#include <vector>

namespace vt
{
// Quintic Hermite weight. Its slope and curvature vanish at both joins.
float smootherStep(float t);

// How a surface meets its rim. The rim need not be level: all three may change along it.
struct SeatEdge
{
    float height = 0;
    glm::vec2 slope{0};     // First derivatives along X and Y.
    glm::mat2 curvature{0}; // Second derivatives.
    bool operator==(const SeatEdge&) const = default;
};

// The lowest and the highest point of a shape, measured from its reference plane.
struct HeightRange
{
    float low = 0, high = 0;
};

// The surface an object brings into the floor. Any smooth shape will do: a hill, a cup or a saddle.
// Heights are measured from the reference plane and offsets from the centre of the seat, in metres.
class SeatShape
{
  public:
    virtual ~SeatShape() = default;
    // Inside the rim.
    virtual float height(glm::vec2 offset) const = 0;
    // At this point of the rim. The ground continues the surface without a crease,
    // so highlights cross the joint unbroken.
    virtual SeatEdge edge(glm::vec2 offset) const = 0;
    virtual HeightRange heights() const = 0;
};

// The pieces of a slab. They number the corners of the rim first and then these points inside it.
struct SeatMesh
{
    std::vector<glm::vec2> points;
    std::vector<std::vector<std::uint32_t>> faces; // Counterclockwise, of any shape. Flat or nearly so.
};

// How an object standing on the floor is built into the terrain. The floor is cut out along the rim, the
// object fills the cut and the ground around it comes up or down to the rim.
// The builder knows nothing else about the object.
struct FloorSeat
{
    glm::vec2 center{0}; // Where the ball respawns, and the origin of the shape.
    Outline rim = {};    // Of any form. An empty one leaves the floor alone.
    SeatMesh mesh = {};  // Needed to follow a shape. An empty one is filled from corner to corner.
    std::shared_ptr<const SeatShape> shape = {}; // Empty for a level platform.

    // How far from the rim the ground changes, in metres.
    static constexpr float reach = 1.2f;
    bool cutsFloor() const
    {
        return !rim.outline.empty();
    }
    // Whether the ground has to follow the shape outside the rim.
    bool bendsGround() const;
    // Offset defined by the object alone. Outside the rim it continues the surface and fades.
    float shapeHeight(glm::vec2 position) const;
};

// A disc. The mesh gets a circle of points at each of these radii, which ascend and stay below the outer one.
FloorSeat roundSeat(glm::vec2 center, float radius, std::shared_ptr<const SeatShape> shape = {},
                    std::span<const float> rings = {});
} // namespace vt
