#include "level/altar.h"
#include "level_checks.h"
#include <cmath>
#include <glm/geometric.hpp>

namespace vt::checks
{
namespace
{
// Rises along X and sinks along Y, so its rim has a different height, slope and curvature everywhere.
class Saddle : public SeatShape
{
  public:
    static constexpr float bend = .2f;
    explicit Saddle(float rimRadius) : rimRadius_(rimRadius) {}
    float height(glm::vec2 offset) const override
    {
        return bend * (offset.x * offset.x - offset.y * offset.y);
    }
    SeatEdge edge(glm::vec2 direction) const override
    {
        const float along = bend * (direction.x * direction.x - direction.y * direction.y);
        return {along * rimRadius_ * rimRadius_, 2 * along * rimRadius_, 2 * along};
    }
    HeightRange heights() const override
    {
        const float highest = bend * rimRadius_ * rimRadius_;
        return {-highest, highest};
    }
    std::span<const float> rings() const override
    {
        static constexpr float radii[] = {.25f, .5f, .75f, 1.f};
        return radii;
    }

  private:
    float rimRadius_;
};

// One-sided derivatives at this distance from the centre. A negative step looks inward.
SeatEdge measure(const FloorSeat& seat, glm::vec2 direction, float distance, float step)
{
    const auto at = [&](float offset) { return seat.shapeHeight(direction * (distance + offset)); };
    const auto slope = [&](float h) { return (4 * at(h) - 3 * at(0) - at(2 * h)) / (2 * h); };
    const auto curvature = [&](float h) { return (at(0) - 2 * at(h) + at(2 * h)) / (h * h); };
    // The second estimate cancels the leading error of the first.
    return {at(0), slope(step), 2 * curvature(step) - curvature(2 * step)};
}
} // namespace

void floorSeatChecks()
{
    FloorSeat seat;
    seat.radius = 1;
    seat.rim = 1.1f;
    seat.shape = std::make_shared<Saddle>(seat.rim * seat.radius);
    bool matches = true, joins = true, settles = true;
    for (int i = 0; i < 16; ++i)
    {
        const float angle = .1f + .3927f * float(i);
        const glm::vec2 direction(std::cos(angle), std::sin(angle));
        const auto edge = seat.shape->edge(direction);
        const float rim = seat.rim * seat.radius;
        const auto inside = measure(seat, direction, rim, -.005f),
                   outside = measure(seat, direction, rim, .005f);
        matches &= std::abs(inside.height - edge.height) < 1e-5f &&
                   std::abs(inside.slope - edge.slope) < .01f &&
                   std::abs(inside.curvature - edge.curvature) < .25f;
        joins &= std::abs(outside.height - edge.height) < 1e-5f &&
                 std::abs(outside.slope - edge.slope) < .01f &&
                 std::abs(outside.curvature - edge.curvature) < .25f;
        const auto ground = measure(seat, direction, seat.socketRadius(), -.005f);
        settles &= std::abs(ground.height) < 1e-5f && std::abs(ground.slope) < .01f &&
                   std::abs(ground.curvature) < .25f && seat.shapeHeight(2.f * direction) == 0;
    }
    expect(matches, "The saddle reports its own height, slope and curvature at the rim");
    expect(joins, "The apron continues a saddle without a step, a crease or a jump in curvature");
    expect(settles, "The apron of a saddle meets the ground just as smoothly");

    const StartAltar hill({-1, 2}, .6f, .2f), slab({-1, 2}, .6f, 0);
    const GoalAltar cup({3, 1}, .9f, .3f);
    const auto middle = [](const BoardObject& altar)
    { return altar.seat().shapeHeight(altar.seat().center); };
    expectNear({{middle(hill), .2f},
                {hill.seat().shape->heights().high, .2f},
                {middle(cup), -.3f},
                {cup.seat().shape->heights().low, -.3f}},
               "The start and the goal bring their own hill and cup");
    expect(!slab.seat().shape && middle(slab) == 0, "An altar without a hill is a flat slab");
}
} // namespace vt::checks
