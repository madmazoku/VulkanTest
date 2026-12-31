#include "board_checks.h"
#include "generator/random_level.h"
#include "play/simulation.h"
#include <cstdint>
#include <cstdio>
#include <exception>

namespace vt::checks
{
void layoutMeshChecks()
{
    // The game draws any 32-bit seed. Spread the sample over that range and name each failure.
    // The step must differ from the retry step in generateMaze, or neighbouring seeds share a maze.
    const auto checkSeed = [](std::uint32_t i)
    {
        const std::uint32_t seed = i * 1812433253u;
        for (const float relief : {0.f, TerrainSettings::maxRelief})
        {
            PhysicsSettings settings;
            settings.terrain = {relief, TerrainSettings::minScale};
            try
            {
                const BoardMesh mesh(makeRandomLevel(seed, settings));
                expect(!mesh.triangles().empty(), "A generated layout must produce a mesh");
            }
            catch (const std::exception& error)
            {
                std::fprintf(stderr, "Layout seed %u, relief %.1f: %s\n", static_cast<unsigned>(seed), relief,
                             error.what());
                expect(false, "Every sampled seed must produce a mesh");
            }
        }
    };
    forEachParallel(128, checkSeed);
}
} // namespace vt::checks
