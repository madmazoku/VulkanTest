#include "play/simulation.h"
#include "view/lava_flash.h"
#include "view_checks.h"
#include <cmath>

namespace vt::checks
{
void lavaFlashChecks()
{
    WorldFrame world;
    world.tick = 500;
    expectEqual(lavaFlash(world), 0.f, "No flash without a contact with lava");
    world.fall = Fall{{}, world.tick, false};
    expectEqual(lavaFlash(world), 0.f, "No flash for a ball that fell beside the board");
    world.fall->intoLava = true;
    expectEqual(lavaFlash(world), 1.f, "The flash starts at full strength");
    world.tick += 30;
    expectNear({{lavaFlash(world), .5f, .0001}}, "The impact is still active after 0.25 seconds");
    world.tick += 30;
    expectEqual(lavaFlash(world), 0.f, "The flash and heat pulse end before the camera leaves the pit");
    world.tick = world.fall->startTick + BoardSimulation::lossPresentationTicks;
    expectEqual(lavaFlash(world), 0.f, "The flash stays off until the respawn");
}
} // namespace vt::checks
