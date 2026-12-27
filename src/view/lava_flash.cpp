#include "view/lava_flash.h"
#include "play/simulation.h"
#include <algorithm>

namespace vt
{
namespace
{
constexpr unsigned flashTicks = BoardSimulation::ticksPerSecond / 2;
static_assert(flashTicks < BoardSimulation::lossPresentationTicks, "Leave a moment of calm before respawn");
} // namespace

float lavaFlash(const WorldFrame& world)
{
    if (!world.fall || !world.fall->intoLava)
        return 0;
    return std::max(0.f, 1.f - float(world.tick - world.fall->startTick) / flashTicks);
}
} // namespace vt
