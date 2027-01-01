#include "play/ball_site.h"
#include "play_checks.h"

namespace vt::checks
{
void ballSiteChecks()
{
    WorldFrame world;
    world.ball.position = {1, 0, .4f};
    world.ball.velocity = {.5f, 0, 0};
    world.floorContact = FloorContact{};
    expect(ballInZone(HoldZone::disc({0, 0}, 1.5f), world), "A zone holds a ball rolling inside it");
    expect(!ballInZone(HoldZone::disc({0, 0}, 1), world), "The border of a zone is outside");
    expect(!ballInZone(HoldZone::disc({1, 0}, 0), world), "An empty zone never holds the ball");
    expect(!ballInZone(HoldZone::disc({0, 0}, 1.5f, .4f), world), "A zone can require a slow ball");
    expect(ballInZone(HoldZone{{{{0, -1}, {1, 1}}, .5f}}, world), "A capsule hold zone follows its segment");
    expect(!ballInZone(HoldZone{{{{0, -1}, {0, 1}}, .5f}}, world),
           "Points beside a capsule hold zone stay outside");
    world.fall = Fall{};
    expect(!ballInZone(HoldZone::disc({0, 0}, 1.5f), world), "A zone ignores a lost ball");
    world.fall.reset();
    world.floorContact.reset();
    expect(!ballInZone(HoldZone::disc({0, 0}, 1.5f), world), "A zone ignores a ball in the air");
}
} // namespace vt::checks
