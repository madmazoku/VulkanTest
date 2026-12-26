#include "app/board_loader.h"
#include <SDL3/SDL_log.h>
#include <chrono>
#include <stdexcept>
#include <utility>

namespace vt
{
namespace
{
// A rare generated outline can defeat the floor mesher. Another seed is as good as the first one.
void resetRandomLevel(BoardSimulation& simulation, const BoardPhysicsSettings& settings, std::uint32_t seed)
{
    constexpr int attempts = 4;
    // Differs from the step of generateMaze, which would replay the same layout.
    for (int attempt = 1;; ++attempt, seed += 0x6a09e667u)
    {
        try
        {
            simulation.reset(makeRandomLevel(seed, settings));
            return;
        }
        catch (const std::logic_error& error)
        {
            SDL_Log("Layout seed %u failed (attempt %d of %d): %s", static_cast<unsigned>(seed), attempt,
                    attempts, error.what());
            if (attempt == attempts)
                throw;
        }
    }
}

LoadedBoard buildBoard(BoardSimulation simulation, const BoardPhysicsSettings& settings,
                       std::optional<std::uint32_t> seed)
{
    const auto previousMesh = simulation.mesh();
    if (seed)
        resetRandomLevel(simulation, settings, *seed);
    else
        simulation.restartWithPhysics(settings);
    LoadedBoard result{std::move(simulation), std::nullopt};
    if (result.simulation.mesh() != previousMesh)
        result.drawing.emplace(result.simulation.mesh());
    return result;
}
} // namespace

void BoardLoader::start(BoardSimulation current, const BoardPhysicsSettings& settings,
                        std::optional<std::uint32_t> seed)
{
    pending_ = std::async(std::launch::async, [current = std::move(current), settings, seed]() mutable
                          { return buildBoard(std::move(current), settings, seed); });
}

bool BoardLoader::ready() const
{
    return pending_.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

LoadedBoard BoardLoader::take()
{
    return pending_.get();
}
} // namespace vt
