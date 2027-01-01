#include "play/ball_site.h"

namespace vt
{
bool ballInArea(const FloorArea& area, const WorldFrame& world)
{
    return !world.fall && area.contains(glm::vec2(world.ball.position));
}
} // namespace vt
