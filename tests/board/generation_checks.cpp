#include "board_checks.h"
#include <cstdint>
#include <cstdio>
#include <exception>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>

namespace vt::checks
{
void layoutChecks()
{
    for (std::uint32_t seed = 0; seed < 1000; ++seed)
    {
        const auto layout = makeRandomLevel(seed);
        expect(layout.maze && layout.halfSize == glm::vec2(16, 20) && layout.holes.size() >= 12 &&
                   layout.holes.size() <= 16,
               "Each seed includes a full maze and its hazards");
        for (const auto& passage : layout.maze->passages)
            for (const auto& hole : layout.holes)
                expect(distanceTo(hole.center, passage) > hole.radius + .60f,
                       "A maximum-radius ball can cross each selected portal without jumping a pit");
        const auto edge = layout.halfSize - layout.goalRadius;
        for (const auto& site : layout.altars())
        {
            const float clearance = site.outerRadius() + MazeLayout::fillet;
            expect(glm::all(glm::lessThanEqual(glm::abs(site.center) + clearance, layout.halfSize)),
                   "All four altar arrows must fit inside the frame");
            for (const auto& axis : layout.maze->axes)
                expect(distanceTo(site.center, axis) >= clearance + MazeLayout::halfWidth,
                       "An altar arrow must clear wall bases");
            for (const auto& hole : layout.holes)
                expect(glm::distance(site.center, hole.center) >= site.outerRadius() + hole.radius,
                       "Altar arrows must stay clear of pit rims");
        }
        expect(glm::distance(layout.start, layout.goal) >= 3.5f && glm::abs(layout.start.x) < edge.x &&
                   glm::abs(layout.goal.x) < edge.x && glm::abs(layout.start.y) < edge.y &&
                   glm::abs(layout.goal.y) < edge.y,
               "Generated markers must be separated and fit inside the board");
        for (const auto& hole : layout.holes)
        {
            expect(glm::distance(layout.start, hole.center) >= hole.radius + layout.ball.radius &&
                       glm::distance(layout.goal, hole.center) >= hole.radius + layout.goalRadius,
                   "Generated markers must stay clear of holes");
        }
        for (const auto& checkpoint : layout.checkpoints)
        {
            expect(glm::distance(layout.start, checkpoint.center) >= checkpoint.radius + layout.ball.radius &&
                       glm::distance(layout.goal, checkpoint.center) >= checkpoint.radius + layout.goalRadius,
                   "Generated markers must stay clear of checkpoints");
        }
    }
}

void layoutMeshChecks()
{
    // The game draws any 32-bit seed. Spread the sample over that range and name each failure.
    // The step must differ from the retry step in generateMaze, or neighbouring seeds share a maze.
    for (std::uint32_t i = 0; i < 128; ++i)
    {
        const std::uint32_t seed = i * 1812433253u;
        for (const float relief : {0.f, 2.f})
        {
            BoardPhysicsSettings settings;
            settings.terrain = {relief, TerrainSettings::minScale};
            try
            {
                const BoardMesh mesh(makeRandomLevel(seed, settings));
                expect(!mesh.triangles().empty(), "A generated layout must produce a mesh");
            }
            catch (const std::exception& error)
            {
                std::fprintf(stderr, "Layout seed %u, relief %.0f: %s\n", static_cast<unsigned>(seed), relief,
                             error.what());
                expect(false, "Every sampled seed must produce a mesh");
            }
        }
    }
}
} // namespace vt::checks
