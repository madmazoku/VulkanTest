#include "play/ball_site.h"
#include "play_checks.h"

namespace vt::checks
{
void ballSiteChecks()
{
    WorldFrame world;
    world.ball.position = {1, 0, .4f};
    const auto disc = [](glm::vec2 center, float radius) { return FloorArea::disc(center, radius); };
    expect(ballInArea(disc({0, 0}, 1.5f), world), "An area holds a ball in the air above it");
    world.floorContact = FloorContact{};
    expect(ballInArea(disc({0, 0}, 1.5f), world), "An area holds a ball rolling inside it");
    expect(!ballInArea(disc({0, 0}, 1), world), "The border of an area is outside");
    expect(!ballInArea(disc({1, 0}, 0), world), "An empty area never holds the ball");
    expect(ballInArea({{{0, -1}, {1, 1}}, .5f}, world), "A strip follows its segment");
    expect(!ballInArea({{{0, -1}, {0, 1}}, .5f}, world), "Points beside a strip stay outside");
    world.fall = Fall{};
    expect(!ballInArea(disc({0, 0}, 1.5f), world), "An area ignores a lost ball");
}
} // namespace vt::checks
