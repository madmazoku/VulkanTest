#include "level/altar.h"
#include "level/contour.h"
#include "level_checks.h"
#include <algorithm>
#include <array>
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
    SeatEdge edge(glm::vec2 offset) const override
    {
        return {height(offset), 2 * bend * glm::vec2(offset.x, -offset.y),
                glm::mat2(2 * bend, 0, 0, -2 * bend)};
    }
    HeightRange heights() const override
    {
        const float highest = bend * rimRadius_ * rimRadius_;
        return {-highest, highest};
    }

  private:
    float rimRadius_;
};

// Waves along X, so the two shores of a bay have different heights and slopes.
class Waves : public SeatShape
{
  public:
    static constexpr float rise = .2f, pitch = 1.1f;
    float height(glm::vec2 offset) const override
    {
        return rise * std::sin(pitch * offset.x);
    }
    SeatEdge edge(glm::vec2 offset) const override
    {
        return {height(offset),
                {rise * pitch * std::cos(pitch * offset.x), 0},
                glm::mat2(-pitch * pitch * height(offset), 0, 0, 0)};
    }
    HeightRange heights() const override
    {
        return {-rise, rise};
    }
};

// A slab as wide as the saddle below, with a notch on one side.
FloorSeat notchedSeat()
{
    FloorSeat seat;
    seat.rim = makeOutline({{-1, -1}, {-1, 1}, {-.3f, 1}, {0, -.2f}, {.3f, 1}, {1, 1}, {1, -1}});
    return seat;
}

struct Derivatives
{
    float height, slope, curvature;
};

// Along this direction.
Derivatives along(const SeatEdge& edge, glm::vec2 direction)
{
    return {edge.height, glm::dot(edge.slope, direction), glm::dot(direction, edge.curvature * direction)};
}

// One-sided derivatives at this point. A negative step looks back.
Derivatives measure(const FloorSeat& seat, glm::vec2 start, glm::vec2 direction, float step)
{
    const auto at = [&](float offset) { return seat.shapeHeight(start + offset * direction); };
    const auto slope = [&](float h) { return (4 * at(h) - 3 * at(0) - at(2 * h)) / (2 * h); };
    const auto curvature = [&](float h) { return (at(0) - 2 * at(h) + at(2 * h)) / (h * h); };
    // The second estimate cancels the leading error of the first.
    return {at(0), slope(step), 2 * curvature(step) - curvature(2 * step)};
}

// An uneven rim with a wide bay, a narrow one and sharp corners.
void unevenRimChecks()
{
    FloorSeat seat;
    seat.rim = makeOutline({{-3.1f, -2.2f},
                            {3.3f, -2.7f},
                            {5.2f, .1f},
                            {2.9f, 2.3f},
                            {2.6f, -.9f},
                            {-.3f, -.8f},
                            {-.4f, 2.4f},
                            {-1.1f, 2.5f},
                            {-1.3f, -.4f},
                            {-1.6f, 2.5f},
                            {-3.2f, 2.1f}});
    seat.shape = std::make_shared<Waves>();
    expect(seat.bendsGround(), "An uneven rim changes the ground around it");
    const auto& corners = seat.rim.outline;
    bool joins = true;
    for (std::size_t i = 0; i < corners.size(); ++i)
    {
        const auto a = corners[i], b = corners[(i + 1) % corners.size()];
        const auto outward = -inwardNormal(a, b), middle = .5f * (a + b);
        const auto edge = along(seat.shape->edge(middle), outward);
        const auto outside = measure(seat, middle, outward, .005f);
        joins &= std::abs(outside.height - edge.height) < 1e-5f &&
                 std::abs(outside.slope - edge.slope) < .01f &&
                 std::abs(outside.curvature - edge.curvature) < .25f;
    }
    expect(joins, "The ground continues every side of an uneven rim with its slope and curvature");

    constexpr float step = .1f;
    float fold = 0; // The largest change of the slope from one step to the next.
    for (float x = -4.5f; x < 6.6f; x += step)
        for (float y = -4.1f; y < 3.9f; y += step)
            for (const auto next : {glm::vec2(step, 0), glm::vec2(0, step)})
            {
                const glm::vec2 p(x, y);
                fold = std::max(fold, std::abs(seat.shapeHeight(p + next) - 2 * seat.shapeHeight(p) +
                                               seat.shapeHeight(p - next)) /
                                          step);
            }
    expect(fold < .14f, "Shores of different heights meet in the middle of a bay without a fold");
}
} // namespace

