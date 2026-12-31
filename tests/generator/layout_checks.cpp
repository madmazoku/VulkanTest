#include "generator/maze_layout.h"
#include "generator/random_level.h"
#include "generator_checks.h"
#include "level/altar.h"
#include "level/board_error.h"
#include "level/pit.h"
#include <algorithm>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>

namespace vt::checks
{
namespace
{
// Four rooms almost meet in a point there. The walls used to turn away from each other and left a slit.
// The first seed selects the original retry of seed 13, whose earlier layout now fits the larger altars.
void closeJointChecks()
{
    struct Joint
    {
        std::uint32_t seed;
        glm::vec2 place;
    };
    for (const auto& [seed, place] : {Joint{387276970u, {-8.266f, -.277f}}, Joint{30, {2.199f, -12.692f}},
                                      Joint{166, {-4.564f, 13.876f}}})
    {
        LevelLayout level;
        float nearest = 100;
        for (const auto& axis : generateMaze(level, seed).axes())
            nearest = std::min(nearest, distanceTo(place, axis));
        expectNear({{nearest, 0, .02}}, "Walls around almost common corners of four rooms meet");
    }
}

void checkLayout(std::uint32_t seed, const LevelDefinition& layout)
{
    const auto pits = pitsOf(layout.layout);
    // The level keeps the areas of the walls, so draw the same maze again for its lines.
    LevelLayout drawn;
    const auto maze = generateMaze(drawn, seed);
    const auto axes = maze.axes();
    expect(!axes.empty() && layout.layout.halfSize == glm::vec2(16, 20) && pits.size() >= 12 &&
               pits.size() <= 16,
           "Each seed includes a full maze and its hazards");
    expect(layout.layout.objects.size() == 4 && objectsOf<StartAltar>(layout.layout.objects).size() == 1 &&
               objectsOf<GoalAltar>(layout.layout.objects).size() == 1 &&
               objectsOf<CheckpointAltar>(layout.layout.objects).size() == 2,
           "Each seed has one start, one goal and two checkpoints");
    for (const auto& passage : maze.passages)
        for (const auto& pit : pits)
            expect(distanceTo(pit.center, passage) > pit.radius + 1.5f * ballRadius,
                   "The ball can cross each selected portal without jumping a pit");
    for (const auto& object : layout.layout.objects)
    {
        const auto& site = object->seat();
        const float clearance = object->outerRadius() + wallFillet;
        expect(glm::all(glm::lessThanEqual(glm::abs(site.center) + clearance, layout.layout.halfSize)),
               "All four altar arrows must fit inside the frame");
        for (const auto& axis : axes)
            expect(distanceTo(site.center, axis) >= clearance + partitionHalfWidth,
                   "An altar arrow must clear wall bases");
        for (const auto& pit : pits)
            expect(glm::distance(site.center, pit.center) >= object->outerRadius() + pit.radius,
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
} // namespace

void layoutChecks()
{
    closeJointChecks();
    const auto checkSeed = [](std::uint32_t seed)
    {
        try
        {
            checkLayout(seed, makeRandomLevel(seed));
        }
        catch (const BoardError& error)
        {
            std::fprintf(stderr, "Layout seed %u: %s\n", static_cast<unsigned>(seed), error.what());
            expect(false, "Every sampled seed must pass the level check");
        }
    };
    forEachParallel(1000, checkSeed);
}
} // namespace vt::checks
