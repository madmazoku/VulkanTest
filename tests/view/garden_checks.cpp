#include "level/altar.h"
#include "play/simulation.h"
#include "view/garden_grid.h"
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
    level.layout.materialRegions = {circleRegion({-2, 0}, .6f, BoardMaterial::Gravel)};
    level.layout.holes.push_back({{2, 0}, .7f});
    const BoardMesh mesh(level);
    constexpr float radius = .5f;
    expect(!roomForPlants(mesh, {.75f, 0}, radius) && !roomForPlants(mesh, {0, 1.75f}, radius) &&
               roomForPlants(mesh, {0, 2}, radius),
           "A plant must clear the fillet on the side and around the rounded end of a wall");
    expect(!roomForPlants(mesh, {-2, 1}, radius) && !roomForPlants(mesh, {2, 1}, radius) &&
               !roomForPlants(mesh, {3.4f, 0}, radius) && roomForPlants(mesh, {3.3f, 0}, radius) &&
               roomForPlants(mesh, {-2, 1.2f}, radius),
           "Roots on grass still need room for the whole group near gravel, pits and the perimeter");
    const float margin = GardenGrid::gravelMargin;
    expect(!roomForPlants(mesh, {-2, 1.1f + .5f * margin}, radius, margin) &&
               roomForPlants(mesh, {-2, 1.11f + margin}, radius, margin) &&
               roomForPlants(mesh, {2, 1.21f}, radius, margin),
           "Only gravel needs the extra space for loose edge stones and the soil blend");
    expect(mesh.materialAt(BoardSurface::Floor, {-2, .61f, 0}) == BoardMaterial::Lawn &&
               mesh.materialAt(BoardSurface::Floor, {-2, .59f, 0}) == BoardMaterial::Gravel,
           "The visual transition preserves the physical boundary of an authored patch");

    LevelDefinition pads;
    pads.layout.halfSize = {8, 8};
    pads.layout.objects = {std::make_shared<StartAltar>(glm::vec2(-2.5f, -3.5f)),
                           std::make_shared<GoalAltar>(glm::vec2(2.5f, 3.5f)),
                           std::make_shared<CheckpointAltar>(glm::vec2(0, 0))};
    const BoardMesh paved(pads);
    for (const auto& object : pads.layout.objects)
    {
        const auto& arrow = object->parts()[1].area;
        const auto tip = arrow.axis.b + glm::vec2(arrow.radius, 0);
        expect(!roomForPlants(paved, tip + glm::vec2(.09f, 0), .1f) &&
                   roomForPlants(paved, tip + glm::vec2(.12f, 0), .1f),
               "A whole flower cluster must clear the arrow tip, even beside a flat slab");
    }

    class Strip final : public BoardObject
    {
      public:
        Strip() : BoardObject({}, 0, {{{{{-2, 0}, {2, 0}}, .2f}, BoardMaterial::Stone}}) {}
    };
    LevelDefinition strip;
    strip.layout.objects = {std::make_shared<Strip>()};
    const BoardMesh stripMesh(strip);
    const glm::vec2 end{1.9f, 0};
    expect(
        stripMesh.materialAt(BoardSurface::Floor, {end, 0}) == BoardMaterial::Stone &&
            stripMesh.materialMap().at(end).material == BoardMaterial::Stone &&
            !roomForPlants(stripMesh, end, .15f) && roomForPlants(stripMesh, {0, 1.5f}, .15f),
        "A seatless strip has a shared visual and physical material and excludes plants along its footprint");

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
            valid &= !object->overlapsFloor(FloorArea::disc(center, reach));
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
                    valid &= generated.materialMap().at(center + offset).material != BoardMaterial::Gravel;
            }
    }
    expect(valid && flowers > 0, "Generated flowers keep their entire projected footprint on the lawn");
    expect(garden.groups == GardenGrid(generated).groups,
           "Rebuilding the same layout keeps the same flowers");
}
} // namespace vt::checks
