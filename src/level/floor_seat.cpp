#include "level/floor_seat.h"
#include "level/contour.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vector_relational.hpp>
#include <utility>

namespace vt
{
float smootherStep(float t)
{
    t = glm::clamp(t, 0.f, 1.f);
    return t * t * t * (t * (6.f * t - 15.f) + 10.f);
}

namespace
{
// Continues the edge of a shape to one point outside. Every part of the rim counts with the sixth power of
// its closeness. The nearest part alone would leave a fold or a step where two shores of a bay are equally
// near.
class EdgeBlend
{
  public:
    EdgeBlend(const FloorSeat& seat, glm::vec2 point) : seat_(seat), point_(point) {}

    void add(const Segment2& part)
    {
        // Short parts compared with their distance let two samples stand for each.
        constexpr float coarseness = .5f;
        const float length = glm::distance(part.a, part.b);
        const auto middle = .5f * (part.a + part.b);
        if (length > coarseness * distanceTo(point_, part))
        {
            add({part.a, middle});
            add({middle, part.b});
            return;
        }
        constexpr float gaussNode = .288675f; // From the middle, in lengths of the part.
        for (const float side : {-gaussNode, gaussNode})
        {
            const auto place = middle + side * (part.b - part.a);
            const auto offset = glm::dvec2(point_) - glm::dvec2(place);
            const double squared = glm::dot(offset, offset);
            const double weight = .5 * length / (squared * squared * squared);
            weight_ += weight;
            height_ += weight * continued(place);
        }
    }
    // The surface at this place of the rim, extended to the point.
    float continued(glm::vec2 place) const
    {
        const auto edge = seat_.shape->edge(place - seat_.center);
        const auto offset = point_ - place;
        return edge.height + glm::dot(edge.slope, offset) + .5f * glm::dot(offset, edge.curvature * offset);
    }
    float height() const
    {
        return float(height_ / weight_);
    }
    // Equals the distance to a long straight rim and changes smoothly everywhere.
    float distance() const
    {
        constexpr double straight = 3 * glm::pi<double>() / 8; // The integral of (1 + x^2)^-3.
        return float(std::pow(straight / weight_, 1. / 5));
    }

  private:
    const FloorSeat& seat_;
    glm::vec2 point_;
    double weight_ = 0, height_ = 0;
};
} // namespace

bool FloorSeat::bendsGround() const
{
    return shape && std::ranges::any_of(rim.outline, [&](glm::vec2 corner)
                                        { return shape->edge(corner - center) != SeatEdge{}; });
}

float FloorSeat::shapeHeight(glm::vec2 position) const
{
    if (!shape || glm::any(glm::greaterThan(position, rim.high + reach)) ||
        glm::any(glm::lessThan(position, rim.low - reach)))
        return 0;
    if (rim.contains(position))
        return shape->height(position - center);
    EdgeBlend blend(*this, position);
    constexpr float touching = 1.e-4f;
    const auto nearest = nearestOnContour(rim.outline, position);
    if (glm::distance(position, nearest) < touching)
        return blend.continued(nearest);
    for (std::size_t i = 0; i < rim.outline.size(); ++i)
        blend.add({rim.outline[i], rim.outline[(i + 1) % rim.outline.size()]});
    // The weight is flat at the rim, so the slope and the curvature stay as they are there.
    return blend.height() * (1 - smootherStep(blend.distance() / reach));
}

FloorSeat roundSeat(glm::vec2 center, float radius, std::shared_ptr<const SeatShape> shape,
                    std::span<const float> rings)
{
    constexpr float sideLength = .16f; // Short enough for a bowl to look round.
    const auto directions =
        circleDirections(4 * std::max(6, int(std::ceil(glm::half_pi<float>() * radius / sideLength))));
    const auto sides = static_cast<std::uint32_t>(directions.size());
    FloorSeat seat;
    seat.center = center;
    seat.shape = std::move(shape);
    seat.rim = makeOutline(circleContour(center, radius, directions));
    auto& [points, triangles] = seat.mesh;
    points.push_back(center);
    for (const float ring : rings)
        for (const auto direction : directions)
            points.push_back(center + ring * direction);
    // The rim is the last ring, but its corners have the first numbers.
    const auto corner = [&](std::size_t ring, std::uint32_t i)
    {
        const auto inner = sides + 1 + static_cast<std::uint32_t>(ring) * sides;
        return (ring < rings.size() ? inner : 0) + i % sides;
    };
    for (std::uint32_t i = 0; i < sides; ++i)
        triangles.push_back({sides, corner(0, i), corner(0, i + 1)});
    for (std::size_t ring = 0; ring < rings.size(); ++ring)
        for (std::uint32_t i = 0; i < sides; ++i)
        {
            const auto a = corner(ring, i), b = corner(ring + 1, i), c = corner(ring + 1, i + 1),
                       d = corner(ring, i + 1);
            triangles.push_back({a, b, c});
            triangles.push_back({a, c, d});
        }
    return seat;
}
} // namespace vt
