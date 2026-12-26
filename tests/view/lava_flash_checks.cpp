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
    expect(lavaFlash(world) == 0.f, "No flash without a contact with lava");
    world.lavaContactTick = world.tick;
    expect(lavaFlash(world) == 1.f, "The flash starts at full strength");
    world.tick += 30;
    expect(std::abs(lavaFlash(world) - .5f) < .0001f, "The impact is still active after 0.25 seconds");
    world.tick += 30;
    expect(lavaFlash(world) == 0.f, "The flash and heat pulse end before the camera leaves the pit");
    world.tick = *world.lavaContactTick + BoardSimulation::lossPresentationTicks;
    expect(lavaFlash(world) == 0.f, "The flash stays off until the respawn");
}
} // namespace vt::checks