void floorSeatChecks()
{
    unevenRimChecks();
    constexpr float radius = 1.1f;
    const auto seat = roundSeat({0, 0}, radius, std::make_shared<Saddle>(radius), std::array{.3f, .6f, .9f});
    const auto& corners = seat.rim.outline;
    bool matches = true, joins = true, settles = true;
    for (int i = 0; i < 16; ++i)
    {
        // In the middle of a side its normal points away from the centre.
        const auto side = std::size_t(i) * corners.size() / 16;
        const auto middle = .5f * (corners[side] + corners[side + 1]);
        const float rim = glm::length(middle);
        const auto direction = middle / rim;
        const auto edge = along(seat.shape->edge(middle), direction);
        const auto inside = measure(seat, middle, direction, -.005f),
                   outside = measure(seat, middle, direction, .005f);
        matches &= std::abs(inside.height - edge.height) < 1e-5f &&
                   std::abs(inside.slope - edge.slope) < .01f &&
                   std::abs(inside.curvature - edge.curvature) < .25f;
        joins &= std::abs(outside.height - edge.height) < 1e-5f &&
                 std::abs(outside.slope - edge.slope) < .01f &&
                 std::abs(outside.curvature - edge.curvature) < .25f;
        const auto ground = measure(seat, middle + FloorSeat::reach * direction, direction, -.005f);
        settles &= std::abs(ground.height) < 1e-5f && std::abs(ground.slope) < .01f &&
                   std::abs(ground.curvature) < .25f && seat.shapeHeight(2.4f * direction) == 0;
    }
    expect(matches, "The saddle reports its own height, slope and curvature at the rim");
    expect(joins, "The ground continues a saddle without a step, a crease or a jump in curvature");
    expect(settles, "The ground beside a saddle becomes level just as smoothly");

    float covered = 0;
    auto points = corners;
    points.insert(points.end(), seat.mesh.points.begin(), seat.mesh.points.end());
    for (const auto& face : seat.mesh.faces)
    {
        std::vector<glm::vec2> around;
        for (const auto index : face)
            around.push_back(points[index]);
        covered += contourArea(around);
    }
    expectNear({{covered, contourArea(corners), 1e-4}}, "The rings of a disc fill its rim");

    const auto notched = notchedSeat();
    expect(contourArea(notched.rim.outline) > 0 && notched.rim.contains({-.6f, .8f}) &&
               !notched.rim.contains({0, .8f}) && notched.rim.closerThan(.31f, glm::vec2(0, 1)) &&
               !notched.rim.closerThan(.2f, glm::vec2(0, 1)) && notched.shapeHeight({0, 0}) == 0,
           "A rim may have inward corners and run in either direction");

    const auto hill = startAltar({-1, 2}, .6f, .2f), slab = startAltar({-1, 2}, .6f, 0),
               cup = goalAltar({3, 1}, .9f, .3f);
    const auto middle = [](const auto& altar) { return altar->seat().shapeHeight(altar->seat().center); };
    expectNear({{middle(hill), .2f},
                {hill->seat().shape->heights().high, .2f},
                {middle(cup), -.3f},
                {cup->seat().shape->heights().low, -.3f}},
               "The start and the goal bring their own hill and cup");
    expect(!slab->seat().shape && middle(slab) == 0, "An altar without a hill is a flat slab");
}
} // namespace vt::checks
