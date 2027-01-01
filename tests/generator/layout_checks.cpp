#include "generator/blob.h"
#include "generator/maze_layout.h"
#include "generator/random_level.h"
#include "generator_checks.h"
#include "level/altar.h"
#include "level/area_fill.h"
#include "level/area_outline.h"
#include "level/board_error.h"
#include "level/pit.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>
#include <vector>

namespace vt::checks
{
namespace
{
// Four rooms almost meet in a point there. The walls used to turn away from each other and left a slit.
// The first seed draws the layout that seed 13 had before the altars and pits changed.
void closeJointChecks()
{
    struct Joint
    {
        std::uint32_t seed;
        glm::vec2 place;
    };
    for (const auto& [seed, place] : {Joint{1161830884u, {-8.266f, -.277f}}, Joint{30, {2.199f, -12.692f}},
                                      Joint{166, {-4.564f, 13.876f}}})
    {
        LevelLayout level;
        float nearest = 100;
        for (const auto& axis : generateMaze(level, seed).axes())
            nearest = std::min(nearest, distanceTo(place, axis));
        expectNear({{nearest, 0, .02}}, "Walls around almost common corners of four rooms meet");
    }
}

std::size_t roundedPits(const LevelLayout& level)
{
    return static_cast<std::size_t>(
        std::ranges::count(level.areas, BoardMaterial::Hole, &BoardArea::material));
}

// The stones come after the gravel, the rounded pits and the walls.
std::vector<AreaOutline> stonesOf(const LevelLayout& level, std::size_t wallCount)
{
    const std::size_t first = 1 + roundedPits(level) + wallCount;
    auto stones = outlinesOf(level, SurfaceLevel::Wall);
    std::erase_if(stones, [&](const AreaOutline& outline) { return outline.area < first; });
    return stones;
}

// The ball needs this much between two feet.
void checkStones(const LevelLayout& level, const Maze& maze)
{
    constexpr float room = 2 * (ballRadius + wallFillet);
    const auto stones = stonesOf(level, maze.walls.size());
    bool open = true, around = true;
    for (const auto& stone : stones)
    {
        for (const auto& passage : maze.passages)
            open &= !stone.closerThan(room, passage);
        around &= glm::all(glm::lessThan(glm::max(-stone.low, stone.high) + room, level.halfSize));
        for (const auto& axis : maze.axes())
            around &= !stone.closerThan(room + partitionHalfWidth, axis);
        for (const auto& pit : pitsOf(level))
            around &= !stone.closerThan(room, pit);
        for (const auto* altar : altarsOf(level.objects))
            around &= !stone.closerThan(room + altar->outerRadius(), altar->seat().center);
        for (const auto& other : stones)
            around &= &other == &stone || !stone.closerThan(room, other);
    }
    expect(!stones.empty(), "Every maze has some stones on the open floor");
    expect(open, "Stones stay off the passages");
    expect(around, "The ball can roll around every stone");
}

// Where the hexagonal columns of one level stand.
std::vector<AreaOutline> columnsOf(const LevelLayout& level, SurfaceLevel surfaceLevel)
{
    auto columns = outlinesOf(level, surfaceLevel);
    std::erase_if(columns, [](const AreaOutline& outline)
                  { return !outline.fill || outline.material == BoardMaterial::Hole; });
    return columns;
}

void checkColumns(const LevelLayout& level)
{
    bool molten = true, apart = true;
    for (const auto& pit : columnsOf(level, SurfaceLevel::Pit))
        molten &= materialIn(level.materials, pit.material).molten;
    expect(molten, "The hexagonal pits of a maze are lava");
    auto solid = outlinesOf(level, SurfaceLevel::Pit);
    for (auto& wall : outlinesOf(level, SurfaceLevel::Wall))
        solid.push_back(std::move(wall));
    for (const auto& floor : columnsOf(level, SurfaceLevel::Floor))
    {
        for (const auto& other : solid)
            apart &= !floor.closerThan(wallFillet, other);
        for (const auto* altar : altarsOf(level.objects))
            apart &= !floor.closerThan(wallFillet + altar->outerRadius(), altar->seat().center);
    }
    expect(apart, "A floor of columns keeps clear of walls, pits and altars");
}

std::vector<const BoardObject*> plantersOf(const LevelLayout& level)
{
    std::vector<const BoardObject*> planters;
    for (const auto& object : level.objects)
        if (!object->altar())
            planters.push_back(object.get());
    return planters;
}

// A planter may stand on a passage, so the ball must fit between it and everything around it.
void checkPlanters(const LevelLayout& level)
{
    constexpr float room = 2 * (ballRadius + wallFillet);
    bool around = true;
    for (const auto* planter : plantersOf(level))
    {
        const auto& rim = planter->seat().rim;
        around &= glm::all(glm::lessThan(glm::max(-rim.low, rim.high) + room, level.halfSize));
        for (const auto kind : {SurfaceLevel::Pit, SurfaceLevel::Wall})
            for (const auto& other : outlinesOf(level, kind))
                around &= !rim.closerThan(room, other);
        for (const auto& other : level.objects)
            around &= other.get() == planter || !other->overlapsFloor(rim, room);
    }
    expect(around, "The ball can roll around every planter");
}

float farthestCorner(const Pit& pit)
{
    float farthest = 0;
    for (const auto corner : pit.outline)
        farthest = std::max(farthest, glm::distance(corner, pit.center));
    return farthest;
}

void checkLayout(std::uint32_t seed, const LevelDefinition& layout)
{
    const auto pits = pitsOf(layout.layout);
    // The level keeps the areas of the walls, so draw the same maze again for its lines.
    LevelLayout drawn;
    const auto maze = generateMaze(drawn, seed);
    const auto axes = maze.axes();
    checkStones(layout.layout, maze);
    checkColumns(layout.layout);
    checkPlanters(layout.layout);
    const auto rounded = roundedPits(layout.layout);
    expect(!axes.empty() && layout.layout.halfSize == glm::vec2(16, 20) && rounded >= 12 && rounded <= 16,
           "Each seed includes a full maze and its hazards");
    const auto altars = altarsOf(layout.layout.objects);
    expect(altars.size() == 4 && altarsOf(layout.layout.objects, AltarKind::Start).size() == 1 &&
               altarsOf(layout.layout.objects, AltarKind::Goal).size() == 1 &&
               altarsOf(layout.layout.objects, AltarKind::Checkpoint).size() == 2,
           "Each seed has one start, one goal and two checkpoints");
    for (const auto& passage : maze.passages)
        for (const auto& pit : pits)
            expect(!pit.closerThan(2.5f * ballRadius, passage),
                   "The ball can cross each selected portal without jumping a pit");
    for (const auto* object : altars)
    {
        const auto& site = object->seat();
        const float clearance = object->outerRadius() + wallFillet;
        expect(glm::all(glm::lessThanEqual(glm::abs(site.center) + clearance, layout.layout.halfSize)),
               "All four altar arrows must fit inside the frame");
        for (const auto& axis : axes)
            expect(distanceTo(site.center, axis) >= clearance + partitionHalfWidth,
                   "An altar arrow must clear wall bases");
        for (const auto& pit : pits)
            expect(!pit.closerThan(object->outerRadius(), site.center),
                   "Altar arrows must stay clear of pit rims");
        for (const auto* other : altars)
            expect(object == other || glm::distance(site.center, other->seat().center) >=
                                          object->outerRadius() + other->outerRadius(),
                   "The room of two altars must not overlap");
    }
    if (const auto* goal = findAltar(layout.layout.objects, AltarKind::Goal))
        expect(glm::distance(startPlace(layout.layout).center, goal->seat().center) >= 3.5f,
               "The start and the goal must be separated");
}
} // namespace

void blobChecks()
{
    constexpr float distance = .75f;
    const std::array one{Disc{{3, -2}, .7f}};
    const auto circle = blobContour(one);
    bool round = true;
    for (const auto p : circle)
        round &= std::abs(glm::distance(p, one[0].center) - one[0].radius) < .01f;
    expect(round && contourArea(circle) > 0, "One disc gives a circle");

    // A ring of discs around an empty place, and a bent chain.
    std::vector<Disc> ring;
    for (const auto direction : circleDirections(12))
        ring.push_back({1.5f * direction, .6f});
    const std::vector<Disc> chain{{{0, 0}, .7f}, {{distance, 0}, .8f}, {{distance, distance}, .7f}};
    for (const auto& discs : {ring, chain})
    {
        const auto outline = blobContour(discs);
        bool close = true, even = true;
        for (std::size_t i = 0; i < outline.size(); ++i)
        {
            float outside = 100;
            for (const auto& disc : discs)
                outside = std::min(outside, glm::distance(outline[i], disc.center) - disc.radius);
            close &= outside > -.02f && outside < blobSwell(discs.size()) + .02f;
            const float side = glm::distance(outline[i], outline[(i + 1) % outline.size()]);
            even &= side > .05f && side < .11f;
        }
        expect(close, "The outline follows the discs from outside");
        expect(even, "The sides of an outline have about the same length");
        expect(contourContains(outline, {0, 0}), "The outline goes around everything");
    }
}

void layoutChecks()
{
    closeJointChecks();
    std::atomic<int> pitCount = 0, longPits = 0;
    std::atomic<int> lavaPlates = 0, columnWalls = 0, columnFloors = 0, planters = 0;
    const auto checkSeed = [&](std::uint32_t seed)
    {
        try
        {
            const auto level = makeRandomLevel(seed);
            checkLayout(seed, level);
            lavaPlates += !columnsOf(level.layout, SurfaceLevel::Pit).empty();
            columnWalls += !columnsOf(level.layout, SurfaceLevel::Wall).empty();
            columnFloors += !columnsOf(level.layout, SurfaceLevel::Floor).empty();
            const auto planterCount = plantersOf(level.layout).size();
            planters += int(planterCount);
            expect(planterCount >= 1, "Every maze has a planter");
            for (const auto& pit : pitsOf(level.layout))
            {
                expect(pit.radius > .6f && pit.radius < 1.6f, "A pit does not outgrow its place");
                ++pitCount;
                longPits += farthestCorner(pit) > 1.25f * pit.radius;
            }
        }
        catch (const BoardError& error)
        {
            std::fprintf(stderr, "Layout seed %u: %s\n", static_cast<unsigned>(seed), error.what());
            expect(false, "Every sampled seed must pass the level check");
        }
    };
    forEachParallel(1000, checkSeed);
    std::printf("Generated pits: %d, %d of them far from round\n", pitCount.load(), longPits.load());
    expect(longPits > pitCount / 3, "Many pits are far from round");
    std::printf("Planters: %d\n", planters.load());
    expect(planters > 2500, "Nearly all mazes have room for three planters");
    std::printf("Mazes with hexagonal lava: %d, walls: %d, floors: %d\n", lavaPlates.load(),
                columnWalls.load(), columnFloors.load());
    expect(lavaPlates > 800 && columnWalls > 400 && columnFloors > 900, "Most mazes have hexagonal places");
}
} // namespace vt::checks
