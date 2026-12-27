#include "level/altar.h"
#include "play/simulation.h"
#include "view/visual_geometry.h"
#include "view_checks.h"
#include <cstdint>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>
#include <memory>

namespace vt::checks
{
void gardenChecks()
{
    LevelDefinition level;
    auto maze = std::make_shared<MazeLayout>();
    maze->axes = {{{0, -2}, {0, 1}}};
    level.layout.maze = maze;
    level.layout.materialRegions = {circleRegion({-2, 0}, .6f, BoardMaterial::Grip)};
    level.layout.holes.push_back({{2, 0}, .7f});
    const BoardMesh mesh(level);
    constexpr float radius = .5f;
    expect(!mesh.clearSmoothFloor({.75f, 0}, radius) && !mesh.clearSmoothFloor({0, 1.75f}, radius) &&
               mesh.clearSmoothFloor({0, 2}, radius),
           "A plant must clear the fillet on the side and around the rounded end of a wall");
    expect(!mesh.clearSmoothFloor({-2, 1}, radius) && !mesh.clearSmoothFloor({2, 1}, radius) &&
               !mesh.clearSmoothFloor({3.4f, 0}, radius) && mesh.clearSmoothFloor({3.3f, 0}, radius) &&
               mesh.clearSmoothFloor({-2, 1.2f}, radius),
           "Roots on grass still need room for the whole group near gravel, pits and the perimeter");
    const float margin = GardenGrid::gravelMargin;
    expect(!mesh.clearSmoothFloor({-2, 1.1f + .5f * margin}, radius, margin) &&
               mesh.clearSmoothFloor({-2, 1.11f + margin}, radius, margin) &&
               mesh.clearSmoothFloor({2, 1.21f}, radius, margin),
           "Only gravel needs the extra space for loose edge stones and the soil blend");
    expect(mesh.materialAt(BoardSurface::Floor, {-2, .61f, 0}) == BoardMaterial::Smooth &&
               mesh.materialAt(BoardSurface::Floor, {-2, .59f, 0}) == BoardMaterial::Grip,
           "The visual transition preserves the physical boundary of an authored patch");

    LevelDefinition pads;
    pads.layout.halfSize = {8, 8};
    pads.layout.objects = {std::make_shared<StartAltar>(glm::vec2(-2.5f, -3.5f)),
                           std::make_shared<GoalAltar>(glm::vec2(2.5f, 3.5f)),
                           std::make_shared<CheckpointAltar>(glm::vec2(0, 0))};
    const BoardMesh paved(pads);
    for (const auto& object : pads.layout.objects)
    {
        const auto tip = object->seat().center + glm::vec2(object->outerRadius(), 0);
        expect(!paved.clearSmoothFloor(tip + glm::vec2(.09f, 0), .1f) &&
                   paved.clearSmoothFloor(tip + glm::vec2(.12f, 0), .1f),
               "A whole flower cluster must clear the arrow tip, even beside a flat slab");
    }

    const auto layout = makeRandomLevel(913);
    const BoardMesh generated(layout);
    const GardenGrid garden(generated);
    int flowers = 0;
    bool valid = true;
    for (const auto& group : garden.groups)
    {
        if (group.width == 0)
            continue;
        const glm::vec2 center = group.center;
        const float reach = .48f * group.width;
        for (const auto& object : layout.layout.objects)
            valid &= glm::distance(center, object->seat().center) > object->outerRadius() + reach;
        if (group.bits & 8u)
            ++flowers;
        for (const auto& edge : generated.wallOutline())
            valid &= distanceTo(center, edge) > reach + MazeLayout::fillet;
        valid &= glm::all(glm::lessThan(glm::abs(center) + reach + MazeLayout::fillet, generated.halfSize()));
        for (int y = -4; y <= 4; ++y)
            for (int x = -4; x <= 4; ++x)
            {
                const auto offset = glm::vec2(x, y) * ((reach + margin) / 4);
                if (glm::length(offset) < reach + margin - .01f)
                    valid &= generated.materialMap().at(center + offset).material != BoardMaterial::Grip;
            }
    }
    expect(valid && flowers > 0, "Generated flowers keep their entire projected footprint on the lawn");
    expect(garden.groups == GardenGrid(generated).groups,
           "Rebuilding the same layout keeps the same flowers");
}
} // namespace vt::checks
