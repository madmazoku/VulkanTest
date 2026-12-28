#include "play/hold_trigger.h"
#include "play_checks.h"

namespace vt::checks
{
void holdTriggerChecks()
{
    HoldTrigger trigger(3);
    expect(!trigger.advance(true) && !trigger.advance(true) && near(trigger.progress(), 2.f / 3.f),
           "A hold trigger reports its progress before firing");
    expect(!trigger.advance(false) && trigger.progress() == 0, "A break restarts the hold");
    trigger.advance(true);
    trigger.advance(true);
    expect(trigger.advance(true) && trigger.progress() == 1, "An unbroken hold fires on the last step");
    expect(!trigger.advance(true) && trigger.progress() == 1, "A completed hold stays at one and fires once");
    expect(!trigger.advance(false) && trigger.progress() == 0, "Leaving the zone rearms the trigger");
    HoldTrigger instant(1);
    expect(!instant.advance(false) && instant.advance(true) && !instant.advance(true),
           "A one-tick hold fires only inside the zone");
    bool rejected = false;
    try
    {
        HoldTrigger invalid(0);
    }
    catch (const std::invalid_argument&)
    {
        rejected = true;
    }
    expect(rejected, "A zero-tick hold is invalid");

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
