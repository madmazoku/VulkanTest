#include "check/level_check.h"
#include "check_checks.h"
#include "level/altar.h"
#include "level/area_fill.h"
#include "level/board_error.h"
#include "level/builtin_levels.h"
#include <cmath>
#include <memory>
#include <string>

namespace vt::checks
{
namespace
{
// Room for a pit in the middle, a start and a goal in opposite corners.
LevelDefinition smallLevel()
{
    LevelDefinition level;
    level.layout.objects = {std::make_shared<StartAltar>(glm::vec2(-2.4f, -3.4f)),
                            std::make_shared<GoalAltar>(glm::vec2(1.9f, 2.9f))};
    return level;
}

// True when the check refuses a small level with this change.
template <typename Change> bool rejects(Change change)
{
    auto invalid = smallLevel();
    checkLevel(invalid);
    try
    {
        change(invalid);
        checkLevel(invalid);
    }
    catch (const BoardError&)
    {
        return true;
    }
    return false;
}

void wallAt(LevelDefinition& level, glm::vec2 p)
{
    level.layout.areas.push_back(wallArea({p, p + glm::vec2(.25f, 0)}));
}
} // namespace

void wallPlacementChecks()
{
    expect(rejects([](auto& l) { wallAt(l, {std::nanf(""), 0}); }),
           "Non-finite wall coordinates are rejected");
    expect(rejects([](auto& l) { wallAt(l, l.layout.objects[0]->seat().center); }),
           "The start must clear the wall foot");
    expect(rejects([](auto& l) { wallAt(l, l.layout.objects[1]->seat().center); }),
           "The finish must clear the wall foot");
    expect(rejects(
               [](auto& l)
               {
                   l.layout.objects.push_back(std::make_shared<CheckpointAltar>(glm::vec2(1, -2), .5f));
                   wallAt(l, {1, -2});
               }),
           "A checkpoint must clear the wall foot");
    expect(rejects(
               [](auto& l)
               {
                   l.layout.areas = {circularPit({0, 1}, .8f)};
                   wallAt(l, {0, 1});
               }),
           "The mouth of a shaft must clear the wall foot");
}

void throatChecks()
{
    expect(rejects([](auto& l) { l.layout.areas.push_back(circularPit({0, 0}, .45f)); }),
           "A throat narrower than the ball must be rejected");
    // The ball would fit through a round throat of this radius.
    expect(rejects([](auto& l) { l.layout.areas.push_back(circularPit({0, 0}, .5505f)); }),
           "The sphere must clear the inscribed faces of the throat");
    expect(!rejects([](auto& l) { l.layout.areas.push_back(circularPit({0, 0}, .56f)); }),
           "A throat slightly wider than the ball is valid");
    // Hexagonal columns leave no lip, so the ball needs less room. A single one is too narrow.
    const auto columnPit = [](float radius)
    {
        return [radius](auto& l)
        {
            l.layout.materials.push_back(columnBasalt(SurfaceLevel::Pit, {.width = .5f}));
            const auto material = static_cast<BoardMaterial>(l.layout.materials.size() - 1);
            l.layout.areas = {circleArea({0, 0}, radius, material)};
        };
    };
    expect(rejects(columnPit(.3f)), "The ball does not fit between the walls of one column");
    expect(!rejects(columnPit(.8f)), "A ring of columns leaves room for the ball");
}

namespace
{
void physicsValueChecks()
{
    expect(rejects([](auto& l) { l.physics.terrain.scale = 0; }), "Zero terrain wavelength is invalid");
    expect(rejects([](auto& l) { l.physics.terrain.relief = 1.05f * TerrainSettings::maxRelief; }),
           "Out-of-range relief is rejected");
    expect(rejects([](auto& l) { l.physics.ball.mass = -1; }), "A ball without mass must be rejected");
    expect(rejects([](auto& l) { l.physics.ball.inertiaRatio = 0; }), "Zero inertia must be rejected");
    expect(rejects([](auto& l) { l.physics.ball.material.slidingFriction = 1.0f; }),
           "Sliding friction above static friction must be rejected");
    expect(rejects([](auto& l) { l.physics.ball.inertiaRatio = -1; }), "A negative inertia must be rejected");
    expect(rejects([](auto& l) { l.physics.ball.material.rollingResistance = -.1f; }),
           "Negative resistance must be rejected");
}

void materialValueChecks()
{
    expect(rejects([](auto& l) { l.layout.materials[0].contact.restitution = 1.1f; }),
           "Unbounded restitution must be rejected");
    expect(rejects([](auto& l) { l.layout.materials[0].solidFinish = static_cast<SolidFinish>(99); }),
           "A material needs a known solid finish");
    expect(rejects([](auto& l) { l.layout.materials[0].level = static_cast<SurfaceLevel>(99); }),
           "A material needs a known level");
    expect(rejects([](auto& l) { l.layout.materials[0].molten = true; }) &&
               rejects([](auto& l) { l.layout.materials[1].molten = true; }),
           "Only a surface in a pit can be lava");
    expect(rejects([](auto& l) { l.layout.materials[0].grain = 1.5f; }), "Unbounded grain must be rejected");
    expect(rejects([](auto& l) { l.layout.materials[0].coarseness = -.1f; }), "Coarseness is a share");
    expect(rejects([](auto& l) { l.layout.materials[0].color.y = std::nanf(""); }), "A color must be valid");
    expect(rejects([](auto& l) { l.layout.materials.pop_back(); }), "A board needs all built-in materials");
    expect(rejects([](auto& l) { l.layout.frameMaterial = static_cast<BoardMaterial>(255); }) &&
               rejects([](auto& l) { l.layout.frameMaterial = BoardMaterial::Gravel; }),
           "The frame must use a material of a wall that exists on the board");
    const auto paveWith = [](std::size_t material)
    {
        return rejects(
            [&](auto& l)
            {
                l.layout.materials.push_back(l.layout.materials[0]);
                l.layout.areas = {circleArea({0, 0}, 1, static_cast<BoardMaterial>(material))};
            });
    };
    expect(!paveWith(defaultMaterials().size()), "A board can add materials of its own");
    expect(paveWith(defaultMaterials().size() + 1), "An area must use a material of the board");
    expect(rejects([](auto& l) { l.layout.materials.resize(257); }),
           "The number of a material must fit in one byte");
    expect(rejects(
               [](auto& l)
               {
                   auto& contour = l.layout.areas.emplace_back().contours.emplace_back();
                   contour.assign(2, glm::vec2(0));
               }),
           "A contour needs three corners");
    expect(
        rejects([](auto& l) { l.layout.areas = {circleArea({0, 0}, std::nanf(""), BoardMaterial::Gravel)}; }),
        "Non-finite contours are rejected");
}

void geometryValueChecks()
{
    expect(rejects([](auto& l) { l.layout.halfSize.x = ballRadius; }),
           "A board narrower than the ball must be rejected");
    expect(rejects([](auto& l)
                   { l.layout.objects[0] = std::make_shared<StartAltar>(glm::vec2(-2.5f, -3.5f), 0.f); }),
           "A start radius must be positive");
    expect(
        rejects([](auto& l)
                { l.layout.objects[1] = std::make_shared<GoalAltar>(glm::vec2(2.3f, 3.3f), std::nanf("")); }),
        "A non-finite goal must be rejected");
    expect(rejects([](auto& l) { l.layout.areas.push_back(circularPit({3.05f, 0}, .9f)); }) &&
               !rejects([](auto& l) { l.layout.areas.push_back(circularPit({2.9f, 0}, .9f)); }),
           "A pit must clear the rounded foot of the frame");
    expect(rejects([](auto& l) { l.layout.areas.push_back(circularPit({0, 0}, 0)); }),
           "A pit must have a size");
    expect(rejects(
               [](auto& l)
               {
                   l.layout.areas.push_back(circularPit({0, 0}, .6f));
                   l.layout.areas.push_back(circularPit({.5f, 0}, .6f));
               }),
           "Overlapping openings must be rejected");
    expect(rejects([](auto& l)
                   { l.layout.areas.push_back(circularPit(l.layout.objects[0]->seat().center, .6f)); }),
           "A pit cannot contain the start altar");
    expect(rejects(
               [](auto& l)
               {
                   l.layout.objects.clear();
                   l.layout.areas.push_back(circularPit(l.layout.spawn, .6f));
               }),
           "A pit cannot contain the spawn");
}

void objectPlacementChecks()
{
    expect(rejects([](auto& l)
                   { l.layout.objects[1] = std::make_shared<GoalAltar>(glm::vec2(l.layout.halfSize.x, 0)); }),
           "A goal outside the board bounds must be rejected");
    expect(rejects([](auto& l) { l.layout.objects[1] = std::make_shared<GoalAltar>(glm::vec2(2.45f, 3)); }),
           "The arrows of a goal must clear the foot of the frame");
    expect(rejects(
               [](auto& l)
               {
                   l.layout.objects.push_back(
                       std::make_shared<CheckpointAltar>(l.layout.objects[1]->seat().center, .5f));
               }),
           "A checkpoint overlapping the goal must be rejected");
    expect(rejects(
               [](auto& l)
               {
                   l.layout.objects.push_back(std::make_shared<CheckpointAltar>(glm::vec2(-1, 0), .6f));
                   l.layout.objects.push_back(std::make_shared<CheckpointAltar>(glm::vec2(-.5f, 0), .6f));
               }),
           "Overlapping checkpoints must be rejected");
    expect(rejects([](auto& l)
                   { l.layout.objects.push_back(std::make_shared<StartAltar>(glm::vec2(0, 0), .5f)); }),
           "A second start altar must be rejected");
    expect(rejects([](auto& l)
                   { l.layout.objects.push_back(std::make_shared<GoalAltar>(glm::vec2(0, 0), .5f)); }),
           "A second goal altar must be rejected");
    expect(rejects(
               [](auto& l)
               {
                   l.layout.objects.push_back(std::make_shared<CheckpointAltar>(glm::vec2(-2.5f, 3.5f), .5f));
                   l.layout.objects.push_back(std::make_shared<CheckpointAltar>(glm::vec2(2.5f, -3.5f), .5f));
                   l.layout.objects.push_back(std::make_shared<CheckpointAltar>(glm::vec2(0, 0), .5f));
               }),
           "More checkpoints than altar slots must be rejected");
}
std::string problemIn(auto change)
{
    auto level = smallLevel();
    change(level);
    try
    {
        checkLevel(level);
    }
    catch (const BoardError& error)
    {
        return error.what();
    }
    return {};
}
} // namespace

void levelValueChecks()
{
    physicsValueChecks();
    materialValueChecks();
    geometryValueChecks();
    objectPlacementChecks();
}

void problemReportChecks()
{
    const auto problem = [](auto change) { return problemIn(change); };
    expectEqual(problem([](auto& l) { l.layout.materials[3].contact.restitution = 2; }),
                "Material 3: restitution must be between 0 and 1",
                "The report names the material and its wrong property");
    expectEqual(
        problem([](auto& l) { l.layout.areas = {circularPit({0, 0}, .6f), circularPit({.5f, 0}, .6f)}; }),
        "Area 1 overlaps area 0", "The report names both pits");
    const auto checkpoint = [](glm::vec2 center) { return std::make_shared<CheckpointAltar>(center, .5f); };
    expectEqual(problem([&](auto& l) { l.layout.objects = {checkpoint({-1, 0}), checkpoint({-.8f, 0})}; }),
                "Object 1 overlaps object 0", "The report names both objects");
    expectEqual(problem(
                    [&](auto& l)
                    {
                        l.layout.areas = {circularPit({1, 0}, .6f)};
                        l.layout.objects = {checkpoint({1, 0})};
                    }),
                "Object 0 overlaps area 0", "The report names the object and the pit under it");
    const auto wallOverPit = [&](float y)
    {
        return problem(
            [&](auto& l)
            {
                l.layout.areas = {circularPit({0, 0}, .6f), wallArea({{-1, y}, {1, y}})};
                l.layout.objects = {checkpoint({0, -2.5f})};
            });
    };
    expectEqual(wallOverPit(.7f), "", "A wall can stand right at the edge of a pit");
    expectEqual(wallOverPit(.3f), "Area 0 is too narrow for the ball beside area 1",
                "The ball would get stuck between the wall and the pit");
}

void builtinLevelChecks()
{
    // The game shows these levels without a check.
    for (const auto& level :
         {LevelDefinition{}, makePrototypeLevel(), makeMaterialLevel(), makeColumnLevel(), makeBodyLevel()})
        checkLevel(level);
}

void startClampChecks()
{
    expectEqual(problemIn(
                    [](auto& l)
                    {
                        l.layout.objects.clear();
                        l.layout.spawn = {100, -100};
                    }),
                "The start does not fit inside the frame", "A start outside the frame must be rejected");
    expectEqual(problemIn([](auto& l) { l.layout.halfSize = {.45f, .45f}; }),
                "The board is smaller than the ball", "Board size check must account for the frame fillet");
    expectEqual(
        problemIn([](auto& l) { l.layout.objects = {std::make_shared<GoalAltar>(glm::vec2(0), .88f, 2.f)}; }),
        "Object 0 reaches into the lava", "A deep cup reaching into the lava must be rejected");
}
} // namespace vt::checks
