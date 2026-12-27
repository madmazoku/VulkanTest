#include "board_checks.h"
#include "play/simulation.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <glm/geometric.hpp>

namespace vt::checks
{
void floorPatternChecks()
{
    auto prototype = makePrototypeLevel();
    BoardSimulation board(prototype);
    const auto& patch = prototype.materialRegions.front();
    expect(board.mesh()->materialAt(BoardSurface::Floor, {patch.center, 0}) == BoardMaterial::Grip &&
               board.mesh()->materialAt(BoardSurface::Floor, {startPlace(prototype).center, 0}) ==
                   BoardMaterial::Smooth,
           "The starting layout has a repeatable comparison patch");

    int coveredGravel = 0;
    bool smoothStone = true;
    for (std::uint32_t seed = 0; seed < 32; ++seed)
    {
        const auto layout = makeRandomLevel(seed);
        const BoardMesh generated(layout);
        for (const auto& object : layout.objects)
            for (int i = 0; i < 64; ++i)
            {
                const auto& altar = object->seat();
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
                   mesh->materialAt(BoardSurface::Frame, {}) == BoardMaterial::Border,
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
    overridden.materialRegions[0] = {{0, 0}, 40, BoardMaterial::Smooth};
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
} // namespace vt::checks
