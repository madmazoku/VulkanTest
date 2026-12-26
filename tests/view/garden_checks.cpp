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
    level.maze = maze;
    level.materialRegions[0] = {BoardSurface::Floor, {-2, 0}, .6f, BoardMaterial::Grip};
    level.holes.push_back({{2, 0}, .7f});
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
    pads.halfSize = {8, 8};
    pads.checkpoints[0] = {{0, 0}, .77f};
    pads.checkpoints[1].center = {-2, 1};
    const BoardMesh paved(pads);
    expect(paved.clearSmoothFloor({-2, 1}, .1f), "Disabled checkpoints reserve no garden space");
    for (const auto& site : pads.altars())
    {
        if (site.radius == 0)
            continue;
        const auto tip = site.center + glm::vec2(site.outerRadius(), 0);
        expect(!paved.clearSmoothFloor(tip + glm::vec2(.09f, 0), .1f) &&
                   paved.clearSmoothFloor(tip + glm::vec2(.12f, 0), .1f),
               "A whole flower cluster must clear the arrow tip, even on a flat pad");
    }

    const auto layout = makeRandomLevel(913);
    const BoardMesh generated(layout);
    const GardenGrid garden(generated);
    int flowers = 0;
    bool valid = true;
    for (const auto& group : garden.groups)
    {
        if (group.z == 0)
            continue;
        const glm::vec2 center(group);
        const float reach = .48f * group.z;
        for (const auto& site : layout.altars())
            valid &= glm::distance(center, site.center) > site.outerRadius() + reach;
        if (std::uint32_t(group.w) & 8u)
            ++flowers;
        for (const auto& edge : generated.wallOutline())
            valid &= distanceTo(center, edge) > reach + MazeLayout::fillet;
        valid &= glm::all(glm::lessThan(glm::abs(center) + reach + MazeLayout::fillet, generated.halfSize()));
        for (int y = -4; y <= 4; ++y)
            for (int x = -4; x <= 4; ++x)
                valid &= !generated.floorPattern().roughAt(center + glm::vec2(x, y) * ((reach + margin) / 4));
    }
    expect(valid && flowers > 0, "Generated flowers keep their entire projected footprint on the lawn");
    expect(garden.groups == GardenGrid(generated).groups,
           "Rebuilding the same layout keeps the same flowers");
}
} // namespace vt::checks
