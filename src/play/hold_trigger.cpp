#include "play/hold_trigger.h"
#include <glm/geometric.hpp>

namespace vt
{
bool ballInZone(const HoldZone& zone, const WorldFrame& world)
{
    return world.floorContact && !world.fall && zone.contains(glm::vec2(world.ball.position)) &&
           glm::length(world.ball.velocity) <= zone.maxSpeed;
}
} // namespace vt
