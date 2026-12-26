#include "board_checks.h"
#include "board_visual_geometry.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>
#include <memory>

namespace vt::checks
{
void grassTrailChecks()
{
    GrassTrail trail;
    const auto touch = [&](unsigned tick, glm::vec2 point)
    { trail.update(tick, standardBallRadius, FloorContact{BoardMaterial::Smooth, 0, point}); };
    for (unsigned i = 0; i <= 240; ++i)
    {
        // A turn followed by a reversal and a change of speed on the same line.
        if (i <= 80)
            touch(i, {.04f * i, 0});
        else if (i <= 160)
            touch(i, {3.2f, .04f * (i - 80)});
        else
            touch(i, {3.2f, 3.2f - .02f * (i - 160)});
    }
    const auto path = trail.samples();
    expect(!path.empty() && path.size() <= GrassTrail::capacity && path.front().tick == 0 &&
               path.back().tick == 240 && std::ranges::count(path, true, &GrassTrail::Sample::start) == 1,
           "A compressed continuous roll retains its endpoints and has no gaps");
    expect(std::ranges::find(path, 80, &GrassTrail::Sample::tick) != path.end() &&
               std::ranges::find(path, 160, &GrassTrail::Sample::tick) != path.end(),
           "Compression preserves a tight turn and a bounce");
    for (unsigned i = 241; i <= 350; ++i)
        touch(i, {3.2f, 1.6f});
    expect(std::ranges::find(trail.samples(), 240, &GrassTrail::Sample::tick) != trail.samples().end(),
           "Standing still must not refresh the approach to the stopping point");
    trail.update(351, standardBallRadius, FloorContact{BoardMaterial::Grip, 1.f, {3, 1}});
    touch(352, {2, 1});
    expect(trail.samples().back().start, "Grass after gravel starts a separate stroke");
    trail.update(352 + GrassTrail::lifetimeTicks - 1, standardBallRadius, {});
    expect(trail.samples().size() == 1, "The last footprint recovers for three simulation seconds");
    trail.update(352 + GrassTrail::lifetimeTicks, standardBallRadius, {});
    expect(trail.samples().empty(), "No footprint survives the recovery period");
    for (unsigned i = 0; i < 100; ++i)
    {
        touch(800 + 2 * i, {float(i), 0});
        trail.update(801 + 2 * i, standardBallRadius, {});
    }
    expect(trail.samples().size() == GrassTrail::capacity &&
               std::ranges::all_of(trail.samples(), &GrassTrail::Sample::start),
           "Even when full, disconnected prints cannot become a continuous line");

    LevelDefinition level;
    BoardSimulation ride(level);
    steps(ride, 48, {1, 0});
    const auto takeoff = ride.frame().tick;
    ride.step({}, 0, {}, ride.hopSpeed());
    steps(ride, 30);
    expect(!ride.frame().floorContact && !ride.frame().grassTrail.samples().empty() &&
               ride.frame().grassTrail.samples().back().tick == takeoff,
           "Airborne travel leaves no marks after takeoff");
    bool stamped = false;
    for (int i = 0; i < 120 && !ride.frame().floorContact; ++i)
    {
        ride.step({}, 0);
        const auto marks = ride.frame().grassTrail.samples();
        if (!marks.empty() && marks.back().tick == ride.frame().tick && !ride.frame().floorContact)
            stamped |= marks.back().start;
    }
    expect(stamped && ride.frame().floorContact, "A brief landing before rebound leaves a separate mark");
    ride.restartWithPhysics(level.physicsSettings());
    expect(ride.frame().grassTrail.samples().size() == 1 &&
               ride.frame().grassTrail.samples().front().point == level.start,
           "Restarting with physics edits leaves only the new spawn contact");
    steps(ride, 60, {1, 0});
    steps(ride, 1600);
    const auto rest = ride.frame().grassTrail.samples();
    expect(rest.size() == 1 && rest.front().start && rest.front().tick == ride.frame().tick,
           "After the approach has recovered only the footprint under the resting ball remains");
}

void floorPatternChecks()
{
    auto prototype = makePrototypeLevel();
    BoardSimulation board(prototype);
    const auto& patch = prototype.materialRegions.front();
    expect(board.mesh()->materialAt(BoardSurface::Floor, {patch.center, 0}) == BoardMaterial::Grip &&
               board.mesh()->materialAt(BoardSurface::Floor, {prototype.start, 0}) == BoardMaterial::Smooth,
           "The starting layout has a repeatable comparison patch");

    int coveredGravel = 0;
    bool smoothStone = true;
    for (std::uint32_t seed = 0; seed < 32; ++seed)
    {
        const auto layout = makeRandomLevel(seed);
        const BoardMesh generated(layout);
        for (const auto& altar : layout.altars())
            for (int i = 0; i < 64; ++i)
            {
                const float angle = .4f * float(i);
                const float distance = altar.radius * altar.rim * (float(i) + .5f) / 65;
                const auto p = altar.center + distance * glm::vec2(std::cos(angle), std::sin(angle));
                coveredGravel += generated.floorPattern().roughAt(p);
                smoothStone &= generated.materialAt(BoardSurface::Floor, {p, 0}) != BoardMaterial::Grip;
            }
    }
    expect(coveredGravel > 0 && smoothStone, "Altar stone hides the friction of gravel under it");

    float lowest = 1, highest = 0;
    for (std::uint32_t seed = 0; seed < 16; ++seed)
    {
        auto layout = makeRandomLevel(seed);
        board.reset(layout);
        const auto mesh = board.mesh();
        const auto profiles = mesh->wallNormals();
        const auto first = mesh->vertices().size() - profiles.size();
        bool outward = true;
        for (const auto& t : mesh->triangles())
        {
            if (t.surface == BoardSurface::WallTop)
                outward &= t.normal.z > .999f;
            if (t.vertices[0] < first)
                continue;
            const auto [a, b, c] = t.vertices;
            outward &= glm::dot(t.normal, glm::vec3(profiles[a - first] + profiles[b - first] +
                                                    profiles[c - first])) >= -.005f;
        }
        expect(outward, "Generated wall profiles must face outward at tight junctions");
        int playable = 0, rough = 0;
        for (int y = 0; y < 90; ++y)
            for (int x = 0; x < 80; ++x)
            {
                const auto p =
                    ((glm::vec2(x + .37f, y + .63f) / glm::vec2(80, 90)) * 2.f - 1.f) * layout.halfSize;
                if (std::any_of(layout.holes.begin(), layout.holes.end(), [&](BoardHole h)
                                { return h.radius > 0 && glm::distance(p, h.center) < h.radius; }))
                    continue;
                ++playable;
                if (mesh->materialAt(BoardSurface::Floor, {p, 0}) == BoardMaterial::Grip)
                    ++rough;
            }
        const float fraction = float(rough) / playable;
        lowest = std::min(lowest, fraction);
        highest = std::max(highest, fraction);
        expect(fraction >= .15f && fraction <= .20f &&
                   mesh->materialAt(BoardSurface::West, {}) == BoardMaterial::Border,
               "Generated roughness occupies the target fraction of playable floor only");
        auto tuned = layout.physicsSettings();
        tuned.surfaces[static_cast<std::size_t>(BoardMaterial::Grip)].rollingResistance = .14f;
        tuned.ball.material.rollingResistance = .09f;
        board.restartWithPhysics(tuned);
        expect(mesh == board.mesh(), "Changing a finish or ball preserves the layout");
    }
    const auto layout = makeRandomLevel(0);
    const BoardMesh original(layout), replay(makeRandomLevel(0)), another(makeRandomLevel(1));
    expect(original.floorPattern().samples() == replay.floorPattern().samples() &&
               original.floorPattern().samples() != another.floorPattern().samples(),
           "Equal seeds reconstruct the field and different seeds change the surface pattern");
    auto overridden = layout;
    overridden.materialRegions[0] = {BoardSurface::Floor, {0, 0}, 40, BoardMaterial::Smooth};
    const BoardMesh overrideMesh(overridden);
    bool found = false;
    for (auto vertex : original.vertices())
        if (original.materialAt(BoardSurface::Floor, vertex) == BoardMaterial::Grip)
        {
            found = true;
            expect(overrideMesh.materialAt(BoardSurface::Floor, vertex) == BoardMaterial::Smooth,
                   "Authored regions override generated patches");
            break;
        }
    expect(found, "The override test must actually find generated rough floor");
    std::printf("Generated rough floor over 16 layouts: %.1f to %.1f percent\n", 100 * lowest, 100 * highest);
}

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
