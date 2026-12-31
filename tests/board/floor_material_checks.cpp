#include "board_checks.h"
#include "play/simulation.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <glm/geometric.hpp>
#include <vector>

namespace vt::checks
{
namespace
{
void regionShapeChecks()
{
    LevelDefinition level;
    // An L-shaped patch with a square opening, a plain stripe over it and a lawn over both.
    const std::vector<glm::vec2> corner{{-3, -4}, {2, -4}, {2, -1}, {-1, -1}, {-1, 3}, {-3, 3}};
    const std::vector<glm::vec2> opening{{-2.6f, -3}, {-2.6f, -2}, {-1.6f, -2}, {-1.6f, -3}};
    const std::vector<glm::vec2> stripe{{-4, 1}, {4, 2}, {4, 2.6f}, {-4, 1.6f}};
    const std::vector<glm::vec2> top{{-2.4f, 1}, {-1.8f, 1}, {-1.8f, 2.8f}, {-2.4f, 2.8f}};
    level.layout.materials.push_back({{}, .2f});
    const auto added = static_cast<BoardMaterial>(level.layout.materials.size() - 1);
    level.layout.materialRegions = {
        {BoardMaterial::Gravel, {corner, opening}}, {added, {stripe}}, {BoardMaterial::Lawn, {top}}};
    for (int i = 0; i < 6; ++i)
        level.layout.materialRegions.push_back(circleRegion({3, -3.5f + .8f * i}, .3f, added));
    const MaterialMap map(level.layout);
    bool same = true, measured = true;
    int compared = 0;
    for (int y = 0; y < 100; ++y)
        for (int x = 0; x < 80; ++x)
        {
            const auto p =
                (glm::vec2(x + .37f, y + .63f) / glm::vec2(80, 100) * 2.f - 1.f) * level.layout.halfSize;
            auto expected = BoardMaterial::Lawn;
            float border = gpu::materialReach;
            for (const auto& region : level.layout.materialRegions)
            {
                bool inside = false;
                for (const auto& contour : region.contours)
                {
                    inside = inside != contourContains(contour, p);
                    for (std::size_t i = 0; i < contour.size(); ++i)
                        border =
                            std::min(border, distanceTo(p, {contour[i], contour[(i + 1) % contour.size()]}));
                }
                if (inside)
                    expected = region.material;
            }
            const auto place = map.at(p);
            // The grid rounds the corners off by less than its step.
            if (border > MaterialMap::spacing)
            {
                ++compared;
                same &= place.material == expected;
            }
            // A covered border still limits the brute force distance, so the map may only exceed it.
            measured &= place.depth >= border - MaterialMap::spacing;
        }
    expect(compared > 3000 && same, "Regions of any shape and number cover the floor in their order");
    expect(measured, "The map measures the distance to the nearest border");
    const auto gravel = map.at({1.8f, -2.5f}), lawn = map.at({2.2f, -2.5f}), open = map.at({3.8f, 4.5f});
    expect(gravel.material == BoardMaterial::Gravel && gravel.neighbor == BoardMaterial::Lawn &&
               lawn.material == BoardMaterial::Lawn && lawn.neighbor == BoardMaterial::Gravel &&
               std::abs(gravel.depth - .2f) < .001f && std::abs(lawn.depth - .2f) < .001f,
           "Both sides of a border know the other material and the distance to it");
    expect(open.neighbor == open.material && std::abs(open.depth - gpu::materialReach) < .001f,
           "Far from a border there is no neighbour");

    const std::vector<glm::vec2> left{{-2, -2}, {0, -2}, {0, 2}, {-2, 2}};
    const std::vector<glm::vec2> right{{0, -2}, {2, -2}, {2, 2}, {0, 2}};
    level.layout.materialRegions = {{BoardMaterial::Gravel, {left}}, {added, {right}}};
    const MaterialMap touching(level.layout);
    expect(touching.at({-.2f, 0}).neighbor == added &&
               touching.at({.2f, 0}).neighbor == BoardMaterial::Gravel,
           "Regions with a common side are neighbours without the ground between them");
    // The side runs through the nodes of the map, where the distance to it is zero.
    bool covered = true;
    for (int i = -30; i <= 30; ++i)
        for (const float x : {-.01f, 0.f, .01f})
            covered &= touching.at({x, .06f * float(i)}).material != BoardMaterial::Lawn;
    expect(covered, "The ground does not show between regions with a common side");
    level.layout.materialRegions[1].material = BoardMaterial::Gravel;
    const MaterialMap joined(level.layout);
    expect(joined.at({0, 0}).material == BoardMaterial::Gravel && joined.at({0, 0}).depth > .4f,
           "A common side inside one material is not a border");
}
} // namespace

void floorMaterialMapChecks()
{
    regionShapeChecks();
    auto prototype = makePrototypeLevel();
    BoardSimulation board(prototype);
    expect(board.mesh()->materialAt(BoardSurface::Floor, {-1.4f, -1, 0}) == BoardMaterial::Gravel &&
               board.mesh()->materialAt(BoardSurface::Floor, {startPlace(prototype.layout).center, 0}) ==
                   BoardMaterial::Stone,
           "The starting layout has a repeatable comparison patch");

    std::atomic<int> coveredGravel = 0;
    std::atomic<bool> allStone = true;
    const auto checkAltars = [&](std::uint32_t seed)
    {
        const auto layout = makeRandomLevel(seed);
        const BoardMesh generated(layout);
        for (const auto& object : layout.layout.objects)
            for (int i = 0; i < 64; ++i)
            {
                const auto& altar = object->seat();
                const float angle = .4f * float(i);
                const float distance = altar.radius * (float(i) + .5f) / 65;
                const auto p = altar.center + distance * glm::vec2(std::cos(angle), std::sin(angle));
                coveredGravel += generated.materialMap().at(p).material == BoardMaterial::Gravel;
                const auto material = generated.materialAt(BoardSurface::Floor, {p, 0});
                if (material != BoardMaterial::Stone && material != BoardMaterial::Cup)
                    allStone = false;
            }
    };
    forEachParallel(32, checkAltars);
    expect(coveredGravel > 0 && allStone, "The slab of an altar hides the gravel under it");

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
                const auto p = ((glm::vec2(x + .37f, y + .63f) / glm::vec2(80, 90)) * 2.f - 1.f) *
                               layout.layout.halfSize;
                if (std::any_of(layout.layout.holes.begin(), layout.layout.holes.end(), [&](BoardHole h)
                                { return h.radius > 0 && glm::distance(p, h.center) < h.radius; }))
                    continue;
                ++playable;
                if (mesh->materialAt(BoardSurface::Floor, {p, 0}) == BoardMaterial::Gravel)
                    ++rough;
            }
        const float fraction = float(rough) / playable;
        lowest = std::min(lowest, fraction);
        highest = std::max(highest, fraction);
        expect(fraction >= .15f && fraction <= .20f &&
                   mesh->materialAt(BoardSurface::Frame, {}) == BoardMaterial::Border,
               "Generated roughness occupies the target fraction of playable floor only");
        auto tuned = layout.physics;
        tuned.ball.material.rollingResistance = .09f;
        board.restartWithPhysics(tuned);
        expect(mesh == board.mesh(), "Changing the ball preserves the layout");
    }
    const auto layout = makeRandomLevel(0);
    const BoardMesh original(layout), replay(makeRandomLevel(0)), another(makeRandomLevel(1));
    const auto nodes = original.materialMap().nodes();
    expect(makeRandomLevel(0).layout.materialRegions == layout.layout.materialRegions &&
               std::ranges::equal(nodes, replay.materialMap().nodes()) &&
               !std::ranges::equal(nodes, another.materialMap().nodes()),
           "Equal seeds outline the same patches and different seeds change them");
    auto overridden = layout;
    overridden.layout.materialRegions.push_back(circleRegion({0, 0}, 40, BoardMaterial::Lawn));
    const BoardMesh overrideMesh(overridden);
    bool found = false;
    for (auto vertex : original.vertices())
        if (original.materialAt(BoardSurface::Floor, vertex) == BoardMaterial::Gravel)
        {
            found = true;
            expectEqual(overrideMesh.materialAt(BoardSurface::Floor, vertex), BoardMaterial::Lawn,
                        "Later regions cover generated patches");
            break;
        }
    expect(found, "The override test must actually find generated rough floor");
    std::printf("Generated rough floor over 16 layouts: %.1f to %.1f percent\n", 100 * lowest, 100 * highest);
}
} // namespace vt::checks
