#include "level/altar.h"
#include "level/builtin_levels.h"
#include "level_checks.h"
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>

namespace vt::checks
{
void layoutChecks()
{
    for (std::uint32_t seed = 0; seed < 1000; ++seed)
    {
        const auto layout = makeRandomLevel(seed);
        expect(layout.layout.maze && layout.layout.halfSize == glm::vec2(16, 20) &&
                   layout.layout.holes.size() >= 12 && layout.layout.holes.size() <= 16,
               "Each seed includes a full maze and its hazards");
        expect(layout.layout.objects.size() == 4 &&
                   objectsOf<StartAltar>(layout.layout.objects).size() == 1 &&
                   objectsOf<GoalAltar>(layout.layout.objects).size() == 1 &&
                   objectsOf<CheckpointAltar>(layout.layout.objects).size() == 2,
               "Each seed has one start, one goal and two checkpoints");
        for (const auto& passage : layout.layout.maze->passages)
            for (const auto& hole : layout.layout.holes)
                expect(distanceTo(hole.center, passage) > hole.radius + 1.5f * ballRadius,
                       "The ball can cross each selected portal without jumping a pit");
        for (const auto& object : layout.layout.objects)
        {
            const auto& site = object->seat();
            const float clearance = object->outerRadius() + MazeLayout::fillet;
            expect(glm::all(glm::lessThanEqual(glm::abs(site.center) + clearance, layout.layout.halfSize)),
                   "All four altar arrows must fit inside the frame");
            for (const auto& axis : layout.layout.maze->axes)
                expect(distanceTo(site.center, axis) >= clearance + MazeLayout::halfWidth,
                       "An altar arrow must clear wall bases");
            for (const auto& hole : layout.layout.holes)
                expect(glm::distance(site.center, hole.center) >= object->outerRadius() + hole.radius,
                       "Altar arrows must stay clear of pit rims");
            for (const auto& other : layout.layout.objects)
                expect(object == other || glm::distance(site.center, other->seat().center) >=
                                              site.socketRadius() + other->seat().socketRadius(),
                       "The sockets of two altars must not overlap");
        }
        if (const auto* goal = firstOf<GoalAltar>(layout.layout.objects))
            expect(glm::distance(startPlace(layout.layout).center, goal->seat().center) >= 3.5f,
                   "The start and the goal must be separated");
    }
}
} // namespace vt::checks
