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
    expect(!trigger.advance(true), "A completed hold fires once");

    WorldFrame world;
    world.ball.position = {1, 0, .4f};
    world.ball.velocity = {.5f, 0, 0};
    world.floorContact = FloorContact{};
    expect(HoldZone{{0, 0}, 1.5f}.holds(world), "A zone holds a ball rolling inside it");
    expect(!HoldZone{{0, 0}, 1}.holds(world), "The border of a zone is outside");
    expect(!HoldZone{{1, 0}, 0}.holds(world), "An empty zone never holds the ball");
    expect(!HoldZone{{0, 0}, 1.5f, .4f}.holds(world), "A zone can require a slow ball");
    world.falling = true;
    expect(!HoldZone{{0, 0}, 1.5f}.holds(world), "A zone ignores a lost ball");
    world.falling = false;
    world.floorContact.reset();
    expect(!HoldZone{{0, 0}, 1.5f}.holds(world), "A zone ignores a ball in the air");
}
} // namespace vt::checks
