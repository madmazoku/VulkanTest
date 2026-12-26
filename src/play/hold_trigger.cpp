#include "play/hold_trigger.h"
#include <glm/geometric.hpp>

namespace vt
{
bool HoldZone::holds(const WorldFrame& world) const
{
    return world.floorContact && !world.falling &&
           glm::distance(center, glm::vec2(world.ball.position)) < radius &&
           glm::length(world.ball.velocity) <= maxSpeed;
}
} // namespace vt
