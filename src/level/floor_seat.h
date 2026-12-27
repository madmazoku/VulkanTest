#pragma once

#include <cstdint>
#include <glm/vec2.hpp>
#include <memory>
#include <span>

namespace vt
{
enum class BoardMaterial : std::uint8_t;

// Quintic Hermite weight. Its slope and curvature vanish at both joins.
float smootherStep(float t);

// How a surface meets its rim. Derivatives point outward from the centre, in board units.
struct SeatEdge
{
    float height = 0;
    float slope = 0;
    float curvature = 0;
};

// The lowest and the highest point of a shape, measured from the slab.
struct HeightRange
{
    float low = 0, high = 0;
};

// The surface an object brings into the floor. Any smooth shape will do: a hill, a cup or a saddle.
// Heights are measured from the slab and offsets from the centre of the seat, in board units.
class SeatShape
{
  public:
    virtual ~SeatShape() = default;
    // Inside the rim.
    virtual float height(glm::vec2 offset) const = 0;
    // On the rim in this unit direction. The apron continues the surface without a crease,
    // so highlights cross the joint unbroken.
    virtual SeatEdge edge(glm::vec2 direction) const = 0;
    virtual HeightRange heights() const = 0;
    // Where the mesh needs rings of vertices to follow the shape, in seat radii, ascending.
    virtual std::span<const float> rings() const = 0;
};

// How an object standing on the floor is built into the terrain. The ground under it is levelled to
// a tilted plane, the floor is cut out and an apron joins the object to its surroundings.
// The builder knows nothing else about the object.
struct FloorSeat
{
    glm::vec2 center{0};
    float radius = 0; // A zero radius disables the seat.
    // The numbers below are in seat radii.
    float rim = 1;                          // Outer edge of the object, where the apron starts.
    std::shared_ptr<const SeatShape> shape; // Empty for a flat slab.
    // A disc of its own material in the middle. It may lie deeper than the slab.
    float centerMaterialRadius = 0;
    BoardMaterial centerMaterial{};

    // The apron starts exactly at the stone rim.
    static constexpr float apronWidth = .42f;
    // Radius of the cut in the floor, in board units.
    float socketRadius() const
    {
        return (rim + apronWidth) * radius;
    }
    // Height of the slab above the levelled ground, in board units.
    float rise() const
    {
        return .060f * radius;
    }
    // Height of the shape above the slab. The apron brings it to zero together with its slope and curvature.
    float shapeHeight(glm::vec2 position) const;
};
} // namespace vt
